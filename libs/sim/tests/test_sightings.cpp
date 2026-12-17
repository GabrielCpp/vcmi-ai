#include "world.h"

#include "vanguard/sim/sightings.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start morning(int day)
{
	Start start = grass(12, 12);
	start.day = day;
	addHero(start, 0, 0);
	return start;
}

void addRival(Start & start, int id, int x, int64_t strength)
{
	int rival = addPlace(start, x, 0);
	start.places[rival].id = id;
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = strength;
	start.places[rival].reach = 300;
	start.places[rival].seen = true;
}

void addEnemy(Start & start, int id, int player, int x, int64_t strength, bool seen = true)
{
	addRival(start, id, x, strength);
	start.places[start.places.size() - 1].player = player;
	start.places[start.places.size() - 1].seen = seen;
}

void addEnemyTown(Start & start, int id, int player, int x, int y)
{
	int town = addPlace(start, x, y);
	start.places[town].id = id;
	start.places[town].kind = "town";
	start.places[town].owner = Owner::Other;
	start.places[town].player = player;
}

void ourTown(Start & start, int x, int y)
{
	TownSpec town;
	town.id = 7;
	town.tile = {x, y, 0};
	town.held = true;
	start.towns.push_back(town);
}

Rivalry presuming()
{
	Rivalry rivalry;
	rivalry.lead = 3000;
	rivalry.pace = 1500;
	return rivalry;
}

const PlaceSpec * rivalOf(const Start & start, int id)
{
	for(const PlaceSpec & place : start.places)
		if(place.kind == "rival" && place.id == id)
			return &place;
	return nullptr;
}

const PlaceSpec * presumedOf(const Start & start, int player)
{
	return rivalOf(start, (1 << 30) + player);
}

}

TEST(Sightings, ARivalOutOfSightStaysWhereItWasLastSeenAndAges)
{
	Sightings sightings;
	Start first = morning(3);
	addRival(first, 40, 8, 1500);
	sightings.recall(first);
	Start later = morning(5);
	sightings.recall(later);
	const PlaceSpec * rival = rivalOf(later, 40);
	ASSERT_NE(rival, nullptr);
	EXPECT_EQ(rival->tile, (Tile{8, 0, 0}));
	EXPECT_EQ(rival->age, 2);
	EXPECT_EQ(rival->guard, 1500);
}

TEST(Sightings, ARivalSeenAgainReplacesItsMemory)
{
	Sightings sightings;
	Start first = morning(3);
	addRival(first, 40, 8, 1500);
	sightings.recall(first);
	Start later = morning(4);
	addRival(later, 40, 5, 2000);
	sightings.recall(later);
	int count = 0;
	for(const PlaceSpec & place : later.places)
		count += place.kind == "rival" ? 1 : 0;
	EXPECT_EQ(count, 1);
	EXPECT_EQ(rivalOf(later, 40)->tile, (Tile{5, 0, 0}));
	EXPECT_EQ(rivalOf(later, 40)->age, 0);
}

TEST(Sightings, ARivalSeenEarlierTodayStaysWhenALaterLookMissesIt)
{
	Sightings sightings;
	Start first = morning(3);
	addRival(first, 40, 8, 1500);
	sightings.recall(first);
	Start again = morning(3);
	sightings.recall(again);
	ASSERT_NE(rivalOf(again, 40), nullptr);
	EXPECT_EQ(rivalOf(again, 40)->age, 0);
}

TEST(Sightings, ARivalUnseenForAWeekIsForgotten)
{
	Sightings sightings;
	Start first = morning(3);
	addRival(first, 40, 8, 1500);
	sightings.recall(first);
	Start week = morning(10);
	sightings.recall(week);
	EXPECT_NE(rivalOf(week, 40), nullptr);
	Start past = morning(11);
	sightings.recall(past);
	EXPECT_EQ(rivalOf(past, 40), nullptr);
}

TEST(Raid, ARivalSeenDaysAgoReachesThoseDaysFurther)
{
	Start start = townStart();
	start.towns[0].garrison = Army(700);
	int rival = addPlace(start, 11, 6);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 1500;
	start.places[rival].reach = 300;
	start.places[rival].age = 1;
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Sightings, ARivalIsKeptAsLongAsTheRivalryKeeps)
{
	Sightings sightings;
	Start first = morning(3);
	first.rules.rivalry.keep = 14;
	addRival(first, 40, 8, 1500);
	sightings.recall(first);
	Start fortnight = morning(17);
	fortnight.rules.rivalry.keep = 14;
	sightings.recall(fortnight);
	EXPECT_NE(rivalOf(fortnight, 40), nullptr);
	Start past = morning(18);
	past.rules.rivalry.keep = 14;
	sightings.recall(past);
	EXPECT_EQ(rivalOf(past, 40), nullptr);
}

TEST(Sightings, AnEnemySeatOutOfSightGetsAPresumedMainHeroAtItsTown)
{
	Sightings sightings;
	Start start = morning(5);
	start.rules.rivalry = presuming();
	start.rules.rivalry.rate = 0.1;
	ourTown(start, 0, 0);
	addEnemyTown(start, 90, 2, 10, 10);
	addEnemyTown(start, 91, 2, 3, 2);
	sightings.recall(start);
	const PlaceSpec * phantom = presumedOf(start, 2);
	ASSERT_NE(phantom, nullptr);
	EXPECT_EQ(phantom->tile, (Tile{3, 2, 0}));
	EXPECT_EQ(phantom->age, 0);
	EXPECT_FALSE(phantom->seen);
	EXPECT_EQ(phantom->reach, 1500);
	EXPECT_EQ(phantom->player, 2);
	EXPECT_EQ(phantom->kind, "rival");
	EXPECT_EQ(phantom->owner, Owner::Other);
	EXPECT_EQ(phantom->guard, std::llround(3000 * std::exp(0.1 * 4)));
}

TEST(Sightings, APresumedHeroStandsWhereTheSeatsStrongestHeroWasLastSeen)
{
	Sightings sightings;
	Start first = morning(2);
	first.rules.rivalry = presuming();
	first.rules.rivalry.keep = 1;
	ourTown(first, 0, 0);
	addEnemy(first, 40, 2, 8, 800);
	addEnemy(first, 41, 2, 6, 100);
	sightings.recall(first);
	Start later = morning(6);
	later.rules.rivalry = presuming();
	later.rules.rivalry.keep = 1;
	later.rules.rivalry.rate = 0.1;
	ourTown(later, 0, 0);
	addEnemyTown(later, 90, 2, 3, 2);
	sightings.recall(later);
	EXPECT_EQ(rivalOf(later, 40), nullptr);
	const PlaceSpec * phantom = presumedOf(later, 2);
	ASSERT_NE(phantom, nullptr);
	EXPECT_EQ(phantom->tile, (Tile{8, 0, 0}));
	EXPECT_EQ(phantom->age, 4);
	EXPECT_EQ(phantom->guard, std::llround(3000 * std::exp(0.1 * 1)));
}

TEST(Sightings, ASeenRivalAsStrongAsThePresumedHeroTakesItsPlace)
{
	Sightings sightings;
	Start start = morning(5);
	start.rules.rivalry = presuming();
	ourTown(start, 0, 0);
	addEnemyTown(start, 90, 2, 3, 2);
	addEnemy(start, 40, 2, 8, 3000);
	addEnemyTown(start, 91, 3, 4, 4);
	addEnemy(start, 41, 3, 9, 2999);
	sightings.recall(start);
	EXPECT_EQ(presumedOf(start, 2), nullptr);
	EXPECT_NE(presumedOf(start, 3), nullptr);
}

TEST(Sightings, NoPresumedHeroWithoutALead)
{
	Sightings sightings;
	Start start = morning(5);
	ourTown(start, 0, 0);
	addEnemyTown(start, 90, 2, 3, 2);
	sightings.recall(start);
	EXPECT_EQ(presumedOf(start, 2), nullptr);
}
