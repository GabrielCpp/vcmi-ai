#include "vanguard/bridge/trial.h"

#include "world.h"

#include <sstream>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Entry entry(int day, Step step, int a, int b, int c = 0, int d = 0)
{
	Entry made;
	made.day = day;
	made.step = step;
	made.a = a;
	made.b = b;
	made.c = c;
	made.d = d;
	return made;
}

Trace tracing(std::vector<Entry> entries)
{
	Trace trace;
	trace.captains = {100};
	trace.entries = std::move(entries);
	return trace;
}

Start slow()
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	start.heroes[0].points = 500;
	start.heroes[0].daily = 500;
	return start;
}

Start walled()
{
	Start start = townStart();
	start.towns[0].id = 500;
	return start;
}

int64_t failures(const Trial & trial, const std::string & reason)
{
	auto found = trial.failures.find(reason);
	return found == trial.failures.end() ? 0 : found->second;
}

}

TEST(Trial, AVisitLoggedOnDayOneIsDoneWithoutLag)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int pile = addPlace(start, 3, 0);
	start.places[pile].gift.once[Res::Gold] = 70;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Visit, 100, pile)}), 3);
	ASSERT_EQ(trial.days.size(), 3u);
	EXPECT_EQ(trial.days[0].done, 1);
	EXPECT_EQ(trial.days[0].row.gold, 70);
	EXPECT_EQ(trial.lag, (std::map<int, int>{{0, 1}}));
	EXPECT_TRUE(trial.failures.empty());
}

TEST(Trial, ATargetTwoDaysAwayIsDoneLaterWithTheRightLag)
{
	Start start = slow();
	int pile = addPlace(start, 9, 0);
	start.places[pile].gift.once[Res::Gold] = 70;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Visit, 100, pile)}), 4);
	EXPECT_EQ(trial.days[0].done, 0);
	EXPECT_EQ(trial.days[0].row.gold, 0);
	EXPECT_EQ(trial.days[1].done, 1);
	EXPECT_EQ(trial.days[1].row.gold, 70);
	EXPECT_EQ(trial.lag, (std::map<int, int>{{1, 1}}));
}

TEST(Trial, ATargetLoggedOnDayThreeIsNotStartedBeforeDayThree)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int pile = addPlace(start, 3, 0);
	start.places[pile].gift.once[Res::Gold] = 70;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(3, Step::Visit, 100, pile)}), 4);
	EXPECT_EQ(trial.days[0].row.gold, 0);
	EXPECT_EQ(trial.days[1].row.gold, 0);
	EXPECT_EQ(trial.days[1].done, 0);
	EXPECT_EQ(trial.days[2].row.gold, 70);
	EXPECT_EQ(trial.lag, (std::map<int, int>{{0, 1}}));
}

TEST(Trial, ABacklogCountsTargetsLeftFromEarlierDays)
{
	Start start = slow();
	int pile = addPlace(start, 11, 0);
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Visit, 100, pile)}), 3);
	EXPECT_EQ(trial.days[0].backlog, 0);
	EXPECT_EQ(trial.days[1].backlog, 1);
	EXPECT_EQ(trial.days[2].backlog, 0);
	EXPECT_EQ(trial.days[2].done, 1);
}

TEST(Trial, AnUnknownHeroOrObjectIsCounted)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int pile = addPlace(start, 3, 0);
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Visit, 999, pile), entry(1, Step::Visit, 100, 999)}), 1);
	EXPECT_EQ(failures(trial, "unknown-hero"), 1);
	EXPECT_EQ(failures(trial, "unknown-object"), 1);
}

TEST(Trial, ABuildThePurseCannotPayIsCountedAsBuildPurse)
{
	Start start = walled();
	start.purse[Res::Gold] = 50;
	start.towns[0].buildings = {building(10, 100)};
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Build, 500, 10)}), 1);
	EXPECT_EQ(failures(trial, "build-purse"), 1);
	EXPECT_EQ(trial.days[0].row.tally.buildGold, 0);
}

TEST(Trial, ABuildWithoutItsNeedsIsCountedAsBuildNeedsAndAGoodOneIsPaid)
{
	Start start = walled();
	BuildingSpec second = building(20, 40);
	second.needs = {10};
	start.towns[0].buildings = {building(10, 100), second};
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Build, 500, 20), entry(1, Step::Build, 500, 99), entry(1, Step::Build, 7, 10)}), 1);
	EXPECT_EQ(failures(trial, "build-needs"), 1);
	EXPECT_EQ(failures(trial, "build-other"), 1);
	EXPECT_EQ(failures(trial, "unknown-object"), 1);
	EXPECT_EQ(trial.days[0].row.tally.buildGold, 0);
}

TEST(Trial, ABuildLoggedBeforeItsNeedWaitsAndIsBuiltTheNextDay)
{
	Start start = walled();
	BuildingSpec second = building(20, 40);
	second.needs = {10};
	start.towns[0].buildings = {building(10, 100), second};
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Build, 500, 20), entry(1, Step::Build, 500, 10)}), 2);
	EXPECT_TRUE(trial.failures.empty());
	EXPECT_EQ(trial.days[0].row.tally.buildGold, 100);
	EXPECT_EQ(trial.days[1].row.tally.buildGold, 140);
	EXPECT_EQ(trial.late[0], 1);
	EXPECT_EQ(trial.late[1], 1);
}

TEST(Trial, ABuildThePurseCannotPayYetIsBuiltWhenTheGoldArrives)
{
	Start start = walled();
	start.purse[Res::Gold] = 50;
	start.towns[0].buildings = {building(10, 100)};
	int pile = addPlace(start, 0, 9);
	start.places[pile].gift.once[Res::Gold] = 70;
	start.heroes[0].points = 500;
	start.heroes[0].daily = 500;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Build, 500, 10), entry(1, Step::Visit, 100, pile)}), 2);
	EXPECT_TRUE(trial.failures.empty());
	EXPECT_EQ(trial.days[0].row.tally.buildGold, 0);
	EXPECT_EQ(trial.days[1].row.tally.buildGold, 100);
	EXPECT_EQ(trial.late[1], 1);
}

TEST(Trial, ARecruitWaitsForTheNextGrowthAndBuysTheRest)
{
	Start start = walled();
	BuildingSpec built = building(1, 0);
	built.level = 0;
	built.unitStrength = 60;
	built.unitCost[Res::Gold] = 50;
	built.growth = 8;
	built.built = true;
	start.towns[0].buildings = {built};
	start.towns[0].waiting = {6};
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Recruit, 500, 0, 10)}), 8);
	EXPECT_TRUE(trial.failures.empty());
	EXPECT_EQ(trial.days[0].row.tally.troopGold, 300);
	EXPECT_EQ(trial.days[7].row.tally.troopGold, 500);
}

TEST(Trial, AHireMapsTheNewHeroIdToTheNewCaptain)
{
	Start start = walled();
	int pile = addPlace(start, 8, 6);
	start.places[pile].gift.once[Res::Gold] = 70;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Hire, 500, 200), entry(1, Step::Visit, 200, pile)}), 1);
	EXPECT_EQ(trial.days[0].row.heroes, 2);
	EXPECT_EQ(trial.days[0].done, 1);
	EXPECT_EQ(trial.days[0].row.gold, 2570);
	EXPECT_EQ(trial.end.captains[1].at, world.place(pile));
	EXPECT_EQ(trial.end.captains[0].at, world.atlas.campNode(0));
	EXPECT_EQ(trial.days[0].row.tally.hireGold, 2500);
}

TEST(Trial, AHireTheRulesRefuseIsCountedAndItsHeroStaysUnknown)
{
	Start start = walled();
	start.purse[Res::Gold] = 100;
	int pile = addPlace(start, 8, 6);
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Hire, 500, 200), entry(1, Step::Visit, 200, pile)}), 1);
	EXPECT_EQ(failures(trial, "hire"), 1);
	EXPECT_EQ(failures(trial, "unknown-hero"), 1);
}

TEST(Trial, ARecruitBuysWhatItCanAndCountsTheMissingUnits)
{
	Start start = walled();
	BuildingSpec built = building(1, 0);
	built.level = 0;
	built.unitStrength = 60;
	built.unitCost[Res::Gold] = 50;
	built.built = true;
	start.towns[0].buildings = {built};
	start.towns[0].waiting = {6};
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Recruit, 500, 0, 10)}), 1);
	EXPECT_EQ(trial.days[0].row.tally.troopGold, 300);
	EXPECT_EQ(failures(trial, "recruit-short"), 1);
	EXPECT_EQ(failures(trial, "recruit-missing"), 4);
}

TEST(Trial, AReachedTileBecomesAWaypointAndAnOffGroundOneIsCounted)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	Trace trace = tracing({entry(1, Step::Reach, 100, 4, 4, 0), entry(1, Step::Reach, 100, 40, 40, 0)});
	World world(withWaypoints(start, trace));
	ASSERT_EQ(world.atlas.start().places.size(), 1u);
	EXPECT_EQ(world.atlas.start().places[0].kind, "waypoint");
	Trial trial = replay(world.rules, world.position, trace, 1);
	EXPECT_EQ(trial.days[0].done, 1);
	EXPECT_EQ(trial.end.captains[0].at, world.place(0));
	EXPECT_EQ(failures(trial, "off-ground"), 1);
}

TEST(Trial, ADeadCaptainDropsItsQueue)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 5000;
	int pile = addPlace(start, 8, 8);
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Visit, 100, monster), entry(1, Step::Visit, 100, pile)}), 2);
	EXPECT_EQ(failures(trial, "dead"), 2);
	EXPECT_EQ(trial.days[0].row.heroes, 0);
	ASSERT_EQ(trial.fights.size(), 1u);
	EXPECT_FALSE(trial.fights[0].won);
	EXPECT_EQ(trial.fights[0].army, 1000);
	EXPECT_EQ(trial.fights[0].after, 0);
}

TEST(Trial, AWonFightIsRecordedWithTheArmyBeforeAndAfter)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 500;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Visit, 100, monster)}), 1);
	ASSERT_EQ(trial.fights.size(), 1u);
	EXPECT_TRUE(trial.fights[0].won);
	EXPECT_EQ(trial.fights[0].army, 1000);
	EXPECT_EQ(trial.fights[0].might, 1000);
	EXPECT_EQ(trial.fights[0].guard, world.place(monster));
	EXPECT_EQ(trial.fights[0].theirs, 500);
	EXPECT_EQ(trial.fights[0].after, trial.end.captains[0].army.total());
	EXPECT_LT(trial.fights[0].after, 1000);
}

TEST(Trial, ACaptainWithNothingQueuedStandsStill)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int pile = addPlace(start, 3, 0);
	start.places[pile].gift.once[Res::Gold] = 70;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({}), 3);
	EXPECT_EQ(trial.end.captains[0].at, world.atlas.campNode(0));
	EXPECT_EQ(trial.days[2].row.gold, 0);
}

TEST(Trial, TheTraceTextReadsBackIntoEntries)
{
	std::istringstream in("vanguard-trace 1\ncaptain 11905\ncaptain 12001\nday 2\nbuild 7884 11\nhire 7884 12020\nrecruit 7884 1 8\nday 3\nvisit 11905 7890\nreach 12001 127 6 0\n");
	Trace trace = readTrace(in);
	EXPECT_EQ(trace.captains, (std::vector<int>{11905, 12001}));
	ASSERT_EQ(trace.entries.size(), 5u);
	EXPECT_EQ(trace.entries[0].step, Step::Build);
	EXPECT_EQ(trace.entries[0].day, 2);
	EXPECT_EQ(trace.entries[2].c, 8);
	EXPECT_EQ(trace.entries[3].day, 3);
	EXPECT_EQ(trace.entries[4].step, Step::Reach);
	EXPECT_EQ(trace.entries[4].d, 0);
	std::istringstream bad("vanguard-trace 1\ndance 3\n");
	EXPECT_THROW(readTrace(bad), BadTrace);
}

TEST(Trial, AVisitToTheSeatACaptainStandsOnTakesTheGarrison)
{
	Start start = walled();
	start.towns[0].garrison = Army(700);
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Hire, 500, 200), entry(1, Step::Visit, 200, 500)}), 1);
	EXPECT_EQ(trial.days[0].done, 1);
	EXPECT_EQ(trial.end.captains[1].army.total(), 1000);
	EXPECT_EQ(trial.end.seats[0].garrison.total(), 0);
}

TEST(Trial, ATargetWithNoWayIsListedAsAMiss)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int island = addPlace(start, 10, 10);
	for(int x = 9; x <= 11; ++x)
		for(int y = 9; y <= 11; ++y)
			if(x != 10 || y != 10)
				start.ground.step[start.ground.index({x, y, 0})] = 0;
	World world(start);
	Trial trial = replay(world.rules, world.position, tracing({entry(1, Step::Visit, 100, island)}), 1);
	EXPECT_EQ(failures(trial, "no-way"), 1);
	ASSERT_EQ(trial.misses.size(), 1u);
	EXPECT_EQ(trial.misses[0].node, world.place(island));
	EXPECT_EQ(trial.misses[0].from, world.atlas.campNode(0));
	EXPECT_EQ(trial.misses[0].reason, "no-way");
}
