#include "vanguard/passage.h"

#include <gtest/gtest.h>

#include <string>

using namespace vanguard;

namespace
{

constexpr int Choices = 3;

std::vector<Tile> around(Tile at)
{
	std::vector<Tile> tiles;
	for(int dy = -1; dy <= 1; ++dy)
		for(int dx = -1; dx <= 1; ++dx)
			if(dx != 0 || dy != 0)
				tiles.push_back(Tile{at.x + dx, at.y + dy, at.z});
	return tiles;
}

struct Scene
{
	Floor floor;
	Tile walker;
	Tile target;
	std::vector<Bystander> friends;
	std::vector<Tile> doors;

	Crossing crossing() const
	{
		return {walker, target, doors.empty() ? around(target) : doors};
	}

	std::vector<Sidestep> ask(int choices = Choices) const
	{
		return makeWay(floor, crossing(), friends, choices);
	}

	Tile wait(ObjectId hero) const
	{
		return waitBehind(floor, crossing(), friends, hero);
	}
};

Scene sceneOf(const std::vector<std::string> & rows)
{
	Scene scene;
	scene.floor.height = static_cast<int>(rows.size());
	scene.floor.width = static_cast<int>(rows.front().size());
	for(int y = 0; y < scene.floor.height; ++y)
	{
		for(int x = 0; x < scene.floor.width; ++x)
		{
			const char mark = rows[y][x];
			scene.floor.open.push_back(mark == '.' || mark == 't');
			if(mark == 'W')
				scene.walker = Tile{x, y, 0};
			else if(mark == 'T' || mark == 't')
				scene.target = Tile{x, y, 0};
			else if(mark >= 'A' && mark <= 'C')
				scene.friends.push_back({mark - 'A', Tile{x, y, 0}});
		}
	}
	return scene;
}

}

TEST(Passage, AFriendInACorridorStepsIntoTheNearestSideTile)
{
	const Scene scene = sceneOf({
		"#######",
		"#W.A.T#",
		"##.####",
		"#######",
	});
	EXPECT_EQ(scene.ask(), (std::vector<Sidestep>{{0, {Tile{2, 2, 0}}}}));
}

TEST(Passage, AFriendBesideTheRouteIsNotAsked)
{
	const Scene scene = sceneOf({
		"#######",
		"#W...T#",
		"#..A..#",
		"#######",
	});
	EXPECT_TRUE(scene.ask().empty());
}

TEST(Passage, AWalledTargetAsksNobody)
{
	const Scene scene = sceneOf({
		"#######",
		"#W.A#T#",
		"#######",
	});
	EXPECT_TRUE(scene.ask().empty());
}

TEST(Passage, AFriendOnTheTargetLeavesIt)
{
	Scene scene = sceneOf({
		"######",
		"#W..A#",
		"####.#",
		"######",
	});
	scene.target = Tile{4, 1, 0};
	EXPECT_EQ(scene.ask(), (std::vector<Sidestep>{{0, {Tile{4, 2, 0}}}}));
}

TEST(Passage, TheRouteAndTheWalkerTileAreNoRefuge)
{
	const Scene scene = sceneOf({
		"########",
		"#W.A..T#",
		"#####.##",
		"########",
	});
	EXPECT_EQ(scene.ask(), (std::vector<Sidestep>{{0, {Tile{5, 2, 0}}}}));
}

TEST(Passage, TwoFriendsInARowEachGetTheirOwnRefuge)
{
	const Scene scene = sceneOf({
		"#########",
		"#W.A.B.T#",
		"##.#.####",
		"#########",
	});
	const std::vector<Sidestep> sidesteps = scene.ask(2);
	ASSERT_EQ(sidesteps.size(), 2u);
	EXPECT_EQ(sidesteps[0], (Sidestep{0, {Tile{2, 2, 0}, Tile{4, 2, 0}}}));
	EXPECT_EQ(sidesteps[1], (Sidestep{1, {Tile{4, 2, 0}}}));
}

TEST(Passage, AFriendLockedInByTheWalkerHasNoRefuge)
{
	Scene scene = sceneOf({
		"#####",
		"#WA##",
		"#####",
	});
	scene.target = Tile{2, 1, 0};
	EXPECT_EQ(scene.ask(), (std::vector<Sidestep>{{0, {}}}));
}

TEST(Passage, TheRouteCrossesAsFewFriendsAsItCan)
{
	const Scene scene = sceneOf({
		"#########",
		"#W.A.B.T#",
		"#.#####.#",
		"#...C...#",
		"###.#####",
		"#########",
	});
	EXPECT_EQ(scene.ask(1), (std::vector<Sidestep>{{2, {Tile{3, 4, 0}}}}));
}

TEST(Passage, AClosedTargetIsEnteredAsTheLastTile)
{
	const Scene scene = sceneOf({
		"######",
		"#WAT.#",
		"#.####",
		"######",
	});
	EXPECT_EQ(scene.ask(), (std::vector<Sidestep>{{0, {Tile{1, 2, 0}}}}));
}

TEST(Passage, TheRefugeLiesOnTheLevelOfTheWalk)
{
	Scene scene = sceneOf({
		"#######",
		"#W.A.T#",
		"##.####",
		"#######",
	});
	scene.walker.z = 1;
	scene.target.z = 1;
	scene.friends.front().tile.z = 1;
	EXPECT_EQ(scene.ask(), (std::vector<Sidestep>{{0, {Tile{2, 2, 1}}}}));
}

TEST(Passage, AFriendOnAnotherLevelIsNotAsked)
{
	Scene scene = sceneOf({
		"#######",
		"#W.A.T#",
		"##.####",
		"#######",
	});
	scene.friends.front().tile.z = 1;
	EXPECT_TRUE(scene.ask().empty());
}

TEST(Passage, ATargetIsEnteredOnlyThroughItsDoors)
{
	Scene scene = sceneOf({
		"########",
		"#W.....#",
		"#.##T###",
		"#.A..###",
		"#.######",
		"########",
	});
	scene.doors = {Tile{3, 3, 0}, Tile{4, 3, 0}, Tile{5, 3, 0}};
	EXPECT_EQ(scene.ask(1), (std::vector<Sidestep>{{0, {Tile{1, 3, 0}}}}));
}

TEST(Passage, ATargetOffTheFloorAsksNobody)
{
	Scene scene = sceneOf({
		"#####",
		"#WA.#",
		"#####",
	});
	scene.target = Tile{9, 9, 0};
	EXPECT_TRUE(scene.ask().empty());
}

TEST(Passage, AWalkerWaitsOnTheTileBeforeAFriendThatStays)
{
	const Scene scene = sceneOf({
		"########",
		"#W..A.T#",
		"########",
	});
	EXPECT_EQ(scene.wait(0), (Tile{3, 1, 0}));
}

TEST(Passage, AWalkerBesideAFriendThatStaysWaitsWhereItStands)
{
	const Scene scene = sceneOf({
		"######",
		"#WA.T#",
		"######",
	});
	EXPECT_EQ(scene.wait(0), scene.walker);
}

TEST(Passage, AWalkerWaitsBehindTheSecondFriendWhenTheFirstMoved)
{
	const Scene scene = sceneOf({
		"#########",
		"#WA..B.T#",
		"#########",
	});
	EXPECT_EQ(scene.wait(1), (Tile{4, 1, 0}));
}

TEST(Passage, AFriendOffTheRouteHoldsNoWalkerBack)
{
	const Scene scene = sceneOf({
		"#######",
		"#W...T#",
		"#..A..#",
		"#######",
	});
	EXPECT_EQ(scene.wait(0), scene.walker);
}

TEST(Passage, AWalledTargetLeavesTheWalkerWhereItStands)
{
	const Scene scene = sceneOf({
		"#######",
		"#W.A#T#",
		"#######",
	});
	EXPECT_EQ(scene.wait(0), scene.walker);
}

TEST(Passage, AStepWakesOnlyAGuardTheWalkDidNotAimAt)
{
	const Tile target{5, 5, 0};

	EXPECT_FALSE(wakes(std::nullopt, target));
	EXPECT_FALSE(wakes(target, target));
	EXPECT_TRUE(wakes(Tile{6, 6, 0}, target));
}
