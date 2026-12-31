#include <gtest/gtest.h>

#include "vanguard/flow/flow.h"
#include "vanguard/flow/knapsack.h"
#include "vanguard/flow/network_flow.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"

#include <chrono>
#include <memory>
#include <set>
#include <vector>

namespace vanguard::sim
{

TEST(FlowKnapsackTest, MatchesBruteForceWithMutexAndPrecedence)
{
	std::vector<KnapsackItem> items;
	{
		KnapsackItem a;
		a.id = 0;
		a.mutexGroup = 0;
		a.cost[Res::Gold] = 1000;
		a.value = 500.0;
		items.push_back(a);

		KnapsackItem b;
		b.id = 1;
		b.mutexGroup = 0;
		b.cost[Res::Gold] = 1200;
		b.value = 600.0;
		items.push_back(b);

		KnapsackItem c;
		c.id = 2;
		c.prerequisites = {0};
		c.cost[Res::Gold] = 500;
		c.value = 400.0;
		items.push_back(c);

		KnapsackItem d;
		d.id = 3;
		d.cost[Res::Gold] = 700;
		d.value = 350.0;
		items.push_back(d);
	}

	Resources budget;
	budget[Res::Gold] = 1600;
	const KnapsackSolution sol = solveEconomyKnapsack(items, budget);
	EXPECT_NEAR(sol.totalValue, 900.0, 1e-6);
	EXPECT_EQ(sol.chosenIndices.size(), 2u);
	std::set<int> s(sol.chosenIndices.begin(), sol.chosenIndices.end());
	EXPECT_TRUE(s.count(0) == 1 && s.count(2) == 1);
}

TEST(FlowNetworkTest, AvoidsDoubleClaimAndBeatsGreedy)
{
	std::vector<FlowEdgeSpec> edges = {
		{0, 0, 1, -1000.0},
		{0, 1, 1, -900.0},
		{1, 0, 1, -950.0},
		{1, 1, 1, -100.0}
	};
	const NetworkFlowSolution sol = solveLogisticsMinCostFlow(2, 2, edges);
	EXPECT_EQ(sol.assignments.size(), 2u);
	EXPECT_NEAR(sol.totalCost, -1850.0, 1e-6);

	std::set<int> targets;
	for(const FlowAssignment & a : sol.assignments)
		targets.insert(a.targetIdx);
	EXPECT_EQ(targets.size(), 2u);
}

TEST(FlowPlannerTest, EmitsRaiseVectorIndexAndRespectsBudget)
{
	Start st;
	st.day = 1;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.purse[Res::Gold] = 5000;
	st.purse[Res::Wood] = 20;
	st.purse[Res::Ore] = 20;

	TownSpec town;
	town.id = 1;
	town.held = true;
	town.tile = {5, 5, 0};

	BuildingSpec built;
	built.id = 10;
	built.built = true;
	town.buildings.push_back(built);

	BuildingSpec hall;
	hall.id = 11;
	hall.built = false;
	hall.cost[Res::Gold] = 2000;
	hall.daily[Res::Gold] = 500;
	town.buildings.push_back(hall);
	st.towns.push_back(town);

	HeroSpec hero;
	hero.id = 100;
	hero.tile = {5, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(1000);
	st.heroes.push_back(hero);

	PlaceSpec mine;
	mine.id = 200;
	mine.tile = {8, 5, 0};
	mine.renewal = Renewal::Owned;
	mine.owner = Owner::None;
	mine.gift.daily[Res::Gold] = 1000;
	mine.guard = 100;
	st.places.push_back(mine);

	Atlas atlas(st);
	FlowOptions opts;
	opts.turnBudgetMs = 1500;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	EXPECT_FALSE(orders.empty());
	EXPECT_LT(planner.lastDiagnostics().evalMs, 2000.0);

	bool sawRaiseIdx1 = false;
	bool sawLeg = false;
	for(const Order & o : orders)
	{
		if(const auto * r = std::get_if<Raise>(&o))
			sawRaiseIdx1 = (r->seat == 0 && r->building == 1);
		if(std::get_if<Leg>(&o))
			sawLeg = true;
	}
	EXPECT_TRUE(sawRaiseIdx1);
	EXPECT_TRUE(sawLeg);
}

TEST(FlowPlannerTest, GatesCarryOnPositiveTransferableStrength)
{
	Start st;
	st.day = 1;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	HeroSpec lead;
	lead.id = 1;
	lead.tile = {5, 5, 0};
	lead.daily = 1500;
	lead.might = 1.0;
	lead.army = Army(5000);
	st.heroes.push_back(lead);

	HeroSpec weak;
	weak.id = 2;
	weak.tile = {6, 5, 0};
	weak.daily = 1500;
	weak.might = 1.0;
	weak.army = Army(100);
	st.heroes.push_back(weak);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	for(const Order & o : orders)
	{
		EXPECT_EQ(std::get_if<Carry>(&o), nullptr);
	}
}

TEST(FlowPlannerTest, AssignsSafeLookoutToWeakSecondaryHero)
{
	Start st;
	st.day = 1;
	st.ground.size = {20, 10, 1};
	const size_t n = 20 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	for(int x = 14; x < 20; ++x)
		for(int y = 0; y < 10; ++y)
			st.ground.seen[static_cast<size_t>(y * 20 + x)] = 0;

	HeroSpec lead;
	lead.id = 1;
	lead.tile = {2, 5, 0};
	lead.daily = 1500;
	lead.might = 1.0;
	lead.army = Army(5000);
	st.heroes.push_back(lead);

	HeroSpec scout;
	scout.id = 2;
	scout.tile = {10, 5, 0};
	scout.daily = 1500;
	scout.might = 1.0;
	scout.army = Army(100);
	st.heroes.push_back(scout);

	PlaceSpec richGuarded;
	richGuarded.id = 10;
	richGuarded.tile = {4, 5, 0};
	richGuarded.guard = 1000;
	richGuarded.gift.once[Res::Gold] = 5000;
	st.places.push_back(richGuarded);

	Atlas atlas(st);
	FlowOptions opts;
	opts.travelCostPerDay = 2500.0;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);

	bool leadOrdered = false;
	bool scoutOrdered = false;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->captain == 0)
				leadOrdered = true;
			if(leg->captain == 1)
				scoutOrdered = true;
		}
	}
	EXPECT_TRUE(leadOrdered);
	EXPECT_TRUE(scoutOrdered);
}

TEST(FlowPlannerTest, SkipsOwnedEmptyWeeklyDwelling)
{
	Start st;
	st.day = 3;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {5, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(2000);
	st.heroes.push_back(hero);

	PlaceSpec emptyOwned;
	emptyOwned.id = 10;
	emptyOwned.tile = {6, 5, 0};
	emptyOwned.seen = true;
	emptyOwned.owner = Owner::Us;
	emptyOwned.renewal = Renewal::Weekly;
	Units u;
	u.available = 0;
	u.growth = 7;
	emptyOwned.gift.units.push_back(u);
	st.places.push_back(emptyOwned);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(const PlaceSpec * p = atlas.place(leg->to))
			{
				EXPECT_NE(p->id, 10);
			}
		}
	}
}

TEST(FlowPlannerTest, PrefersFogLookoutOverTinyCarryToLargeLead)
{
	Start st;
	st.day = 10;
	st.ground.size = {20, 10, 1};
	const size_t n = 20 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	for(int x = 15; x < 20; ++x)
		for(int y = 0; y < 10; ++y)
			st.ground.seen[static_cast<size_t>(y * 20 + x)] = 0;

	HeroSpec lead;
	lead.id = 1;
	lead.tile = {8, 5, 0};
	lead.daily = 1500;
	lead.might = 1.0;
	lead.army = Army(50000);
	st.heroes.push_back(lead);

	HeroSpec scout;
	scout.id = 2;
	scout.tile = {10, 5, 0};
	scout.daily = 1500;
	scout.might = 1.0;
	scout.army.troops[0] = Troop{1, 1000};
	scout.army.troops[1] = Troop{2, 200};
	st.heroes.push_back(scout);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);

	bool scoutCarried = false;
	bool scoutExplored = false;
	for(const Order & o : orders)
	{
		if(const auto * carry = std::get_if<Carry>(&o))
		{
			if(carry->captain == 1)
				scoutCarried = true;
		}
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->captain == 1)
				scoutExplored = true;
		}
	}
	EXPECT_FALSE(scoutCarried);
	EXPECT_TRUE(scoutExplored);
}

TEST(FlowPlannerTest, BuildsHighTierDwellingWithSurplusGoldAndFort)
{
	Start st;
	st.day = 28;
	st.ground.size = {10, 10, 1};
	const size_t n = 10 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.purse[Res::Gold] = 30000;

	TownSpec town;
	town.id = 1;
	town.held = true;
	town.tile = {5, 5, 0};
	BuildingSpec castle;
	castle.id = 1;
	castle.built = true;
	castle.fort = 100;
	town.buildings.push_back(castle);
	BuildingSpec highDwelling;
	highDwelling.id = 2;
	highDwelling.level = 5;
	highDwelling.growth = 2;
	highDwelling.cost[Res::Gold] = 10000;
	highDwelling.unitCost[Res::Gold] = 1500;
	town.buildings.push_back(highDwelling);
	st.towns.push_back(town);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool builtHighDwelling = false;
	for(const Order & o : orders)
	{
		if(const auto * raise = std::get_if<Raise>(&o))
		{
			if(raise->building == 1)
				builtHighDwelling = true;
		}
	}
	EXPECT_TRUE(builtHighDwelling);
}

TEST(FlowPlannerTest, DefersLowerNpvDwellingToSaveForIncomeBuilding)
{
	Start st;
	st.day = 6;
	st.ground.size = {10, 10, 1};
	const size_t n = 10 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.purse[Res::Gold] = 3000;

	TownSpec town;
	town.id = 1;
	town.held = true;
	town.tile = {5, 5, 0};
	BuildingSpec cityHall;
	cityHall.id = 12;
	cityHall.daily[Res::Gold] = 500;
	cityHall.cost[Res::Gold] = 5000;
	town.buildings.push_back(cityHall);
	BuildingSpec cheapDwelling;
	cheapDwelling.id = 32;
	cheapDwelling.level = 1;
	cheapDwelling.growth = 6;
	cheapDwelling.cost[Res::Gold] = 1500;
	cheapDwelling.unitCost[Res::Gold] = 100;
	town.buildings.push_back(cheapDwelling);
	st.towns.push_back(town);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	for(const Order & o : orders)
	{
		EXPECT_EQ(std::get_if<Raise>(&o), nullptr);
	}
}

TEST(FlowPlannerTest, SkipsSeenEmptyNonZonePlace)
{
	Start st;
	st.day = 10;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {5, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(2000);
	st.heroes.push_back(hero);

	PlaceSpec well;
	well.id = 99;
	well.tile = {6, 5, 0};
	well.seen = true;
	well.owner = Owner::None;
	well.renewal = Renewal::Never;
	st.places.push_back(well);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(const PlaceSpec * p = atlas.place(leg->to))
			{
				EXPECT_NE(p->id, 99);
			}
		}
	}
}

TEST(FlowPlannerTest, SkipsVisitedOwnedWeeklyDwellingInSameWeek)
{
	Start st;
	st.day = 10;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {5, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(2000);
	st.heroes.push_back(hero);

	PlaceSpec dwelling;
	dwelling.id = 5472;
	dwelling.tile = {6, 5, 0};
	dwelling.seen = true;
	dwelling.owner = Owner::Us;
	dwelling.renewal = Renewal::Weekly;
	Units u;
	u.available = 9;
	u.growth = 9;
	dwelling.gift.units.push_back(u);
	st.places.push_back(dwelling);

	class DummyGame : public Game
	{
	public:
		Tile mapSize() const override { return {16, 16, 1}; }
		TileView tile(Tile) const override { return {}; }
		int day() const override { return 10; }
		Resources purse() const override { return {}; }
		Resources salePrices() const override { return {}; }
		std::vector<Hero> heroes() const override { return {}; }
		std::vector<Town> towns() const override { return {}; }
		std::vector<Prize> prizes() const override { return {}; }
		std::vector<Guard> guards() const override { return {}; }
		std::vector<Dwelling> dwellings() const override { return {}; }
		std::optional<double> daysTo(ObjectId, Tile) const override { return 0.5; }
		MoveResult moveToward(ObjectId, Tile) override { return MoveResult::Arrived; }
		bool build(ObjectId, int) override { return false; }
		int recruit(ObjectId, int, int) override { return 0; }
		int upgrade(ObjectId, ObjectId, int) override { return 0; }
		bool hire(ObjectId) override { return false; }
		bool sell(Res, int64_t) override { return false; }
		bool buy(Res, int64_t) override { return false; }
		bool takeGarrison(ObjectId, ObjectId) override { return false; }
		bool leaveGarrison(ObjectId, ObjectId) override { return false; }
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override { return false; }
		MoveResult carry(ObjectId, ObjectId) override { return MoveResult::Stuck; }
		bool buySpellbook(ObjectId) override { return false; }
		bool buyWarMachine(ObjectId, const std::string &) override { return false; }
		bool buyArtifact(ObjectId, ObjectId, const std::string &) override { return false; }
		bool cast(ObjectId, const std::string &, Tile) override { return false; }
	};

	DummyGame game;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const TurnReport r1 = planner.takeTurn(game);
	bool visitedFirst = false;
	for(const Event & ev : r1.events)
	{
		if(const auto * step = std::get_if<Step>(&ev); step && step->result == MoveResult::Arrived && step->aim.tile == dwelling.tile)
			visitedFirst = true;
	}
	EXPECT_TRUE(visitedFirst);

	st.day = 11;
	const Atlas atlas(st);
	const auto ordersNextDay = planner.planDayWithAtlas(st, atlas);
	for(const Order & o : ordersNextDay)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(const PlaceSpec * p = atlas.place(leg->to))
			{
				EXPECT_NE(p->id, 5472);
			}
		}
	}
}

TEST(FlowPlannerTest, RetainsStuckTilesAcrossWeekRolloverUntilGuardCleared)
{
	Start st;
	st.day = 7;
	st.ground.size = {12, 12, 1};
	const size_t n = 12 * 12;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {1, 1, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(5000);
	st.heroes.push_back(hero);

	PlaceSpec blocked;
	blocked.id = 5464;
	blocked.tile = {5, 1, 0};
	blocked.kind = "pile";
	blocked.seen = true;
	blocked.gift.once[Res::Gold] = 1000;
	st.places.push_back(blocked);

	PlaceSpec guard;
	guard.id = 4335;
	guard.tile = {1, 5, 0};
	guard.kind = "guard";
	guard.seen = true;
	guard.zone = true;
	guard.guard = 1000;
	guard.gift.once[Res::Gold] = 500;
	st.places.push_back(guard);

	struct ScriptedGame final : Game
	{
		bool cleared = false;
		Tile mapSize() const override { return {12, 12, 1}; }
		TileView tile(Tile) const override { return {}; }
		int day() const override { return 7; }
		Resources purse() const override { return {}; }
		Resources salePrices() const override { return {}; }
		std::vector<Hero> heroes() const override { return {}; }
		std::vector<Town> towns() const override { return {}; }
		std::vector<Prize> prizes() const override { return {}; }
		std::vector<Guard> guards() const override { return {}; }
		std::vector<Dwelling> dwellings() const override { return {}; }
		std::optional<double> daysTo(ObjectId, Tile) const override { return 0.5; }
		MoveResult moveToward(ObjectId, Tile t) override
		{
			if(t == Tile{5, 1, 0})
				return MoveResult::Stuck;
			if(t == Tile{1, 5, 0})
			{
				cleared = true;
				return MoveResult::Arrived;
			}
			return MoveResult::Arrived;
		}
		bool build(ObjectId, int) override { return false; }
		int recruit(ObjectId, int, int) override { return 0; }
		int upgrade(ObjectId, ObjectId, int) override { return 0; }
		bool hire(ObjectId) override { return false; }
		bool sell(Res, int64_t) override { return false; }
		bool buy(Res, int64_t) override { return false; }
		bool takeGarrison(ObjectId, ObjectId) override { return false; }
		bool leaveGarrison(ObjectId, ObjectId) override { return false; }
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override { return false; }
		MoveResult carry(ObjectId, ObjectId) override { return MoveResult::Stuck; }
		bool buySpellbook(ObjectId) override { return false; }
		bool buyWarMachine(ObjectId, const std::string &) override { return false; }
		bool buyArtifact(ObjectId, ObjectId, const std::string &) override { return false; }
		bool cast(ObjectId, const std::string &, Tile) override { return false; }
	};

	ScriptedGame game;
	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	planner.takeTurn(game);

	st.day = 8;
	const Atlas atlasAfterRollover(st);
	const auto ordersWeek2 = planner.planDayWithAtlas(st, atlasAfterRollover);
	for(const Order & o : ordersWeek2)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(const PlaceSpec * p = atlasAfterRollover.place(leg->to))
			{
				EXPECT_NE(p->id, 5464);
			}
		}
	}

	planner.takeTurn(game);
	EXPECT_TRUE(game.cleared);

	st.places[1].spent = true;
	const Atlas atlasAfterGuard(st);
	const auto ordersUnlocked = planner.planDayWithAtlas(st, atlasAfterGuard);
	bool retriedBlocked = false;
	for(const Order & o : ordersUnlocked)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(const PlaceSpec * p = atlasAfterGuard.place(leg->to))
			{
				if(p->id == 5464)
					retriedBlocked = true;
			}
		}
	}
	EXPECT_TRUE(retriedBlocked);
}

TEST(FlowPlannerTest, PrefersCityHallOverCastleWhenBothAffordable)
{
	Start st;
	st.day = 11;
	st.ground.size = {10, 10, 1};
	const size_t n = 10 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.purse[Res::Gold] = 6115;

	TownSpec town;
	town.id = 1;
	town.held = true;
	town.tile = {5, 5, 0};

	BuildingSpec citadel;
	citadel.id = 8;
	citadel.built = true;
	citadel.fort = 50;
	town.buildings.push_back(citadel);

	BuildingSpec castle;
	castle.id = 9;
	castle.fort = 100;
	castle.cost[Res::Gold] = 5000;
	town.buildings.push_back(castle);

	BuildingSpec cityHall;
	cityHall.id = 12;
	cityHall.daily[Res::Gold] = 1000;
	cityHall.cost[Res::Gold] = 5000;
	town.buildings.push_back(cityHall);

	st.towns.push_back(town);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	int builtIndex = -1;
	for(const Order & o : orders)
	{
		if(const auto * raise = std::get_if<Raise>(&o))
		{
			builtIndex = raise->building;
		}
	}
	EXPECT_EQ(builtIndex, 2);
}

TEST(FlowPlannerTest, BreaksZoneGuardWhenWinIsSafeEvenIfCasualtiesExceedFlatFogValue)
{
	Start st;
	st.day = 30;
	st.ground.size = {12, 12, 1};
	const size_t n = 12 * 12;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec lead;
	lead.id = 1;
	lead.tile = {3, 3, 0};
	lead.daily = 1500;
	lead.might = 1.0;
	lead.army = Army(60000);
	st.heroes.push_back(lead);

	PlaceSpec zoneGuard;
	zoneGuard.id = 500;
	zoneGuard.kind = "monster";
	zoneGuard.tile = {5, 3, 0};
	zoneGuard.seen = true;
	zoneGuard.zone = true;
	zoneGuard.guard = 10000;
	st.places.push_back(zoneGuard);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool attacksZoneGuard = false;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(const PlaceSpec * p = atlas.place(leg->to))
			{
				if(p->id == 500)
					attacksZoneGuard = true;
			}
		}
	}
	EXPECT_TRUE(attacksZoneGuard);
}

TEST(FlowPlannerTest, SellsSurplusResourcesAtMarketWhenGoldShortForLevyOrBuild)
{
	Start st;
	st.day = 25;
	st.ground.size = {8, 8, 1};
	const size_t n = 8 * 8;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.purse[Res::Gold] = 100;
	st.purse[Res::Wood] = 80;
	st.purse[Res::Gems] = 60;
	st.rules.sale[Res::Wood] = 50;
	st.rules.sale[Res::Gems] = 100;

	TownSpec town;
	town.id = 1;
	town.held = true;
	town.tile = {3, 3, 0};

	BuildingSpec market;
	market.id = 14;
	market.built = true;
	market.market = true;
	town.buildings.push_back(market);

	BuildingSpec cityHall;
	cityHall.id = 12;
	cityHall.daily[Res::Gold] = 1000;
	cityHall.cost[Res::Gold] = 5000;
	cityHall.cost[Res::Wood] = 20;
	cityHall.cost[Res::Gems] = 10;
	town.buildings.push_back(cityHall);

	st.towns.push_back(town);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	int64_t soldWood = 0;
	int64_t soldGems = 0;
	for(const Order & o : orders)
	{
		if(const auto * sell = std::get_if<Sell>(&o))
		{
			if(sell->resource == Res::Wood)
				soldWood += sell->amount;
			if(sell->resource == Res::Gems)
				soldGems += sell->amount;
		}
	}
	EXPECT_GT(soldWood, 0);
	EXPECT_LE(soldWood, 60);
	EXPECT_LE(soldGems, 50);
	EXPECT_GE(soldWood * 50 + soldGems * 100, 4900);
}

TEST(FlowPlannerTest, CarriesLargeReinforcementToStrongLeadHero)
{
	Start st;
	st.day = 25;
	st.ground.size = {12, 8, 1};
	const size_t n = 12 * 8;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.ground.seen[static_cast<size_t>(4 * 12 + 11)] = 0;

	HeroSpec lead;
	lead.id = 1;
	lead.tile = {3, 4, 0};
	lead.daily = 1500;
	lead.might = 1.4;
	lead.army = Army(60000);
	st.heroes.push_back(lead);

	HeroSpec courier;
	courier.id = 2;
	courier.tile = {5, 4, 0};
	courier.daily = 1500;
	courier.might = 1.0;
	courier.army.troops[0] = Troop{1, 10000};
	courier.army.troops[1] = Troop{2, 200};
	st.heroes.push_back(courier);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool carried = false;
	for(const Order & o : orders)
	{
		if(const auto * c = std::get_if<Carry>(&o))
		{
			if(c->captain == 1 && c->with == 0)
				carried = true;
		}
	}
	EXPECT_TRUE(carried);
}

TEST(FlowPlannerTest, PerHeroFeasiblePlaceSelectionDoesNotEvictSafeNearbyTarget)
{
	Start st;
	st.day = 20;
	st.ground.size = {20, 12, 1};
	const size_t n = 20 * 12;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {2, 2, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(5000);
	st.heroes.push_back(hero);

	for(int i = 0; i < 6; ++i)
	{
		PlaceSpec strong;
		strong.id = 100 + i;
		strong.tile = {14 + (i % 5), 8 + (i / 5), 0};
		strong.seen = true;
		strong.zone = true;
		strong.guard = 50000;
		strong.gift.once[Res::Gold] = 5000;
		st.places.push_back(strong);
	}

	PlaceSpec safe;
	safe.id = 200;
	safe.tile = {4, 2, 0};
	safe.seen = true;
	safe.guard = 0;
	safe.gift.once[Res::Gold] = 500;
	st.places.push_back(safe);

	Atlas atlas(st);
	FlowOptions opts;
	opts.maxTargets = 4;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool tookSafe = false;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && atlas.node(leg->to).tile == safe.tile)
				tookSafe = true;
		}
	}
	EXPECT_TRUE(tookSafe);
}

TEST(FlowPlannerTest, PrefersHigherGuardExperienceForLeadHero)
{
	Start st;
	st.day = 20;
	st.ground.size = {14, 10, 1};
	const size_t n = 14 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {7, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(50000);
	st.heroes.push_back(hero);

	PlaceSpec lowXp;
	lowXp.id = 10;
	lowXp.tile = {4, 5, 0};
	lowXp.seen = true;
	lowXp.guard = 5000;
	lowXp.guardExperience = 100;
	lowXp.gift.once[Res::Gold] = 500;
	st.places.push_back(lowXp);

	PlaceSpec highXp;
	highXp.id = 11;
	highXp.tile = {10, 5, 0};
	highXp.seen = true;
	highXp.guard = 5000;
	highXp.guardExperience = 3000;
	highXp.gift.once[Res::Gold] = 500;
	st.places.push_back(highXp);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool tookHighXp = false;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && atlas.node(leg->to).tile == highXp.tile)
				tookHighXp = true;
		}
	}
	EXPECT_TRUE(tookHighXp);
}

TEST(FlowPlannerTest, ActiveTargetInertiaKeepsHeroOnSameDayRoute)
{
	Start st;
	st.day = 1;
	st.ground.size = {14, 14, 1};
	const size_t n = 14 * 14;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {0, 0, 0};
	hero.daily = 2000;
	hero.might = 1.0;
	hero.army = Army(10000);
	st.heroes.push_back(hero);

	PlaceSpec placeA;
	placeA.id = 10;
	placeA.tile = {6, 0, 0};
	placeA.seen = true;
	placeA.gift.once[Res::Gold] = 1000;
	st.places.push_back(placeA);

	PlaceSpec placeB;
	placeB.id = 11;
	placeB.tile = {0, 6, 0};
	placeB.seen = true;
	placeB.gift.once[Res::Gold] = 950;
	st.places.push_back(placeB);

	class InertiaGame : public Game
	{
	public:
		explicit InertiaGame(Start & state) : st_(state) {}
		std::vector<Tile> moves;
		int roundCount = 0;

		Tile mapSize() const override { return {16, 16, 1}; }
		TileView tile(Tile) const override { return {}; }
		int day() const override { return st_.day; }
		Resources purse() const override { return st_.purse; }
		Resources salePrices() const override { return {}; }
		std::vector<Hero> heroes() const override { return {}; }
		std::vector<Town> towns() const override { return {}; }
		std::vector<Prize> prizes() const override { return {}; }
		std::vector<Guard> guards() const override { return {}; }
		std::vector<Dwelling> dwellings() const override { return {}; }
		std::optional<double> daysTo(ObjectId, Tile) const override { return 0.5; }
		MoveResult moveToward(ObjectId, Tile t) override
		{
			moves.push_back(t);
			++roundCount;
			if(roundCount == 1)
			{
				st_.places[1].gift.once[Res::Gold] = 1100;
				return MoveResult::OnTheWay;
			}
			return MoveResult::Arrived;
		}
		bool build(ObjectId, int) override { return false; }
		int recruit(ObjectId, int, int) override { return 0; }
		int upgrade(ObjectId, ObjectId, int) override { return 0; }
		bool hire(ObjectId) override { return false; }
		bool sell(Res, int64_t) override { return false; }
		bool buy(Res, int64_t) override { return false; }
		bool takeGarrison(ObjectId, ObjectId) override { return false; }
		bool leaveGarrison(ObjectId, ObjectId) override { return false; }
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override { return false; }
		MoveResult carry(ObjectId, ObjectId) override { return MoveResult::Stuck; }
		bool buySpellbook(ObjectId) override { return false; }
		bool buyWarMachine(ObjectId, const std::string &) override { return false; }
		bool buyArtifact(ObjectId, ObjectId, const std::string &) override { return false; }
		bool cast(ObjectId, const std::string &, Tile) override { return false; }

	private:
		Start & st_;
	};

	InertiaGame game(st);
	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	planner.takeTurn(game);
	ASSERT_EQ(game.moves.size(), 1u);
	EXPECT_EQ(game.moves[0], placeA.tile);

	const auto sameDayOrders = planner.planDayWithAtlas(st, Atlas(st));
	bool stayedOnA = false;
	for(const Order & o : sameDayOrders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && Atlas(st).node(leg->to).tile == placeA.tile)
				stayedOnA = true;
		}
	}
	EXPECT_TRUE(stayedOnA);

	st.day = 2;
	const auto day2Orders = planner.planDayWithAtlas(st, Atlas(st));
	bool choseB = false;
	for(const Order & o : day2Orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && Atlas(st).node(leg->to).tile == placeB.tile)
				choseB = true;
		}
	}
	EXPECT_TRUE(choseB);
}

TEST(FlowPlannerTest, SkipsFullySeenNonFrontierLookoutsAndPrefersFogFrontier)
{
	Start st;
	st.day = 5;
	st.ground.size = {28, 10, 1};
	const size_t n = 28 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	for(int x = 20; x < 28; ++x)
	{
		for(int y = 0; y < 10; ++y)
			st.ground.seen[static_cast<size_t>(y * 28 + x)] = 0;
	}

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {10, 5, 0};
	hero.daily = 2000;
	hero.might = 1.0;
	hero.army = Army(5000);
	st.heroes.push_back(hero);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool choseFrontierOrFog = false;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode)
			{
				const NodeInfo & info = atlas.node(leg->to);
				EXPECT_TRUE(info.frontier || info.unseen > 0);
				if(info.frontier || info.fog || info.unseen > 0)
					choseFrontierOrFog = true;
			}
		}
	}
	EXPECT_TRUE(choseFrontierOrFog);
}

TEST(FlowPlannerTest, StuckCarryBlocksPairWithoutPoisoningOriginTile)
{
	Start st;
	st.day = 1;
	st.ground.size = {10, 10, 1};
	const size_t n = 10 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec lead;
	lead.id = 10;
	lead.tile = {3, 3, 0};
	lead.daily = 2000;
	lead.might = 2.0;
	lead.army = Army(5000);
	st.heroes.push_back(lead);

	HeroSpec scout;
	scout.id = 20;
	scout.tile = {4, 3, 0};
	scout.daily = 2000;
	scout.might = 1.0;
	scout.army.troops[0] = Troop{1, 2000};
	scout.army.troops[1] = Troop{2, 50};
	st.heroes.push_back(scout);

	PlaceSpec originPrize;
	originPrize.id = 99;
	originPrize.tile = {0, 0, 0};
	originPrize.seen = true;
	originPrize.gift.once[Res::Gold] = 500;
	st.places.push_back(originPrize);

	class StuckCarryGame : public Game
	{
	public:
		explicit StuckCarryGame(const Start & state) : st_(state) {}
		int carryCalls = 0;

		Tile mapSize() const override { return {10, 10, 1}; }
		TileView tile(Tile) const override { return {}; }
		int day() const override { return st_.day; }
		Resources purse() const override { return st_.purse; }
		Resources salePrices() const override { return {}; }
		std::vector<Hero> heroes() const override { return {}; }
		std::vector<Town> towns() const override { return {}; }
		std::vector<Prize> prizes() const override { return {}; }
		std::vector<Guard> guards() const override { return {}; }
		std::vector<Dwelling> dwellings() const override { return {}; }
		std::optional<double> daysTo(ObjectId, Tile) const override { return 0.5; }
		MoveResult moveToward(ObjectId, Tile) override { return MoveResult::OnTheWay; }
		bool build(ObjectId, int) override { return false; }
		int recruit(ObjectId, int, int) override { return 0; }
		int upgrade(ObjectId, ObjectId, int) override { return 0; }
		bool hire(ObjectId) override { return false; }
		bool sell(Res, int64_t) override { return false; }
		bool buy(Res, int64_t) override { return false; }
		bool takeGarrison(ObjectId, ObjectId) override { return false; }
		bool leaveGarrison(ObjectId, ObjectId) override { return false; }
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override { return false; }
		MoveResult carry(ObjectId, ObjectId) override
		{
			++carryCalls;
			return MoveResult::Stuck;
		}
		bool buySpellbook(ObjectId) override { return false; }
		bool buyWarMachine(ObjectId, const std::string &) override { return false; }
		bool buyArtifact(ObjectId, ObjectId, const std::string &) override { return false; }
		bool cast(ObjectId, const std::string &, Tile) override { return false; }

	private:
		const Start & st_;
	};

	StuckCarryGame game(st);
	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	planner.takeTurn(game);
	ASSERT_EQ(game.carryCalls, 1);

	st.day = 2;
	const auto day2Orders = planner.planDayWithAtlas(st, Atlas(st));
	bool retriedCarry = false;
	bool keptOriginPrize = false;
	const Atlas atlas(st);
	for(const Order & o : day2Orders)
	{
		if(std::holds_alternative<Carry>(o))
			retriedCarry = true;
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && atlas.node(leg->to).tile == Tile{0, 0, 0})
				keptOriginPrize = true;
		}
	}
	EXPECT_FALSE(retriedCarry);
	EXPECT_TRUE(keptOriginPrize);

	st.day = 8;
	const auto week2Orders = planner.planDayWithAtlas(st, atlas);
	bool carryAvailableWeek2 = false;
	for(const Order & o : week2Orders)
	{
		if(std::holds_alternative<Carry>(o))
			carryAvailableWeek2 = true;
	}
	EXPECT_TRUE(carryAvailableWeek2);
}

TEST(FlowPlannerTest, StuckTilesClearedOnWeekRollover)
{
	Start st;
	st.day = 1;
	st.ground.size = {10, 10, 1};
	const size_t n = 10 * 10;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec hero;
	hero.id = 10;
	hero.tile = {3, 3, 0};
	hero.daily = 2000;
	hero.might = 1.0;
	hero.army = Army(5000);
	st.heroes.push_back(hero);

	PlaceSpec prize;
	prize.id = 77;
	prize.tile = {5, 3, 0};
	prize.seen = true;
	prize.gift.once[Res::Gold] = 1500;
	st.places.push_back(prize);

	class StuckTileGame : public Game
	{
	public:
		explicit StuckTileGame(const Start & state) : st_(state) {}
		int moveCalls = 0;

		Tile mapSize() const override { return {10, 10, 1}; }
		TileView tile(Tile) const override { return {}; }
		int day() const override { return st_.day; }
		Resources purse() const override { return st_.purse; }
		Resources salePrices() const override { return {}; }
		std::vector<Hero> heroes() const override { return {}; }
		std::vector<Town> towns() const override { return {}; }
		std::vector<Prize> prizes() const override { return {}; }
		std::vector<Guard> guards() const override { return {}; }
		std::vector<Dwelling> dwellings() const override { return {}; }
		std::optional<double> daysTo(ObjectId, Tile) const override { return 0.5; }
		MoveResult moveToward(ObjectId, Tile) override
		{
			++moveCalls;
			return MoveResult::Stuck;
		}
		bool build(ObjectId, int) override { return false; }
		int recruit(ObjectId, int, int) override { return 0; }
		int upgrade(ObjectId, ObjectId, int) override { return 0; }
		bool hire(ObjectId) override { return false; }
		bool sell(Res, int64_t) override { return false; }
		bool buy(Res, int64_t) override { return false; }
		bool takeGarrison(ObjectId, ObjectId) override { return false; }
		bool leaveGarrison(ObjectId, ObjectId) override { return false; }
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override { return false; }
		MoveResult carry(ObjectId, ObjectId) override { return MoveResult::Stuck; }
		bool buySpellbook(ObjectId) override { return false; }
		bool buyWarMachine(ObjectId, const std::string &) override { return false; }
		bool buyArtifact(ObjectId, ObjectId, const std::string &) override { return false; }
		bool cast(ObjectId, const std::string &, Tile) override { return false; }

	private:
		const Start & st_;
	};

	StuckTileGame game(st);
	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const Atlas atlas(st);
	planner.takeTurn(game);
	ASSERT_EQ(game.moveCalls, 1);

	st.day = 2;
	const auto day2Orders = planner.planDayWithAtlas(st, atlas);
	bool retriedDay2 = false;
	for(const Order & o : day2Orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && atlas.node(leg->to).tile == Tile{5, 3, 0})
				retriedDay2 = true;
		}
	}
	EXPECT_FALSE(retriedDay2);

	st.day = 8;
	const auto week2Orders = planner.planDayWithAtlas(st, atlas);
	bool retriedWeek2 = false;
	for(const Order & o : week2Orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && atlas.node(leg->to).tile == Tile{5, 3, 0})
				retriedWeek2 = true;
		}
	}
	EXPECT_TRUE(retriedWeek2);
}

TEST(FlowPlannerTest, PicksReachableLookoutWhenUnreachableLookoutsAreCloser)
{
	Start st;
	st.day = 1;
	st.rules.sight = 2;
	st.ground.size = {40, 20, 1};
	const size_t n = 40 * 20;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 0);
	st.ground.sides.assign(n, 0xFF);

	for(int y = 0; y < 20; ++y)
		st.ground.step[static_cast<size_t>(y) * 40 + 4] = 0;
	for(int x = 0; x < 4; ++x)
	{
		for(int y = 0; y < 20; ++y)
			st.ground.step[static_cast<size_t>(y) * 40 + x] = 0;
	}
	for(int y = 0; y < 12; ++y)
	{
		for(int x = 5; x < 10; ++x)
			st.ground.seen[static_cast<size_t>(y) * 40 + x] = 1;
	}

	HeroSpec hero;
	hero.id = 10;
	hero.tile = {6, 2, 0};
	hero.daily = 2000;
	hero.might = 1.0;
	hero.army = Army(5000);
	st.heroes.push_back(hero);

	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const Atlas atlas(st);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool foundExploreLeg = false;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->to != NoNode && atlas.node(leg->to).kind == NodeKind::Lookout)
				foundExploreLeg = true;
		}
	}
	EXPECT_TRUE(foundExploreLeg);
}

TEST(FlowPlannerTest, BuysMissingResourceAtMarketWhenGoldCoversBuildAndPurchase)
{
	Start st;
	st.day = 20;
	st.rules.sale[Res::Wood] = 50;
	st.rules.sale[Res::Ore] = 50;
	st.rules.price[Res::Wood] = 500;
	st.rules.price[Res::Ore] = 500;
	st.purse[Res::Gold] = 25000;
	st.purse[Res::Wood] = 10;
	st.purse[Res::Ore] = 2;

	TownSpec town;
	town.id = 1;
	town.tile = {2, 2, 0};
	town.held = true;
	town.builtToday = false;

	BuildingSpec market;
	market.id = 10;
	market.built = true;
	market.market = true;
	town.buildings.push_back(market);

	BuildingSpec capitol;
	capitol.id = 20;
	capitol.built = false;
	capitol.cost[Res::Gold] = 10000;
	capitol.cost[Res::Ore] = 10;
	capitol.daily[Res::Gold] = 4000;
	town.buildings.push_back(capitol);

	st.towns.push_back(town);
	st.ground.size = {6, 6, 1};
	st.ground.step.assign(36, 100);
	st.ground.road.assign(36, 100);
	st.ground.seen.assign(36, 1);
	st.ground.sides.assign(36, 0xFF);

	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const Atlas atlas(st);
	const auto orders = planner.planDayWithAtlas(st, atlas);

	int64_t boughtOre = 0;
	bool raisedCapitol = false;
	for(const Order & o : orders)
	{
		if(const auto * b = std::get_if<Buy>(&o))
		{
			if(b->resource == Res::Ore)
				boughtOre += b->amount;
		}
		if(const auto * r = std::get_if<Raise>(&o))
		{
			if(r->building == 1)
				raisedCapitol = true;
		}
	}
	EXPECT_EQ(boughtOre, 8);
	EXPECT_TRUE(raisedCapitol);
}

TEST(FlowPlannerTest, HiresBeyondFourHeroesWithMultipleHeldTowns)
{
	Start st;
	st.day = 25;
	st.rules.hireCost[Res::Gold] = 2500;
	st.rules.heroCap = 8;
	st.purse[Res::Gold] = 10000;
	st.ground.size = {10, 10, 1};
	st.ground.step.assign(100, 100);
	st.ground.road.assign(100, 100);
	st.ground.seen.assign(100, 1);
	st.ground.sides.assign(100, 0xFF);

	for(int i = 0; i < 4; ++i)
	{
		HeroSpec h;
		h.id = 100 + i;
		h.tile = {i, 0, 0};
		h.daily = 1500;
		h.army = Army(2000);
		st.heroes.push_back(h);
	}
	for(int t = 0; t < 2; ++t)
	{
		TownSpec town;
		town.id = t + 1;
		town.tile = {t * 5, 5, 0};
		town.held = true;
		town.builtToday = true;
		town.tavernEmpty = false;
		st.towns.push_back(town);
	}

	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const Atlas atlas(st);
	const auto orders = planner.planDayWithAtlas(st, atlas);

	int callCount = 0;
	for(const Order & o : orders)
	{
		if(std::get_if<Call>(&o))
			++callCount;
	}
	EXPECT_EQ(callCount, 1);
}

TEST(FlowPlannerTest, DoesNotHireUnprofitableHeroWhenHoldingOneTown)
{
	Start st;
	st.day = 7;
	st.rules.hireCost[Res::Gold] = 2500;
	st.rules.heroCap = 8;
	st.purse[Res::Gold] = 10000;
	st.ground.size = {10, 10, 1};
	st.ground.step.assign(100, 100);
	st.ground.road.assign(100, 100);
	st.ground.seen.assign(100, 1);
	st.ground.sides.assign(100, 0xFF);

	for(int i = 0; i < 3; ++i)
	{
		HeroSpec h;
		h.id = 200 + i;
		h.tile = {i, 0, 0};
		h.daily = 1500;
		h.army = Army(2000);
		st.heroes.push_back(h);
	}
	TownSpec town;
	town.id = 1;
	town.tile = {0, 5, 0};
	town.held = true;
	town.builtToday = true;
	town.tavernEmpty = false;
	st.towns.push_back(town);

	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const Atlas atlas(st);
	const auto orders = planner.planDayWithAtlas(st, atlas);

	int callCount = 0;
	for(const Order & o : orders)
	{
		if(std::get_if<Call>(&o))
			++callCount;
	}
	EXPECT_EQ(callCount, 0);
}

TEST(FlowPlannerTest, HiresFourthHeroWithOneTownAndCapitolIncome)
{
	Start st;
	st.day = 20;
	st.rules.hireCost[Res::Gold] = 2500;
	st.rules.heroCap = 8;
	st.purse[Res::Gold] = 15000;
	st.ground.size = {10, 10, 1};
	st.ground.step.assign(100, 100);
	st.ground.road.assign(100, 100);
	st.ground.seen.assign(100, 1);
	st.ground.sides.assign(100, 0xFF);

	for(int i = 0; i < 3; ++i)
	{
		HeroSpec h;
		h.id = 200 + i;
		h.tile = {i, 0, 0};
		h.daily = 1500;
		h.army = Army(2000);
		st.heroes.push_back(h);
	}
	TownSpec town;
	town.id = 1;
	town.tile = {0, 5, 0};
	town.held = true;
	town.builtToday = true;
	town.tavernEmpty = false;
	BuildingSpec capitol;
	capitol.id = 13;
	capitol.name = "Capitol";
	capitol.built = true;
	capitol.daily[Res::Gold] = 4000;
	town.buildings.push_back(capitol);
	st.towns.push_back(town);

	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const Atlas atlas(st);
	const auto orders = planner.planDayWithAtlas(st, atlas);

	int callCount = 0;
	for(const Order & o : orders)
	{
		if(std::get_if<Call>(&o))
			++callCount;
	}
	EXPECT_EQ(callCount, 1);
}

TEST(FlowPlannerTest, KeepsExperiencedHeroAsLeadAndCarryReceiverOverFreshLevelOneCourier)
{
	Start st;
	st.day = 18;
	st.purse[Res::Gold] = 2000;
	st.ground.size = {10, 10, 1};
	st.ground.step.assign(100, 100);
	st.ground.road.assign(100, 100);
	st.ground.seen.assign(100, 1);
	st.ground.sides.assign(100, 0xFF);

	HeroSpec mainHero;
	mainHero.id = 401;
	mainHero.tile = {5, 5, 0};
	mainHero.daily = 1500;
	mainHero.level = 5;
	mainHero.might = 1.2;
	mainHero.army = Army(6000);
	st.heroes.push_back(mainHero);

	HeroSpec courier;
	courier.id = 402;
	courier.tile = {4, 5, 0};
	courier.daily = 1500;
	courier.level = 1;
	courier.might = 1.0;
	courier.army.troops[0] = Troop{1, 11800};
	courier.army.troops[1] = Troop{2, 200};
	st.heroes.push_back(courier);

	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const Atlas atlas(st);
	const auto orders = planner.planDayWithAtlas(st, atlas);

	bool carriedToMain = false;
	for(const Order & o : orders)
	{
		if(const auto * c = std::get_if<Carry>(&o))
		{
			if(c->captain == 1 && c->with == 0)
				carriedToMain = true;
		}
	}
	EXPECT_TRUE(carriedToMain);
}

TEST(FlowPlannerTest, TownGarrisonPickupUsesKitAndStuckEnlistDoesNotPoisonTownTile)
{
	Start st;
	st.day = 36;
	st.ground.size = {10, 10, 1};
	st.ground.step.assign(100, 100);
	st.ground.road.assign(100, 100);
	st.ground.seen.assign(100, 1);
	st.ground.sides.assign(100, 0xFF);

	TownSpec town;
	town.id = 4601;
	town.tile = {5, 5, 0};
	town.held = true;
	town.garrison = Army(25000);
	st.towns.push_back(town);

	HeroSpec fullHero;
	fullHero.id = 7856;
	fullHero.tile = {5, 5, 0};
	fullHero.daily = 1500;
	fullHero.army = Army(5000);
	st.heroes.push_back(fullHero);

	HeroSpec helper;
	helper.id = 7783;
	helper.tile = {4, 5, 0};
	helper.daily = 1500;
	helper.army = Army(2000);
	st.heroes.push_back(helper);

	Atlas atlas(st);
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool usedKit = false;
	bool usedStation = false;
	for(const Order & o : orders)
	{
		if(const auto * k = std::get_if<Kit>(&o))
		{
			if(k->captain == 0 && k->seat == 0 && k->fullMobilize)
				usedKit = true;
		}
		if(std::get_if<Station>(&o))
			usedStation = true;
	}
	EXPECT_TRUE(usedKit);
	EXPECT_FALSE(usedStation);

	class StuckEnlistGame : public Game
	{
	public:
		explicit StuckEnlistGame(const Start & state) : st_(state) {}
		int kitCalls = 0;

		Tile mapSize() const override { return {10, 10, 1}; }
		TileView tile(Tile) const override { return {}; }
		int day() const override { return st_.day; }
		Resources purse() const override { return st_.purse; }
		Resources salePrices() const override { return {}; }
		std::vector<Hero> heroes() const override { return {}; }
		std::vector<Town> towns() const override { return {}; }
		std::vector<Prize> prizes() const override { return {}; }
		std::vector<Guard> guards() const override { return {}; }
		std::vector<Dwelling> dwellings() const override { return {}; }
		std::optional<double> daysTo(ObjectId, Tile) const override { return 0.5; }
		MoveResult moveToward(ObjectId, Tile) override { return MoveResult::OnTheWay; }
		bool build(ObjectId, int) override { return false; }
		int recruit(ObjectId, int, int) override { return 0; }
		int upgrade(ObjectId, ObjectId, int) override { return 0; }
		bool hire(ObjectId) override { return false; }
		bool sell(Res, int64_t) override { return false; }
		bool buy(Res, int64_t) override { return false; }
		bool takeGarrison(ObjectId, ObjectId) override { return false; }
		bool leaveGarrison(ObjectId, ObjectId) override { return false; }
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override
		{
			++kitCalls;
			return false;
		}
		MoveResult carry(ObjectId, ObjectId) override { return MoveResult::Stuck; }
		bool buySpellbook(ObjectId) override { return false; }
		bool buyWarMachine(ObjectId, const std::string &) override { return false; }
		bool buyArtifact(ObjectId, ObjectId, const std::string &) override { return false; }
		bool cast(ObjectId, const std::string &, Tile) override { return false; }

	private:
		const Start & st_;
	};

	StuckEnlistGame game(st);
	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner turnPlanner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	turnPlanner.takeTurn(game);
	EXPECT_EQ(game.kitCalls, 1);

	st.day = 37;
	st.heroes[0].tile = {2, 2, 0};
	const Atlas nextAtlas(st);
	const auto nextOrders = turnPlanner.planDayWithAtlas(st, nextAtlas);
	bool helperTargetsTown = false;
	for(const Order & o : nextOrders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(leg->captain == 1 && nextAtlas.node(leg->to).tile == town.tile)
				helperTargetsTown = true;
		}
	}
	EXPECT_TRUE(helperTargetsTown);
}

TEST(FlowPlannerTest, EnlistedTodayStopsSameDaySpinAndAllowsMultipleTownCarriers)
{
	Start st;
	st.day = 25;
	st.ground.size = {12, 12, 1};
	st.ground.step.assign(144, 100);
	st.ground.road.assign(144, 100);
	st.ground.seen.assign(144, 1);
	st.ground.sides.assign(144, 0xFF);

	TownSpec town1;
	town1.id = 101;
	town1.tile = {2, 2, 0};
	town1.held = true;
	town1.garrison = Army(20000);
	st.towns.push_back(town1);

	TownSpec town2;
	town2.id = 102;
	town2.tile = {8, 2, 0};
	town2.held = true;
	town2.garrison = Army(20000);
	st.towns.push_back(town2);

	HeroSpec lead;
	lead.id = 1;
	lead.tile = {5, 6, 0};
	lead.daily = 1500;
	lead.level = 6;
	lead.might = 1.5;
	lead.army = Army(12000);
	st.heroes.push_back(lead);

	PlaceSpec leadPrize;
	leadPrize.id = 201;
	leadPrize.tile = {5, 7, 0};
	leadPrize.owner = Owner::None;
	leadPrize.gift.once[Res::Gold] = 100000;
	st.places.push_back(leadPrize);

	HeroSpec c1;
	c1.id = 2;
	c1.tile = {2, 2, 0};
	c1.daily = 1500;
	c1.might = 1.0;
	c1.army.troops[0] = Troop{1, 10000};
	c1.army.troops[1] = Troop{2, 200};
	st.heroes.push_back(c1);

	HeroSpec c2;
	c2.id = 3;
	c2.tile = {8, 2, 0};
	c2.daily = 1500;
	c2.might = 1.0;
	c2.army.troops[0] = Troop{1, 10000};
	c2.army.troops[1] = Troop{2, 200};
	st.heroes.push_back(c2);

	class EnlistOnceGame : public Game
	{
	public:
		explicit EnlistOnceGame(const Start & state) : st_(state) {}
		int kitCalls = 0;

		Tile mapSize() const override { return {12, 12, 1}; }
		TileView tile(Tile) const override { return {}; }
		int day() const override { return st_.day; }
		Resources purse() const override { return st_.purse; }
		Resources salePrices() const override { return {}; }
		std::vector<Hero> heroes() const override { return {}; }
		std::vector<Town> towns() const override { return {}; }
		std::vector<Prize> prizes() const override { return {}; }
		std::vector<Guard> guards() const override { return {}; }
		std::vector<Dwelling> dwellings() const override { return {}; }
		std::optional<double> daysTo(ObjectId, Tile) const override { return 0.5; }
		MoveResult moveToward(ObjectId, Tile) override { return MoveResult::OnTheWay; }
		bool build(ObjectId, int) override { return false; }
		int recruit(ObjectId, int, int) override { return 0; }
		int upgrade(ObjectId, ObjectId, int) override { return 0; }
		bool hire(ObjectId) override { return false; }
		bool sell(Res, int64_t) override { return false; }
		bool buy(Res, int64_t) override { return false; }
		bool takeGarrison(ObjectId, ObjectId) override { return false; }
		bool leaveGarrison(ObjectId, ObjectId) override { return false; }
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override
		{
			++kitCalls;
			return true;
		}
		MoveResult carry(ObjectId, ObjectId) override { return MoveResult::OnTheWay; }
		bool buySpellbook(ObjectId) override { return false; }
		bool buyWarMachine(ObjectId, const std::string &) override { return false; }
		bool buyArtifact(ObjectId, ObjectId, const std::string &) override { return false; }
		bool cast(ObjectId, const std::string &, Tile) override { return false; }

	private:
		const Start & st_;
	};

	EnlistOnceGame game(st);
	FlowOptions opts;
	opts.rounds = 1;
	FlowPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	planner.takeTurn(game);
	EXPECT_EQ(game.kitCalls, 2) << planner.lastDiagnostics().signature();

	const Atlas sameDayAtlas(st);
	const auto sameDayOrders = planner.planDayWithAtlas(st, sameDayAtlas);
	int kitCountSameDay = 0;
	for(const Order & o : sameDayOrders)
	{
		if(std::get_if<Kit>(&o))
			++kitCountSameDay;
	}
	EXPECT_EQ(kitCountSameDay, 0) << planner.lastDiagnostics().signature();

	st.towns[0].garrison = Army();
	st.towns[1].garrison = Army();
	const Atlas carryAtlas(st);
	const auto carryOrders = planner.planDayWithAtlas(st, carryAtlas);
	int carryTargets = 0;
	for(const Order & o : carryOrders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(carryAtlas.node(leg->to).tile == lead.tile && (leg->captain == 1 || leg->captain == 2))
				++carryTargets;
		}
		else if(const auto * carry = std::get_if<Carry>(&o))
		{
			if(carry->with == 0 && (carry->captain == 1 || carry->captain == 2))
				++carryTargets;
		}
	}
	EXPECT_EQ(carryTargets, 2) << planner.lastDiagnostics().signature();

	st.day = 26;
	st.towns[0].garrison = Army(20000);
	st.towns[1].garrison = Army(20000);
	const Atlas nextDayAtlas(st);
	const auto nextDayOrders = planner.planDayWithAtlas(st, nextDayAtlas);
	int kitCountNextDay = 0;
	for(const Order & o : nextDayOrders)
	{
		if(std::get_if<Kit>(&o))
			++kitCountNextDay;
	}
	EXPECT_EQ(kitCountNextDay, 2) << planner.lastDiagnostics().signature();
}

TEST(FlowPlannerTest, PrefersHighTierUnownedDwellingOverWeakDwellingAndGoldPile)
{
	Start st;
	st.day = 15;
	st.ground.size = {12, 12, 1};
	st.ground.step.assign(144, 100);
	st.ground.road.assign(144, 100);
	st.ground.seen.assign(144, 1);
	st.ground.sides.assign(144, 0xFF);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {5, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(10000);
	st.heroes.push_back(hero);

	PlaceSpec weakDwelling;
	weakDwelling.id = 10;
	weakDwelling.kind = "dwelling";
	weakDwelling.tile = {3, 5, 0};
	weakDwelling.owner = Owner::None;
	weakDwelling.renewal = Renewal::Weekly;
	Units weakUnit;
	weakUnit.available = 14;
	weakUnit.growth = 14;
	weakUnit.unitStrength = 80;
	weakUnit.unitCost[Res::Gold] = 60;
	weakDwelling.gift.units.push_back(weakUnit);
	st.places.push_back(weakDwelling);

	PlaceSpec goldPile;
	goldPile.id = 11;
	goldPile.kind = "pile";
	goldPile.tile = {5, 3, 0};
	goldPile.owner = Owner::None;
	goldPile.gift.once[Res::Gold] = 1500;
	st.places.push_back(goldPile);

	PlaceSpec highDwelling;
	highDwelling.id = 12;
	highDwelling.kind = "dwelling";
	highDwelling.tile = {7, 5, 0};
	highDwelling.owner = Owner::None;
	highDwelling.renewal = Renewal::Weekly;
	Units highUnit;
	highUnit.available = 1;
	highUnit.growth = 1;
	highUnit.unitStrength = 8776;
	highUnit.unitCost[Res::Gold] = 5000;
	highDwelling.gift.units.push_back(highUnit);
	st.places.push_back(highDwelling);

	const Atlas atlas(st);
	FlowPlanner planner(nullptr, std::make_shared<FixedOdds>(0.5));
	const auto orders = planner.planDayWithAtlas(st, atlas);

	bool choseHighDwelling = false;
	for(const Order & o : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
		{
			if(atlas.node(leg->to).tile == highDwelling.tile)
				choseHighDwelling = true;
		}
	}
	EXPECT_TRUE(choseHighDwelling) << planner.lastDiagnostics().signature();
}

}
