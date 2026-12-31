#include <gtest/gtest.h>

#include "vanguard/bridge/stage.h"
#include "vanguard/random/random.h"
#include "vanguard/rhea/model.h"
#include "vanguard/rhea/rhea.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/morning.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/rulebook.h"
#include "vanguard/sim/start.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace vanguard::sim
{
namespace
{

int extractDayNumber(const std::filesystem::path & p)
{
	const std::string name = p.stem().string();
	const auto dash = name.rfind('-');
	if(dash == std::string::npos)
		return 0;
	try
	{
		return std::stoi(name.substr(dash + 1));
	}
	catch(...)
	{
		return 0;
	}
}

std::vector<std::filesystem::path> loadSortedViews(const std::string & dirPath)
{
	const std::filesystem::path dir = dirPath;
	if(!std::filesystem::exists(dir))
		return {};
	std::vector<std::filesystem::path> files;
	for(const auto & entry : std::filesystem::directory_iterator(dir))
	{
		if(!entry.is_regular_file())
			continue;
		const std::string fname = entry.path().filename().string();
		if(fname.rfind("day-", 0) == 0 || fname.rfind("belief-0-", 0) == 0)
			files.push_back(entry.path());
	}
	std::sort(files.begin(), files.end(), [](const std::filesystem::path & a, const std::filesystem::path & b)
	{
		const int da = extractDayNumber(a);
		const int db = extractDayNumber(b);
		if(da != db)
			return da < db;
		return a.filename().string() < b.filename().string();
	});
	return files;
}

std::vector<std::filesystem::path> sampleSlice(const std::vector<std::filesystem::path> & all, size_t begin, size_t end, size_t maxViews)
{
	if(begin >= end || begin >= all.size())
		return {};
	end = std::min(end, all.size());
	const size_t count = end - begin;
	if(count <= maxViews)
		return std::vector<std::filesystem::path>(all.begin() + static_cast<ptrdiff_t>(begin), all.begin() + static_cast<ptrdiff_t>(end));
	std::vector<std::filesystem::path> sampled;
	const size_t stride = std::max<size_t>(1, count / maxViews);
	for(size_t i = begin; i < end && sampled.size() < maxViews; i += stride)
		sampled.push_back(all[i]);
	return sampled;
}

void evaluateBeatRandom(const std::vector<std::filesystem::path> & files, const RheaOptions & opts, const char * label)
{
	ASSERT_FALSE(files.empty()) << label;
	std::mt19937_64 rng(0xC0FFEE1234ULL);
	RatioOdds odds;
	int wins = 0;
	int tested = 0;
	double rheaSum = 0.0;
	double randSum = 0.0;

	for(const auto & path : files)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in)) << path.string();
		const Start st = read(in);
		const Atlas atlas(st);
		const CandidateSet cs = buildCandidateSet(
			st, atlas, odds, opts.weights, opts.maxCandidatesPerHero, {}, {}, {}, {});

		bool hasAny = false;
		for(const auto & ht : cs.byHero)
			if(!ht.entries.empty())
				hasAny = true;
		if(!hasAny)
			continue;

		RheaPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
		(void)planner.planDayWithAtlas(st, atlas);
		const double rheaScore = planner.lastDiagnostics().bestFitness;

		Genome rndGenome;
		rndGenome.heroes.resize(cs.byHero.size());
		for(size_t h = 0; h < cs.byHero.size(); ++h)
		{
			rndGenome.heroes[h].resize(static_cast<size_t>(opts.horizon));
			const auto & entries = cs.byHero[h].entries;
			if(entries.empty())
				continue;
			std::uniform_int_distribution<int> d(0, static_cast<int>(entries.size()) - 1);
			for(int t = 0; t < opts.horizon; ++t)
			{
				const int s = d(rng);
				rndGenome.heroes[h][static_cast<size_t>(t)] = {entries[static_cast<size_t>(s)].kind, s};
			}
		}
		rndGenome.towns.resize(cs.townSeats.size());
		for(size_t ti = 0; ti < cs.townSeats.size(); ++ti)
		{
			const int n = static_cast<int>(cs.feasibleBuildIndices[ti].size());
			if(n > 0)
			{
				std::uniform_int_distribution<int> d(0, n - 1);
				rndGenome.towns[ti].priority = d(rng);
			}
		}
		const double randScore = evaluateGenome(st, cs, rndGenome, odds, opts.weights, opts.horizon).total;

		rheaSum += rheaScore;
		randSum += randScore;
		if(rheaScore > randScore)
			++wins;
		++tested;
	}

	ASSERT_GT(tested, 0) << label;
	EXPECT_GT(rheaSum / tested, randSum / tested) << label << ": RHEA mean did not beat random";
	EXPECT_GE(static_cast<double>(wins) / static_cast<double>(tested), 0.80) << label << ": RHEA win rate < 80%";
}

double kingdomScore(const Position & pos, const Atlas & atlas)
{
	const int64_t gold = pos.purse[Res::Gold];
	const int64_t income = pos.income[Res::Gold];
	int64_t army = 0;
	for(const Captain & cap : pos.captains)
		army += cap.army.total();
	for(const Seat & seat : pos.seats)
		army += seat.garrison.total();
	int owned = 0;
	for(Node n = 0; n < atlas.size(); ++n)
		if(atlas.node(n).kind == NodeKind::Place && (pos.marks[n] & Taken))
			++owned;
	return static_cast<double>(gold) + static_cast<double>(income) * 10.0 + static_cast<double>(army) + static_cast<double>(owned) * 500.0;
}

}

TEST(RheaGeneralityTest, BeatsRandomOnDevCorpus)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	RheaOptions opts;
	opts.population = 16;
	opts.maxGenerations = 12;
	opts.maxRollouts = 192;
	evaluateBeatRandom(sampleSlice(all, 0, all.size() / 2, 12), opts, "dev");
}

TEST(RheaGeneralityTest, BeatsRandomOnHeldOutCorpora)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	RheaOptions opts;
	opts.population = 16;
	opts.maxGenerations = 12;
	opts.maxRollouts = 192;
	evaluateBeatRandom(sampleSlice(all, all.size() / 2, all.size(), 12), opts, "held-out");
}

TEST(RheaGeneralityTest, StrategyParametersChangeDecisions)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	const auto views = sampleSlice(all, 0, all.size() / 2, 8);

	int horizonDiffs = 0;
	int popDiffs = 0;
	int mutDiffs = 0;
	int weightDiffs = 0;

	RheaOptions base;
	base.population = 16;
	base.maxGenerations = 12;
	base.maxRollouts = 192;

	for(const auto & path : views)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in)) << path.string();
		const Start st = read(in);
		const Atlas atlas(st);

		RheaPlanner pBase([&]() { return st; }, std::make_shared<RatioOdds>(), base);
		(void)pBase.planDayWithAtlas(st, atlas);
		const std::string sigBase = pBase.lastDiagnostics().signature();

		auto oH = base;
		oH.horizon = 2;
		RheaPlanner pH([&]() { return st; }, std::make_shared<RatioOdds>(), oH);
		(void)pH.planDayWithAtlas(st, atlas);
		if(pH.lastDiagnostics().signature() != sigBase)
			++horizonDiffs;

		auto oP = base;
		oP.population = 6;
		RheaPlanner pP([&]() { return st; }, std::make_shared<RatioOdds>(), oP);
		(void)pP.planDayWithAtlas(st, atlas);
		if(pP.lastDiagnostics().signature() != sigBase)
			++popDiffs;

		auto oM = base;
		oM.mutationRate = 0.45;
		RheaPlanner pM([&]() { return st; }, std::make_shared<RatioOdds>(), oM);
		(void)pM.planDayWithAtlas(st, atlas);
		if(pM.lastDiagnostics().signature() != sigBase)
			++mutDiffs;

		auto oW = base;
		oW.weights.wIncome = 4.0;
		oW.weights.wLoss = 0.2;
		RheaPlanner pW([&]() { return st; }, std::make_shared<RatioOdds>(), oW);
		(void)pW.planDayWithAtlas(st, atlas);
		if(pW.lastDiagnostics().signature() != sigBase)
			++weightDiffs;
	}

	EXPECT_GT(horizonDiffs, 0) << "horizon is a dead parameter";
	EXPECT_GT(popDiffs, 0) << "population is a dead parameter";
	EXPECT_GT(mutDiffs, 0) << "mutationRate is a dead parameter";
	EXPECT_GT(weightDiffs, 0) << "weights are dead parameters";
}

TEST(RheaGeneralityTest, BeatsRandomInFullSimulatedMatches)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";

	auto dev = sampleSlice(all, 0, all.size() / 2, 3);
	auto held = sampleSlice(all, all.size() / 2, all.size(), 3);
	std::vector<std::filesystem::path> views = dev;
	views.insert(views.end(), held.begin(), held.end());

	constexpr int daysPerMatch = 5;
	const uint64_t seeds[] = {0x1111222233334444ULL, 0x9999AAAABBBBCCCCULL};
	int wins = 0;
	int matches = 0;
	double rheaSum = 0.0;
	double randomSum = 0.0;

	for(const auto & path : views)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in)) << path.string();
		const Start st = read(in);
		const Atlas atlas(st);
		const RatioOdds odds;
		const Rulebook rules(atlas, odds);
		const Position initial = first(atlas, 1);

		for(uint64_t seed : seeds)
		{
			Position posRhea = initial;
			Stage stageRhea(rules, posRhea);
			RheaOptions opts;
			opts.rounds = 2;
			opts.population = 12;
			opts.maxGenerations = 8;
			opts.maxRollouts = 96;
			RheaPlanner rhea([&]() { return morning(rules, posRhea, false); }, std::make_shared<RatioOdds>(), opts);
			for(int d = 0; d < daysPerMatch; ++d)
			{
				(void)rhea.takeTurn(stageRhea);
				stageRhea.endDay();
			}

			Position posRnd = initial;
			Stage stageRnd(rules, posRnd);
			RandomOptions rOpts;
			rOpts.seed = seed;
			RandomPlanner rnd(rOpts);
			for(int d = 0; d < daysPerMatch; ++d)
			{
				(void)rnd.takeTurn(stageRnd);
				stageRnd.endDay();
			}

			const double sRhea = kingdomScore(posRhea, atlas);
			const double sRnd = kingdomScore(posRnd, atlas);
			rheaSum += sRhea;
			randomSum += sRnd;
			if(sRhea > sRnd)
				++wins;
			++matches;
		}
	}

	ASSERT_GT(matches, 0);
	EXPECT_GT(rheaSum / matches, randomSum / matches) << "RHEA mean kingdom score did not beat random";
	EXPECT_GT(static_cast<double>(wins) / static_cast<double>(matches), 0.50) << "RHEA win rate vs random <= 0.50";
}

}
