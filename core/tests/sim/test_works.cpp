#include "world.h"

#include "vanguard/sim/campaign.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

constexpr int Hall = 0;
constexpr int Lair = 1;

Start hamlet(bool hallBuilt)
{
	Start start = townStart();
	BuildingSpec hall = building(1, 1000);
	hall.daily[Res::Gold] = 500;
	hall.built = hallBuilt;
	BuildingSpec lair = building(2, 1000);
	lair.level = 0;
	lair.growth = 10;
	lair.kind = 3;
	lair.unitStrength = 50;
	lair.unitCost[Res::Gold] = 60;
	start.towns[0].buildings = {hall, lair};
	start.towns[0].waiting = {0};
	return start;
}

bool raises(const World & world, const Plan & plan, int building)
{
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	return std::find(orders.begin(), orders.end(), Order{(Raise{0, building})}) != orders.end();
}

}

TEST(Works, ATownBuysADwellingOnADayThePlanNamesNone)
{
	World world(hamlet(true));
	Plan plan;
	EXPECT_TRUE(raises(world, plan, Lair));
}

TEST(Works, ATownBuysNoDwellingOfItsOwnWhenThePlanSaysSo)
{
	World world(hamlet(true));
	Plan plan;
	plan.habits.dwell = false;
	EXPECT_FALSE(raises(world, plan, Lair));
}

TEST(Works, APlanThatBuysNoDwellingOfItsOwnStillRaisesIncome)
{
	World world(hamlet(false));
	Plan plan;
	plan.habits.dwell = false;
	EXPECT_TRUE(raises(world, plan, Hall));
}

TEST(Works, AGoalOfThePlanRaisesADwellingWhateverTheHabit)
{
	World world(hamlet(true));
	Plan plan;
	plan.habits.dwell = false;
	plan.builds = {{Lair}};
	EXPECT_TRUE(raises(world, plan, Lair));
}

TEST(Works, AGoalShortOfAResourceNobodyEarnsGivesWayToTheNextGoal)
{
	Start start = hamlet(true);
	start.towns[0].buildings[Hall].built = false;
	start.towns[0].buildings[Hall].cost[Res::Wood] = 5;
	start.purse[Res::Wood] = 3;
	World world(start);
	Plan plan;
	plan.builds = {{Hall, Lair}};
	EXPECT_FALSE(raises(world, plan, Hall));
	EXPECT_TRUE(raises(world, plan, Lair));
}

TEST(Works, BuysTheOreTheNextBuildingLacks)
{
	Start start = hamlet(true);
	start.towns[0].buildings[Hall].built = false;
	start.towns[0].buildings[Hall].cost[Res::Ore] = 5;
	start.rules.price[Res::Ore] = 100;
	start.purse[Res::Ore] = 3;
	World world(start);
	Plan plan;
	plan.builds = {{Hall, Lair}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	const auto buy = std::find(orders.begin(), orders.end(), Order{(Buy{Res::Ore, 2})});
	const auto raise = std::find(orders.begin(), orders.end(), Order{(Raise{0, Hall})});
	ASSERT_NE(buy, orders.end());
	ASSERT_NE(raise, orders.end());
	EXPECT_LT(buy, raise);
	EXPECT_FALSE(raises(world, plan, Lair));
}

TEST(Works, BuysNothingWhenTheGoldAboveTheReserveFallsShort)
{
	Start start = hamlet(true);
	start.towns[0].buildings[Hall].built = false;
	start.towns[0].buildings[Hall].cost[Res::Ore] = 5;
	start.rules.price[Res::Ore] = 1000;
	start.purse[Res::Gold] = 2500;
	start.purse[Res::Ore] = 3;
	World world(start);
	Plan plan;
	plan.builds = {{Hall, Lair}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Buy{Res::Ore, 2})}), orders.end());
	EXPECT_FALSE(raises(world, plan, Lair));
}

TEST(Works, AGoalShortOfAnEarnedResourceStillWaits)
{
	Start start = hamlet(true);
	start.towns[0].buildings[Hall].built = false;
	start.towns[0].buildings[Hall].cost[Res::Wood] = 5;
	start.purse[Res::Wood] = 3;
	BuildingSpec sawmill = building(3, 0);
	sawmill.daily[Res::Wood] = 1;
	sawmill.built = true;
	start.towns[0].buildings.push_back(sawmill);
	World world(start);
	Plan plan;
	plan.builds = {{Hall, Lair}};
	EXPECT_FALSE(raises(world, plan, Lair));
}

namespace
{

Start stocked(bool income = false)
{
	Start start = hamlet(false);
	start.towns[0].buildings[Lair].built = true;
	start.towns[0].buildings[Hall].built = false;
	start.towns[0].buildings[Hall].daily[Res::Gold] = income ? 500 : 0;
	start.towns[0].waiting = {10};
	start.purse[Res::Gold] = 800;
	return start;
}

bool levies(const World & world, const Plan & plan)
{
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	return std::any_of(orders.begin(), orders.end(), [](const Order & order) { return std::holds_alternative<Levy>(order); });
}

}

TEST(Works, RecruitsBeforeSavingForABuilding)
{
	World world(stocked());
	Plan plan;
	plan.builds = {{Hall}};
	plan.habits.troopsFirst = true;
	EXPECT_TRUE(levies(world, plan));
}

TEST(Works, KeepsSavingWithoutTroopsFirst)
{
	World world(stocked());
	Plan plan;
	plan.builds = {{Hall}};
	EXPECT_FALSE(levies(world, plan));
}

TEST(Works, SavesForAnIncomeBuildingBeforeRecruiting)
{
	Start start = stocked(true);
	start.purse[Res::Gold] = 1000;
	World world(start);
	Plan plan;
	plan.builds = {{Hall}};
	plan.habits.troopsFirst = true;
	EXPECT_FALSE(levies(world, plan));
}

TEST(Works, SavesForAnIncomeBuildingTwoTargetsAhead)
{
	Start start = stocked(true);
	start.purse[Res::Gold] = 1000;
	BuildingSpec second = building(3, 1000);
	second.level = 0;
	second.growth = 10;
	second.unitCost[Res::Gold] = 60;
	start.towns[0].buildings.push_back(second);
	World world(start);
	Plan plan;
	plan.builds = {{2, Hall}};
	plan.habits.troopsFirst = true;
	EXPECT_FALSE(levies(world, plan));
}

TEST(Works, BuysTroopsOnADayFarFromAnIncomeBuilding)
{
	World world(stocked(true));
	Plan plan;
	plan.builds = {{Hall}};
	plan.habits.troopsFirst = true;
	EXPECT_TRUE(levies(world, plan));
}

TEST(Works, BuysEveryWaitingTroopBeforeAnIncomeBuildingWhenTheSeatBuysAll)
{
	Start start = stocked(true);
	start.purse[Res::Gold] = 1000;
	World world(start);
	Plan plan;
	plan.builds = {{Hall}};
	plan.habits.buyAll = true;
	EXPECT_TRUE(levies(world, plan));
}
