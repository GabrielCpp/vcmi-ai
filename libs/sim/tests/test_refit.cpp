#include "world.h"

#include "vanguard/sim/campaign.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

constexpr int Pike = 3;
constexpr int Halberd = 4;
constexpr int Archer = 5;
constexpr int Marksman = 6;

BuildingSpec tier(int id, int level, int kind, int64_t strength, int64_t unitGold, int replaces = -1)
{
	BuildingSpec spec = building(id, 1000);
	spec.built = true;
	spec.level = level;
	spec.growth = 10;
	spec.kind = kind;
	spec.unitStrength = strength;
	spec.unitCost[Res::Gold] = unitGold;
	spec.replaces = replaces;
	return spec;
}

Start barracks()
{
	Start start = townStart();
	start.towns[0].buildings = {tier(1, 0, Pike, 50, 60), tier(2, 0, Halberd, 80, 75, 1)};
	start.towns[0].waiting = {0};
	start.towns[0].garrison.troops[0] = Troop{Pike, 500};
	return start;
}

Start visiting()
{
	Start start = barracks();
	start.towns[0].garrison = Army();
	start.heroes[0].army = Army();
	start.heroes[0].army.troops[0] = Troop{Pike, 250};
	return start;
}

int64_t gold(const Position & position)
{
	return position.purse[Res::Gold];
}

}

TEST(Refit, AGarrisonStackTurnsIntoTheTopBuiltTierForThePriceDifference)
{
	World world(barracks());
	EXPECT_EQ(world.rules.refit(world.position, 0, 0), std::vector<int>{Pike});
	const Army & garrison = world.position.seats[0].garrison;
	EXPECT_EQ(garrison.total(), 800);
	EXPECT_EQ(garrison.weakest(), (Troop{Halberd, 800}));
	EXPECT_EQ(gold(world.position), 5000 - 10 * 15);
	EXPECT_EQ(world.position.tally.troopGold, 150);
}

TEST(Refit, ATierNotBuiltUpgradesNothing)
{
	Start start = barracks();
	start.towns[0].buildings[1].built = false;
	World world(start);
	EXPECT_TRUE(world.rules.refit(world.position, 0, 0).empty());
	EXPECT_EQ(world.position.seats[0].garrison.weakest(), (Troop{Pike, 500}));
	EXPECT_EQ(gold(world.position), 5000);
}

TEST(Refit, AStackTheGoldCannotCoverStaysWhole)
{
	Start start = barracks();
	start.purse[Res::Gold] = 149;
	World world(start);
	EXPECT_TRUE(world.rules.refit(world.position, 0, 0).empty());
	EXPECT_EQ(world.position.seats[0].garrison.weakest(), (Troop{Pike, 500}));
	EXPECT_EQ(gold(world.position), 149);
}

TEST(Refit, TheGoldKeptForABuildingIsNotSpent)
{
	World world(barracks());
	EXPECT_TRUE(world.rules.refit(world.position, 0, 4851).empty());
	EXPECT_EQ(world.rules.refit(world.position, 0, 4850), std::vector<int>{Pike});
	EXPECT_EQ(gold(world.position), 4850);
}

TEST(Refit, ACaptainStandingInTheSeatIsRefit)
{
	Start start = visiting();
	start.heroes[0].tile = {6, 6, 0};
	World world(start);
	EXPECT_EQ(world.rules.refit(world.position, 0, 0), std::vector<int>{Pike});
	EXPECT_EQ(world.position.captains[0].army.weakest(), (Troop{Halberd, 400}));
	EXPECT_EQ(gold(world.position), 5000 - 5 * 15);
}

TEST(Refit, ACaptainAwayFromTheSeatKeepsItsStacks)
{
	World world(visiting());
	EXPECT_TRUE(world.rules.refit(world.position, 0, 0).empty());
	EXPECT_EQ(world.position.captains[0].army.weakest(), (Troop{Pike, 250}));
	EXPECT_EQ(gold(world.position), 5000);
}

TEST(Refit, AnUpgradedStackJoinsTheStackOfItsNewKind)
{
	Start start = barracks();
	start.towns[0].garrison.troops[1] = Troop{Halberd, 160};
	World world(start);
	EXPECT_EQ(world.rules.refit(world.position, 0, 0), std::vector<int>{Pike});
	EXPECT_EQ(world.position.seats[0].garrison.total(), 960);
	EXPECT_EQ(world.position.seats[0].garrison.weakest(), (Troop{Halberd, 960}));
}

TEST(Refit, AKindTheTownDoesNotSellStaysAsItIs)
{
	Start start = barracks();
	start.towns[0].garrison.troops[0] = Troop{99, 500};
	World world(start);
	EXPECT_TRUE(world.rules.refit(world.position, 0, 0).empty());
	EXPECT_EQ(world.position.seats[0].garrison.weakest(), (Troop{99, 500}));
}

TEST(Refit, TheBestGainPerGoldGoesFirstWhenGoldIsShort)
{
	Start start = barracks();
	start.towns[0].buildings.push_back(tier(3, 1, Archer, 100, 100));
	start.towns[0].buildings.push_back(tier(4, 1, Marksman, 250, 150, 3));
	start.towns[0].waiting = {0, 0};
	start.towns[0].garrison.troops[1] = Troop{Archer, 500};
	start.purse[Res::Gold] = 300;
	World world(start);
	EXPECT_EQ(world.rules.refit(world.position, 0, 0), std::vector<int>{Archer});
	EXPECT_EQ(gold(world.position), 50);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 500 + 1250);
}

TEST(Refit, TodayRefitsAfterItLevies)
{
	Start start = barracks();
	start.towns[0].waiting = {4};
	World world(start);
	Plan plan;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	const auto levy = std::find(orders.begin(), orders.end(), Order{(Levy{0, 0, 4})});
	const auto refit = std::find(orders.begin(), orders.end(), Order{(Refit{0, Pike})});
	ASSERT_NE(levy, orders.end());
	ASSERT_NE(refit, orders.end());
	EXPECT_LT(levy - orders.begin(), refit - orders.begin());
}

TEST(Refit, AnArmyAwayReadsWhatTheSeatWouldAddToIt)
{
	World world(visiting());
	EXPECT_EQ(world.rules.refits(world.position, 0, world.position.captains[0].army, 0), 150);
	EXPECT_EQ(world.rules.refits(world.position, 0, world.position.captains[0].army, 4926), 0);
	EXPECT_EQ(world.position.captains[0].army.weakest(), (Troop{Pike, 250}));
	EXPECT_EQ(gold(world.position), 5000);
}

TEST(Refit, ACaptainWalksHomeForTheUpgradeAndGetsItOnArrival)
{
	World world(visiting());
	Plan plan;
	plan.habits.heroes = 1;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	const auto leg = std::find(orders.begin(), orders.end(), Order{(Leg{0, world.atlas.seatNode(0), plan.habits.learn})});
	const auto refit = std::find(orders.begin(), orders.end(), Order{(Refit{0, Pike})});
	ASSERT_NE(leg, orders.end());
	ASSERT_NE(refit, orders.end());
	EXPECT_LT(leg - orders.begin(), refit - orders.begin());
	const Position evening = oneDay(world.rules, world.position, plan, 3);
	EXPECT_EQ(evening.captains[0].army.weakest(), (Troop{Halberd, 400}));
	EXPECT_EQ(gold(evening), 5000 - 5 * 15);
}

TEST(Refit, APlanTargetAtTheSeatStandsWhileAStackCanBeUpgraded)
{
	World world(visiting());
	Plan plan;
	plan.targets = {{Target{world.atlas.seatNode(0), false}}};
	const Position evening = oneDay(world.rules, world.position, plan, 3);
	EXPECT_EQ(evening.captains[0].army.weakest(), (Troop{Halberd, 400}));
}

TEST(Refit, TheGoldOfABuildingThatWaitsOnAResourceNobodyBringsIsFree)
{
	Start start = barracks();
	BuildingSpec vault = building(3, 4900);
	vault.cost[Res::Mercury] = 5;
	start.towns[0].buildings.push_back(vault);
	World world(start);
	Plan plan;
	plan.builds = {{2}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Refit{0, Pike})}), orders.end());
}

TEST(Refit, TheGoldOfABuildingStaysKeptWhileIncomeBringsItsResource)
{
	Start start = barracks();
	BuildingSpec vault = building(3, 4900);
	vault.cost[Res::Mercury] = 5;
	start.towns[0].buildings.push_back(vault);
	start.towns[0].buildings[1].daily[Res::Mercury] = 1;
	World world(start);
	Plan plan;
	plan.builds = {{2}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Refit{0, Pike})}), orders.end());
}

TEST(Refit, TheGoldOfABuildingThatWaitsOnGoldAloneStaysKept)
{
	Start start = barracks();
	start.towns[0].buildings.push_back(building(3, 6000));
	World world(start);
	Plan plan;
	plan.builds = {{2}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Refit{0, Pike})}), orders.end());
}
