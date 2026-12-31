#include <gtest/gtest.h>

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"
#include "vanguard/utility/utility.h"

#include <memory>

namespace vanguard::sim
{
namespace
{

Start makeOpenStart(int w, int h)
{
	Start st;
	st.ground.size = {w, h, 1};
	const size_t n = static_cast<size_t>(w * h);
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	return st;
}

}

TEST(UtilityPlannerTest, PicksHigherPayoffPerDayTarget)
{
	Start st = makeOpenStart(16, 16);
	st.purse[Res::Gold] = 3000;

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {2, 2, 0};
	hero.daily = 1500;
	hero.points = 1500;
	hero.army = Army(2000);
	st.heroes.push_back(hero);

	PlaceSpec weak;
	weak.id = 10;
	weak.tile = {3, 2, 0};
	weak.seen = true;
	weak.gift.once[Res::Gold] = 100;
	st.places.push_back(weak);

	PlaceSpec strong;
	strong.id = 11;
	strong.tile = {4, 2, 0};
	strong.seen = true;
	strong.gift.once[Res::Gold] = 5000;
	strong.gift.daily[Res::Gold] = 500;
	strong.renewal = Renewal::Owned;
	st.places.push_back(strong);

	Atlas atlas(st);
	UtilityPlanner planner([st]() { return st; }, std::make_shared<RatioOdds>());
	const auto orders = planner.planDayWithAtlas(st, atlas);
	ASSERT_FALSE(orders.empty());
	const auto & diag = planner.lastDiagnostics();
	ASSERT_EQ(diag.chosenHeroCandidates.size(), 1u);
	EXPECT_EQ(diag.chosenHeroCandidates.front().node, atlas.placeNode(1));
	EXPECT_LT(diag.evalMs, 500.0);
}

TEST(UtilityPlannerTest, EmitsEconomyOrdersWithinPurse)
{
	Start st = makeOpenStart(12, 12);
	st.purse[Res::Gold] = 6000;

	TownSpec town;
	town.id = 1;
	town.tile = {2, 2, 0};
	town.held = true;
	BuildingSpec hall;
	hall.id = 10;
	hall.name = "Town Hall";
	hall.cost[Res::Gold] = 2500;
	hall.daily[Res::Gold] = 1000;
	town.buildings.push_back(hall);

	BuildingSpec dwell;
	dwell.id = 20;
	dwell.name = "Barracks";
	dwell.built = true;
	dwell.level = 0;
	dwell.growth = 10;
	dwell.unitStrength = 80;
	dwell.unitCost[Res::Gold] = 100;
	town.buildings.push_back(dwell);
	town.waiting = {5};
	st.towns.push_back(town);

	Atlas atlas(st);
	UtilityPlanner planner([st]() { return st; }, std::make_shared<RatioOdds>());
	const auto orders = planner.planDayWithAtlas(st, atlas);
	EXPECT_FALSE(orders.empty());
	EXPECT_FALSE(planner.lastDiagnostics().chosenEconomyCandidates.empty());
}

}
