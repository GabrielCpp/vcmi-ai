#include "vanguard/bred/campaigner.h"

#include "recorder.h"
#include "world.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <sstream>
#include <string>
#include <thread>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

class Told : public Breeder
{
public:
	Plan plan;
	std::vector<Plan> * given = nullptr;
	std::vector<int> * horizons = nullptr;
	std::vector<size_t> * lands = nullptr;

	Bred breed(const Season & season, Plan from, const Budget &, uint64_t) const override
	{
		if(horizons)
			horizons->push_back(season.lastDay);
		if(lands)
			lands->push_back(season.lands.size());
		if(given)
			given->push_back(std::move(from));
		Bred bred;
		bred.plan = plan;
		return bred;
	}
};

Start guarded()
{
	Start start = corridor();
	int prize = addPlace(start, 10, 1);
	start.places[prize].gift.once[Res::Gold] = 100;
	int monster = addPlace(start, 5, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 900;
	return start;
}

Start guardedInFog(int from, int to)
{
	Start start = guarded();
	for(int x = from; x <= to; ++x)
		start.ground.seen[start.ground.index({x, 1, 0})] = 0;
	return start;
}

Start twoOfEach()
{
	Start start = townStart();
	addHero(start, 11, 11);
	start.heroes[0].id = 7;
	start.heroes[1].id = 9;
	start.towns[0].id = 11;
	start.towns[0].buildings = {building(1, 100), building(2, 100)};
	start.places[addPlace(start, 3, 3)].id = 30;
	start.places[addPlace(start, 9, 9)].id = 40;
	return start;
}

Start turned()
{
	Start start = twoOfEach();
	std::swap(start.heroes[0], start.heroes[1]);
	std::swap(start.places[0], start.places[1]);
	std::swap(start.towns[0].buildings[0], start.towns[0].buildings[1]);
	return start;
}

bool spoke(const Recorder & game, const std::string & line)
{
	return std::find(game.said.begin(), game.said.end(), line) != game.said.end();
}

bool inOrder(const Recorder & game, const std::vector<std::string> & lines)
{
	auto from = game.said.begin();
	for(const std::string & line : lines)
	{
		from = std::find(from, game.said.end(), line);
		if(from == game.said.end())
			return false;
	}
	return true;
}

std::vector<Event> hires(const TurnReport & report)
{
	std::vector<Event> found;
	for(const Event & event : report.events)
		if(const Spent * spent = std::get_if<Spent>(&event))
			if(std::holds_alternative<Hire>(spent->purchase))
				found.push_back(event);
	return found;
}

class Sequel : public Breeder
{
public:
	std::vector<Plan> plans;
	mutable size_t next = 0;

	Bred breed(const Season &, Plan, const Budget &, uint64_t) const override
	{
		Bred bred;
		bred.plan = plans[std::min(next++, plans.size() - 1)];
		return bred;
	}
};

int addPile(Start & start, int x, int id)
{
	int pile = addPlace(start, x, 0);
	start.places[pile].id = id;
	start.places[pile].gift.once[Res::Gold] = 100;
	return pile;
}

Start fogged()
{
	Start start = grass(21, 1);
	for(int x = 11; x < 21; ++x)
	{
		start.ground.seen[start.ground.index({x, 0, 0})] = 0;
		start.ground.step[start.ground.index({x, 0, 0})] = 0;
	}
	addPile(start, 0, 0);
	addPile(start, 8, 1);
	addHero(start, 5, 0);
	return start;
}

Start cleared()
{
	Start start = grass(21, 1);
	addPile(start, 0, 0);
	addPile(start, 12, 2);
	addHero(start, 8, 0);
	start.heroes[0].points = 700;
	return start;
}

std::shared_ptr<Sequel> outThenBack()
{
	auto sequel = std::make_shared<Sequel>();
	Plan out;
	out.targets = {{Target{1, false}, Target{0, false}}};
	Plan on;
	on.targets = {{Target{1, false}}};
	sequel->plans = {out, on};
	return sequel;
}

Campaigner twoLooks(std::shared_ptr<const Breeder> breeder, int rounds)
{
	auto looks = std::make_shared<int>(0);
	Drill drill{200, 2, 3, 0, {}, 3, {}};
	drill.rounds = rounds;
	return Campaigner([looks] { return (*looks)++ == 0 ? fogged() : cleared(); }, std::move(breeder), std::make_shared<FixedOdds>(1.0), drill);
}

std::vector<std::string> walks(const Recorder & game)
{
	std::vector<std::string> found;
	for(const std::string & line : game.said)
		if(line.rfind("move", 0) == 0)
			found.push_back(line);
	return found;
}

Campaigner campaigner(Start start, std::shared_ptr<const Breeder> breeder)
{
	return Campaigner([start] { return start; }, std::move(breeder), std::make_shared<FixedOdds>(1.0), Drill{200, 2, 3, 0, {}, 3, {}});
}

class SureOf : public Meeting
{
public:
	explicit SureOf(double odds)
		: odds(odds)
	{
	}

	double chance(int64_t, int64_t) const override { return odds; }
	double loss(int64_t, int64_t) const override { return 0.0; }

private:
	double odds;
};

class Led : public Worth
{
public:
	double of(const Rulebook &, const Position & position) const override
	{
		if(position.lead < 0)
		{
			double total = 0.0;
			for(const Captain & each : position.captains)
				total += static_cast<double>(each.army.total()) * each.might;
			return total;
		}
		const Captain & captain = position.captains[position.lead];
		return static_cast<double>(captain.army.total()) * captain.might;
	}
};

Start rivals(double boost, bool withFirst)
{
	Start start = grass(21, 1);
	if(withFirst)
		addHero(start, 2, 0);
	const int second = addHero(start, 4, 0);
	start.heroes[second].id = 5;
	start.heroes[second].might = boost;
	if(withFirst)
		start.heroes[0].id = 3;
	return start;
}

Campaigner ledBy(std::shared_ptr<const Breeder> breeder, double boost, std::shared_ptr<bool> present)
{
	return Campaigner([boost, present] { return rivals(boost, *present); }, std::move(breeder), std::make_shared<FixedOdds>(1.0), Drill{200, 2, 3, 0, {}, 3, {}}, std::make_shared<Bare>(), std::make_shared<Led>());
}

int leadAfterTwoMornings(double boost, bool firstFalls, int firstLead = 0)
{
	auto told = std::make_shared<Told>();
	auto present = std::make_shared<bool>(true);
	Campaigner planner = ledBy(told, boost, present);
	Recorder game(rivals(boost, true));
	told->plan.lead = firstLead;
	planner.takeTurn(game);
	*present = !firstFalls;
	told->plan.lead = firstFalls ? 0 : 1;
	planner.takeTurn(game);
	return planner.brief().lead;
}

}

TEST(Orders, TodayRaisesThenLevies)
{
	World world(choice());
	Plan plan;
	plan.builds = {{1}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 2u);
	EXPECT_EQ(orders[0], Order{(Raise{0, 1})});
	EXPECT_EQ(orders[1], Order{(Levy{0, 0, 10})});
}

TEST(Orders, TodaySellsTheSpareBeforeItBuilds)
{
	Start start = choice();
	start.rules.sale[Res::Wood] = 25;
	start.purse[Res::Wood] = 4;
	start.purse[Res::Gold] = 900;
	World world(start);
	Plan plan;
	plan.builds = {{0}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 2u);
	EXPECT_EQ(orders[0], Order{(Sell{Res::Wood, 4})});
	EXPECT_EQ(orders[1], Order{(Raise{0, 0})});
}

TEST(Orders, TodaySellsPastTheHorizon)
{
	Start start = choice();
	start.rules.sale[Res::Ore] = 30;
	start.towns[0].buildings[0].cost[Res::Ore] = 4;
	start.towns[0].buildings[1].cost[Res::Ore] = 6;
	start.purse[Res::Ore] = 20;
	World world(start);
	Plan plan;
	plan.builds = {{0, 1}};
	plan.habits.horizon = 1;
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 1u);
	EXPECT_EQ(orders[0], Order{(Sell{Res::Ore, 16})});
}

TEST(Orders, APlanWithNoHorizonSellsWhatItsQueueDoesNotRaise)
{
	Start start = choice();
	start.rules.sale[Res::Ore] = 30;
	start.towns[0].buildings[0].cost[Res::Ore] = 4;
	start.towns[0].buildings[1].cost[Res::Ore] = 6;
	start.purse[Res::Ore] = 20;
	World world(start);
	Plan plan;
	plan.builds = {{0}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 1u);
	EXPECT_EQ(orders[0], Order{(Sell{Res::Ore, 16})});
}

TEST(Orders, APlanWithNoHorizonKeepsWhatItsQueueRaises)
{
	Start start = choice();
	start.rules.sale[Res::Ore] = 30;
	start.towns[0].buildings[0].cost[Res::Ore] = 4;
	start.towns[0].buildings[1].cost[Res::Ore] = 6;
	start.purse[Res::Ore] = 20;
	start.purse[Res::Gold] = 5000;
	World world(start);
	Plan plan;
	plan.builds = {{0, 1}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 1u);
	EXPECT_EQ(orders[0], Order{(Sell{Res::Ore, 10})});
}

TEST(Orders, ALegStopsAtEachGuardOnTheWay)
{
	World world(guarded());
	Plan plan;
	plan.targets = {{Target{world.place(0), false}}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 2u);
	EXPECT_EQ(orders[0], Order{(Leg{0, world.place(1), false})});
	EXPECT_EQ(orders[1], Order{(Leg{0, world.place(0), false})});
}

TEST(Orders, ALegIntoTheFogEndsAtTheLastSeenTile)
{
	World world(guardedInFog(7, 8));
	Plan plan;
	plan.targets = {{Target{world.place(0), false}}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 2u);
	EXPECT_EQ(orders[0], Order{(Leg{0, world.place(1), false})});
	EXPECT_EQ(orders[1], Order{(Venture{0, Tile{6, 1, 0}})});
}

TEST(Orders, AGuardPastTheFogEdgeIsNoStopToday)
{
	World world(guardedInFog(2, 3));
	Plan plan;
	plan.targets = {{Target{world.place(0), false}}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	ASSERT_GE(orders.size(), 1u);
	EXPECT_EQ(orders[0], Order{(Venture{0, Tile{1, 1, 0}})});
}

TEST(Orders, TodayLeavesThePositionAlone)
{
	World world(choice());
	Position before = world.position;
	today(world.rules, world.position, Plan{}, 3);
	EXPECT_EQ(world.position.purse, before.purse);
	EXPECT_EQ(world.position.day, before.day);
}

TEST(Briefs, APlanComesBackUnchangedOnTheSameAtlas)
{
	Atlas atlas(twoOfEach(), quiet());
	Plan plan;
	plan.habits.heroes = 3;
	plan.lead = 1;
	plan.builds = {{1, 0}};
	plan.targets = {{Target{atlas.placeNode(0), false}, Target{atlas.seatNode(0), false}}, {Target{atlas.placeNode(1), true}}};
	EXPECT_EQ(settle(lift(plan, atlas), atlas), plan);
}

TEST(Briefs, APlanFollowsItsHeroesAndPlacesByIdentity)
{
	Atlas atlas(twoOfEach(), quiet());
	Plan plan;
	plan.builds = {{1, 0}};
	plan.targets = {{Target{atlas.placeNode(0), false}, Target{atlas.seatNode(0), false}}, {Target{atlas.placeNode(1), true}}};

	Atlas other(turned(), quiet());
	plan.lead = 0;
	Plan settled = settle(lift(plan, atlas), other);
	EXPECT_EQ(settled.lead, 1);
	EXPECT_EQ(settled.builds, (std::vector<std::vector<int>>{{0, 1}}));
	ASSERT_EQ(settled.targets.size(), 2u);
	EXPECT_EQ(settled.targets[0], (std::vector<Target>{Target{other.placeNode(0), true}}));
	EXPECT_EQ(settled.targets[1], (std::vector<Target>{Target{other.placeNode(1), false}, Target{other.seatNode(0), false}}));
}

TEST(Briefs, AFallenHerosRouteIsDroppedAndAHiredOneTakesTheSpare)
{
	Atlas atlas(twoOfEach(), quiet());
	Brief brief;
	brief.routes = {Route{5, {Spot{NodeKind::Place, 30, {3, 3, 0}, false}}}, Route{NoObject, {Spot{NodeKind::Place, 40, {9, 9, 0}, false}}}};
	brief.lead = 5;
	Plan plan = settle(brief, atlas);
	EXPECT_EQ(plan.lead, -1);
	ASSERT_EQ(plan.targets.size(), 1u);
	EXPECT_EQ(plan.targets[0], (std::vector<Target>{Target{atlas.placeNode(1), false}}));
}

TEST(Briefs, AGoalThatLeftTheMapIsDropped)
{
	Atlas atlas(twoOfEach(), quiet());
	Brief brief;
	brief.works = {Works{11, {99, 2}}, Works{12, {1}}};
	brief.routes = {Route{7, {Spot{NodeKind::Place, 99, {1, 1, 0}, false}, Spot{NodeKind::Lookout, NoObject, {5000, 5000, 0}, false}, Spot{NodeKind::Seat, 11, {6, 6, 0}, true}}}};
	Plan plan = settle(brief, atlas);
	EXPECT_EQ(plan.builds, (std::vector<std::vector<int>>{{1}}));
	ASSERT_EQ(plan.targets.size(), 1u);
	EXPECT_EQ(plan.targets[0], (std::vector<Target>{Target{atlas.seatNode(0), true}}));
}

TEST(Briefs, AFogAimFollowsItsCellAsTheFogLifts)
{
	auto veil = [](int seenTo)
	{
		Start start = grass(14, 7);
		fogFrom(start, seenTo);
		addHero(start, 0, 0);
		return start;
	};
	Atlas before(veil(7), gapped(7));
	Atlas after(veil(9), gapped(7));
	Node fog = lookoutAt(before, {10, 3, 0});
	ASSERT_NE(fog, NoNode);
	Node lifted = NoNode;
	for(Node node = 0; node < after.size(); ++node)
		if(after.node(node).kind == NodeKind::Lookout && cellOf(after.node(node).tile, 7) == Cell{1, 0, 0})
			lifted = node;
	ASSERT_NE(lifted, NoNode);
	ASSERT_NE(after.node(lifted).tile, before.node(fog).tile);
	Plan plan;
	plan.targets = {{Target{fog, false}}};
	Plan settled = settle(lift(plan, before), after);
	ASSERT_EQ(settled.targets.size(), 1u);
	EXPECT_EQ(settled.targets[0], (std::vector<Target>{Target{lifted, false}}));
}

TEST(Orders, AnAimAtAFogLookoutVenturesToTheEdge)
{
	Start start = grass(14, 7);
	fogFrom(start, 7);
	addHero(start, 0, 3);
	Start open = start;
	std::fill(open.ground.step.begin(), open.ground.step.end(), 100);
	World world(start, gapped(7));
	sim::Land land(open, world.atlas, world.odds);
	Node fog = fogLookout(world.atlas);
	ASSERT_NE(fog, NoNode);
	Plan plan;
	plan.targets = {{Target{fog, false}}};
	std::vector<Order> orders = today(land.rulebook, land.first, land.named(plan), 3);
	ASSERT_FALSE(orders.empty());
	EXPECT_EQ(orders[0], Order{(Venture{0, Tile{6, 3, 0}})});
	for(const Order & order : orders)
	{
		const Leg * leg = std::get_if<Leg>(&order);
		if(leg)
		{
			EXPECT_NE(land.atlas.node(leg->to).kind, NodeKind::Lookout);
		}
	}
}

TEST(Campaigning, ATurnCarriesOutTheFirstDayOfTheBredPlan)
{
	auto told = std::make_shared<Told>();
	told->plan.builds = {{1}};
	Start start = choice();
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	ASSERT_GE(game.said.size(), 3u);
	EXPECT_EQ(game.said[0], "build 7 2");
	EXPECT_EQ(game.said[1], "recruit 7 0 10");
	EXPECT_EQ(game.said[2], "garrison 0 7");
	ASSERT_GE(report.events.size(), 2u);
	EXPECT_EQ(report.events[0], Event{(Spent{Build{7, 2}, 1})});
	EXPECT_EQ(report.events[1], Event{(Spent{Recruit{7, 0, 10}, 10})});
	EXPECT_EQ(report.rounds, 1);
}

TEST(Orders, StudyBecomesABuySpellbookCall)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 0;
	Start start = choice();
	start.purse[Res::Gold] = 5000;
	start.towns[0].guild = 1;
	start.towns[0].spells = {GuildSpell{"magicArrow", 1, true, false}};
	start.heroes[0].tile = start.towns[0].tile;
	start.heroes[0].castMight = 1.5;
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_TRUE(spoke(game, "book " + std::to_string(start.heroes[0].id)));
	EXPECT_NE(std::find(report.events.begin(), report.events.end(), Event{(Spent{vanguard::Study{start.heroes[0].id}, 1})}), report.events.end());
}

TEST(Orders, ForgeBecomesABuyWarMachineCall)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 0;
	Start start = choice();
	start.purse[Res::Gold] = 5000;
	start.towns[0].machines = {Machine{"ballista", 900, 300.0}};
	start.heroes[0].tile = start.towns[0].tile;
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_TRUE(spoke(game, "machine ballista " + std::to_string(start.heroes[0].id)));
	EXPECT_NE(std::find(report.events.begin(), report.events.end(), Event{(Spent{vanguard::Forge{start.heroes[0].id, "ballista"}, 1})}), report.events.end());
}

TEST(Campaigning, ATurnSellsTheSpareAtTheMarket)
{
	auto told = std::make_shared<Told>();
	Start start = choice();
	start.rules.sale[Res::Ore] = 25;
	start.purse[Res::Ore] = 6;
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	ASSERT_FALSE(game.said.empty());
	EXPECT_EQ(game.said[0], "sell " + std::to_string(static_cast<int>(Res::Ore)) + " 6");
	ASSERT_FALSE(report.events.empty());
	EXPECT_EQ(report.events[0], Event{(Sold{Sale{Res::Ore, 6}, true})});
}

TEST(Campaigning, ATurnKeepsTheEveningItsPlanExpects)
{
	auto told = std::make_shared<Told>();
	told->plan.builds = {{1}};
	Start start = choice();
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	const Outlook & outlook = planner.outlook();
	EXPECT_EQ(outlook.evening.day, outlook.morning.day);
	EXPECT_EQ(outlook.morning.tally.troopGold, 0);
	EXPECT_GT(outlook.evening.tally.troopGold, 0);
	EXPECT_LT(outlook.evening.gold, outlook.morning.gold);
	EXPECT_GT(outlook.evening.army, outlook.morning.army);
}

TEST(Campaigning, AHeroThatDoesNotArriveStopsForTheDay)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	Atlas atlas(start, quiet());
	told->plan.targets = {{Target{atlas.placeNode(0), false}}};
	Recorder game(start);
	game.moves = MoveResult::Stuck;
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_EQ(game.said, (std::vector<std::string>{"move 0 5 0"}));
	ASSERT_EQ(report.events.size(), 1u);
	const Step & step = std::get<Step>(report.events[0]);
	EXPECT_EQ(step.aim.kind, AimKind::Open);
	EXPECT_EQ(step.aim.target, 1);
	EXPECT_EQ(step.result, MoveResult::Stuck);
}

TEST(Campaigning, AHeroWaitsBeforeAGuardItCannotBeatToday)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	Atlas atlas(start, quiet());
	told->plan.targets = {{Target{atlas.placeNode(0), false}}};
	Recorder game(start);
	game.band[0].strength = 300;
	game.standing = {Guard{start.places[1].id, {5, 0, 0}, 900}};
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	EXPECT_TRUE(walks(game).empty());
}

TEST(Campaigning, AHeroWalksPastAGuardItCanBeatToday)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	Atlas atlas(start, quiet());
	told->plan.targets = {{Target{atlas.placeNode(0), false}}};
	Recorder game(start);
	game.band[0].strength = 1000;
	game.standing = {Guard{start.places[1].id, {5, 0, 0}, 900}};
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	EXPECT_EQ(walks(game).size(), 2u);
}

TEST(Campaigning, TheGeneralStrikesTheStrongestGuardItBeatsToday)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	told->plan.lead = 0;
	Recorder game(start);
	game.band[0].strength = 1000;
	game.band[0].movePoints = 1500;
	game.standing = {Guard{70, {3, 0, 0}, 200}, Guard{71, {4, 0, 0}, 600}, Guard{72, {6, 0, 0}, 2000}, Guard{73, {9, 0, 0}, 700}};
	game.distance = {{{3, 0, 0}, 0.2}, {{4, 0, 0}, 0.4}, {{6, 0, 0}, 0.5}, {{9, 0, 0}, 1.5}};
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	ASSERT_FALSE(walks(game).empty());
	EXPECT_EQ(walks(game).front(), "move 0 4 0");
}

TEST(Campaigning, TheGeneralStrikesOnlyAGuardItOutnumbersTwoToOne)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	told->plan.lead = 0;
	Recorder game(start);
	game.band[0].strength = 1000;
	game.band[0].movePoints = 1500;
	game.standing = {Guard{70, {3, 0, 0}, 400}, Guard{71, {4, 0, 0}, 600}};
	game.distance = {{{3, 0, 0}, 0.2}, {{4, 0, 0}, 0.4}};
	Campaigner planner([start] { return start; }, told, std::make_shared<RatioOdds>(), Drill{200, 2, 3, 0, {}, 3, {}});
	planner.takeTurn(game);

	ASSERT_FALSE(walks(game).empty());
	EXPECT_EQ(walks(game).front(), "move 0 3 0");
}

TEST(Campaigning, TheGeneralStrikesNoGuardInAStrongerRivalsReach)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	start.ground.step[start.ground.index({4, 0, 0})] = 100;
	int guard = addPlace(start, 4, 0);
	start.places[guard].id = 71;
	start.places[guard].zone = true;
	start.places[guard].guard = 600;
	int rival = addPlace(start, 6, 1);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 5000;
	start.places[rival].reach = 1500;
	told->plan.lead = 0;
	Recorder game(start);
	game.band[0].strength = 1000;
	game.band[0].movePoints = 1500;
	game.standing = {Guard{71, {4, 0, 0}, 600}};
	game.distance = {{{4, 0, 0}, 0.4}};
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	const std::vector<std::string> moved = walks(game);
	EXPECT_EQ(std::count(moved.begin(), moved.end(), "move 0 4 0"), 0);
}

std::vector<std::string> strikesAt(double caution)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	told->plan.lead = 0;
	told->plan.habits.caution = caution;
	Recorder game(start);
	game.band[0].strength = 1000;
	game.band[0].movePoints = 1500;
	game.standing = {Guard{71, {4, 0, 0}, 600}};
	game.distance = {{{4, 0, 0}, 0.4}};
	Campaigner planner([start] { return start; }, told, std::make_shared<SureOf>(0.99), Drill{200, 2, 3, 0, {}, 3, {}});
	planner.takeTurn(game);
	return walks(game);
}

TEST(Campaigning, StrikesAtThePlannedCaution)
{
	const std::vector<std::string> bold = strikesAt(0.985);
	const std::vector<std::string> wary = strikesAt(0.995);
	EXPECT_GT(std::count(bold.begin(), bold.end(), "move 0 4 0"), 0);
	EXPECT_EQ(std::count(wary.begin(), wary.end(), "move 0 4 0"), 0);
}

TEST(Campaigning, TheGeneralStrikesNoGuardBeyondToday)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	told->plan.lead = 0;
	Recorder game(start);
	game.band[0].strength = 1000;
	game.band[0].movePoints = 1500;
	game.standing = {Guard{73, {9, 0, 0}, 700}};
	game.distance = {{{9, 0, 0}, 1.5}};
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	const std::vector<std::string> walked = walks(game);
	EXPECT_EQ(std::count(walked.begin(), walked.end(), "move 0 9 0"), 0);
}

TEST(Campaigning, TheStrongestHeroStrikesWhenThePlanNamesNoGeneral)
{
	auto told = std::make_shared<Told>();
	Start start = guarded();
	told->plan.lead = -1;
	Recorder game(start);
	game.band[0].strength = 1000;
	game.band[0].movePoints = 1500;
	game.standing = {Guard{71, {4, 0, 0}, 600}};
	game.distance = {{{4, 0, 0}, 0.4}};
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	ASSERT_FALSE(walks(game).empty());
	EXPECT_EQ(walks(game).front(), "move 0 4 0");
}

TEST(Campaigning, AHiredHeroMarchesUnderItsNewIdentity)
{
	auto told = std::make_shared<Told>();
	Start start = townStart();
	start.towns[0].id = 11;
	int far = addPlace(start, 11, 11);
	start.places[far].gift.once[Res::Gold] = 100;
	Atlas atlas(start, quiet());
	told->plan.targets = {{}, {Target{atlas.placeNode(far), false}}};
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	auto hired = std::find(game.said.begin(), game.said.end(), "hire 11");
	ASSERT_NE(hired, game.said.end());
	EXPECT_NE(std::find(hired, game.said.end(), "move 42 11 11"), game.said.end());
	ASSERT_EQ(planner.brief().routes.size(), 2u);
	EXPECT_EQ(planner.brief().routes[1].hero, NoObject);
}

TEST(Campaigning, AHireRefusedWhileAHeroStandsInTownIsAskedAgainOnceItLeft)
{
	auto told = std::make_shared<Told>();
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	start.towns[0].id = 11;
	int near = addPlace(start, 2, 2);
	int far = addPlace(start, 11, 11);
	start.places[near].gift.once[Res::Gold] = 100;
	start.places[far].gift.once[Res::Gold] = 100;
	Atlas atlas(start, quiet());
	told->plan.targets = {{Target{atlas.placeNode(near), false}}, {Target{atlas.placeNode(far), false}}};
	Recorder game(start);
	game.occupied = true;
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	auto left = std::find(game.said.begin(), game.said.end(), "move 0 2 2");
	ASSERT_NE(left, game.said.end());
	auto hired = std::find(left, game.said.end(), "hire 11");
	ASSERT_NE(hired, game.said.end());
	auto mustered = std::find(hired, game.said.end(), "garrison 42 11");
	ASSERT_NE(mustered, game.said.end());
	EXPECT_NE(std::find(mustered, game.said.end(), "move 42 11 11"), game.said.end());
	EXPECT_EQ(hires(report), (std::vector<Event>{Event{(Spent{Hire{11}, 1})}}));
}

TEST(Campaigning, TheOtherHeroesLeaveTheirTroopsBeforeTheGeneralTakesThem)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 1;
	Start start = twoOfEach();
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	EXPECT_TRUE(inOrder(game, {"leave 7 11", "garrison 9 11"}));
	EXPECT_FALSE(spoke(game, "garrison 7 11"));
	EXPECT_FALSE(spoke(game, "leave 9 11"));
	EXPECT_EQ(planner.brief().lead, 9);
}

TEST(Campaigning, AHeroBesideTheGeneralIsSentToCarryItsTroopsOver)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 1;
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	addHero(start, 3, 0);
	start.heroes[0].id = 7;
	start.heroes[1].id = 9;
	start.rules.hireToken = 40;
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_TRUE(spoke(game, "carry 7 9"));
	EXPECT_FALSE(spoke(game, "carry 9 7"));
	bool stepped = false;
	for(const Event & event : report.events)
		if(const Step * step = std::get_if<Step>(&event))
			stepped = stepped || (step->aim.kind == AimKind::Carry && step->aim.hero == 7 && step->aim.target == 9);
	EXPECT_TRUE(stepped);
}

TEST(Campaigning, AHeroInTheFieldWithABigArmyIsSentToCarryOnAFreshMorning)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 1;
	Start start = grass(30, 30);
	addHero(start, 0, 0);
	addHero(start, 25, 0);
	start.heroes[0].id = 7;
	start.heroes[1].id = 9;
	start.heroes[0].army = Army(500);
	start.rules.hireToken = 40;
	const int prize = addPlace(start, 0, 4);
	start.places[prize].gift.once[Res::Gold] = 100;
	Atlas atlas(start, quiet());
	told->plan.targets = {{Target{atlas.placeNode(prize), false}}, {}};
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_FALSE(spoke(game, "move 7 0 4"));
	EXPECT_TRUE(spoke(game, "carry 7 9"));
	bool stepped = false;
	for(const Event & event : report.events)
		if(const Step * step = std::get_if<Step>(&event))
			stepped = stepped || (step->aim.kind == AimKind::Carry && step->aim.hero == 7 && step->aim.target == 9);
	EXPECT_TRUE(stepped);
}

TEST(Campaigning, AHiredHeroLeavesItsTroopsForTheGeneral)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 0;
	Start start = townStart();
	start.towns[0].id = 11;
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	EXPECT_TRUE(inOrder(game, {"hire 11", "leave 42 11", "garrison 0 11"}));
	EXPECT_FALSE(spoke(game, "garrison 42 11"));
	EXPECT_FALSE(spoke(game, "leave 0 11"));
}

TEST(Herald, ALevyGoesToTheHeroInTheTownBeforeItWalksOff)
{
	auto told = std::make_shared<Told>();
	Start start = choice();
	start.heroes[0].tile = {5, 5, 0};
	const int prize = addPlace(start, 9, 9);
	start.places[prize].gift.once[Res::Gold] = 100;
	Atlas atlas(start, quiet());
	told->plan.builds = {{1}};
	told->plan.targets = {{Target{atlas.placeNode(prize), false}}};
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	const auto taken = std::find(game.said.begin(), game.said.end(), "garrison 0 7");
	const auto moved = std::find(game.said.begin(), game.said.end(), "move 0 9 9");
	ASSERT_NE(moved, game.said.end());
	EXPECT_LT(taken, moved);
}

TEST(Herald, ALevyGoesToTheGeneralInTheTownBeforeItStrikes)
{
	auto told = std::make_shared<Told>();
	Start start = choice();
	start.heroes[0].tile = {5, 5, 0};
	const int guard = addPlace(start, 7, 5);
	start.places[guard].id = 71;
	start.places[guard].zone = true;
	start.places[guard].guard = 600;
	told->plan.lead = 0;
	told->plan.builds = {{1}};
	Recorder game(start);
	game.band[0].strength = 1000;
	game.band[0].movePoints = 1500;
	game.standing = {Guard{71, {7, 5, 0}, 600}};
	game.distance = {{{7, 5, 0}, 0.4}};
	Campaigner planner([start] { return start; }, told, std::make_shared<SureOf>(0.99), Drill{200, 2, 3, 0, {}, 3, {}});
	planner.takeTurn(game);

	const auto taken = std::find(game.said.begin(), game.said.end(), "garrison 0 7");
	const auto struck = std::find(game.said.begin(), game.said.end(), "move 0 7 5");
	ASSERT_NE(struck, game.said.end());
	EXPECT_LT(taken, struck);
}

TEST(Campaigning, AHeroThatComesHomeLeavesItsTroopsForTheGeneral)
{
	auto told = std::make_shared<Told>();
	Start start = townStart();
	start.heroes[0].tile = {11, 11, 0};
	addHero(start, 6, 6);
	start.purse[Res::Gold] = 0;
	start.towns[0].id = 11;
	start.heroes[0].army = Army(200);
	Atlas atlas(start, quiet());
	told->plan.lead = 1;
	told->plan.targets = {{Target{atlas.seatNode(0), false}}};
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_TRUE(inOrder(game, {"move 0 6 6", "leave 0 11", "garrison 1 11"}));
	EXPECT_FALSE(spoke(game, "garrison 0 11"));
	for(const Event & event : report.events)
	{
		const Step * step = std::get_if<Step>(&event);
		EXPECT_FALSE(step && step->garrisonTaken);
	}
}

TEST(Campaigning, AHireStillRefusedAtTheEndOfTheTurnIsReportedOnce)
{
	auto told = std::make_shared<Told>();
	Start start = townStart();
	start.towns[0].id = 11;
	Recorder game(start);
	game.occupied = true;
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_EQ(hires(report), (std::vector<Event>{Event{(Spent{Hire{11}, 0})}}));
}

TEST(Campaigning, TomorrowStartsFromTodaysPlan)
{
	auto told = std::make_shared<Told>();
	std::vector<Plan> given;
	told->given = &given;
	Start start = twoOfEach();
	Atlas atlas(start, quiet());
	told->plan.habits.heroes = 1;
	told->plan.builds = {{1, 0}};
	told->plan.targets = {{Target{atlas.placeNode(1), true}}};
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);
	planner.takeTurn(game);

	ASSERT_EQ(given.size(), 2u);
	EXPECT_EQ(given[0], Plan{});
	EXPECT_EQ(given[1], told->plan);
}

TEST(Campaigning, TheOutlookKeepsThePlanTheMorningCarried)
{
	auto told = std::make_shared<Told>();
	Start start = twoOfEach();
	Atlas atlas(start, quiet());
	told->plan.habits.heroes = 1;
	told->plan.builds = {{1, 0}};
	told->plan.targets = {{Target{atlas.placeNode(1), true}}};
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);
	EXPECT_EQ(planner.outlook().carried, Brief{});
	planner.takeTurn(game);

	EXPECT_EQ(planner.outlook().carried, lift(told->plan, atlas));
}

TEST(Briefs, ABriefReadsBackAsWritten)
{
	Brief brief;
	brief.lead = 1849;
	brief.habits.caution = 1.0 / 3.0;
	brief.habits.explore = 12.5;
	brief.habits.armyGold = 0.79;
	brief.habits.experienceGold = 1.49;
	brief.habits.reserve = 1500;
	brief.habits.horizon = 21;
	brief.habits.heroes = 3;
	brief.habits.learn = true;
	brief.habits.dwell = false;
	brief.habits.book = false;
	brief.habits.forge = false;
	brief.habits.troopsFirst = true;
	brief.habits.buyAll = true;
	brief.habits.courierShare = 0.4;
	brief.habits.couriers = true;
	brief.works = {Works{1325, {20, 35, 48}}, Works{1083, {}}};
	brief.routes = {Route{1840, {Spot{NodeKind::Place, 1201, Tile{69, 20, 0}, true}, Spot{NodeKind::Camp, NoObject, Tile{68, 26, 1}, false}}}, Route{1905, {}}};
	std::stringstream text;
	write(brief, text);

	EXPECT_EQ(readBrief(text), brief);
}

class Twins : public Beyond
{
public:
	std::vector<Start> lands(const Start & seen, int count) const override
	{
		return std::vector<Start>(count, seen);
	}
};

TEST(Campaigning, TheHorizonEndsOnTheJudgedDay)
{
	auto told = std::make_shared<Told>();
	std::vector<int> horizons;
	told->horizons = &horizons;
	auto odds = std::make_shared<FixedOdds>(1.0);
	Start start = choice();
	start.day = 20;
	Recorder game(start);
	Drill drill{200, 2, 28, 14, {}, 3, {}};
	Campaigner([start] { return start; }, told, odds, drill).takeTurn(game);
	drill.judged = 28;
	Campaigner([start] { return start; }, told, odds, drill).takeTurn(game);
	start.day = 28;
	Campaigner([start] { return start; }, told, odds, drill).takeTurn(game);
	start.day = 29;
	Campaigner([start] { return start; }, told, odds, drill).takeTurn(game);

	EXPECT_EQ(horizons, (std::vector<int>{34, 28, 28, 43}));
}

TEST(Campaigning, APlanIsJudgedInTheLandsBeyond)
{
	auto told = std::make_shared<Told>();
	std::vector<size_t> lands;
	told->lands = &lands;
	auto odds = std::make_shared<FixedOdds>(1.0);
	Start start = choice();
	Recorder game(start);
	Drill drill{200, 2, 3, 0, {}, 3, {}};
	drill.lands = 2;
	Campaigner([start] { return start; }, told, odds, drill).takeTurn(game);
	Campaigner([start] { return start; }, told, odds, drill, std::make_shared<Twins>()).takeTurn(game);

	EXPECT_EQ(lands, (std::vector<size_t>{0, 2}));
}

class Lifted : public Beyond
{
public:
	std::vector<Start> lands(const Start & seen, int) const override
	{
		Start land = seen;
		for(auto & step : land.ground.step)
			if(step == 0)
				step = 100;
		return {land};
	}
};

Start veiled()
{
	Start start = grass(21, 3);
	for(int x = 9; x < 14; ++x)
		for(int y = 0; y < 3; ++y)
		{
			start.ground.seen[start.ground.index({x, y, 0})] = 0;
			start.ground.step[start.ground.index({x, y, 0})] = 0;
		}
	int pile = addPlace(start, 16, 1);
	start.places[pile].gift.once[Res::Gold] = 100;
	addHero(start, 5, 1);
	return start;
}

TEST(Campaigning, AHeroBoundThroughTheFogWalksToItsEdge)
{
	Start start = veiled();
	Recorder game(start);
	auto told = std::make_shared<Told>();
	told->plan.targets = {{Target{0, false}}};
	Drill drill{200, 2, 3, 0, {}, 3, {}};
	drill.lands = 1;
	Campaigner([start] { return start; }, told, std::make_shared<FixedOdds>(1.0), drill, std::make_shared<Lifted>()).takeTurn(game);

	EXPECT_EQ(walks(game), (std::vector<std::string>{"move 0 8 1"}));
}

TEST(Campaigning, ATurnLooksAgainAfterAHeroSeesNewLand)
{
	Recorder game(fogged());
	game.band[0].movePoints = 700;
	Campaigner planner = twoLooks(outThenBack(), 4);
	TurnReport report = planner.takeTurn(game);

	std::vector<std::string> walked = walks(game);
	ASSERT_GE(walked.size(), 2u);
	EXPECT_EQ(walked[0], "move 0 8 0");
	EXPECT_EQ(walked[1], "move 0 12 0");
	EXPECT_EQ(report.rounds, 2);
}

TEST(Campaigning, ALaterRoundOfATurnDoesNotHireAgainToday)
{
	const auto tavern = [](Start start)
	{
		start.purse[Res::Gold] = 5000;
		start.rules.hireCost[Res::Gold] = 2500;
		start.rules.hireArmy = 300;
		start.rules.tavern = {Army(300), Army(300)};
		addTown(start, 3, 0);
		return start;
	};
	Recorder game(tavern(fogged()));
	game.band[0].movePoints = 700;
	auto sequel = outThenBack();
	for(Plan & plan : sequel->plans)
		plan.hires = {Hiring{1, 0}};
	auto looks = std::make_shared<int>(0);
	Drill drill{200, 2, 3, 0, {}, 3, {}};
	drill.rounds = 4;
	TurnReport report = Campaigner([looks, tavern] { return tavern((*looks)++ == 0 ? fogged() : cleared()); }, sequel, std::make_shared<FixedOdds>(1.0), drill).takeTurn(game);

	ASSERT_EQ(report.rounds, 2);
	ASSERT_EQ(report.roundEnds.size(), 2u);
	EXPECT_EQ(report.roundEnds.back(), report.events.size());
	EXPECT_EQ(std::count(game.said.begin(), game.said.end(), "hire 0"), 1);
}

TEST(Campaigning, ATurnLooksAgainAfterAGuardHaltsAHero)
{
	Recorder game(fogged());
	game.band[0].movePoints = 700;
	game.moves = MoveResult::Halted;
	Campaigner planner = twoLooks(outThenBack(), 2);
	TurnReport report = planner.takeTurn(game);

	EXPECT_EQ(walks(game).size(), 2u);
	EXPECT_EQ(report.rounds, 2);
}

TEST(Campaigning, AHeroWithNoMovementLeftEndsTheTurn)
{
	Recorder game(fogged());
	Campaigner planner = twoLooks(outThenBack(), 4);
	TurnReport report = planner.takeTurn(game);

	EXPECT_EQ(walks(game), (std::vector<std::string>{"move 0 8 0"}));
	EXPECT_EQ(report.rounds, 1);
}

TEST(Campaigning, TheLastRoundOfATurnWalksThePlanThrough)
{
	Recorder game(fogged());
	game.band[0].movePoints = 700;
	Campaigner planner = twoLooks(outThenBack(), 1);
	TurnReport report = planner.takeTurn(game);

	std::vector<std::string> walked = walks(game);
	ASSERT_GE(walked.size(), 2u);
	EXPECT_EQ(walked[0], "move 0 8 0");
	EXPECT_EQ(walked[1], "move 0 0 0");
	EXPECT_EQ(report.rounds, 1);
}

TEST(Campaigning, ARealBreederFindsTheBuildAndTheGameGetsIt)
{
	Start start = choice();
	Recorder game(start);
	Campaigner planner = campaigner(start, std::make_shared<Niches>());
	planner.takeTurn(game);
	EXPECT_EQ(planner.bred().worth, 1500.0);
	EXPECT_NE(std::find(game.said.begin(), game.said.end(), "build 7 2"), game.said.end());
}

TEST(Campaigning, ATurnUpgradesEachStackOfTheKindThePlanRefits)
{
	auto told = std::make_shared<Told>();
	Start start = choice();
	start.purse[Res::Gold] = 5000;
	TownSpec & spec = start.towns[0];
	for(BuildingSpec & each : spec.buildings)
		each.built = true;
	spec.buildings[1].kind = 3;
	BuildingSpec den = building(3, 800);
	den.built = true;
	den.level = 0;
	den.growth = 10;
	den.unitStrength = 80;
	den.unitCost[Res::Gold] = 75;
	den.kind = 4;
	den.replaces = 2;
	spec.buildings.push_back(den);
	spec.garrison.troops[0] = Troop{3, 500};
	Recorder game(start);
	Town estate;
	estate.id = 7;
	UpgradeOption kept;
	kept.slot = 2;
	kept.kind = 3;
	UpgradeOption carried;
	carried.holder = 0;
	carried.slot = 1;
	carried.kind = 3;
	UpgradeOption other;
	other.slot = 4;
	other.kind = 9;
	UpgradeOption away;
	away.holder = 5;
	away.slot = 6;
	away.kind = 3;
	estate.upgrades = {kept, carried, other, away};
	game.estates = {estate};
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_TRUE(spoke(game, "upgrade 7 -1 2"));
	EXPECT_TRUE(spoke(game, "upgrade 7 0 1"));
	EXPECT_FALSE(spoke(game, "upgrade 7 -1 4"));
	EXPECT_FALSE(spoke(game, "upgrade 7 5 6"));
	const Event spent{(Spent{Upgrade{7, NoObject, 2}, 4})};
	EXPECT_NE(std::find(report.events.begin(), report.events.end(), spent), report.events.end());
}

TEST(Campaigning, HoldsTheGeneralAgainstANarrowMargin)
{
	EXPECT_EQ(leadAfterTwoMornings(1.02, false), 3);
}

TEST(Campaigning, TakesAFarStrongerGeneral)
{
	EXPECT_EQ(leadAfterTwoMornings(2.0, false), 5);
}

TEST(Campaigning, NamesANewGeneralWhenTheOldOneFell)
{
	EXPECT_EQ(leadAfterTwoMornings(1.02, true), 5);
}

TEST(Campaigning, AdoptsAGeneralWhenTheCarriedPlanNamedNone)
{
	EXPECT_EQ(leadAfterTwoMornings(1.02, false, -1), 5);
}

namespace
{

Start armed(int first, int second)
{
	Start start = grass(21, 1);
	addHero(start, 2, 0);
	addHero(start, 4, 0);
	start.heroes[0].id = 3;
	start.heroes[1].id = 5;
	start.heroes[0].army = Army(first);
	start.heroes[1].army = Army(second);
	return start;
}

Campaigner strongestBy(std::shared_ptr<const Breeder> breeder, std::shared_ptr<Start> present)
{
	Drill drill{200, 2, 3, 0, {}, 3, {}};
	drill.strongestLeads = true;
	return Campaigner([present] { return *present; }, std::move(breeder), std::make_shared<FixedOdds>(1.0), drill);
}

}

TEST(Campaigning, TheStrongestHeroLeadsWhenThePlanNamesNone)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = -1;
	auto present = std::make_shared<Start>(armed(100, 900));
	Campaigner planner = strongestBy(told, present);
	Recorder game(*present);
	planner.takeTurn(game);
	EXPECT_EQ(planner.brief().lead, 5);
	EXPECT_EQ(planner.outlook().general, 5);
}

TEST(Campaigning, TheStrongestHeroOverridesAWeakBredGeneral)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 0;
	auto present = std::make_shared<Start>(armed(100, 900));
	Campaigner planner = strongestBy(told, present);
	Recorder game(*present);
	planner.takeTurn(game);
	EXPECT_EQ(planner.brief().lead, 5);
	EXPECT_EQ(planner.outlook().general, 5);
}

TEST(Campaigning, AGeneralWithinTheKeepIsNotReplaced)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = -1;
	auto present = std::make_shared<Start>(armed(1000, 500));
	Campaigner planner = strongestBy(told, present);
	Recorder game(*present);
	planner.takeTurn(game);
	ASSERT_EQ(planner.brief().lead, 3);
	*present = armed(1000, 900);
	told->plan.lead = 1;
	planner.takeTurn(game);
	EXPECT_EQ(planner.brief().lead, 3);
}

TEST(Campaigning, ReportsTheTimeOfEachPhase)
{
	using namespace std::chrono;
	class Slow : public Told
	{
	public:
		Bred breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const override
		{
			std::this_thread::sleep_for(milliseconds(20));
			return Told::breed(season, std::move(from), budget, seed);
		}
	};
	class Lagging : public Recorder
	{
	public:
		using Recorder::Recorder;
		MoveResult moveToward(ObjectId hero, Tile to) override
		{
			std::this_thread::sleep_for(milliseconds(15));
			return Recorder::moveToward(hero, to);
		}
	};
	auto slow = std::make_shared<Slow>();
	slow->plan.lead = 0;
	slow->plan.targets = {{Target{1, false}}};
	const Start start = fogged();
	Campaigner planner([start] { std::this_thread::sleep_for(milliseconds(10)); return start; }, slow, std::make_shared<FixedOdds>(1.0), Drill{200, 2, 3, 0, {}, 3, {}});
	Lagging game(start);
	const auto began = steady_clock::now();
	planner.takeTurn(game);
	const auto whole = duration_cast<milliseconds>(steady_clock::now() - began);
	const Outlook & outlook = planner.outlook();
	EXPECT_GE(outlook.scout.count(), 10);
	EXPECT_GE(outlook.breed.count(), 20);
	EXPECT_GE(outlook.herald.count(), 15);
	EXPECT_LE(outlook.scout + outlook.breed + outlook.herald, whole);
}

TEST(Orders, CastBecomesACastCallAndTheHeroStandsAtTheTown)
{
	auto told = std::make_shared<Told>();
	Start start = choice();
	start.heroes[0].tile = {9, 9, 0};
	start.towns[0].garrison = Army(500);
	start.heroes[0].points = 300;
	start.heroes[0].daily = 300;
	start.heroes[0].book = true;
	start.heroes[0].mana = 20;
	start.heroes[0].manaCap = 20;
	start.heroes[0].spells = {KnownSpell{"townPortal", 8, 1}};
	told->plan.targets = {{Target{Atlas(start).seatNode(0), false}}};
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_TRUE(spoke(game, "cast townPortal " + std::to_string(start.heroes[0].id) + " 5 5"));
	EXPECT_NE(std::find(report.events.begin(), report.events.end(), Event{(Spent{vanguard::Cast{start.heroes[0].id, "townPortal", Tile{5, 5, 0}}, 1})}), report.events.end());
}

TEST(Orders, ShopBecomesABuyArtifactCall)
{
	auto told = std::make_shared<Told>();
	Start start = choice();
	start.purse[Res::Gold] = 5000;
	const int merchant = addPlace(start, 4, 4);
	start.places[merchant].id = 77;
	start.places[merchant].kind = "merchant";
	start.places[merchant].offers = {Offer{"sword", 300, 3.0}};
	start.heroes[0].tile = start.places[merchant].tile;
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	TurnReport report = planner.takeTurn(game);

	EXPECT_TRUE(spoke(game, "artifact sword " + std::to_string(start.heroes[0].id) + " 77"));
	EXPECT_NE(std::find(report.events.begin(), report.events.end(), Event{(Spent{vanguard::Shop{start.heroes[0].id, 77, "sword"}, 1})}), report.events.end());
}

TEST(Campaigning, TheOutlookHoldsTheMorningsSevenAndFourteenDaysOn)
{
	auto told = std::make_shared<Told>();
	Start start = choice();
	addRival(start, 5, 5, 100, 100);
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	const Outlook & outlook = planner.outlook();
	ASSERT_EQ(outlook.ahead.size(), 3u);
	EXPECT_EQ(outlook.ahead[0].day, start.day + 1);
	EXPECT_EQ(outlook.ahead[1].day, start.day + 7);
	EXPECT_EQ(outlook.ahead[2].day, start.day + 14);
	ASSERT_EQ(outlook.rivals.size(), 1u);
	EXPECT_EQ(outlook.rivals[0].kind, "rival");
}

TEST(Campaigning, TheOutlookHoldsTheSpecOfEachPlacePromised)
{
	auto told = std::make_shared<Told>();
	told->plan.lead = 0;
	told->plan.targets = {{Target{1, false}}};
	Start start = cleared();
	start.places[1].gift.once[Res::Gold] = 700;
	Recorder game(start);
	Campaigner planner = campaigner(start, told);
	planner.takeTurn(game);

	const Outlook & outlook = planner.outlook();
	ASSERT_FALSE(outlook.promised.empty());
	ASSERT_EQ(outlook.promisedPlaces.size(), outlook.promised.size());
	for(size_t i = 0; i < outlook.promised.size(); ++i)
		EXPECT_EQ(outlook.promisedPlaces[i].id, outlook.promised[i].id);
	EXPECT_EQ(outlook.promisedPlaces[0].gift.once[Res::Gold], 700);
}
