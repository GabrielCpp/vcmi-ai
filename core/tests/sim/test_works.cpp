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
