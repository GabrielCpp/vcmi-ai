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
