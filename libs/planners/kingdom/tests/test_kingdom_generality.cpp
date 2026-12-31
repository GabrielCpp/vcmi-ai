#include <gtest/gtest.h>

#include "vanguard/bridge/stage.h"
#include "vanguard/kingdom/intent.h"
#include "vanguard/kingdom/kingdom.h"
#include "vanguard/random/random.h"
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

std::vector<std::unique_ptr<AimSource>> makeSources()
{
	std::vector<std::unique_ptr<AimSource>> sources;
	sources.push_back(std::make_unique<CollectSource>());
	sources.push_back(std::make_unique<OpenSource>());
	sources.push_back(std::make_unique<GatherSource>());
	sources.push_back(std::make_unique<EnlistSource>());
	sources.push_back(std::make_unique<ExploreSource>());
	sources.push_back(std::make_unique<CarrySource>());
	return sources;
}

void evaluateBeatRandom(const std::vector<std::filesystem::path> & files, const char * label)
{
	ASSERT_FALSE(files.empty()) << label;
	std::mt19937_64 rng(0xBADC0FFEULL);
	int comparisons = 0;
	int wins = 0;
	double plannerSum = 0.0;
	double randomSum = 0.0;

	const auto sources = makeSources();
	const StrengthForecast forecast;
	Yield yield;
	yield.horizonDays = 28;
	const std::set<Ban> banned;

	for(const auto & path : files)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in)) << path.string();
		const Start st = read(in);
		const Atlas atlas(st);
		const RatioOdds odds;
		const Rulebook rules(atlas, odds);
		Position pos = first(atlas, 1);
		Stage stage(rules, pos);

		const Land land = survey(stage);
		const std::vector<Prize> prizes = stage.prizes();
		const std::vector<Guard> guards = stage.guards();
		const std::vector<Town> towns = stage.towns();
		const std::vector<Dwelling> dwellings = stage.dwellings();
		const std::vector<Hero> heroes = stage.heroes();
		const Resources liquid = stage.purse();
		const Situation situation{stage, land, prizes, guards, towns, dwellings, heroes, liquid, forecast, yield, banned};

		for(const Hero & hero : heroes)
		{
			if(hero.movePoints <= 0)
				continue;
			std::vector<Aim> pool;
			for(const auto & src : sources)
			{
				auto proposed = src->propose(hero, situation);
				pool.insert(pool.end(), proposed.begin(), proposed.end());
			}
			if(pool.size() < 2)
				continue;
			const std::vector<Aim> ranked = rank(pool);
			if(ranked.empty())
				continue;
			const double chosenRate = ranked.front().rate();
			std::uniform_int_distribution<size_t> dist(0, pool.size() - 1);
			double trialSum = 0.0;
			constexpr int trials = 64;
			for(int t = 0; t < trials; ++t)
				trialSum += pool[dist(rng)].rate();
			const double randomMean = trialSum / static_cast<double>(trials);
			plannerSum += chosenRate;
			randomSum += randomMean;
			if(chosenRate > randomMean)
				++wins;
			++comparisons;
		}
	}

	ASSERT_GT(comparisons, 0) << label;
	EXPECT_GT(plannerSum / comparisons, randomSum / comparisons) << label;
	EXPECT_GT(static_cast<double>(wins) / static_cast<double>(comparisons), 0.50) << label;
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

TEST(KingdomGeneralityTest, BeatsRandomOnDevViews)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	evaluateBeatRandom(sampleSlice(all, 0, all.size() / 2, 6), "dev");
}

TEST(KingdomGeneralityTest, BeatsRandomOnHeldOutViews)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	evaluateBeatRandom(sampleSlice(all, all.size() / 2, all.size(), 6), "held-out");
}

TEST(KingdomGeneralityTest, HorizonDaysChangesBuildChoices)
{
	Town town;
	town.id = 1;
	town.canBuildToday = true;
	BuildOption slowIncome;
	slowIncome.id = 10;
	slowIncome.kind = BuildKind::Income;
	slowIncome.cost[Res::Gold] = 2000;
	slowIncome.dailyGold = 100;
	town.builds = {slowIncome};

	Resources gold;
	gold[Res::Gold] = 2500;

	Yield shortHorizon;
	shortHorizon.horizonDays = 7;
	Purse pShort{gold, {}};
	const auto shortBuilds = Outlay::builds({town}, pShort, shortHorizon);

	Yield longHorizon;
	longHorizon.horizonDays = 28;
	Purse pLong{gold, {}};
	const auto longBuilds = Outlay::builds({town}, pLong, longHorizon);

	EXPECT_TRUE(shortBuilds.empty());
	ASSERT_EQ(longBuilds.size(), 1u);
}

TEST(KingdomGeneralityTest, BeatsRandomInFullSimulatedMatches)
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
	double kingdomSum = 0.0;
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
			Position posK = initial;
			Stage stageK(rules, posK);
			Kingdom kingdom = makeKingdom();
			for(int d = 0; d < daysPerMatch; ++d)
			{
				(void)kingdom.takeTurn(stageK);
				stageK.endDay();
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

			const double scoreK = kingdomScore(posK, atlas);
			const double scoreR = kingdomScore(posR, atlas);
			kingdomSum += scoreK;
			randomSum += scoreR;
			if(scoreK > scoreR)
				++wins;
			++matches;
		}
	}

	ASSERT_GT(matches, 0);
	EXPECT_GT(kingdomSum / matches, randomSum / matches) << "kingdom mean kingdom score did not beat random";
	EXPECT_GT(static_cast<double>(wins) / static_cast<double>(matches), 0.50) << "kingdom win rate vs random <= 0.50";
}

}
