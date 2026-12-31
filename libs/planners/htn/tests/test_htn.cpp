#include <gtest/gtest.h>

#include "vanguard/htn/htn.h"
#include "vanguard/htn/profile.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"

namespace vanguard::sim
{
namespace
{

Start makeSimpleStart()
{
	Start st;
	st.ground.size = {10, 10, 1};
	const size_t n = 100;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.day = 1;
	st.purse[Res::Gold] = 5000;
	st.rules.hireCost[Res::Gold] = 2500;
	st.rules.bookCost = 500;

	TownSpec town;
	town.id = 1;
	town.tile = {0, 0, 0};
	town.held = true;
	BuildingSpec hall;
	hall.id = 10;
	hall.name = "TownHall";
	hall.cost[Res::Gold] = 2500;
	hall.daily[Res::Gold] = 1000;
	town.buildings.push_back(hall);
	BuildingSpec fort;
	fort.id = 11;
	fort.name = "Fort";
	fort.cost[Res::Gold] = 5000;
	fort.fort = 1;
	town.buildings.push_back(fort);
	st.towns.push_back(town);

	HeroSpec hero;
	hero.id = 100;
	hero.tile = {0, 0, 0};
	hero.points = 1500;
	hero.daily = 1500;
	hero.might = 1.2;
	hero.army = Army(500);
	st.heroes.push_back(hero);

	PlaceSpec goldPile;
	goldPile.id = 200;
	goldPile.tile = {2, 0, 0};
	goldPile.gift.once[Res::Gold] = 1500;
	st.places.push_back(goldPile);

	PlaceSpec mine;
	mine.id = 201;
	mine.tile = {4, 0, 0};
	mine.renewal = Renewal::Owned;
	mine.gift.daily[Res::Gold] = 1000;
	st.places.push_back(mine);

	PlaceSpec guarded;
	guarded.id = 202;
	guarded.tile = {6, 0, 0};
	guarded.guard = 2500;
	guarded.gift.once[Res::Gold] = 2000;
	st.places.push_back(guarded);

	return st;
}

}

TEST(HtnProfileTest, SpellsAndMobilityShiftEffectiveWeights)
{
	HeroSpec plain;
	plain.daily = 1500;
	plain.might = 1.0;

	HeroSpec spec = plain;
	spec.daily = 2000;
	spec.casts = true;
	spec.book = true;
	spec.gain = 0.25;
	spec.artifacts = 3;
	spec.spells.push_back({"townPortal", 12, 2});

	const HtnProfileWeights base;
	const auto pPlain = buildHeroHtnProfile(plain, base);
	const auto pSpec = buildHeroHtnProfile(spec, base);

	EXPECT_TRUE(pSpec.hasTownPortal);
	EXPECT_GT(pSpec.mobilityFactor, pPlain.mobilityFactor);
	EXPECT_GT(pSpec.spellLeverage, pPlain.spellLeverage);
	EXPECT_GT(pSpec.effective.wTempo, pPlain.effective.wTempo);
	EXPECT_GT(pSpec.effective.wSpell, pPlain.effective.wSpell);
	EXPECT_GT(pSpec.effective.wExplore, pPlain.effective.wExplore);
}

TEST(HtnPlannerTest, EmitsRaiseWithVectorIndexAndOrdersHero)
{
	const Start st = makeSimpleStart();
	const Atlas atlas(st);
	HtnOptions opts;
	opts.turnBudgetMs = 2000;
	HtnPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	ASSERT_FALSE(orders.empty());

	bool sawRaise = false;
	bool sawLeg = false;
	for(const Order & o : orders)
	{
		if(const auto * r = std::get_if<Raise>(&o))
		{
			sawRaise = true;
			EXPECT_EQ(r->seat, 0);
			EXPECT_GE(r->building, 0);
			EXPECT_LT(r->building, static_cast<int>(st.towns[0].buildings.size()));
		}
		else if(std::get_if<Leg>(&o))
		{
			sawLeg = true;
		}
	}
	EXPECT_TRUE(sawRaise);
	EXPECT_TRUE(sawLeg);
	EXPECT_GT(planner.lastDiagnostics().expandedNodes, 0);
}

TEST(HtnPlannerTest, RespectsMaxDepthAndNodeBudget)
{
	const Start st = makeSimpleStart();
	const Atlas atlas(st);
	HtnOptions opts;
	opts.maxDepth = 0;
	HtnPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	EXPECT_TRUE(orders.empty());
}

TEST(HtnPlannerTest, GatesCarryOnPositiveTransferableStrength)
{
	Start st = makeSimpleStart();
	HeroSpec scout;
	scout.id = 101;
	scout.tile = {1, 0, 0};
	scout.points = 1500;
	scout.daily = 1500;
	scout.army = Army(50);
	st.heroes.push_back(scout);

	const Atlas atlas(st);
	HtnPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	for(const Order & o : orders)
	{
		EXPECT_EQ(std::get_if<Carry>(&o), nullptr);
	}
}

}
