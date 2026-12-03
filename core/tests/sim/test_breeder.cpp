#include "vanguard/sim/breeder.h"

#include "world.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

struct Bench
{
	World world;
	ArmyWorth worth;
	LastEvening reckoning;
	Season season;

	explicit Bench(Start start, int lastDay = 3)
		: world(std::move(start))
		, season{world.rules, worth, reckoning, world.position, lastDay, {1, 2}, {}}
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

TEST(Worth, AProspectAddsWhatItsDaysOfIncomeBuy)
{
	Position position;
	position.captains.resize(1);
	position.captains[0].army = Army(1000);
	position.income[Res::Gold] = 700;
	EXPECT_DOUBLE_EQ(LeadWorth().of(position), 1000.0);
	EXPECT_DOUBLE_EQ(ProspectWorth(14).of(position), 15000.0);
	EXPECT_DOUBLE_EQ(ProspectWorth(0).of(position), 1000.0);
}

TEST(Worth, AMusterCountsEveryHeroAndEveryGarrison)
{
	Position position;
	position.captains.resize(3);
	position.captains[0].army = Army(1000);
	position.captains[0].might = 1.5;
	position.captains[1].army = Army(400);
	position.captains[2].army = Army(900);
	position.captains[2].alive = false;
	position.seats.resize(2);
	position.seats[1].garrison = Army(300);
	position.income[Res::Gold] = 700;
	EXPECT_DOUBLE_EQ(ProspectWorth(14).of(position), 15500.0);
	EXPECT_DOUBLE_EQ(MusterWorth(14).of(position), 16200.0);
	EXPECT_DOUBLE_EQ(MusterWorth(0).of(position), 2200.0);
}

TEST(Reckoning, TheLastEveningIsTheWorthOfTheMonth)
{
	EXPECT_EQ(LastEvening().of({1.0, 5.0, 9.0}), 9.0);
}

TEST(Reckoning, EveryEveningCountsTheSame)
{
	EXPECT_EQ(EveryEvening().of({1.0, 5.0, 9.0}), 5.0);
}

double monthOfAPileAt(int x, const Reckoning & reckoning)
{
	Start start = grass(24, 2);
	addHero(start, 0, 0);
	int pile = addPlace(start, x, 0);
	start.places[pile].gift.army = Army(3000);
	World world(std::move(start));
	ArmyWorth worth;
	Season season{world.rules, worth, reckoning, world.position, 3, {1}, {}};
	Plan plan;
	plan.targets = {{Target{world.place(pile), false}}};
	return season.month(plan, 1);
}

TEST(Breeding, AMonthReckonedOnItsLastEveningIgnoresWhenAGainCame)
{
	EXPECT_EQ(monthOfAPileAt(3, LastEvening()), 4000.0);
	EXPECT_EQ(monthOfAPileAt(20, LastEvening()), 4000.0);
}

TEST(Breeding, AMonthReckonedOnEveryEveningRewardsTheEarlierGain)
{
	EXPECT_EQ(monthOfAPileAt(3, EveryEvening()), 4000.0);
	EXPECT_EQ(monthOfAPileAt(20, EveryEvening()), 3000.0);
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

TEST_P(EveryBreeder, ABudgetWhoseTimeIsOutStopsTheSearch)
{
	Bench bench(choice());
	Bred bred = GetParam()->breed(bench.season, Plan{}, Budget(100000, std::chrono::milliseconds(0)), 1);
	EXPECT_LE(bred.months, 3);
	EXPECT_GE(bred.worth, 1000.0);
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

TEST_P(EveryBreeder, ABreederNamesAGeneralWhereOnlyTheWholeArmyBeatsTheGuard)
{
	Start start = townStart();
	addHero(start, 6, 6);
	start.purse[Res::Gold] = 0;
	start.rules.hireToken = 40;
	int hoard = addPlace(start, 11, 11);
	start.places[hoard].guard = 1300;
	start.places[hoard].gift.army = Army(3000);
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	ArmyWorth worth;
	LastEvening reckoning;
	Season season{rules, worth, reckoning, first(atlas, 1), 8, {1, 2}, {}};
	EXPECT_EQ(season.score(Plan{}), 2000.0);
	Bred bred = GetParam()->breed(season, Plan{}, 400, 1);
	EXPECT_GE(bred.plan.lead, 0);
	EXPECT_GT(bred.worth, 4100.0);
}
