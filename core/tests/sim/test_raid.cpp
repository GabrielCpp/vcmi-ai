#include "world.h"

#include <sstream>

#include "vanguard/sim/campaign.h"
#include "vanguard/sim/start.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start field()
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	return start;
}

Start besieged(int64_t garrison)
{
	Start start = townStart();
	start.towns[0].garrison = Army(garrison);
	addRival(start, 9, 6, 1500, 400);
	return start;
}

class CoinOdds : public Meeting
{
public:
	double chance(int64_t, int64_t) const override { return 0.45; }
	double loss(int64_t, int64_t) const override { return 0.25; }
};

}

TEST(Raid, ARivalStrikesAtDawnACaptainItExpectsToBeat)
{
	Start start = field();
	int rival = addRival(start, 5, 0, 5000, 1500);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
	EXPECT_EQ(world.position.captains[0].army.total(), 0);
	EXPECT_EQ(world.position.lost, 1);
	EXPECT_EQ(world.position.tally.fallen, 1000);
	EXPECT_EQ(world.position.clash, (Clash{world.place(rival), 1000, 5000, false}));
}

TEST(Raid, ARivalGrowsByTheRivalryRate)
{
	Start flat = field();
	addRival(flat, 5, 0, 900, 1500);
	World still(flat);
	for(int i = 0; i < 5; ++i)
		still.rules.dawn(still.position);
	EXPECT_TRUE(still.position.captains[0].alive);

	Start growing = field();
	growing.rules.rivalry.rate = 0.1;
	addRival(growing, 5, 0, 900, 1500);
	World world(growing);
	world.rules.dawn(world.position);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
	EXPECT_EQ(world.position.day, 4);
}

TEST(Raid, ARivalLeavesACaptainAsStrongAsItselfAlone)
{
	Start start = field();
	addRival(start, 5, 0, 1000, 1500);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
	EXPECT_EQ(world.position.captains[0].army.total(), 1000);
	EXPECT_EQ(world.position.lost, 0);
}

TEST(Raid, ARivalCountsTheMightOfTheCaptain)
{
	Start start = field();
	start.heroes[0].might = 2.0;
	addRival(start, 5, 0, 1900, 1500);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
}

TEST(Raid, ARivalLeavesACaptainPastItsDayOfWalkAlone)
{
	Start start = field();
	addRival(start, 5, 0, 5000, 400);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
}

TEST(Raid, ARivalDoesNotStrikeThroughAStandingGuard)
{
	Start start = corridor();
	int monster = addPlace(start, 5, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 400;
	addRival(start, 10, 1, 5000, 2000);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
	world.position.marks[world.place(monster)] |= Fallen;
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
}

TEST(Raid, ARivalStrikesPastAPlaceOnItsWay)
{
	Start start = grass(12, 1);
	addHero(start, 0, 0);
	int gift = addPlace(start, 3, 0);
	start.places[gift].gift.once[Res::Gold] = 100;
	addRival(start, 6, 0, 5000, 1500);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
}

TEST(Raid, ARivalDoesNotStrikeThroughAStandingGuardOnALongerWalk)
{
	Start start = grass(12, 1);
	addHero(start, 0, 0);
	int monster = addPlace(start, 3, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 400;
	addRival(start, 6, 0, 5000, 1500);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
}

TEST(Raid, ACaptainWalkingTowardARivalIsStruckMidWay)
{
	Start start = field();
	start.heroes[0].points = 600;
	start.heroes[0].daily = 600;
	int far = addPlace(start, 11, 0);
	start.places[far].gift.once[Res::Gold] = 100;
	int rival = addRival(start, 6, 6, 5000, 700);
	World world(start);
	const Node camp = world.atlas.campNode(0);
	ASSERT_NE(world.atlas.way(camp, world.place(rival)), nullptr);
	ASSERT_NE(world.atlas.way(world.place(rival), world.place(far)), nullptr);
	ASSERT_GT(world.atlas.way(camp, world.place(rival))->cost, 700);
	ASSERT_GT(world.atlas.way(world.place(rival), world.place(far))->cost, 700);
	ASSERT_TRUE(world.rules.go(world.position, 0, world.place(far), false));
	ASSERT_TRUE(world.rules.march(world.position, 0));
	ASSERT_GT(world.position.captains[0].gone, 0);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
}

TEST(Raid, AnExposedCaptainIsOneARivalExpectsToBeat)
{
	Start weak = field();
	addRival(weak, 5, 0, 5000, 1500);
	World exposed(weak);
	EXPECT_TRUE(exposed.rules.exposed(exposed.position, exposed.position.captains[0]));

	Start strong = field();
	strong.heroes[0].army = Army(6000);
	addRival(strong, 5, 0, 5000, 1500);
	World matched(strong);
	EXPECT_FALSE(matched.rules.exposed(matched.position, matched.position.captains[0]));

	Start seated = townStart();
	seated.heroes[0].tile = {6, 6, 0};
	addRival(seated, 9, 6, 5000, 1500);
	World held(seated);
	EXPECT_FALSE(held.rules.exposed(held.position, held.position.captains[0]));

	Start far = field();
	addRival(far, 11, 11, 5000, 100);
	World away(far);
	EXPECT_FALSE(away.rules.exposed(away.position, away.position.captains[0]));
}

TEST(Raid, ARivalStrikesOnceANightTheCaptainWithTheMostTroops)
{
	Start start = field();
	int small = addHero(start, 2, 2);
	start.heroes[small].army = Army(400);
	addRival(start, 5, 0, 5000, 1500);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
	EXPECT_TRUE(world.position.captains[small].alive);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[small].alive);
}

TEST(Raid, ABeatenRivalStrikesNoMore)
{
	Start start = field();
	int small = addHero(start, 2, 2);
	start.heroes[small].army = Army(100);
	int rival = addRival(start, 5, 0, 500, 1500);
	World world(start);
	world.travel(0, world.place(rival));
	ASSERT_TRUE(world.position.marks[world.place(rival)] & Fallen);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[small].alive);
}

TEST(Raid, ACaptainOnItsWayIsStruckThroughThePlaceItNears)
{
	Start start = field();
	start.heroes[0].tile = {0, 11, 0};
	start.heroes[0].points = 700;
	start.heroes[0].daily = 700;
	int far = addPlace(start, 11, 11);
	start.places[far].gift.once[Res::Gold] = 100;
	addRival(start, 11, 8, 5000, 800);
	World world(start);
	ASSERT_TRUE(world.rules.go(world.position, 0, world.place(far), false));
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
	ASSERT_TRUE(world.rules.march(world.position, 0));
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
}

TEST(Raid, ACaptainOnASeatDefendsWithItsGarrison)
{
	Start start = besieged(700);
	start.heroes[0].tile = {6, 6, 0};
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 700);
}

TEST(Raid, ACaptainOnASeatFallsWithAGarrisonTooWeak)
{
	Start start = besieged(300);
	start.heroes[0].tile = {6, 6, 0};
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
	EXPECT_EQ(world.position.tally.fallen, 1300);
}

TEST(Raid, ASeatWithNoCaptainLosesItsGarrison)
{
	World world(besieged(700));
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
	EXPECT_EQ(world.position.tally.fallen, 700);
	EXPECT_EQ(world.position.lost, 1);
}

TEST(Raid, ARivalWalksItsReachEachDayTowardAWeakSeat)
{
	Start start = townStart();
	start.towns[0].garrison = Army(700);
	addRival(start, 11, 6, 1500, 300);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 700);
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
	EXPECT_FALSE(world.rules.holds(world.position, 0));
}

TEST(Raid, ARivalTakesAnEmptySeatInReach)
{
	World world(besieged(0));
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.rules.holds(world.position, 0));
	EXPECT_EQ(world.position.lost, 1);
}

TEST(Raid, AHeroHiredInATownOnTheNightOfTheThreatKeepsIt)
{
	Start start = besieged(0);
	start.rules.tavern = {Army(2000), Army(2000)};
	World world(start);
	Plan bare;
	bare.habits.heroes = 1;
	Plan hiring = bare;
	hiring.hires = {Hiring{world.position.day, 0}};
	EXPECT_TRUE(world.rules.holds(play(world.rules, world.position, hiring, world.position.day + 1), 0));
	EXPECT_FALSE(world.rules.holds(play(world.rules, world.position, bare, world.position.day + 1), 0));
}

TEST(Raid, ARivalTakesALostSeatOnce)
{
	Start start = besieged(0);
	BuildingSpec hall = building(1, 0);
	hall.built = true;
	hall.daily[Res::Gold] = 500;
	start.towns[0].buildings = {hall};
	World world(start);
	world.rules.dawn(world.position);
	const Resources income = world.position.income;
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.lost, 1);
	EXPECT_EQ(world.position.income, income);
}

TEST(Raid, ARivalTakesASeatBeforeAStrongerCaptainItCanBeat)
{
	Start start = besieged(200);
	start.places.back().guard = 5000;
	start.heroes[0].tile = {9, 5, 0};
	start.heroes[0].army = Army(1000);
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.rules.holds(world.position, 0));
	EXPECT_TRUE(world.position.captains[0].alive);
}

TEST(Raid, ASeatLostToARivalStopsPayingAndSelling)
{
	Start start = besieged(700);
	BuildingSpec hall = building(1, 1000);
	hall.daily[Res::Gold] = 500;
	hall.built = true;
	start.towns[0].buildings.push_back(hall);
	start.towns[0].waiting = {5};
	World world(start);
	ASSERT_TRUE(world.rules.holds(world.position, 0));
	ASSERT_EQ(world.position.income[Res::Gold], 500);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.rules.holds(world.position, 0));
	EXPECT_EQ(world.position.income[Res::Gold], 0);
	EXPECT_EQ(world.position.seats[0].waiting, std::vector<int>{0});
}

TEST(Raid, ASeatWithAGarrisonTheRivalCannotBeatIsLeftAlone)
{
	World world(besieged(1500));
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 1500);
	EXPECT_EQ(world.position.lost, 0);
}

TEST(Raid, ADefenceWonFellsTheRivalAndCostsTroops)
{
	Start start = field();
	int rival = addRival(start, 5, 0, 5000, 1500);
	start.places[rival].guardExperience = 300;
	Atlas atlas(start, quiet());
	CoinOdds odds;
	Rulebook rules(atlas, odds);
	int wins = 0;
	int losses = 0;
	for(uint64_t seed = 1; seed <= 40; ++seed)
	{
		Position position = first(atlas, seed);
		rules.dawn(position);
		const Captain & hero = position.captains[0];
		if(!hero.alive)
		{
			++losses;
			EXPECT_FALSE(position.marks[atlas.placeNode(rival)] & Fallen);
			continue;
		}
		++wins;
		EXPECT_TRUE(position.marks[atlas.placeNode(rival)] & Fallen);
		EXPECT_EQ(hero.army.total(), 750);
		EXPECT_EQ(hero.experience, 300);
		EXPECT_EQ(position.won, 1);
		EXPECT_EQ(position.tally.fallen, 250);
	}
	EXPECT_GT(wins, 0);
	EXPECT_GT(losses, 0);
}

TEST(Raid, AReachComesBackTheSameFromItsText)
{
	Start start = field();
	addRival(start, 5, 0, 5000, 1500);
	std::stringstream stream;
	write(start, stream);
	EXPECT_NE(stream.str().find(" reach 1500"), std::string::npos);
	EXPECT_EQ(read(stream), start);
}

TEST(Raid, APlaceWithNoReachWritesNone)
{
	Start start = field();
	addPlace(start, 5, 0);
	std::ostringstream out;
	write(start, out);
	EXPECT_EQ(out.str().find(" reach "), std::string::npos);
}
