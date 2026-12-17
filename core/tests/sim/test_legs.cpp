#include "vanguard/sim/legs.h"

#include "world.h"

#include <sstream>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

struct Map
{
	Start start = grass(20, 20);
	int first = 0;
	int second = 0;
	int near = 0;
	int far = 0;
	int beast = 0;

	Map()
	{
		first = addHero(start, 1, 1);
		second = addHero(start, 10, 10);
		start.heroes[first].id = 70;
		start.heroes[second].id = 71;
		near = addPlace(start, 3, 3);
		far = addPlace(start, 15, 15);
		beast = addPlace(start, 8, 2);
		start.places[beast].kind = "monster";
	}
};

}

TEST(Legs, EachHeroFollowsTheListedStopsInOrder)
{
	Map map;
	Atlas atlas(map.start, quiet());
	std::istringstream text("hero 70 8,2,0:monster 3,3,0:resource\nhero 71 15,15,0:mine\n");
	const Legs legs = routed(atlas, text);
	const std::vector<std::vector<Target>> expected = {
		{Target{atlas.placeNode(map.beast), false}, Target{atlas.placeNode(map.near), false}},
		{Target{atlas.placeNode(map.far), false}},
	};
	EXPECT_EQ(legs.plan.targets, expected);
	EXPECT_EQ(legs.plan.lead, 0);
	EXPECT_TRUE(legs.unmatched.empty());
}

TEST(Legs, AStopOneTileOffMatchesThePlaceAndAFarOneIsReported)
{
	Map map;
	Atlas atlas(map.start, quiet());
	std::istringstream text("hero 70 4,3,0:resource:6 12,5,0:chest\n");
	const Legs legs = routed(atlas, text);
	const std::vector<Target> expected = {Target{atlas.placeNode(map.near), false, 13}};
	EXPECT_EQ(legs.plan.targets.front(), expected);
	EXPECT_EQ(legs.days.front(), std::vector<int>{6});
	EXPECT_EQ(legs.unmatched, std::vector<std::string>{"12,5,0:chest"});
}

TEST(Legs, AnUnknownHeroIsTheNextHireAndHiresJoinThePlan)
{
	Map map;
	Atlas atlas(map.start, quiet());
	std::istringstream text("hire 2 0\nhero 99 3,3,0:resource\n");
	const Legs legs = routed(atlas, text);
	ASSERT_EQ(legs.plan.targets.size(), 3u);
	const std::vector<Target> expected = {Target{atlas.placeNode(map.near), false}};
	EXPECT_EQ(legs.plan.targets[2], expected);
	const std::vector<Hiring> hires = {Hiring{2, 0}};
	EXPECT_EQ(legs.plan.hires, hires);
	EXPECT_EQ(legs.plan.habits.heroes, 2);
	EXPECT_DOUBLE_EQ(legs.plan.habits.caution, Habits{}.caution);
}

TEST(Legs, BuildsJoinTheStartTownInOrderAndAnUnknownOneIsReported)
{
	Map map;
	const int town = addTown(map.start, 5, 5);
	map.start.towns[town].buildings = {building(11, 2500), building(14, 500), building(30, 400)};
	Atlas atlas(map.start, quiet());
	std::istringstream text("build 3 30\nbuild 3 11\nbuild 5 99\n");
	const Legs legs = routed(atlas, text);
	const std::vector<std::vector<int>> expected = {{2, 0}};
	EXPECT_EQ(legs.plan.builds, expected);
	EXPECT_EQ(legs.unmatched, std::vector<std::string>{"build:99"});
}

TEST(Legs, ABuildThatNamesItsTownJoinsThatTown)
{
	Map map;
	const int home = addTown(map.start, 5, 5);
	const int second = addTown(map.start, 12, 12);
	map.start.towns[home].id = 40;
	map.start.towns[second].id = 41;
	map.start.towns[home].buildings = {building(11, 2500), building(14, 500)};
	map.start.towns[second].buildings = {building(14, 500), building(11, 2500)};
	Atlas atlas(map.start, quiet());
	std::istringstream text("build 3 11 41\nbuild 3 14 40\nbuild 5 14\n");
	const Legs legs = routed(atlas, text);
	const std::vector<std::vector<int>> expected = {{1, 1}, {1}};
	EXPECT_EQ(legs.plan.builds, expected);
}

TEST(Legs, SharesGoToEachListedHeroAndTheHoldToTheGarrison)
{
	Map map;
	Atlas atlas(map.start, quiet());
	std::istringstream text("hero 99 3,3,0:resource\nshare 71 2\nshare 99 1\nhold 4\n");
	const Legs legs = routed(atlas, text);
	EXPECT_EQ(legs.plan.shares, (std::vector<int>{0, 2, 1}));
	EXPECT_EQ(legs.plan.hold, 4);
}

TEST(Legs, AMeetingNamesItsDayAndBothHeroesAfterTheirHeroLines)
{
	Map map;
	Atlas atlas(map.start, quiet());
	std::istringstream text("hero 99 3,3,0:resource\nmeet 5 99 71\n");
	const Legs legs = routed(atlas, text);
	EXPECT_EQ(legs.plan.meets, (std::vector<Meet>{{5, 2, 1}}));
}

TEST(Legs, AStopWithItsLoggedDayLapsesAWeekAfterIt)
{
	Map map;
	Atlas atlas(map.start, quiet());
	std::istringstream text("hero 70 8,2,0:monster:4 3,3,0:resource\n");
	const Legs legs = routed(atlas, text);
	ASSERT_EQ(legs.plan.targets.size(), 1u);
	EXPECT_EQ(legs.plan.targets[0][0].until, 11);
	EXPECT_EQ(legs.plan.targets[0][1].until, 0);
}
