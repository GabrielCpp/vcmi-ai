#include <gtest/gtest.h>

#include "vanguard/bridge/stage.h"
#include "vanguard/random/random.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/morning.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/rulebook.h"
#include "vanguard/sim/start.h"
#include "vanguard/utility/utility.h"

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

std::vector<std::filesystem::path> loadViewsFrom(const std::string & dirPath, size_t maxViews)
{
	const auto all = loadSortedViews(dirPath);
	return sampleSlice(all, 0, all.size(), maxViews);
}

void evaluateBeatRandom(const std::vector<std::filesystem::path> & files, const UtilityOptions & opts, const char * label)
{
	ASSERT_FALSE(files.empty()) << label;
	std::mt19937_64 rng(0xBADC0FFEULL);
	int comparisons = 0;
	int wins = 0;
	double plannerSum = 0.0;
	double randomSum = 0.0;
	double maxEvalMs = 0.0;

	for(const auto & path : files)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in)) << path.string();
		const Start st = read(in);
		const Atlas atlas(st);
		UtilityPlanner planner([st]() { return st; }, std::make_shared<RatioOdds>(), opts);
		(void)planner.planDayWithAtlas(st, atlas);
		const UtilityDiagnostics & diag = planner.lastDiagnostics();
		maxEvalMs = std::max(maxEvalMs, diag.evalMs);

		for(const UtilityCandidate & chosen : diag.chosenHeroCandidates)
		{
			std::vector<const UtilityCandidate *> pool;
			for(const UtilityCandidate & cand : diag.feasibleHeroCandidates)
				if(cand.actor == chosen.actor)
					pool.push_back(&cand);
			if(pool.size() < 2)
				continue;
			std::uniform_int_distribution<size_t> dist(0, pool.size() - 1);
			double trialSum = 0.0;
			constexpr int trials = 64;
			for(int t = 0; t < trials; ++t)
				trialSum += pool[dist(rng)]->payoffPerDay;
			const double randMean = trialSum / static_cast<double>(trials);
			plannerSum += chosen.payoffPerDay;
			randomSum += randMean;
			if(chosen.payoffPerDay > randMean)
				++wins;
			++comparisons;
		}
	}

	EXPECT_LT(maxEvalMs, 18000.0) << label;
	ASSERT_GT(comparisons, 0) << label;
	const double winRate = static_cast<double>(wins) / static_cast<double>(comparisons);
	EXPECT_GT(plannerSum / comparisons, randomSum / comparisons) << label << " mean payoff/day did not beat random";
	EXPECT_GT(winRate, 0.50) << label << " win rate <= 0.50 (" << winRate << ")";
}

}

TEST(UtilityGeneralityTest, BeatsRandomOnDevCorpus)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 4)
		GTEST_SKIP() << "Dev corpus not present";
	const auto devFiles = sampleSlice(all, 0, all.size() / 2, 16);
	evaluateBeatRandom(devFiles, UtilityOptions{}, "dev");
}

TEST(UtilityGeneralityTest, BeatsRandomOnHeldOutCorpora)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 4)
		GTEST_SKIP() << "Held-out corpus views not present";
	const auto heldOut = sampleSlice(all, all.size() / 2, all.size(), 16);
	evaluateBeatRandom(heldOut, UtilityOptions{}, "held-out");
}

TEST(UtilityGeneralityTest, StrategyParametersChangeDecisions)
{
	const auto files = loadViewsFrom("data/corpora/2026-12-19_13-32_Shattered_Odys/views", 16);
	if(files.empty())
		GTEST_SKIP() << "Dev corpus not present";

	UtilityOptions base;
	int cautionDiffs = 0;
	int slopeDiffs = 0;
	int urgencyDiffs = 0;
	int strikeDiffs = 0;
	int profileDiffs = 0;

	for(const auto & path : files)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in));
		const Start st = read(in);
		const Atlas atlas(st);

		auto sigOf = [&](const UtilityOptions & opts)
		{
			UtilityPlanner p([st]() { return st; }, std::make_shared<RatioOdds>(), opts);
			(void)p.planDayWithAtlas(st, atlas);
			return p.lastDiagnostics().signature();
		};

		const std::string baseSig = sigOf(base);

		UtilityOptions oCautionHigh = base;
		oCautionHigh.caution = 0.96;
		UtilityOptions oCautionLow = base;
		oCautionLow.caution = 0.20;
		const std::string cHi = sigOf(oCautionHigh);
		const std::string cLo = sigOf(oCautionLow);
		if(cHi != baseSig || cLo != baseSig || cHi != cLo)
			++cautionDiffs;

		UtilityOptions oSlope = base;
		oSlope.curveSlope = 8.0;
		if(sigOf(oSlope) != baseSig)
			++slopeDiffs;

		UtilityOptions oUrgency = base;
		oUrgency.urgencyWeight = 2.8;
		if(sigOf(oUrgency) != baseSig)
			++urgencyDiffs;

		UtilityOptions oStrikeLow = base;
		oStrikeLow.strikeBar = 0.30;
		UtilityOptions oStrikeHigh = base;
		oStrikeHigh.strikeBar = 0.96;
		const std::string sLo = sigOf(oStrikeLow);
		const std::string sHi = sigOf(oStrikeHigh);
		if(sLo != baseSig || sHi != baseSig || sLo != sHi)
			++strikeDiffs;

		UtilityOptions oProfile = base;
		oProfile.profileWeights.logisticsWeight = 3.0;
		oProfile.profileWeights.earthMagicWeight = 3.0;
		oProfile.profileWeights.necromancyWeight = 3.0;
		if(sigOf(oProfile) != baseSig)
			++profileDiffs;
	}

	EXPECT_GT(cautionDiffs, 0) << "caution is a dead parameter";
	EXPECT_GT(slopeDiffs, 0) << "curveSlope is a dead parameter";
	EXPECT_GT(urgencyDiffs, 0) << "urgencyWeight is a dead parameter";
	EXPECT_GT(strikeDiffs, 0) << "strikeBar is a dead parameter";
	EXPECT_GT(profileDiffs, 0) << "profileWeights are dead parameters";
}

namespace
{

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

TEST(UtilityGeneralityTest, BeatsRandomInFullSimulatedMatches)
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
	double utilitySum = 0.0;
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
			Position posU = initial;
			Stage stageU(rules, posU);
			UtilityOptions opts;
			opts.rounds = 2;
			UtilityPlanner utility([&]() { return morning(rules, posU, false); }, std::make_shared<RatioOdds>(), opts);
			for(int d = 0; d < daysPerMatch; ++d)
			{
				(void)utility.takeTurn(stageU);
				stageU.endDay();
			}

			Position posR = initial;
			Stage stageR(rules, posR);
			RandomOptions rOpts;
			rOpts.seed = seed;
			RandomPlanner rnd(rOpts);
			for(int d = 0; d < daysPerMatch; ++d)
			{
				(void)rnd.takeTurn(stageR);
				stageR.endDay();
			}

			const double scoreU = kingdomScore(posU, atlas);
			const double scoreR = kingdomScore(posR, atlas);
			utilitySum += scoreU;
			randomSum += scoreR;
			if(scoreU > scoreR)
				++wins;
			++matches;
		}
	}

	ASSERT_GT(matches, 0);
	EXPECT_GT(utilitySum / matches, randomSum / matches) << "utility mean kingdom score did not beat random";
	EXPECT_GT(static_cast<double>(wins) / static_cast<double>(matches), 0.50) << "utility win rate vs random <= 0.50";
}

}
