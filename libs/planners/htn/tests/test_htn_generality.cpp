#include <gtest/gtest.h>

#include "vanguard/bridge/stage.h"
#include "vanguard/htn/htn.h"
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

double scorePlace(const PlaceSpec & p)
{
	int64_t wait = 0;
	for(const Units & u : p.gift.units)
		wait += u.available + u.growth;
	const double once = static_cast<double>(p.gift.once[Res::Gold] + 250 * (p.gift.once[Res::Wood] + p.gift.once[Res::Ore]));
	const double daily = static_cast<double>(p.gift.daily[Res::Gold]) * 12.0;
	const double growth = static_cast<double>(wait) * 180.0;
	const double own = (p.renewal == Renewal::Owned && p.owner != Owner::Us) ? 900.0 : 0.0;
	const double rival = (p.owner == Owner::Other) ? 1600.0 : 0.0;
	return once + daily + growth + own + rival + static_cast<double>(p.gift.army.total());
}

double evalOrdersValue(const Start & st, const Atlas & atlas, const std::vector<Order> & orders, const Meeting & odds)
{
	double total = 0.0;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->captain < 0 || static_cast<size_t>(leg->captain) >= st.heroes.size())
				continue;
			const HeroSpec & h = st.heroes[static_cast<size_t>(leg->captain)];
			const int64_t hp = static_cast<int64_t>(static_cast<double>(h.army.total()) * std::max(0.1, h.might));
			if(const PlaceSpec * p = atlas.place(leg->to))
			{
				const double wc = p->guard > 0 ? odds.chance(hp, p->guard) : 1.0;
				total += scorePlace(*p) * wc;
			}
		}
		else if(std::get_if<Raise>(&o))
		{
			total += 1200.0;
		}
		else if(const auto * levy = std::get_if<Levy>(&o))
		{
			total += 120.0 * static_cast<double>(levy->count);
		}
	}
	return total;
}

double kingdomScore(const Position & pos, const Atlas & atlas)
{
	const int64_t gold = pos.purse[Res::Gold];
	const int64_t income = pos.income[Res::Gold];
	int64_t army = 0;
	for(const Captain & c : pos.captains)
		army += c.army.total();
	for(const Seat & s : pos.seats)
		army += s.garrison.total();
	int owned = 0;
	for(Node n = 0; n < atlas.size(); ++n)
		if(atlas.node(n).kind == NodeKind::Place && (pos.marks[n] & Taken))
			++owned;
	return static_cast<double>(gold) + static_cast<double>(income) * 10.0 + static_cast<double>(army) + static_cast<double>(owned) * 500.0;
}

void evaluateBeatRandom(const std::vector<std::filesystem::path> & files, const HtnOptions & opts, const char * label)
{
	ASSERT_FALSE(files.empty()) << label;
	std::mt19937_64 rng(0xFEEDFACE1234ULL);
	RatioOdds odds;
	int wins = 0;
	int tested = 0;

	for(const auto & path : files)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in)) << path.string();
		const Start st = read(in);
		const Atlas atlas(st);

		HtnPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
		const auto htnOrders = planner.planDayWithAtlas(st, atlas);
		if(htnOrders.empty())
			continue;

		std::vector<Node> feasible;
		for(size_t pi = 0; pi < st.places.size(); ++pi)
		{
			const PlaceSpec & p = st.places[pi];
			if(p.spent || (p.owner == Owner::Us && p.renewal == Renewal::Owned))
				continue;
			const Node n = atlas.placeNode(static_cast<int>(pi));
			if(n != NoNode)
				feasible.push_back(n);
		}
		if(feasible.empty())
			continue;

		std::vector<Order> randOrders;
		std::uniform_int_distribution<size_t> d(0, feasible.size() - 1);
		for(size_t h = 0; h < st.heroes.size(); ++h)
			randOrders.emplace_back(Leg{static_cast<int>(h), feasible[d(rng)], false});

		const double htnScore = evalOrdersValue(st, atlas, htnOrders, odds);
		const double randScore = evalOrdersValue(st, atlas, randOrders, odds);
		if(htnScore > randScore)
			++wins;
		++tested;
	}

	ASSERT_GT(tested, 0) << label;
	const double winRate = static_cast<double>(wins) / static_cast<double>(tested);
	EXPECT_GT(winRate, 0.55) << label << " winRate=" << winRate << " (" << wins << "/" << tested << ")";
}

}

TEST(HtnGeneralityTest, BeatsRandomOnDevViews)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	const auto dev = sampleSlice(all, 0, all.size() / 2, 16);
	HtnOptions opts;
	evaluateBeatRandom(dev, opts, "dev");
}

TEST(HtnGeneralityTest, BeatsRandomOnHeldOutViews)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	const auto heldOut = sampleSlice(all, all.size() / 2, all.size(), 16);
	HtnOptions opts;
	evaluateBeatRandom(heldOut, opts, "held-out");
}

TEST(HtnGeneralityTest, ParametersChangeChosenActions)
{
	const auto all = loadSortedViews("data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(all.size() < 12)
		GTEST_SKIP() << "Corpus views not present";
	const auto views = sampleSlice(all, 0, all.size(), 12);

	HtnOptions baseOpts;
	HtnOptions lowStrike = baseOpts;
	lowStrike.strikeBar = 0.25;
	lowStrike.caution = 0.20;
	HtnOptions highStrike = baseOpts;
	highStrike.strikeBar = 0.99;
	highStrike.caution = 0.99;

	HtnOptions shallowOpts = baseOpts;
	shallowOpts.maxDepth = 0;

	HtnOptions econOpts = baseOpts;
	econOpts.weights.wEconomy = 4.0;
	econOpts.weights.wExplore = 0.1;

	HtnOptions exploreOpts = baseOpts;
	exploreOpts.weights.wEconomy = 0.1;
	exploreOpts.weights.wExplore = 4.0;

	int strikeDiffs = 0;
	int depthDiffs = 0;
	int weightDiffs = 0;

	for(const auto & path : views)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in));
		const Start st = read(in);
		const Atlas atlas(st);

		HtnPlanner pBase([&]() { return st; }, std::make_shared<RatioOdds>(), baseOpts);
		HtnPlanner pLow([&]() { return st; }, std::make_shared<RatioOdds>(), lowStrike);
		HtnPlanner pHigh([&]() { return st; }, std::make_shared<RatioOdds>(), highStrike);
		HtnPlanner pShallow([&]() { return st; }, std::make_shared<RatioOdds>(), shallowOpts);
		HtnPlanner pEcon([&]() { return st; }, std::make_shared<RatioOdds>(), econOpts);
		HtnPlanner pExplore([&]() { return st; }, std::make_shared<RatioOdds>(), exploreOpts);

		(void)pBase.planDayWithAtlas(st, atlas);
		(void)pLow.planDayWithAtlas(st, atlas);
		(void)pHigh.planDayWithAtlas(st, atlas);
		(void)pShallow.planDayWithAtlas(st, atlas);
		(void)pEcon.planDayWithAtlas(st, atlas);
		(void)pExplore.planDayWithAtlas(st, atlas);

		if(pLow.lastDiagnostics().signature() != pHigh.lastDiagnostics().signature())
			++strikeDiffs;
		if(pBase.lastDiagnostics().signature() != pShallow.lastDiagnostics().signature())
			++depthDiffs;
		if(pEcon.lastDiagnostics().signature() != pExplore.lastDiagnostics().signature())
			++weightDiffs;
	}

	EXPECT_GT(strikeDiffs, 0);
	EXPECT_GT(depthDiffs, 0);
	EXPECT_GT(weightDiffs, 0);
}

TEST(HtnGeneralityTest, BeatsRandomInFullSimulatedMatches)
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
	double htnSum = 0.0;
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
			Position posHtn = initial;
			Stage stageHtn(rules, posHtn);
			HtnOptions opts;
			opts.rounds = 2;
			HtnPlanner htn([&]() { return morning(rules, posHtn, false); }, std::make_shared<RatioOdds>(), opts);
			for(int d = 0; d < daysPerMatch; ++d)
			{
				(void)htn.takeTurn(stageHtn);
				stageHtn.endDay();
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

			const double sHtn = kingdomScore(posHtn, atlas);
			const double sRnd = kingdomScore(posRnd, atlas);
			htnSum += sHtn;
			randomSum += sRnd;
			if(sHtn > sRnd)
				++wins;
			++matches;
		}
	}

	ASSERT_GT(matches, 0);
	EXPECT_GT(htnSum / matches, randomSum / matches);
	EXPECT_GT(static_cast<double>(wins) / static_cast<double>(matches), 0.50);
}

}
