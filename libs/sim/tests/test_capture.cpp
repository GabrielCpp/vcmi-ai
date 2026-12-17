#include "world.h"

#include "vanguard/sim/campaign.h"
#include "vanguard/sim/worth.h"

#include <sstream>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

constexpr int TownId = 77;

Start frontier(int heroX = 0)
{
	Start start = grass(13, 3);
	start.purse[Res::Gold] = 5000;
	addHero(start, heroX, 1);
	int town = addTown(start, 6, 1);
	TownSpec & spec = start.towns[town];
	spec.id = TownId;
	spec.held = false;
	spec.garrison = Army(900);
	BuildingSpec hall = building(1, 0);
	hall.built = true;
	hall.daily[Res::Gold] = 500;
	BuildingSpec lair = building(2, 0);
	lair.built = true;
	lair.level = 0;
	lair.growth = 10;
	lair.unitStrength = 50;
	lair.unitCost[Res::Gold] = 60;
	BuildingSpec nest = building(3, 1000);
	nest.level = 1;
	nest.growth = 6;
	nest.unitStrength = 200;
	nest.unitCost[Res::Gold] = 250;
	spec.buildings = {hall, lair, nest};
	spec.waiting = {8, 0};
	int place = addPlace(start, 6, 1);
	start.places[place].id = TownId;
	start.places[place].kind = "town";
	start.places[place].renewal = Renewal::Owned;
	start.places[place].gift.daily[Res::Gold] = 500;
	return start;
}

const Leg * firstLeg(const std::vector<Order> & orders)
{
	for(const Order & order : orders)
		if(const Leg * leg = std::get_if<Leg>(&order))
			return leg;
	return nullptr;
}

}

TEST(Capture, ATownNotHeldIsAPlaceAndNoSeat)
{
	World world(frontier());
	const Node town = world.atlas.seatNode(0);
	EXPECT_EQ(town, world.place(0));
	EXPECT_EQ(world.atlas.node(town).kind, NodeKind::Place);
	EXPECT_EQ(world.atlas.seatAt(town), 0);
	EXPECT_EQ(world.atlas.seatAt(world.atlas.campNode(0)), -1);
}

TEST(Capture, ATownNotHeldGivesNothingBeforeAHeroTakesIt)
{
	World world(frontier(6));
	EXPECT_FALSE(world.rules.holds(world.position, 0));
	EXPECT_EQ(world.position.income[Res::Gold], 0);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
	EXPECT_FALSE(world.rules.canBuild(world.position, 0, 2));
	EXPECT_FALSE(world.rules.build(world.position, 0, 2));
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 0);
	EXPECT_EQ(world.rules.enlist(world.position, 0, 0, 4), 0);
	EXPECT_FALSE(world.rules.hire(world.position, 0));
	EXPECT_EQ(world.rules.seatUnder(world.position, 0), -1);
	EXPECT_EQ(world.position.seats[0].waiting[0], 8);
	EXPECT_EQ(world.position.purse[Res::Gold], 5000);
}

TEST(Capture, ACaptainThatTakesTheTownHoldsItAsASeat)
{
	World world(frontier());
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_TRUE(world.rules.holds(world.position, 0));
	EXPECT_EQ(world.position.income[Res::Gold], 500);
	EXPECT_EQ(world.rules.seatUnder(world.position, 0), 0);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 400);
	EXPECT_EQ(world.position.seats[0].waiting[0], 0);
	EXPECT_EQ(world.position.captains[0].army.total(), 1400);
	EXPECT_EQ(world.position.purse[Res::Gold], 5000 - 8 * 60);
	EXPECT_TRUE(world.rules.canBuild(world.position, 0, 2));
	EXPECT_TRUE(world.rules.build(world.position, 0, 2));
	EXPECT_EQ(world.position.purse[Res::Gold], 4000 - 8 * 60);
}

TEST(Capture, ATakenTownLostToARivalStopsPaying)
{
	Start start = frontier();
	int rival = addPlace(start, 12, 1);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 5000;
	start.places[rival].reach = 700;
	World world(start);
	world.travel(0, world.atlas.seatNode(0));
	ASSERT_TRUE(world.rules.holds(world.position, 0));
	ASSERT_EQ(world.position.income[Res::Gold], 500);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].alive);
	EXPECT_FALSE(world.rules.holds(world.position, 0));
	EXPECT_EQ(world.position.income[Res::Gold], 0);
}

TEST(Capture, ARivalWithNoBoldnessLeavesTheTownItCouldTake)
{
	Start start = frontier();
	int rival = addPlace(start, 12, 1);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 5000;
	start.places[rival].reach = 700;
	World world(start);
	const Rulebook timid(world.atlas, world.odds, 0.0);
	world.travel(0, world.atlas.seatNode(0));
	timid.dawn(world.position);
	EXPECT_TRUE(world.position.captains[0].alive);
	EXPECT_TRUE(timid.holds(world.position, 0));
	EXPECT_EQ(world.position.income[Res::Gold], 500);
}

TEST(Capture, ATownNotHeldFillsAtHalfRateAndAtFullRateOnceHeld)
{
	World world(frontier());
	for(int i = 0; i < 7; ++i)
		world.rules.dawn(world.position);
	EXPECT_EQ(world.position.day, 8);
	EXPECT_EQ(world.position.seats[0].waiting[0], 8 + 5);
	EXPECT_EQ(world.position.seats[0].waiting[1], 0);
	world.travel(0, world.atlas.seatNode(0));
	for(int i = 0; i < 7; ++i)
		world.rules.dawn(world.position);
	EXPECT_EQ(world.position.seats[0].waiting[0], 8 + 5 + 10);
}

TEST(Capture, ATownSellsWhatWaitsAndWhatTheWeeksBring)
{
	World world(frontier());
	EXPECT_EQ(world.rules.sells(world.position, 0, 0), 8 * 50);
	EXPECT_EQ(world.rules.sells(world.position, 0, 2), (8 + 2 * 5) * 50);
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.rules.sells(world.position, 0, 2), (8 + 2 * 10) * 50);
}

TEST(Capture, ATownNotHeldWithNoPlaceIsRefused)
{
	Start start = frontier();
	start.places[0].id = TownId + 1;
	EXPECT_THROW(Atlas(start, quiet()), BadStart);
}

TEST(Capture, AHeldTownKeepsItsSeatNodeBesideAPlaceOfItsId)
{
	Start start = frontier();
	start.towns[0].held = true;
	World world(start);
	EXPECT_EQ(world.atlas.node(world.atlas.seatNode(0)).kind, NodeKind::Seat);
	EXPECT_NE(world.atlas.seatNode(0), world.place(0));
	EXPECT_EQ(world.position.seats[0].garrison.total(), 900);
	EXPECT_EQ(world.position.income[Res::Gold], 500);
}

TEST(Capture, ThePlanWalksToATownForTheTroopsItSells)
{
	Start start = frontier(6);
	start.heroes[0].tile = {3, 1, 0};
	start.places[0].gift.daily[Res::Gold] = 0;
	start.towns[0].buildings[0].daily[Res::Gold] = 0;
	start.towns[0].waiting = {60, 0};
	int pile = addPlace(start, 0, 1);
	start.places[pile].gift.once[Res::Gold] = 400;
	World world(start);
	Plan plan;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 9);
	const Leg * leg = firstLeg(orders);
	ASSERT_NE(leg, nullptr);
	EXPECT_EQ(leg->to, world.atlas.seatNode(0));
}

TEST(Capture, ATownWithNothingToSellLosesToThePile)
{
	Start start = frontier(6);
	start.heroes[0].tile = {3, 1, 0};
	start.places[0].gift.daily[Res::Gold] = 0;
	start.towns[0].buildings[0].daily[Res::Gold] = 0;
	start.towns[0].buildings[1].built = false;
	start.towns[0].waiting = {0, 0};
	int pile = addPlace(start, 0, 1);
	start.places[pile].gift.once[Res::Gold] = 400;
	World world(start);
	Plan plan;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 9);
	const Leg * leg = firstLeg(orders);
	ASSERT_NE(leg, nullptr);
	EXPECT_EQ(leg->to, world.place(pile));
}

TEST(Capture, AForecastTakesTheTownBuildsInItAndBuysItsTroops)
{
	World world(frontier());
	Plan plan;
	plan.builds = {{2}};
	const Position end = play(world.rules, world.position, plan, 9);
	EXPECT_TRUE(end.marks[world.atlas.seatNode(0)] & Ours);
	EXPECT_TRUE(end.seats[0].built[2]);
	EXPECT_EQ(end.income[Res::Gold], 500);
	EXPECT_GT(end.captains[0].army.total() + end.seats[0].garrison.total(), 1000 + 8 * 50);
}

TEST(Capture, AStartKeepsATownNotHeldThroughItsText)
{
	const Start start = frontier();
	std::stringstream stream;
	write(start, stream);
	EXPECT_NE(stream.str().find(" held 0\n"), std::string::npos);
	const Start back = read(stream);
	EXPECT_EQ(back, start);
	EXPECT_FALSE(back.towns[0].held);
}

TEST(Capture, AnOlderTextWithNoHeldWordReadsTheTownAsHeld)
{
	Start start = frontier();
	start.towns[0].held = true;
	std::ostringstream out;
	write(start, out);
	std::string text = out.str();
	const size_t at = text.find(" held 1\n");
	ASSERT_NE(at, std::string::npos);
	text.erase(at, 7);
	const std::string current = "vanguard-start " + std::to_string(StartVersion);
	const size_t version = text.find(current);
	ASSERT_NE(version, std::string::npos);
	text.replace(version, current.size(), "vanguard-start 4");
	std::istringstream in(text);
	EXPECT_TRUE(read(in).towns[0].held);
}

TEST(Capture, ALongerAloneSpanPaysForATakenTown)
{
	Start start = frontier();
	start.places[0].gift.daily[Res::Gold] = 30;
	start.towns[0].waiting = {0, 0};
	start.towns[0].buildings[1].built = false;
	start.towns[0].buildings[0].daily[Res::Gold] = 60;
	start.towns[0].garrison = Army(0);
	start.places[0].guard = 600;
	const int home = addTown(start, 0, 0);
	start.towns[home].buildings = start.towns[0].buildings;
	start.towns[home].buildings[1].built = true;
	for(BuildingSpec & spec : start.towns[home].buildings)
		spec.id += 10;
	start.towns[home].waiting = {0, 0};
	Atlas atlas(start, quiet());
	FixedOdds odds(1.0, 0.6);
	Rulebook rules(atlas, odds);
	Plan takes;
	takes.targets = {{{atlas.seatNode(0), false}}};
	Plan stays;
	stays.habits.caution = 1.5;
	const Position took = play(rules, first(atlas, 1), takes, 9);
	const Position idled = play(rules, first(atlas, 1), stays, 9);
	ASSERT_TRUE(took.marks[atlas.seatNode(0)] & Ours);
	ASSERT_FALSE(idled.marks[atlas.seatNode(0)] & Ours);
	const double short14 = OutputWorth(14).of(rules, took) - OutputWorth(14).of(rules, idled);
	const double long42 = OutputWorth(42).of(rules, took) - OutputWorth(42).of(rules, idled);
	EXPECT_LT(short14, 0.0);
	EXPECT_GT(long42, 0.0);
}

TEST(Capture, ATownTakenAtACostOutweighsTheTroopsKeptOnlyOverTheWeeksAhead)
{
	World kept(frontier());
	kept.position.captains[0].army = Army(9000);
	World taken(frontier());
	taken.travel(0, taken.atlas.seatNode(0));
	taken.position.captains[0].army = Army(1500);
	EXPECT_GT(OutputWorth(14).of(kept.rules, kept.position), OutputWorth(14).of(taken.rules, taken.position));
	EXPECT_GT(PotentialWorth(14, 10).of(taken.rules, taken.position), PotentialWorth(14, 10).of(kept.rules, kept.position));
}
