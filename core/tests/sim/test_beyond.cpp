#include "vanguard/sim/beyond.h"

#include "world.h"

#include <set>
#include <tuple>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start fogged(int width, int height, int seenWidth)
{
	Start start = grass(width, height);
	for(int y = 0; y < height; ++y)
		for(int x = seenWidth; x < width; ++x)
		{
			start.ground.step[start.ground.index({x, y, 0})] = 0;
			start.ground.seen[start.ground.index({x, y, 0})] = 0;
		}
	return start;
}

int addKind(Start & start, const std::string & kind, int x, int y)
{
	int index = addPlace(start, x, y);
	start.places[index].kind = kind;
	return index;
}

Start guardedChest()
{
	Start start = fogged(80, 80, 10);
	addKind(start, "chest", 5, 5);
	PlaceSpec & monster = start.places[addKind(start, "monster", 6, 5)];
	monster.zone = true;
	monster.guard = 700;
	return start;
}

std::vector<PlaceSpec> drawnIn(const Start & seen, const Start & land)
{
	return {land.places.begin() + static_cast<long>(seen.places.size()), land.places.end()};
}

bool beside(const PlaceSpec & a, const PlaceSpec & b)
{
	return std::abs(a.tile.x - b.tile.x) <= 1 && std::abs(a.tile.y - b.tile.y) <= 1;
}

Start walled()
{
	Start start = fogged(30, 9, 10);
	for(int x = 0; x < 10; ++x)
		start.ground.step[start.ground.index({x, 4, 0})] = 0;
	addKind(start, "pile", 2, 1);
	addKind(start, "pile", 2, 7);
	return start;
}

bool watched(const Start & seen, const Start & land, Tile at)
{
	std::vector<PlaceSpec> drawn = drawnIn(seen, land);
	return std::any_of(drawn.begin(), drawn.end(), [&](const PlaceSpec & place) { return place.zone && std::abs(place.tile.x - at.x) <= 1 && std::abs(place.tile.y - at.y) <= 1; });
}

bool walks(const Start & seen, const Start & land, Tile from, Tile to, bool pastGuards)
{
	const sim::Ground & ground = land.ground;
	std::vector<bool> reached(ground.step.size(), false);
	std::vector<Tile> queue{from};
	reached[ground.index(from)] = true;
	for(size_t head = 0; head < queue.size(); ++head)
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				const Tile next{queue[head].x + dx, queue[head].y + dy, 0};
				if(!ground.holds(next) || reached[ground.index(next)] || ground.step[ground.index(next)] == 0)
					continue;
				if(!pastGuards && watched(seen, land, next))
					continue;
				reached[ground.index(next)] = true;
				queue.push_back(next);
			}
	return reached[ground.index(to)];
}

}

TEST(Beyond, BareImaginesNothing)
{
	Start seen = fogged(30, 6, 10);
	addKind(seen, "pile", 2, 2);
	EXPECT_TRUE(Bare().lands(seen, 3).empty());
}

TEST(Likeness, OpensTheGroundPastTheFogAsFarAsItsReach)
{
	Start seen = fogged(30, 6, 10);
	for(int x = 0; x < 10; ++x)
		for(int y = 0; y < 6; ++y)
			seen.ground.step[seen.ground.index({x, y, 0})] = 125;
	addKind(seen, "pile", 2, 2);
	std::vector<Start> lands = Likeness(5).lands(seen, 1);

	ASSERT_EQ(lands.size(), 1u);
	const sim::Ground & ground = lands[0].ground;
	EXPECT_EQ(ground.step[ground.index({10, 0, 0})], 125);
	EXPECT_EQ(ground.step[ground.index({14, 3, 0})], 125);
	EXPECT_EQ(ground.step[ground.index({15, 3, 0})], 0);
	EXPECT_EQ(ground.seen[ground.index({10, 0, 0})], 0);
}

TEST(Likeness, AWindingFogCostsTheUsualStepTimesTheWinding)
{
	Start seen = fogged(30, 6, 10);
	for(int x = 0; x < 10; ++x)
		for(int y = 0; y < 6; ++y)
			seen.ground.step[seen.ground.index({x, y, 0})] = 125;
	addKind(seen, "pile", 2, 2);
	std::vector<Start> lands = Likeness(5, 1.6).lands(seen, 1);

	ASSERT_EQ(lands.size(), 1u);
	const sim::Ground & ground = lands[0].ground;
	EXPECT_EQ(ground.step[ground.index({12, 3, 0})], 200);
	EXPECT_EQ(ground.step[ground.index({5, 3, 0})], 125);
}

TEST(Likeness, OpensTheWholeFogWhenNoReachIsGiven)
{
	Start seen = fogged(300, 4, 10);
	addKind(seen, "pile", 2, 2);
	std::vector<Start> lands = Likeness().lands(seen, 1);

	ASSERT_EQ(lands.size(), 1u);
	const sim::Ground & ground = lands[0].ground;
	EXPECT_GT(ground.step[ground.index({299, 3, 0})], 0);
}

TEST(Likeness, DrawsPlacesLikeTheSeenOnesAsDenselyAsTheSeenLand)
{
	Start seen = fogged(60, 60, 20);
	for(int i = 0; i < 60; ++i)
		seen.places[addKind(seen, "pile", (i * 7) % 20, i)].gift.once[Res::Gold] = 500;
	std::vector<Start> lands = Likeness(40).lands(seen, 1);

	ASSERT_EQ(lands.size(), 1u);
	std::vector<PlaceSpec> drawn = drawnIn(seen, lands[0]);
	EXPECT_GT(drawn.size(), 80u);
	EXPECT_LT(drawn.size(), 155u);
	std::set<std::tuple<int, int>> tiles;
	std::set<int> ids;
	for(const PlaceSpec & place : drawn)
	{
		EXPECT_FALSE(place.seen);
		EXPECT_LT(place.id, 0);
		EXPECT_GE(place.tile.x, 21);
		EXPECT_EQ(place.kind, "pile");
		EXPECT_EQ(place.gift.once[Res::Gold], 500);
		tiles.insert({place.tile.x, place.tile.y});
		ids.insert(place.id);
	}
	EXPECT_EQ(tiles.size(), drawn.size());
	EXPECT_EQ(ids.size(), drawn.size());
}

TEST(Likeness, AGuardedPrizeBringsItsGuard)
{
	Start seen = guardedChest();
	int chests = 0;
	int monsters = 0;
	for(const Start & land : Likeness(60).lands(seen, 4))
	{
		std::vector<PlaceSpec> drawn = drawnIn(seen, land);
		for(const PlaceSpec & place : drawn)
		{
			if(place.zone)
			{
				++monsters;
				EXPECT_EQ(place.guard, 700);
				continue;
			}
			++chests;
			EXPECT_TRUE(std::any_of(drawn.begin(), drawn.end(), [&](const PlaceSpec & other) { return other.zone && beside(other, place); }));
		}
	}
	EXPECT_GT(chests, 4);
	EXPECT_EQ(monsters, chests);
}

TEST(Likeness, ALooseMonsterIsDrawnAlone)
{
	Start seen = fogged(80, 80, 10);
	PlaceSpec & monster = seen.places[addKind(seen, "monster", 6, 5)];
	monster.zone = true;
	monster.guard = 700;
	std::vector<Start> lands = Likeness(60).lands(seen, 4);

	ASSERT_EQ(lands.size(), 4u);
	size_t drawn = 0;
	for(const Start & land : lands)
		for(const PlaceSpec & place : drawnIn(seen, land))
		{
			EXPECT_TRUE(place.zone);
			++drawn;
		}
	EXPECT_GT(drawn, 4u);
}

TEST(Likeness, LeavesOutTownsAndWhatOthersOwn)
{
	Start seen = fogged(30, 6, 10);
	addKind(seen, "town", 2, 2);
	addKind(seen, "other", 4, 2);
	seen.places[addKind(seen, "mine", 6, 2)].owner = Owner::Other;
	seen.places[addKind(seen, "pile", 8, 2)].seen = false;
	EXPECT_TRUE(Likeness(10).lands(seen, 2).empty());
}

TEST(Likeness, AMineWeOwnIsDrawnUnowned)
{
	Start seen = fogged(60, 60, 10);
	seen.places[addKind(seen, "mine", 6, 2)].owner = Owner::Us;
	size_t drawn = 0;
	for(const Start & land : Likeness(50).lands(seen, 4))
		for(const PlaceSpec & place : drawnIn(seen, land))
		{
			EXPECT_EQ(place.owner, Owner::None);
			++drawn;
		}
	EXPECT_GT(drawn, 4u);
}

TEST(Likeness, EachLandIsItsOwnDrawAndTheSameEveryTime)
{
	Start seen = guardedChest();
	std::vector<Start> once = Likeness(60).lands(seen, 2);
	std::vector<Start> again = Likeness(60).lands(seen, 2);

	ASSERT_EQ(once.size(), 2u);
	EXPECT_NE(once[0].places, once[1].places);
	EXPECT_EQ(once, again);
}

TEST(Likeness, ALandWithNoFogHasNothingBeyond)
{
	Start seen = grass(20, 20);
	addKind(seen, "pile", 2, 2);
	EXPECT_TRUE(Likeness(10).lands(seen, 2).empty());
}

TEST(Likeness, ASeenWallGoesOnIntoTheFogWithOneGuardedDoor)
{
	Start seen = walled();
	PlaceSpec & monster = seen.places[addKind(seen, "monster", 6, 1)];
	monster.zone = true;
	monster.guard = 700;
	std::vector<Start> lands = Likeness(8).lands(seen, 4);

	ASSERT_EQ(lands.size(), 4u);
	std::set<int> doors;
	for(const Start & land : lands)
	{
		EXPECT_TRUE(walks(seen, land, {2, 1, 0}, {2, 7, 0}, true));
		EXPECT_FALSE(walks(seen, land, {2, 1, 0}, {2, 7, 0}, false));
		int gaps = 0;
		for(int x = 10; x < 18; ++x)
			if(land.ground.step[land.ground.index({x, 4, 0})] > 0)
			{
				++gaps;
				doors.insert(x);
				EXPECT_TRUE(watched(seen, land, {x, 4, 0}));
			}
		EXPECT_EQ(gaps, 1);
	}
	EXPECT_GT(doors.size(), 1u);
}

TEST(Likeness, ADoorStandsOpenWhenNoGuardWasSeen)
{
	Start seen = walled();
	std::vector<Start> lands = Likeness(8).lands(seen, 2);

	ASSERT_EQ(lands.size(), 2u);
	for(const Start & land : lands)
	{
		EXPECT_TRUE(walks(seen, land, {2, 1, 0}, {2, 7, 0}, false));
		for(const PlaceSpec & place : drawnIn(seen, land))
			EXPECT_FALSE(place.zone);
	}
}

TEST(Likeness, NoPrizeIsDrawnBesideADoor)
{
	Start seen = walled();
	for(int i = 0; i < 30; ++i)
		addKind(seen, "pile", i % 10, i % 3);
	for(const Start & land : Likeness(8).lands(seen, 4))
		for(int x = 10; x < 18; ++x)
		{
			if(land.ground.step[land.ground.index({x, 4, 0})] == 0)
				continue;
			for(const PlaceSpec & place : drawnIn(seen, land))
				EXPECT_FALSE(std::abs(place.tile.x - x) <= 1 && std::abs(place.tile.y - 4) <= 1);
		}
}
