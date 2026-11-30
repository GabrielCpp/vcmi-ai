#include "vanguard/sim/breeder.h"

#include "world.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start choice()
{
	Start start = grass(10, 10);
	start.purse[Res::Gold] = 1000;
	start.rules.hireCost[Res::Gold] = 2500;
	TownSpec town;
	town.tile = {5, 5, 0};
	BuildingSpec hall = building(1, 1000);
	hall.daily[Res::Gold] = 100;
	BuildingSpec lair = building(2, 400);
	lair.level = 0;
	lair.growth = 10;
	lair.unitStrength = 50;
	lair.unitCost[Res::Gold] = 60;
	town.buildings = {hall, lair};
	town.waiting = {0};
	start.towns.push_back(town);
	addHero(start, 0, 0);
	return start;
}

struct Bench
{
	World world;
	ArmyWorth worth;
	Season season;

	explicit Bench(Start start, int lastDay = 3)
		: world(std::move(start))
		, season{world.rules, worth, world.position, lastDay, {1, 2}}
	{
	}
};

}

TEST(Breeding, ASeasonScoresTheMeanOfItsMonths)
{
	Bench bench(choice());
	EXPECT_EQ(bench.season.month(Plan{}, 1), 1000.0);
	Plan lairFirst;
	lairFirst.builds = {{1}};
	EXPECT_EQ(bench.season.score(lairFirst), 1500.0);
}

class EveryBreeder : public testing::TestWithParam<std::shared_ptr<Breeder>>
{
};

INSTANTIATE_TEST_SUITE_P(Breeding, EveryBreeder, testing::Values(std::make_shared<Evolution>(), std::make_shared<Niches>()));

TEST_P(EveryBreeder, ABredPlanBeatsTheDefaultWhereTheDefaultBuildsWrong)
{
	Bench bench(choice());
	Bred bred = GetParam()->breed(bench.season, Plan{}, 400, 1);
	EXPECT_EQ(bred.worth, 1500.0);
	EXPECT_GT(bred.kept, 0);
	EXPECT_EQ(bench.season.score(bred.plan), bred.worth);
}

TEST_P(EveryBreeder, TheSameSeedBreedsTheSamePlan)
{
	Bench bench(choice());
	Bred a = GetParam()->breed(bench.season, Plan{}, 200, 5);
	Bred b = GetParam()->breed(bench.season, Plan{}, 200, 5);
	EXPECT_EQ(a.plan, b.plan);
	EXPECT_EQ(a.months, b.months);
}

TEST_P(EveryBreeder, TheBudgetBoundsTheMonthsPlayed)
{
	Bench bench(choice());
	for(int budget : {3, 10, 57, 200})
	{
		Bred bred = GetParam()->breed(bench.season, Plan{}, budget, 1);
		EXPECT_LE(bred.months, std::max(budget, 3)) << budget;
		EXPECT_GE(bred.worth, 1000.0) << budget;
	}
}

TEST_P(EveryBreeder, NoSeedsGiveThePlanBack)
{
	Bench bench(choice());
	bench.season.seeds.clear();
	Plan plan;
	plan.habits.heroes = 3;
	Bred bred = GetParam()->breed(bench.season, plan, 100, 1);
	EXPECT_EQ(bred.plan, plan);
	EXPECT_EQ(bred.months, 0);
}

TEST(Breeding, NichesKeepTheBestPlanOfEachKind)
{
	Bench bench(choice());
	Bred bred = Niches().breed(bench.season, Plan{}, 400, 1);
	EXPECT_GT(bred.kinds, 1);
	EXPECT_EQ(Evolution().breed(bench.season, Plan{}, 400, 1).kinds, 1);
}
