#include "vanguard/bridge/stage.h"

#include "vanguard/bred/campaigner.h"
#include "vanguard/sim/morning.h"

#include "world.h"

#include <gtest/gtest.h>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start field()
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	const int pile = addPlace(start, 3, 0);
	start.places[pile].id = 30;
	start.places[pile].gift.once[Res::Gold] = 700;
	const int hidden = addPlace(start, 9, 0);
	start.places[hidden].id = 31;
	start.places[hidden].seen = false;
	const int beside = addPlace(start, 8, 0);
	start.places[beside].id = 32;
	const int monster = addPlace(start, 3, 6);
	start.places[monster].id = 33;
	start.places[monster].zone = true;
	start.places[monster].guard = 400;
	start.places[monster].seen = false;
	return start;
}

class Toward : public Breeder
{
public:
	explicit Toward(Tile tile)
		: tile(tile)
	{
	}

	Bred breed(const Season & season, Plan, const Budget &, uint64_t) const override
	{
		const Atlas & atlas = season.rulebook.atlas();
		Bred bred;
		bred.plan.targets.resize(1);
		for(Node node = 0; node < atlas.size(); ++node)
			if(atlas.node(node).kind == NodeKind::Place && atlas.node(node).tile == tile)
				bred.plan.targets[0].push_back(Target{node, false});
		return bred;
	}

private:
	Tile tile;
};

}

TEST(Stage, AWalkHaltsBeforeAGuardItsOrderDoesNotName)
{
	Start start = corridor();
	const int monster = addPlace(start, 5, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 400;
	start.places[monster].seen = false;
	const int prize = addPlace(start, 10, 1);
	start.places[prize].id = 34;
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	position.captains[0].points = 100000;
	Stage stage(rules, position);

	EXPECT_EQ(stage.moveToward(0, {10, 1, 0}), MoveResult::Halted);
	EXPECT_FALSE(position.marks[atlas.placeNode(monster)] & Fallen);
	EXPECT_TRUE(position.marks[atlas.placeNode(monster)] & Known);

	EXPECT_EQ(stage.moveToward(0, {5, 0, 0}), MoveResult::Arrived);
	EXPECT_TRUE(position.marks[atlas.placeNode(monster)] & Fallen);
	EXPECT_EQ(stage.moveToward(0, {10, 1, 0}), MoveResult::Arrived);
}

TEST(Stage, AMoveTakesThePlaceAtTheTile)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const int64_t gold = position.purse[Res::Gold];
	Stage stage(rules, position);

	EXPECT_EQ(stage.moveToward(0, {3, 0, 0}), MoveResult::Arrived);
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(0));
	EXPECT_TRUE(position.marks[atlas.placeNode(0)] & Taken);
	EXPECT_EQ(position.purse[Res::Gold], gold + 700);
}

TEST(Stage, AMoveTowardAnUnseenPlaceEndsAtTheNearestKnownStop)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);

	stage.moveToward(0, {9, 0, 0});
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(2));
	EXPECT_FALSE(position.marks[atlas.placeNode(1)] & Taken);
}

TEST(Stage, AMoveToBareGroundNeverPicksAFightWithAKnownGuardBeside)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	const int bank = addPlace(start, 8, 0);
	start.places[bank].id = 40;
	start.places[bank].guard = 100000;
	const int pile = addPlace(start, 5, 0);
	start.places[pile].id = 41;
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);

	EXPECT_EQ(stage.moveToward(0, {9, 0, 0}), MoveResult::Arrived);
	EXPECT_TRUE(position.captains[0].alive);
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(pile));
}

TEST(Stage, AMoveToBareGroundSeesWhatStandsWithinSightOfIt)
{
	Start start = grass(20, 5);
	addHero(start, 0, 0);
	const int stop = addPlace(start, 5, 0);
	start.places[stop].id = 43;
	const int hidden = addPlace(start, 11, 0);
	start.places[hidden].id = 42;
	start.places[hidden].seen = false;
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const int points = position.captains[0].points;
	ASSERT_GE(points, 700);
	Stage stage(rules, position);

	EXPECT_EQ(stage.moveToward(0, {7, 0, 0}), MoveResult::Arrived);
	EXPECT_TRUE(position.marks[atlas.placeNode(hidden)] & Known);
	EXPECT_EQ(position.captains[0].points, points - 700);
}

TEST(Stage, TheGuardsAreTheStandingOnesTheSeatKnows)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);
	EXPECT_TRUE(stage.guards().empty());

	position.marks[atlas.placeNode(3)] |= Known;
	ASSERT_EQ(stage.guards().size(), 1u);
	EXPECT_EQ(stage.guards()[0].id, 33);
	EXPECT_EQ(stage.guards()[0].strength, 400);

	position.marks[atlas.placeNode(3)] |= Fallen;
	EXPECT_TRUE(stage.guards().empty());
}

TEST(Stage, ATurnPlannedOnTheMorningIsPlayedOnTheWholeMap)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);
	Drill drill;
	drill.months = 1;
	drill.seeds = 1;
	drill.rounds = 1;
	Campaigner planner([&] { return morning(rules, position, true); }, std::make_shared<Toward>(Tile{3, 0, 0}), std::make_shared<RatioOdds>(), drill);

	planner.takeTurn(stage);
	EXPECT_TRUE(position.marks[atlas.placeNode(0)] & Taken);
	EXPECT_FALSE(position.marks[atlas.placeNode(1)] & Taken);
}
