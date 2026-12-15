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
	Plan bred;
	bred.targets = {{Target{atlas.placeNode(map.far), false}}, {}};
	std::istringstream text("hero 70 8,2,0:monster 3,3,0:resource\nhero 71 15,15,0:mine\n");
	const Legs legs = routed(atlas, bred, text);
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
	std::istringstream text("hero 70 4,3,0:resource 12,5,0:chest\n");
	const Legs legs = routed(atlas, Plan{}, text);
	const std::vector<Target> expected = {Target{atlas.placeNode(map.near), false}};
	EXPECT_EQ(legs.plan.targets.front(), expected);
	EXPECT_EQ(legs.unmatched, std::vector<std::string>{"12,5,0:chest"});
}

TEST(Legs, AnUnknownHeroIsTheNextHireAndHiresJoinThePlan)
{
	Map map;
	Atlas atlas(map.start, quiet());
	std::istringstream text("hire 2 0\nhero 99 3,3,0:resource\n");
	Plan bred;
	bred.habits.caution = 0.95;
	const Legs legs = routed(atlas, bred, text);
	ASSERT_EQ(legs.plan.targets.size(), 3u);
	const std::vector<Target> expected = {Target{atlas.placeNode(map.near), false}};
	EXPECT_EQ(legs.plan.targets[2], expected);
	const std::vector<Hiring> hires = {Hiring{2, 0}};
	EXPECT_EQ(legs.plan.hires, hires);
	EXPECT_EQ(legs.plan.habits.heroes, 2);
	EXPECT_DOUBLE_EQ(legs.plan.habits.caution, 0.95);
}
