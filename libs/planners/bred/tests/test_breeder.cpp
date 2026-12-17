#include <algorithm>
#include "vanguard/bred/breeder.h"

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

INSTANTIATE_TEST_SUITE_P(Breeding, EveryBreeder, testing::Values(std::make_shared<Evolution>(), std::make_shared<Niches>(), std::make_shared<Neighbourhood>(), std::make_shared<Neighbourhood>(10, std::vector<Opening>{}, false, true)));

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

TEST(Breeding, ANeighbourhoodRanksDistinctPlansBestFirst)
{
	Bench bench(choice());
	Bred bred = Neighbourhood(4).breed(bench.season, Plan{}, 400, 1);
	ASSERT_FALSE(bred.ranked.empty());
	EXPECT_LE(bred.ranked.size(), 4u);
	EXPECT_EQ(bred.ranked.front().plan, bred.plan);
	EXPECT_EQ(bred.ranked.front().worth, bred.worth);
	for(size_t i = 1; i < bred.ranked.size(); ++i)
	{
		EXPECT_GE(bred.ranked[i - 1].worth, bred.ranked[i].worth);
		EXPECT_NE(bred.ranked[i - 1].plan, bred.ranked[i].plan);
		EXPECT_EQ(bench.season.score(bred.ranked[i].plan), bred.ranked[i].worth);
	}
}

TEST(Breeding, ANeighbourhoodHiresInTheThreatenedTownOnTheNightOfTheThreat)
{
	Start start = grass(30, 30);
	start.purse[Res::Gold] = 2500;
	start.rules.hireCost[Res::Gold] = 2500;
	start.rules.tavern = {Army(2000), Army(2000)};
	addTown(start, 2, 2);
	const int far = addTown(start, 25, 25);
	BuildingSpec hall = building(1, 0);
	hall.built = true;
	hall.daily[Res::Gold] = 2000;
	start.towns[far].buildings = {hall};
	addHero(start, 0, 0);
	addRival(start, 28, 25, 1500, 400);
	World world(start);
	MusterWorth worth(14);
	LastEvening reckoning;
	Season season{world.rules, worth, reckoning, world.position, world.position.day + 3, {1, 2}, {}};
	Plan bare;
	bare.habits.heroes = 1;
	Bred bred = Neighbourhood(4).breed(season, bare, 400, 1);
	EXPECT_TRUE(world.rules.holds(play(world.rules, world.position, bred.plan, world.position.day + 1), far));
	EXPECT_NE(std::find(bred.plan.hires.begin(), bred.plan.hires.end(), Hiring{world.position.day, far}), bred.plan.hires.end());
}

TEST(Breeding, NichesKeepTheBestPlanOfEachKind)
{
	Bench bench(choice());
	Bred bred = Niches().breed(bench.season, Plan{}, 400, 1);
	EXPECT_GT(bred.kinds, 1);
	EXPECT_EQ(Evolution().breed(bench.season, Plan{}, 400, 1).kinds, 1);
}

TEST_P(EveryBreeder, ABreederGathersTheWholeArmyWhereOnlyItBeatsTheGuard)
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
	EXPECT_GT(bred.worth, 4100.0);
}

namespace
{

bool offered(const Pool & pool, Node node)
{
	return std::find(pool.fog.begin(), pool.fog.end(), node) != pool.fog.end();
}

}

TEST(Pools, AFrontierFogLookoutIsOffered)
{
	Start start = grass(28, 7);
	fogFrom(start, 7);
	addHero(start, 0, 0);
	World world(start, gapped(7));
	Node near = lookoutAt(world.atlas, {10, 3, 0});
	Node middle = lookoutAt(world.atlas, {17, 3, 0});
	Node deep = lookoutAt(world.atlas, {24, 3, 0});
	ASSERT_NE(near, NoNode);
	ASSERT_NE(middle, NoNode);
	ASSERT_NE(deep, NoNode);
	Pool pool = poolFrom(world.atlas, world.position.marks);
	EXPECT_TRUE(offered(pool, near));
	EXPECT_FALSE(offered(pool, middle));
	EXPECT_FALSE(offered(pool, deep));
	EXPECT_FALSE(std::find(pool.known.begin(), pool.known.end(), near) != pool.known.end());
}

TEST(Pools, ASeenLookoutWhoseTwinIsUnknownIsOffered)
{
	Start start = grass(28, 7);
	fogFrom(start, 7);
	addHero(start, 0, 0);
	World world(start, gapped(7));
	Node seen = lookoutAt(world.atlas, {3, 3, 0});
	ASSERT_NE(seen, NoNode);
	ASSERT_FALSE(world.atlas.node(seen).fog);
	std::vector<uint8_t> marks = world.position.marks;
	marks[seen] &= static_cast<uint8_t>(~Known);
	EXPECT_TRUE(offered(poolFrom(world.atlas, marks), seen));
	marks[seen] |= Taken;
	EXPECT_FALSE(offered(poolFrom(world.atlas, marks), seen));
}

TEST(Breeding, APlanCanAimAHeroIntoTheFog)
{
	Start start = grass(24, 12);
	fogFrom(start, 12);
	addHero(start, 0, 6);
	Start open = start;
	std::fill(open.ground.step.begin(), open.ground.step.end(), 100);
	World world(start, gapped(6));
	Land land(open, world.atlas, world.odds);
	RevealWorth worth(std::make_shared<ArmyWorth>(), 100);
	LastEvening reckoning;
	Season season{world.rules, worth, reckoning, world.position, 6, {1, 2}, {&land}};
	Plan seed;
	seed.habits.explore = 0;
	Bred bred = Evolution().breed(season, seed, 300, 1);
	bool aimed = false;
	for(const std::vector<Target> & targets : bred.plan.targets)
		for(const Target & target : targets)
			aimed = aimed || (target.node >= 0 && world.atlas.node(target.node).kind == NodeKind::Lookout && world.atlas.node(target.node).fog);
	EXPECT_TRUE(aimed);
}

TEST(Breeding, NoBredPlanFallsBelowTheCautionFloor)
{
	Bench bench(choice());
	for(int seed = 1; seed <= 20; ++seed)
	{
		Bred bred = Evolution().breed(bench.season, Plan{}, 2000, seed);
		EXPECT_GE(bred.plan.habits.caution, CautionFloor);
	}
}

TEST(Breeding, APinnedGeneralSurvivesEveryMutation)
{
	Start start = grass(24, 2);
	addHero(start, 0, 0);
	addHero(start, 1, 0);
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	ArmyWorth worth;
	LastEvening reckoning;
	Season season{rules, worth, reckoning, first(atlas, 1), 8, {1, 2}, {}};
	season.lead = 1;
	Plan from;
	from.lead = -1;
	Bred bred = Niches().breed(season, from, 600, 1);
	EXPECT_EQ(bred.plan.lead, 1);
}

TEST(Breeding, ANeighbourhoodWithFlowSendsTheTownsTroopsToTheHeroWhoNeedsThemForTheGuard)
{
	Start start = meetingStart();
	start.purse[Res::Gold] = 0;
	const int hoard = static_cast<int>(start.places.size()) - 1;
	start.places[hoard].gift.army = Army(4000);
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	ArmyWorth worth;
	LastEvening reckoning;
	Season season{rules, worth, reckoning, first(atlas, 1), 4, {1, 2}, {}};
	season.lead = 1;
	EXPECT_FALSE(season.end(Neighbourhood().breed(season, Plan{}, 600, 1).plan, 1).marks[atlas.placeNode(hoard)] & Fallen);
	Bred bred = Neighbourhood(10, {}, true).breed(season, Plan{}, 600, 1);
	EXPECT_TRUE(season.end(bred.plan, 1).marks[atlas.placeNode(hoard)] & Fallen);
}

TEST(Breeding, ASweepFindsTheBuildingAtTheHeadOfTheQueueThatTheSearchHadNoMonthsFor)
{
	Bench bench(choice());
	EXPECT_EQ(Neighbourhood().breed(bench.season, Plan{}, 10, 1).worth, 1000.0);
	Bred swept = Neighbourhood(10, {}, false, true).breed(bench.season, Plan{}, 10, 1);
	EXPECT_EQ(swept.worth, 1500.0);
	EXPECT_EQ(bench.season.score(swept.plan), 1500.0);
}

TEST(Breeding, ASweepGivesTheWinnerBackWhereNoHeadBuildingBeatsIt)
{
	Bench bench(choice());
	const Bred best = Neighbourhood().breed(bench.season, Plan{}, 400, 1);
	ASSERT_EQ(best.worth, 1500.0);
	Bred swept = Neighbourhood(10, {}, false, true).breed(bench.season, best.plan, 10, 1);
	EXPECT_EQ(swept.plan, best.plan);
	EXPECT_EQ(swept.worth, 1500.0);
}

TEST(Breeding, AMorningWhoseSeatHiredItsCapOffersNoHireToday)
{
	Start start = townStart();
	start.day = 8;
	start.began = 1;
	start.hired = 3;
	World world(start);
	MusterWorth worth(14);
	LastEvening reckoning;
	Season season{world.rules, worth, reckoning, world.position, world.position.day + 3, {1, 2}, {}};
	Plan bare;
	bare.habits.heroes = 2;
	Bred bred = Neighbourhood(4).breed(season, bare, 200, 1);
	EXPECT_EQ(std::find(bred.plan.hires.begin(), bred.plan.hires.end(), Hiring{8, 0}), bred.plan.hires.end());
}
