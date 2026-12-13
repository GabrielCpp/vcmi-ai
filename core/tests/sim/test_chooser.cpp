#include "vanguard/bestiary.h"
#include "vanguard/sim/chooser.h"

#include "play.h"
#include "recorder.h"
#include "world.h"

#include <chrono>
#include <optional>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

struct Field
{
	Atlas atlas;
	RatioOdds odds;
	Rulebook rules;
	Position position;

	explicit Field(Start start)
		: atlas(std::move(start), quiet())
		, rules(atlas, odds)
		, position(first(atlas, 1))
	{
	}

	Plan plan(int carried = -1, const Bearing & bearing = {}) const
	{
		return choose(rules, position, carried, bearing);
	}

	std::vector<Order> day(const Plan & made) const
	{
		return today(rules, position, made, 14);
	}
};

std::optional<Leg> firstLeg(const std::vector<Order> & orders)
{
	for(const Order & order : orders)
		if(const Leg * leg = std::get_if<Leg>(&order))
			return *leg;
	return std::nullopt;
}

bool legsTo(const std::vector<Order> & orders, Node node)
{
	for(const Order & order : orders)
		if(const Leg * leg = std::get_if<Leg>(&order); leg && leg->to == node)
			return true;
	return false;
}

int indexOf(const std::vector<Order> & orders, const Order & wanted)
{
	const auto found = std::find(orders.begin(), orders.end(), wanted);
	return found == orders.end() ? -1 : static_cast<int>(found - orders.begin());
}

Start piles()
{
	Start start = grass(20, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	const int gold[] = {500, 2000, 800};
	const int tiles[] = {3, 6, 12};
	for(int i = 0; i < 3; ++i)
	{
		const int pile = addPlace(start, tiles[i], 0);
		start.places[pile].gift.once[Res::Gold] = gold[i];
	}
	return start;
}

Start twoHeroes(int64_t first, int64_t second, int gap)
{
	Start start = grass(20, 3);
	for(const auto & [x, force] : {std::pair{0, first}, std::pair{gap, second}})
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	return start;
}

Start guardedPrize(int64_t guard)
{
	Start start = grass(20, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(1500);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	const int prize = addPlace(start, 3, 0);
	start.places[prize].zone = true;
	start.places[prize].guard = guard;
	start.places[prize].gift.once[Res::Gold] = 5000;
	return start;
}

Start hamletOf(bool hallFirst)
{
	Start start = townStart();
	start.purse[Res::Gold] = 1200;
	BuildingSpec hall = building(1, 1000);
	hall.daily[Res::Gold] = 500;
	BuildingSpec lair = building(2, 1000);
	lair.level = 1;
	lair.growth = 10;
	lair.unitStrength = 50;
	lair.unitCost[Res::Gold] = 60;
	BuildingSpec low = building(3, 1000);
	low.level = 0;
	low.growth = 10;
	low.unitStrength = 30;
	low.unitCost[Res::Gold] = 40;
	if(hallFirst)
		start.towns[0].buildings = {hall, lair, low};
	else
		start.towns[0].buildings = {lair, low, hall};
	start.towns[0].waiting = {0, 0};
	return start;
}

Start busyPair()
{
	Start start = townStart();
	start.purse[Res::Gold] = 1000;
	start.heroes[0].id = 7;
	addHero(start, 11, 11);
	start.heroes[1].id = 9;
	start.towns[0].id = 11;
	start.places[addPlace(start, 3, 3)].id = 30;
	start.places[addPlace(start, 9, 9)].id = 40;
	start.places[0].gift.once[Res::Gold] = 300;
	start.places[1].gift.once[Res::Gold] = 300;
	return start;
}

Start besieged(int64_t hero)
{
	Start start = grass(24, 12);
	addTown(start, 10, 5);
	start.towns[0].garrison = Army(200);
	const int captain = addHero(start, 16, 5);
	start.heroes[captain].army = Army(hero);
	start.heroes[captain].daily = 300;
	start.heroes[captain].points = 300;
	addRival(start, 1, 5, 2000, 300, 2);
	const int pile = addPlace(start, 22, 5);
	start.places[pile].gift.once[Res::Gold] = 1000;
	return start;
}

Start raided(bool rival)
{
	Start start = grass(30, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(1000);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	const int pile = addPlace(start, 3, 0);
	start.places[pile].gift.once[Res::Gold] = 1000;
	if(rival)
		addRival(start, 10, 0, 3000, 800);
	return start;
}

Start schooled(bool learned)
{
	Start start = grass(20, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(1000);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	start.heroes[hero].castMight = 1.5;
	bless(start, hero, 20, learned ? std::vector<KnownSpell>{{"magicArrow", 5, 1}} : std::vector<KnownSpell>{});
	start.heroes[hero].casts = learned;
	const int town = addTown(start, 3, 0);
	start.towns[town].held = true;
	start.towns[town].guild = 1;
	start.towns[town].spells = {GuildSpell{"magicArrow", 1, true, false}};
	return start;
}

}

TEST(Chooser, TakesTheBestValuePerDayFirst)
{
	Field field(piles());
	const std::optional<Leg> leg = firstLeg(field.day(field.plan()));
	ASSERT_TRUE(leg);
	EXPECT_EQ(leg->to, field.atlas.placeNode(1));
}

TEST(Chooser, StrongestHeroLeads)
{
	Field field(twoHeroes(10, 30, 9));
	EXPECT_EQ(field.plan().lead, 1);
	Field close(twoHeroes(25, 30, 9));
	EXPECT_EQ(close.plan(0).lead, 0);
}

TEST(Chooser, SecondHeroCarriesToTheLead)
{
	Field field(twoHeroes(1000, 3000, 9));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.lead, 1);
	const std::vector<Order> orders = field.day(plan);
	EXPECT_GE(indexOf(orders, Order{(Carry{0})}), 0);
}

TEST(Chooser, FightsAPricedGuardAboveTheBar)
{
	Field strong(guardedPrize(1000));
	EXPECT_TRUE(legsTo(strong.day(strong.plan()), strong.atlas.placeNode(0)));
	Field weak(guardedPrize(1300));
	EXPECT_FALSE(legsTo(weak.day(weak.plan()), weak.atlas.placeNode(0)));
}

TEST(Chooser, RefusesAShooterGuardItAcceptsAsMelee)
{
	Bestiary bestiary;
	bestiary.declare(1, 104);
	bestiary.declare(2, 104, true);
	Field melee(guardedPrize(bestiary.worth({{1, 9}})));
	EXPECT_TRUE(legsTo(melee.day(melee.plan()), melee.atlas.placeNode(0)));
	Field shooter(guardedPrize(bestiary.worth({{2, 9}})));
	EXPECT_FALSE(legsTo(shooter.day(shooter.plan()), shooter.atlas.placeNode(0)));
}

TEST(Chooser, HallChainBuildsLowDwellingsBeforeTheHall)
{
	Start start = townStart();
	start.purse[Res::Gold] = 1200;
	const auto dwelling = [](int id, int level, int replaces)
	{
		BuildingSpec spec = building(id, 1000);
		spec.level = level;
		spec.replaces = replaces;
		spec.growth = 10;
		spec.unitStrength = 30;
		spec.unitCost[Res::Gold] = 40;
		return spec;
	};
	const auto hall = [](int id, int daily)
	{
		BuildingSpec spec = building(id, 1000);
		spec.daily[Res::Gold] = daily;
		return spec;
	};
	start.towns[0].buildings = {hall(1, 500), dwelling(2, 3, -1), dwelling(3, 2, -1), dwelling(4, 1, -1), dwelling(5, 0, -1), hall(6, 1000), hall(7, 1500), dwelling(8, 0, 5), dwelling(9, 5, -1)};
	start.towns[0].waiting = {0, 0, 0, 0, 0, 0};
	Field field(start);
	EXPECT_EQ(hallChain(field.atlas, field.position, 0), (std::vector<int>{4, 3, 0, 2, 5, 1, 6, 7, 8}));
	const std::vector<Order> orders = field.day(field.plan());
	const auto raise = std::find_if(orders.begin(), orders.end(), [](const Order & order) { return std::holds_alternative<Raise>(order); });
	ASSERT_NE(raise, orders.end());
	EXPECT_EQ(*raise, Order{(Raise{0, 4})});
}

TEST(Chooser, HallChainPutsUpgradesAndHighDwellingsLast)
{
	Start start = hamletOf(true);
	BuildingSpec upgrade = building(4, 10);
	upgrade.level = 0;
	upgrade.replaces = 3;
	upgrade.growth = 10;
	BuildingSpec tall = building(5, 500);
	tall.level = 5;
	tall.growth = 2;
	start.towns[0].buildings.push_back(upgrade);
	start.towns[0].buildings.push_back(tall);
	start.towns[0].waiting = {0, 0, 0, 0, 0, 0};
	Field field(start);
	EXPECT_EQ(hallChain(field.atlas, field.position, 0), (std::vector<int>{2, 1, 0, 3, 4}));
}

Start marketTown(int64_t lairWood, bool built)
{
	Start start = hamletOf(true);
	start.rules.sale[Res::Wood] = 25;
	start.purse[Res::Wood] = 50;
	start.towns[0].buildings[2].cost[Res::Wood] = lairWood;
	BuildingSpec market = building(4, 100);
	market.market = true;
	market.built = built;
	start.towns[0].buildings.push_back(market);
	return start;
}

TEST(Chooser, PutsTheMarketFirstWhenTheStockOutrunsTheHorizon)
{
	Field field(marketTown(0, false));
	Bearing bearing;
	bearing.horizon = 1;
	std::vector<int> chain = hallChain(field.atlas, field.position, 0, bearing);
	chain.insert(chain.begin(), 3);
	EXPECT_EQ(field.plan(-1, bearing).builds[0], chain);
}

TEST(Chooser, LeavesTheChainWithAMarketBuilt)
{
	Field field(marketTown(0, true));
	Bearing bearing;
	bearing.horizon = 1;
	EXPECT_EQ(field.plan(-1, bearing).builds[0], hallChain(field.atlas, field.position, 0, bearing));
}

TEST(Chooser, LeavesTheChainWhenTheHorizonNeedsTheStock)
{
	Field field(marketTown(50, false));
	Bearing bearing;
	bearing.horizon = 1;
	EXPECT_EQ(field.plan(-1, bearing).builds[0], hallChain(field.atlas, field.position, 0, bearing));
}

TEST(Chooser, LeavesTheChainAndHabitsWithNoHorizon)
{
	Field field(marketTown(0, false));
	const Plan plan = field.plan();
	EXPECT_EQ(plan.builds[0], hallChain(field.atlas, field.position, 0));
	EXPECT_EQ(plan.habits.horizon, 0);
}

TEST(Chooser, PlanCarriesTheHorizon)
{
	Field field(hamletOf(true));
	Bearing bearing;
	bearing.horizon = 7;
	EXPECT_EQ(field.plan(-1, bearing).habits.horizon, 7);
}

TEST(Chooser, PlansTroopsFirst)
{
	Field field(hamletOf(true));
	EXPECT_TRUE(field.plan().habits.troopsFirst);
}

BuildingSpec lodging(int id, int level, int64_t cost, int growth, int64_t strength, int64_t price)
{
	BuildingSpec spec = building(id, cost);
	spec.level = level;
	spec.growth = growth;
	spec.unitStrength = strength;
	spec.unitCost[Res::Gold] = price;
	return spec;
}

BuildingSpec hallOf(int id, int64_t cost, int64_t daily)
{
	BuildingSpec spec = building(id, cost);
	spec.daily[Res::Gold] = daily;
	return spec;
}

Start manor(std::vector<BuildingSpec> buildings, int64_t gold, std::vector<int> waiting)
{
	Start start = townStart();
	start.purse[Res::Gold] = gold;
	start.towns[0].buildings = std::move(buildings);
	start.towns[0].waiting = std::move(waiting);
	return start;
}

std::vector<Margin> marginsOf(const Field & field, std::vector<int> candidates, int horizon = 7)
{
	return margins(field.rules, field.position, 0, candidates, horizon);
}

Bearing margined()
{
	Bearing bearing;
	bearing.horizon = 7;
	bearing.margin = true;
	return bearing;
}

Start tiered()
{
	return manor({hallOf(1, 100, 100), lodging(2, 2, 400, 10, 50, 60)}, 5000, {0, 0, 0});
}

TEST(Chooser, MarginCountsADwellingsUnitsWhenGoldSuffices)
{
	Field field(manor({lodging(2, 0, 400, 10, 50, 60)}, 5000, {0}));
	EXPECT_EQ(marginsOf(field, {0}), (std::vector<Margin>{{0, 1000.0, 400}}));
}

TEST(Chooser, MarginGivesIncomeNothingWhenNoUnitsWait)
{
	Field field(manor({hallOf(1, 1000, 100)}, 5000, {}));
	EXPECT_EQ(marginsOf(field, {0}), (std::vector<Margin>{{0, 0.0, 1000}}));
}

TEST(Chooser, MarginValuesIncomeWhenGoldBinds)
{
	BuildingSpec lair = lodging(2, 0, 400, 10, 50, 100);
	lair.built = true;
	Field field(manor({hallOf(1, 400, 200), lair}, 1000, {20}));
	EXPECT_EQ(marginsOf(field, {0}), (std::vector<Margin>{{0, 500.0, 400}}));
}

TEST(Chooser, MarginChargesNeedsToTheGoal)
{
	BuildingSpec lair = lodging(2, 0, 400, 10, 50, 60);
	lair.needs = {1};
	Field field(manor({hallOf(1, 600, 0), lair}, 1100, {0}));
	EXPECT_EQ(marginsOf(field, {1}), (std::vector<Margin>{{1, 50.0, 1000}}));
}

TEST(Chooser, MarginSwapsTheLotForAnUpgrade)
{
	BuildingSpec base = lodging(2, 0, 400, 10, 30, 40);
	base.built = true;
	BuildingSpec upgrade = lodging(3, 0, 300, 10, 50, 60);
	upgrade.replaces = 2;
	upgrade.needs = {2};
	Field field(manor({base, upgrade}, 1000, {0}));
	EXPECT_EQ(marginsOf(field, {1}), (std::vector<Margin>{{1, 200.0, 300}}));
}

TEST(Chooser, MarginSkipsABuiltBuildingAndAMissingNeed)
{
	BuildingSpec built = hallOf(1, 100, 10);
	built.built = true;
	BuildingSpec orphan = lodging(2, 0, 400, 10, 50, 60);
	orphan.needs = {9};
	Field field(manor({built, orphan}, 5000, {0}));
	const std::vector<Margin> found = marginsOf(field, {0, 1});
	ASSERT_EQ(found.size(), 2u);
	EXPECT_LT(found[0].army, 0.0);
	EXPECT_LT(found[1].army, 0.0);
}

TEST(Chooser, MarginRanksTheChainByArmyPerGold)
{
	Field field(tiered());
	EXPECT_EQ(hallChain(field.atlas, field.position, 0), (std::vector<int>{0, 1}));
	EXPECT_EQ(field.plan(-1, margined()).builds[0], (std::vector<int>{1, 0}));
	Bearing off = margined();
	off.margin = false;
	EXPECT_EQ(field.plan(-1, off).builds[0], (std::vector<int>{0, 1}));
}

TEST(Chooser, MarginBuildsFirstWhenABuildingBeatsTroops)
{
	Field field(tiered());
	EXPECT_FALSE(field.plan(-1, margined()).habits.troopsFirst);
}

TEST(Chooser, MarginKeepsTroopsFirstWhenNoBuildingPays)
{
	Field field(manor({hallOf(1, 100, 100)}, 5000, {}));
	const Plan plan = field.plan(-1, margined());
	EXPECT_TRUE(plan.habits.troopsFirst);
	EXPECT_EQ(plan.builds[0], (std::vector<int>{0}));
}

TEST(Chooser, MarginWithNoHorizonLeavesThePlan)
{
	Field field(tiered());
	Bearing bearing = margined();
	bearing.horizon = 0;
	EXPECT_EQ(field.plan(-1, bearing), field.plan());
}

TEST(Chooser, MarginRaisesBeforeLevyingWeakTroops)
{
	BuildingSpec weak = lodging(3, 0, 400, 10, 30, 40);
	weak.built = true;
	Field field(manor({weak, lodging(4, 2, 400, 10, 100, 50)}, 1000, {10, 0, 0}));
	const std::vector<Order> orders = field.day(field.plan(-1, margined()));
	const auto levy = std::find_if(orders.begin(), orders.end(), [](const Order & order) { return std::holds_alternative<Levy>(order); });
	const int raise = indexOf(orders, Order{(Raise{0, 1})});
	ASSERT_GE(raise, 0);
	ASSERT_NE(levy, orders.end());
	EXPECT_LT(raise, static_cast<int>(levy - orders.begin()));
}

TEST(Chooser, SpendsSpareGoldOnTroops)
{
	Start start = choice();
	start.towns[0].buildings[0].built = true;
	Field field(start);
	const std::vector<Order> orders = field.day(field.plan());
	const int raise = indexOf(orders, Order{(Raise{0, 1})});
	const int levy = indexOf(orders, Order{(Levy{0, 0, 10})});
	ASSERT_GE(raise, 0);
	EXPECT_GT(levy, raise);
}

TEST(Chooser, TurnMovesEveryHero)
{
	const Start start = busyPair();
	Bearing bearing;
	Chooser chooser([start] { return start; }, std::make_shared<RatioOdds>(), bearing);
	Recorder game(start);
	const auto began = std::chrono::steady_clock::now();
	const std::vector<TurnReport> reports = play(chooser, game, 3);
	EXPECT_LT(std::chrono::steady_clock::now() - began, *bearing.time * 3);
	std::set<ObjectId> moved;
	for(const Step & step : stepsOf({reports[0]}))
		moved.insert(step.aim.hero);
	EXPECT_EQ(moved, (std::set<ObjectId>{7, 9}));
}

TEST(Chooser, ReturnsToATownARivalWouldTake)
{
	Field field(besieged(3000));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 1u);
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, field.atlas.seatNode(0));
	const std::optional<Leg> leg = firstLeg(field.day(plan));
	ASSERT_TRUE(leg);
	EXPECT_EQ(leg->to, field.atlas.seatNode(0));
}

TEST(Chooser, LeavesAHopelessTownAlone)
{
	Field field(besieged(500));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 1u);
	EXPECT_TRUE(plan.targets[0].empty());
}

TEST(Chooser, DoesNotEndBesideAStrongerRival)
{
	Field open(raided(false));
	EXPECT_TRUE(legsTo(open.day(open.plan()), open.atlas.placeNode(0)));
	Field watched(raided(true));
	EXPECT_FALSE(legsTo(watched.day(watched.plan()), watched.atlas.placeNode(0)));
}

TEST(Chooser, WalksToAGuildThatTeachesANewSpell)
{
	Field field(schooled(false));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 1u);
	ASSERT_EQ(plan.targets[0].size(), 1u);
	EXPECT_EQ(plan.targets[0][0].node, field.atlas.seatNode(0));
	EXPECT_TRUE(legsTo(field.day(plan), field.atlas.seatNode(0)));
}

TEST(Chooser, SkipsAGuildItHasLearned)
{
	Field field(schooled(true));
	EXPECT_TRUE(field.plan().targets[0].empty());
}

TEST(Chooser, HiresAThirdHeroWithGoldToSpare)
{
	Start start = townStart();
	addHero(start, 11, 11);
	start.purse[Res::Gold] = 10000;
	Field field(start);
	const std::vector<Order> orders = field.day(field.plan());
	EXPECT_GE(indexOf(orders, Order{(Call{0})}), 0);
}

TEST(Chooser, AllowsAHeroForEachTownHeld)
{
	Start start = townStart();
	const int second = addTown(start, 2, 2);
	start.towns[0].held = true;
	start.towns[second].held = true;
	Field field(start);
	EXPECT_EQ(field.plan().habits.heroes, 4);
}

TEST(Chooser, OnlyOneCourierServesTheLead)
{
	Start start = grass(20, 3);
	const std::pair<int, int64_t> heroes[] = {{0, 3000}, {5, 1000}, {13, 400}};
	for(const auto & [x, force] : heroes)
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	const int pile = addPlace(start, 15, 0);
	start.places[pile].gift.once[Res::Gold] = 2000;
	Field field(start);
	const Plan plan = field.plan();
	ASSERT_EQ(plan.lead, 0);
	const std::vector<Order> orders = field.day(plan);
	EXPECT_GE(indexOf(orders, Order{(Carry{1})}), 0);
	EXPECT_LT(indexOf(orders, Order{(Carry{2})}), 0);
	EXPECT_TRUE(legsTo(orders, field.atlas.placeNode(pile)));
}

namespace
{

Start spared(int64_t guard)
{
	Start start = grass(30, 3);
	const std::pair<int, int64_t> heroes[] = {{0, 3000}, {1, 1000}, {6, 400}};
	for(const auto & [x, force] : heroes)
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	const int pile = addPlace(start, 2, 2);
	start.places[pile].gift.once[Res::Gold] = 300;
	const int mine = addPlace(start, 12, 0);
	start.places[mine].kind = "mine";
	start.places[mine].renewal = Renewal::Owned;
	start.places[mine].gift.daily[Res::Gold] = 1000;
	start.places[mine].guard = guard;
	return start;
}

bool legOf(const std::vector<Order> & orders, int captain, Node node)
{
	for(const Order & order : orders)
		if(const Leg * leg = std::get_if<Leg>(&order); leg && leg->captain == captain && leg->to == node)
			return true;
	return false;
}

}

TEST(Chooser, SendsAHeroToAnUnownedMine)
{
	Field field(spared(0));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 3u);
	ASSERT_FALSE(plan.targets[1].empty());
	EXPECT_EQ(plan.targets[1].front().node, field.atlas.placeNode(1));
	EXPECT_TRUE(legOf(field.day(plan), 1, field.atlas.placeNode(1)));
}

TEST(Chooser, SendsASpareHeroIntoTheFog)
{
	Start start = grass(40, 3);
	fogFrom(start, 20, 100);
	const std::pair<int, int64_t> heroes[] = {{0, 3000}, {1, 1000}, {6, 400}};
	for(const auto & [x, force] : heroes)
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	Atlas atlas(start, gapped(6));
	const Node fog = fogLookout(atlas);
	ASSERT_NE(fog, NoNode);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const Position position = first(atlas, 1);
	const Plan plan = choose(rules, position, -1, Bearing{});
	ASSERT_EQ(plan.targets.size(), 3u);
	ASSERT_FALSE(plan.targets[2].empty());
	EXPECT_EQ(atlas.node(plan.targets[2].front().node).kind, NodeKind::Lookout);
	bool moves = false;
	for(const Order & order : today(rules, position, plan, 14))
	{
		const Venture * venture = std::get_if<Venture>(&order);
		moves = moves || (venture && venture->captain == 2);
	}
	EXPECT_TRUE(moves);
}

TEST(Chooser, LeavesAMineGuardedPastCaution)
{
	Field field(spared(4000));
	const Plan plan = field.plan();
	for(const std::vector<Target> & targets : plan.targets)
		for(const Target & target : targets)
			EXPECT_NE(target.node, field.atlas.placeNode(1));
	EXPECT_FALSE(legsTo(field.day(plan), field.atlas.placeNode(1)));
}

TEST(Chooser, LeavesAMineBehindAGuardItCannotPass)
{
	Start start = spared(0);
	for(int y = 1; y < 3; ++y)
		start.ground.step[start.ground.index({9, y, 0})] = 0;
	const int monster = addPlace(start, 9, 0);
	start.places[monster].kind = "monster";
	start.places[monster].zone = true;
	start.places[monster].guard = 4000;
	Field field(start);
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 3u);
	EXPECT_TRUE(plan.targets[2].empty());
}

namespace
{

Start dwelt(int64_t guard, bool stocked, Owner owner = Owner::None)
{
	Start start = grass(30, 3);
	const std::pair<int, int64_t> heroes[] = {{0, 3000}, {1, 1000}, {6, 400}};
	for(const auto & [x, force] : heroes)
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	const int pile = addPlace(start, 2, 2);
	start.places[pile].gift.once[Res::Gold] = 300;
	const int dwelling = addPlace(start, 12, 0);
	start.places[dwelling].kind = "dwelling";
	start.places[dwelling].renewal = Renewal::Weekly;
	start.places[dwelling].guard = guard;
	start.places[dwelling].owner = owner;
	if(stocked)
	{
		Units units;
		units.available = 5;
		units.growth = 5;
		units.unitStrength = 40;
		units.unitCost[Res::Gold] = 100;
		start.places[dwelling].gift.units = {units};
	}
	return start;
}

}

TEST(Chooser, SendsAHeroToAnUnownedDwelling)
{
	Field field(dwelt(0, true));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 3u);
	ASSERT_FALSE(plan.targets[1].empty());
	EXPECT_EQ(plan.targets[1].front().node, field.atlas.placeNode(1));
	EXPECT_TRUE(legOf(field.day(plan), 1, field.atlas.placeNode(1)));
}

TEST(Chooser, ClaimsADwellingWithNoStock)
{
	Field field(dwelt(0, false));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 3u);
	ASSERT_FALSE(plan.targets[1].empty());
	EXPECT_EQ(plan.targets[1].front().node, field.atlas.placeNode(1));
	EXPECT_TRUE(legOf(field.day(plan), 1, field.atlas.placeNode(1)));
}

TEST(Chooser, LeavesADwellingGuardedPastCaution)
{
	Field field(dwelt(4000, true));
	const Plan plan = field.plan();
	for(const std::vector<Target> & targets : plan.targets)
		for(const Target & target : targets)
			EXPECT_NE(target.node, field.atlas.placeNode(1));
	EXPECT_FALSE(legsTo(field.day(plan), field.atlas.placeNode(1)));
}

TEST(Chooser, SkipsADwellingItOwns)
{
	Field field(dwelt(0, true, Owner::Us));
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 3u);
	for(const Target & target : plan.targets[2])
		EXPECT_NE(target.node, field.atlas.placeNode(1));
}

TEST(Chooser, SendsTheCourierToADwellingWhenItHasNoErrand)
{
	Start start = dwelt(0, true);
	start.heroes.pop_back();
	Field field(start);
	const Plan plan = field.plan();
	ASSERT_EQ(plan.targets.size(), 2u);
	ASSERT_FALSE(plan.targets[1].empty());
	EXPECT_EQ(plan.targets[1].front().node, field.atlas.placeNode(1));
}

namespace
{

Start watchedMines()
{
	Start start = grass(60, 3);
	const std::pair<int, int64_t> heroes[] = {{0, 3000}, {1, 1000}, {2, 400}};
	for(const auto & [y, force] : heroes)
	{
		const int hero = addHero(start, 0, y);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	for(const int x : {6, 30})
	{
		const int mine = addPlace(start, x, 0);
		start.places[mine].kind = "mine";
		start.places[mine].renewal = Renewal::Owned;
		start.places[mine].gift.daily[Res::Gold] = 1000;
	}
	addRival(start, 8, 2, 5000, 300, 1);
	return start;
}

Hazard fitted()
{
	Hazard hazard;
	hazard.bias = -2.0;
	hazard.distance = -1.0;
	hazard.odds = 0.5;
	return hazard;
}

Start twoTowns()
{
	Start start = grass(24, 14);
	for(const int y : {2, 12})
	{
		const int town = addTown(start, 10, y);
		start.towns[town].garrison = Army(200);
		addRival(start, 1, y, 2000, 300, 2);
	}
	BuildingSpec hall = building(1, 1000);
	hall.built = true;
	hall.daily[Res::Gold] = 500;
	start.towns[1].buildings = {hall};
	start.towns[1].waiting = {0};
	const int hero = addHero(start, 12, 7);
	start.heroes[hero].army = Army(3000);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	return start;
}

Start twoDefenders()
{
	Start start = grass(24, 12);
	addTown(start, 10, 5);
	start.towns[0].garrison = Army(200);
	for(const auto & [x, force] : {std::pair{14, 3000}, std::pair{18, 9000}})
	{
		const int captain = addHero(start, x, 5);
		start.heroes[captain].army = Army(force);
		start.heroes[captain].daily = 300;
		start.heroes[captain].points = 300;
	}
	addRival(start, 1, 5, 2000, 300, 2);
	return start;
}

}

TEST(Chooser, ClaimsTheMineFarFromAStrongRival)
{
	Field field(watchedMines());
	const Plan plain = field.plan();
	ASSERT_EQ(plain.targets.size(), 3u);
	ASSERT_FALSE(plain.targets[1].empty());
	EXPECT_EQ(plain.targets[1].front().node, field.atlas.placeNode(0));
	Bearing bearing;
	bearing.hazard = fitted();
	const Plan wary = field.plan(-1, bearing);
	ASSERT_FALSE(wary.targets[1].empty());
	EXPECT_EQ(wary.targets[1].front().node, field.atlas.placeNode(1));
}

TEST(Chooser, DefendsTheThreatenedTownFirst)
{
	Field field(twoTowns());
	const Plan plain = field.plan();
	ASSERT_EQ(plain.targets.size(), 1u);
	ASSERT_FALSE(plain.targets[0].empty());
	EXPECT_EQ(plain.targets[0].front().node, field.atlas.seatNode(0));
	Bearing bearing;
	bearing.hazard = Hazard{};
	const Plan wary = field.plan(-1, bearing);
	ASSERT_FALSE(wary.targets[0].empty());
	EXPECT_EQ(wary.targets[0].front().node, field.atlas.seatNode(1));
}

TEST(Chooser, DefendsWithTheBestOddsNotTheNearest)
{
	Field field(twoDefenders());
	const Plan plain = field.plan();
	ASSERT_EQ(plain.targets.size(), 2u);
	ASSERT_FALSE(plain.targets[0].empty());
	EXPECT_EQ(plain.targets[0].front().node, field.atlas.seatNode(0));
	Bearing bearing;
	bearing.hazard = Hazard{};
	const Plan wary = field.plan(-1, bearing);
	EXPECT_TRUE(wary.targets[0].empty() || wary.targets[0].front().node != field.atlas.seatNode(0));
	ASSERT_FALSE(wary.targets[1].empty());
	EXPECT_EQ(wary.targets[1].front().node, field.atlas.seatNode(0));
}

TEST(Chooser, LeavesAHopelessTownAloneUnderAHazard)
{
	Field field(besieged(500));
	Bearing bearing;
	bearing.hazard = Hazard{};
	const Plan plan = field.plan(-1, bearing);
	ASSERT_EQ(plan.targets.size(), 1u);
	EXPECT_TRUE(plan.targets[0].empty());
}

namespace
{

Start oneMine()
{
	Start start = grass(30, 3);
	for(const auto & [x, force] : {std::pair{0, 3000}, std::pair{1, 1000}})
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	const int mine = addPlace(start, 12, 0);
	start.places[mine].kind = "mine";
	start.places[mine].renewal = Renewal::Owned;
	start.places[mine].gift.daily[Res::Gold] = 1000;
	return start;
}

Start townOf(Owner owner)
{
	Start start = grass(30, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(3000);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	const int town = addTown(start, 10, 0);
	start.towns[town].held = false;
	const int place = addPlace(start, 10, 0);
	start.places[place].kind = "town";
	start.places[place].owner = owner;
	return start;
}

Start duel(int64_t rival)
{
	Start start = grass(30, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(3000);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	addRival(start, 10, 0, rival, 300);
	return start;
}

Bearing weighed(const char * text)
{
	Bearing bearing;
	bearing.scorer = parseScorer(text);
	return bearing;
}

}

TEST(Chooser, StartingWeightsCopyTodaysClaims)
{
	const Bearing bearing = weighed("worth=1 days=-1 risky=-12 guard=-12 lead=-12");
	for(const Start & start : {spared(0), watchedMines(), dwelt(0, true)})
	{
		Field field(start);
		const Plan plain = field.plan();
		const Plan scored = field.plan(-1, bearing);
		ASSERT_EQ(plain.targets.size(), 3u);
		EXPECT_FALSE(plain.targets[1].empty());
		EXPECT_EQ(scored.targets, plain.targets);
	}
}

TEST(Chooser, LeadTakesAnEnemyTownWhenItsWeightsFavourIt)
{
	const Bearing bearing = weighed("enemyTown=5 days=-1");
	Field enemy(townOf(Owner::Other));
	const Plan plan = enemy.plan(-1, bearing);
	ASSERT_EQ(plan.targets.size(), 1u);
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, enemy.atlas.seatNode(0));
	EXPECT_TRUE(enemy.plan().targets[0].empty());
	Field neutral(townOf(Owner::None));
	EXPECT_TRUE(neutral.plan(-1, bearing).targets[0].empty());
}

TEST(Chooser, TwoHeroesNeverShareATarget)
{
	Field field(oneMine());
	const Plan plan = field.plan(-1, weighed("worth=1 days=-1"));
	ASSERT_EQ(plan.targets.size(), 2u);
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, field.atlas.placeNode(0));
	EXPECT_TRUE(plan.targets[1].empty());
}

TEST(Chooser, AHeroWithNoPositiveScoreKeepsTodaysTarget)
{
	Field field(spared(0));
	const Plan plain = field.plan();
	ASSERT_FALSE(plain.targets[1].empty());
	EXPECT_EQ(field.plan(-1, weighed("bias=-1")), plain);
}

TEST(Chooser, ChoosesARivalHeroWithGoodOdds)
{
	const Bearing bearing = weighed("rival=5 win=5 days=-1 risky=-30");
	Field weak(duel(1500));
	const Plan sent = weak.plan(-1, bearing);
	ASSERT_EQ(sent.targets.size(), 1u);
	ASSERT_FALSE(sent.targets[0].empty());
	EXPECT_EQ(sent.targets[0].front().node, weak.atlas.placeNode(0));
	Field strong(duel(9000));
	EXPECT_TRUE(strong.plan(-1, bearing).targets[0].empty());
}

namespace
{

Start gifted(const char * kind, int64_t gold, double might = 1.0, int x = 3)
{
	Start start = grass(30, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(3000);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	const int prize = addPlace(start, x, 0);
	start.places[prize].kind = kind;
	start.places[prize].gift.once[Res::Gold] = gold;
	start.places[prize].gift.might = might;
	return start;
}

Start leadAndSpare()
{
	Start start = grass(30, 3);
	const std::pair<int, int64_t> heroes[] = {{0, 100000}, {1, 100}};
	for(const auto & [x, force] : heroes)
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	const int pile = addPlace(start, 3, 1);
	start.places[pile].kind = "pile";
	start.places[pile].gift.once[Res::Gold] = 100;
	const int artifact = addPlace(start, 3, 2);
	start.places[artifact].kind = "artifact";
	start.places[artifact].gift.might = 1.05;
	return start;
}

}

TEST(Chooser, SendsAHeroToAPileWhenPrizeIsWeighed)
{
	Field field(gifted("pile", 1000));
	const Node pile = field.atlas.placeNode(0);
	const Plan plan = field.plan(-1, weighed("prize=1 worth=1 days=-1"));
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, pile);
	EXPECT_TRUE(legOf(field.day(plan), 0, pile));
	EXPECT_EQ(field.plan(-1, weighed("worth=1 days=-1")), field.plan());
}

TEST(Chooser, PricesAnArtifactAgainstTheLeadsArmy)
{
	Field field(leadAndSpare());
	const Plan plan = field.plan(-1, weighed("prize=1 worth=1 days=-1 lead=-100"));
	ASSERT_EQ(plan.lead, 0);
	ASSERT_FALSE(plan.targets[1].empty());
	EXPECT_EQ(plan.targets[1].front().node, field.atlas.placeNode(1));
}

TEST(Chooser, SkipsABoostWithNoGiftOrAlreadyUsed)
{
	const Bearing bearing = weighed("prize=1 worth=1 days=-1");
	Field empty(gifted("boost", 0));
	EXPECT_TRUE(empty.plan(-1, bearing).targets[0].empty());
	Field fresh(gifted("boost", 500));
	ASSERT_FALSE(fresh.plan(-1, bearing).targets[0].empty());
	Start used = gifted("boost", 500);
	used.places[0].renewal = Renewal::PerHero;
	Field spent(used);
	ASSERT_FALSE(spent.plan(-1, bearing).targets[0].empty());
	spent.position.visitedBy[spent.atlas.placeNode(0)] |= 1;
	EXPECT_TRUE(spent.plan(-1, bearing).targets[0].empty());
}

namespace
{

Start fogged(int heroes)
{
	Start start = grass(40, 3);
	fogFrom(start, 20, 100);
	for(int x = 0; x < heroes; ++x)
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(3000);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	return start;
}

int lookouts(const Atlas & atlas)
{
	int count = 0;
	for(Node node = 0; node < atlas.size(); ++node)
		count += atlas.node(node).kind == NodeKind::Lookout;
	return count;
}

}

TEST(Chooser, SendsASpareHeroToALookoutWhenExploreIsWeighed)
{
	Start start = fogged(1);
	Atlas atlas(start, gapped(40));
	ASSERT_EQ(lookouts(atlas), 1);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const Position position = first(atlas, 1);
	const Node lookout = fogLookout(atlas);
	ASSERT_NE(lookout, NoNode);
	ASSERT_GT(atlas.node(lookout).unseen, 0);
	const Plan plan = choose(rules, position, -1, weighed("explore=1 worth=1 days=-1"));
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, lookout);
	EXPECT_EQ(choose(rules, position, -1, weighed("worth=1 days=-1")), choose(rules, position, -1, Bearing{}));
}

TEST(Chooser, SendsOnlyOneHeroToALookout)
{
	Start start = fogged(2);
	Atlas atlas(start, gapped(40));
	ASSERT_EQ(lookouts(atlas), 1);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const Position position = first(atlas, 1);
	const Plan plan = choose(rules, position, -1, weighed("explore=1 worth=1 days=-1"));
	ASSERT_EQ(plan.targets.size(), 2u);
	EXPECT_EQ(plan.targets[0].size() + plan.targets[1].size(), 1u);
}

namespace
{

Start nearAndFar()
{
	Start start = grass(20, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(3000);
	start.heroes[hero].daily = 1200;
	start.heroes[hero].points = 1200;
	const std::pair<int, int64_t> piles[] = {{1, 600}, {10, 1000}};
	for(const auto & [x, gold] : piles)
	{
		const int pile = addPlace(start, x, 0);
		start.places[pile].kind = "pile";
		start.places[pile].gift.once[Res::Gold] = gold;
	}
	return start;
}

}

TEST(Chooser, AWholeDayFloorTakesTheRicherPileWithinADay)
{
	Field field(nearAndFar());
	const Plan plan = field.plan(-1, weighed("worth=1 days=-1 prize=1"));
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, field.atlas.placeNode(1));
}

TEST(Chooser, ALowerDayFloorTakesTheNearPileFirst)
{
	Field field(nearAndFar());
	Bearing bearing = weighed("worth=1 days=-1 prize=1");
	bearing.dayFloor = 0.05;
	const Plan plan = field.plan(-1, bearing);
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, field.atlas.placeNode(0));
}

namespace
{

Start threeAbreast()
{
	Start start = grass(20, 3);
	const std::pair<int, int64_t> heroes[] = {{0, 3000}, {5, 1000}, {13, 400}};
	for(const auto & [x, force] : heroes)
	{
		const int hero = addHero(start, x, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	return start;
}

bool moves(const std::vector<Order> & orders, int captain)
{
	return std::any_of(orders.begin(), orders.end(), [captain](const Order & order) {
		const Leg * leg = std::get_if<Leg>(&order);
		return (leg && leg->captain == captain) || order == Order{(Carry{captain})};
	});
}

}

TEST(Chooser, OneCourierCarriesWhenTheOthersStay)
{
	Field field(threeAbreast());
	Bearing bearing;
	bearing.courierShare = 0.1;
	const std::vector<Order> orders = field.day(field.plan(-1, bearing));
	EXPECT_GE(indexOf(orders, Order{(Carry{1})}), 0);
	EXPECT_FALSE(moves(orders, 2));
}

TEST(Chooser, EveryHeroCarriesWhenAllAreCouriers)
{
	Field field(threeAbreast());
	Bearing bearing;
	bearing.courierShare = 0.1;
	bearing.couriers = true;
	const std::vector<Order> orders = field.day(field.plan(-1, bearing));
	EXPECT_GE(indexOf(orders, Order{(Carry{1})}), 0);
	EXPECT_TRUE(moves(orders, 2));
}

namespace
{

Start leadAndHelper(int64_t helper)
{
	Start start = grass(20, 3);
	for(const int64_t force : {int64_t{3000}, helper})
	{
		const int hero = addHero(start, 0, 0);
		start.heroes[hero].army = Army(force);
		start.heroes[hero].daily = 300;
		start.heroes[hero].points = 300;
	}
	const int pile = addPlace(start, 6, 0);
	start.places[pile].kind = "pile";
	start.places[pile].gift.once[Res::Gold] = 1000;
	return start;
}

}

TEST(Chooser, TheGeneralLeavesAPileItsRoleDoesNotWantToItsCollector)
{
	Field field(leadAndHelper(1000));
	const Plan shared = field.plan(0, weighed("worth=1 days=-1 prize=1"));
	EXPECT_FALSE(shared.targets[0].empty());
	EXPECT_TRUE(shared.targets[1].empty());
	const Plan split = field.plan(0, weighed("worth=1 days=-1 prize=1 general.prize=-20"));
	EXPECT_TRUE(split.targets[0].empty());
	ASSERT_FALSE(split.targets[1].empty());
	EXPECT_EQ(split.targets[1].front().node, field.atlas.placeNode(0));
}

TEST(Chooser, AHeroGoesBackToBuyWhatItsOwnDwellingGathered)
{
	Start start = grass(20, 3);
	const int hero = addHero(start, 0, 0);
	start.heroes[hero].army = Army(3000);
	start.heroes[hero].daily = 300;
	start.heroes[hero].points = 300;
	start.purse[Res::Gold] = 10000;
	const int dwelling = addPlace(start, 6, 0);
	start.places[dwelling].kind = "dwelling";
	start.places[dwelling].owner = Owner::Us;
	Units units;
	units.available = 0;
	units.growth = 10;
	units.unitStrength = 100;
	units.unitCost[Res::Gold] = 100;
	units.kind = 1;
	start.places[dwelling].gift.units.push_back(units);
	Field empty(start);
	EXPECT_TRUE(empty.plan(0, weighed("worth=1 days=-1 dwelling=1")).targets[0].empty());
	start.places[dwelling].gift.units[0].available = 20;
	Field stocked(start);
	const Plan plan = stocked.plan(0, weighed("worth=1 days=-1 dwelling=1"));
	ASSERT_FALSE(plan.targets[0].empty());
	EXPECT_EQ(plan.targets[0].front().node, stocked.atlas.placeNode(dwelling));
}

TEST(Chooser, AHelperUnderTheCollectorShareScoresAsAScout)
{
	Field field(leadAndHelper(500));
	Bearing bearing = weighed("worth=1 days=-1 prize=1 general.prize=-20 scout.prize=-20");
	bearing.collectorShare = 0.1;
	EXPECT_FALSE(field.plan(0, bearing).targets[1].empty());
	bearing.collectorShare = 0.25;
	EXPECT_TRUE(field.plan(0, bearing).targets[1].empty());
	EXPECT_EQ(roleOf(1, 500.0, 0, 3000.0, 0.25), Role::Scout);
	EXPECT_EQ(roleOf(1, 750.0, 0, 3000.0, 0.25), Role::Collector);
	EXPECT_EQ(roleOf(0, 3000.0, 0, 3000.0, 0.25), Role::General);
}
