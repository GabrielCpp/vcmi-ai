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

const PlaceSpec * rivalOf(const Start & start, int id)
{
	for(const PlaceSpec & place : start.places)
		if(place.kind == "rival" && place.id == id)
			return &place;
	return nullptr;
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
	Sightings sightings(7);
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
