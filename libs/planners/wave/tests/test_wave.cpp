#include "vanguard/bridge/stage.h"
#include "vanguard/wave/wave.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <variant>
#include <vector>

namespace vanguard::sim
{

namespace
{

Ground makeOpenGround(int w, int h)
{
	Ground g;
	g.size = Tile{w, h, 1};
	const size_t total = static_cast<size_t>(w * h);
	g.step.assign(total, 100);
	g.road.assign(total, 100);
	g.seen.assign(total, 1);
	g.sides.assign(total, EverySide);
	g.water.assign(total, 0);
	return g;
}

void addVerticalWallWithChoke(Ground & g, int wallX, int chokeY)
{
	for(int y = 0; y < g.size.y; ++y)
	{
		if(y == chokeY)
			continue;
		const Tile t{wallX, y, 0};
		if(g.holds(t))
		{
			const size_t idx = g.index(t);
			g.step[idx] = 0;
			g.sides[idx] = 0;
		}
	}
}

Start makeBaseStart(int w = 36, int h = 24)
{
	Start s;
	s.day = 8;
	s.began = 1;
	s.purse[Res::Gold] = 10000;
	s.purse[Res::Wood] = 15;
	s.purse[Res::Ore] = 15;
	s.purse[Res::Mercury] = 4;
	s.purse[Res::Sulfur] = 4;
	s.purse[Res::Crystal] = 4;
	s.purse[Res::Gems] = 4;
	s.rules.aliveRivals = 1;
	s.rules.heroCap = 8;
	s.rules.bookCost = 500;
	s.rules.hireCost[Res::Gold] = 2500;
	s.rules.hireArmy = 500;
	s.rules.hireMight = 1.05;
	s.rules.hireDaily = 1500;
	s.rules.heads = {10, 50, 200, 500};
	s.rules.speeds = {5, 6, 7, 9};
	s.rules.alignments = {0, 0, 0, 0};
	for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
	{
		const Res r = static_cast<Res>(i);
		if(r == Res::Gold)
			continue;
		const bool basic = (r == Res::Wood || r == Res::Ore);
		s.rules.sale[r] = basic ? 50 : 100;
		s.rules.price[r] = basic ? 375 : 750;
	}
	s.ground = makeOpenGround(w, h);

	TownSpec home;
	home.id = 100;
	home.tile = Tile{2, 2, 0};
	home.held = true;
	home.guild = 1;
	home.spells.push_back(GuildSpell{"magicArrow", 1, true, false});

	BuildingSpec hall;
	hall.id = 10;
	hall.name = "Town Hall";
	hall.built = true;
	hall.daily[Res::Gold] = 1000;
	home.buildings.push_back(hall);

	BuildingSpec fort;
	fort.id = 11;
	fort.name = "Fort";
	fort.built = true;
	fort.fort = 1;
	home.buildings.push_back(fort);

	BuildingSpec dw1;
	dw1.id = 30;
	dw1.name = "Guardhouse";
	dw1.built = true;
	dw1.level = 0;
	dw1.growth = 14;
	dw1.unitStrength = 80;
	dw1.unitCost[Res::Gold] = 60;
	dw1.kind = 0;
	home.buildings.push_back(dw1);
	home.waiting.assign(8, 0);
	s.towns.push_back(home);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = Tile{3, 2, 0};
	join(hero.army, Troop{2, 24000});
	hero.might = 1.25;
	hero.level = 6;
	hero.points = 1600;
	hero.daily = 1600;
	hero.mana = 30;
	hero.manaCap = 30;
	hero.book = true;
	s.heroes.push_back(hero);
	return s;
}

}

TEST(WavePlannerTest, TarjanChokeCondensationAndZoneDagDpBreachesRichPocket)
{
	Start s = makeBaseStart(32, 16);
	addVerticalWallWithChoke(s.ground, 10, 5);
	addVerticalWallWithChoke(s.ground, 20, 5);

	PlaceSpec choke1;
	choke1.id = 201;
	choke1.tile = Tile{10, 5, 0};
	choke1.kind = "monster";
	choke1.seen = true;
	choke1.zone = true;
	choke1.guard = 6000;
	s.places.push_back(choke1);

	PlaceSpec goldMine;
	goldMine.id = 202;
	goldMine.tile = Tile{14, 5, 0};
	goldMine.kind = "mine";
	goldMine.seen = true;
	goldMine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(goldMine);

	PlaceSpec pocketDwelling;
	pocketDwelling.id = 203;
	pocketDwelling.tile = Tile{16, 6, 0};
	pocketDwelling.kind = "dwelling";
	pocketDwelling.seen = true;
	Units u;
	u.available = 4;
	u.growth = 4;
	u.unitStrength = 900;
	u.unitCost[Res::Gold] = 400;
	u.kind = 2;
	pocketDwelling.gift.units.push_back(u);
	s.places.push_back(pocketDwelling);

	PlaceSpec pyrrhicChoke;
	pyrrhicChoke.id = 204;
	pyrrhicChoke.tile = Tile{20, 5, 0};
	pyrrhicChoke.kind = "monster";
	pyrrhicChoke.seen = true;
	pyrrhicChoke.zone = true;
	pyrrhicChoke.guard = 120000;
	s.places.push_back(pyrrhicChoke);

	PlaceSpec farTown;
	farTown.id = 205;
	farTown.tile = Tile{25, 5, 0};
	farTown.kind = "town";
	farTown.owner = Owner::Other;
	farTown.seen = true;
	farTown.guard = 5000;
	farTown.gift.daily[Res::Gold] = 2000;
	s.places.push_back(farTown);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();

	EXPECT_GE(diag.zones.size(), 3u);
	EXPECT_FALSE(diag.zoneDagPlan.zoneSequence.empty());
	ASSERT_FALSE(diag.primaryPlan.steps.empty());

	const Tile targetTile = diag.primaryPlan.steps.front().tile;
	EXPECT_GE(targetTile.x, 10);
	EXPECT_LT(targetTile.x, 20);

	bool hasMoveLeg = false;
	for(const Order & ord : orders)
		if(std::holds_alternative<Leg>(ord))
			hasMoveLeg = true;
	EXPECT_TRUE(hasMoveLeg);
}

TEST(WavePlannerTest, BoundaryOnlyTownRefitForbidsMidZoneSpellbookWalkBackAndTakesTurn1Decapitation)
{
	Start s = makeBaseStart(48, 24);
	s.day = 57;
	s.heroes[0].id = 1768;
	s.heroes[0].tile = Tile{34, 12, 0};
	s.heroes[0].book = false;
	s.heroes[0].level = 13;
	s.heroes[0].might = 1.55;
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{3, 215000});

	PlaceSpec nearbyArtifact;
	nearbyArtifact.id = 301;
	nearbyArtifact.tile = Tile{38, 12, 0};
	nearbyArtifact.kind = "artifact";
	nearbyArtifact.seen = true;
	nearbyArtifact.gift.might = 1.12;
	s.places.push_back(nearbyArtifact);

	PlaceSpec exposedRival;
	exposedRival.id = 302;
	exposedRival.tile = Tile{36, 12, 0};
	exposedRival.kind = "hero";
	exposedRival.owner = Owner::Other;
	exposedRival.seen = true;
	exposedRival.guard = 150000;
	exposedRival.reach = 1600;
	exposedRival.gift.might = 1.45;
	s.places.push_back(exposedRival);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	planner.planDay(s);
	const WaveDiagnostics & diag1 = planner.lastDiagnostics();
	EXPECT_EQ(diag1.chosenAction, WaveActionKind::DecapitateRivalVector);
	ASSERT_FALSE(diag1.primaryPlan.steps.empty());
	EXPECT_EQ(diag1.primaryPlan.steps.back().tile, exposedRival.tile);

	s.places.pop_back();
	FogPin enemyPin;
	enemyPin.tile = Tile{42, 14, 0};
	enemyPin.kind = "town";
	enemyPin.age = 1;
	s.fogPins.push_back(enemyPin);

	WavePlanner planner2([s]() { return s; }, std::make_shared<RatioOdds>());
	planner2.planDay(s);
	const WaveDiagnostics & diag2 = planner2.lastDiagnostics();
	EXPECT_NE(diag2.chosenAction, WaveActionKind::BoundaryTownRefit);
	ASSERT_FALSE(diag2.primaryPlan.steps.empty());
	EXPECT_NE(diag2.primaryPlan.steps.front().tile, s.towns[0].tile);
}

TEST(WavePlannerTest, SpanningTreeCohortWaveRelaysDistantRearGarrisonToFrontierHub)
{
	Start s = makeBaseStart(72, 24);
	s.day = 64;

	s.towns[0].id = 101;
	s.towns[0].tile = Tile{3, 10, 0};
	join(s.towns[0].garrison, Troop{2, 42000});

	TownSpec midHub = s.towns[0];
	midHub.id = 102;
	midHub.tile = Tile{28, 10, 0};
	midHub.garrison = Army{};
	s.towns.push_back(midHub);

	TownSpec frontHub = s.towns[0];
	frontHub.id = 103;
	frontHub.tile = Tile{50, 10, 0};
	frontHub.garrison = Army{};
	s.towns.push_back(frontHub);

	s.heroes[0].tile = Tile{62, 10, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{3, 180000});

	HeroSpec rearCourier;
	rearCourier.id = 2;
	rearCourier.tile = Tile{3, 10, 0};
	join(rearCourier.army, Troop{0, 80});
	rearCourier.points = 1500;
	rearCourier.daily = 1500;
	s.heroes.push_back(rearCourier);

	PlaceSpec enemyTown;
	enemyTown.id = 401;
	enemyTown.tile = Tile{68, 10, 0};
	enemyTown.kind = "town";
	enemyTown.owner = Owner::Other;
	enemyTown.seen = true;
	enemyTown.guard = 35000;
	enemyTown.gift.daily[Res::Gold] = 4000;
	s.places.push_back(enemyTown);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();

	EXPECT_EQ(diag.frontierHubSeat, 2);
	ASSERT_NE(diag.townSpanningParent.find(0), diag.townSpanningParent.end());
	EXPECT_GE(diag.townSpanningParent.at(0), 1);
	EXPECT_FALSE(diag.cohortRelays.empty());

	bool kittedRear = false;
	bool marchedForward = false;
	for(const Order & ord : orders)
	{
		if(const auto * kit = std::get_if<Kit>(&ord))
			if(kit->captain == 1 && kit->seat == 0 && !kit->fullMobilize)
				kittedRear = true;
		if(const auto * leg = std::get_if<Leg>(&ord))
			if(leg->captain == 1)
				marchedForward = true;
	}
	EXPECT_TRUE(kittedRear);
	EXPECT_TRUE(marchedForward);
}

TEST(WavePlannerTest, ZeroHeroUnderThreatReconstitutesAndLastTownNeverMarkedDoomed)
{
	Start s = makeBaseStart(24, 24);
	s.day = 95;
	s.heroes.clear();
	s.purse[Res::Gold] = 8000;
	s.towns[0].waiting[0] = 25;
	join(s.towns[0].garrison, Troop{1, 3000});

	PlaceSpec attacker;
	attacker.id = 501;
	attacker.tile = Tile{6, 2, 0};
	attacker.kind = "hero";
	attacker.owner = Owner::Other;
	attacker.seen = true;
	attacker.guard = 60000;
	attacker.reach = 1600;
	s.places.push_back(attacker);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();

	EXPECT_TRUE(diag.doomedTownIds.empty());
	bool hiredHero = false;
	bool leviedTroops = false;
	for(const Order & ord : orders)
	{
		if(std::holds_alternative<Call>(ord))
			hiredHero = true;
		if(std::holds_alternative<Levy>(ord))
			leviedTroops = true;
	}
	EXPECT_TRUE(hiredHero);
	EXPECT_TRUE(leviedTroops);
}

TEST(WavePlannerTest, TavernBastionFreesPrimaryVectorAndBasicTownPortalChecksNearestSeat)
{
	Start s = makeBaseStart(48, 24);
	s.day = 42;
	s.purse[Res::Gold] = 12000;

	BuildingSpec castle;
	castle.id = 13;
	castle.name = "Castle";
	castle.built = true;
	castle.fort = 3;
	s.towns[0].buildings.push_back(castle);
	s.towns[0].waiting[0] = 40;
	join(s.towns[0].garrison, Troop{2, 13000});

	TownSpec frontHub = s.towns[0];
	frontHub.id = 105;
	frontHub.tile = Tile{38, 10, 0};
	frontHub.waiting.assign(8, 0);
	frontHub.garrison = Army{};
	s.towns.push_back(frontHub);

	s.heroes[0].tile = Tile{40, 10, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{3, 95000});
	s.heroes[0].spells.push_back(KnownSpell{"townPortal", 16, 1});

	PlaceSpec lightRaider;
	lightRaider.id = 601;
	lightRaider.tile = Tile{6, 2, 0};
	lightRaider.kind = "hero";
	lightRaider.owner = Owner::Other;
	lightRaider.seen = true;
	lightRaider.guard = 22000;
	lightRaider.reach = 1500;
	s.places.push_back(lightRaider);

	PlaceSpec enemyTown;
	enemyTown.id = 602;
	enemyTown.tile = Tile{44, 10, 0};
	enemyTown.kind = "town";
	enemyTown.owner = Owner::Other;
	enemyTown.seen = true;
	enemyTown.guard = 20000;
	enemyTown.gift.daily[Res::Gold] = 2000;
	s.places.push_back(enemyTown);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();

	EXPECT_FALSE(orders.empty());
	EXPECT_FALSE(diag.bastionTownIds.empty());
	EXPECT_NE(diag.chosenAction, WaveActionKind::FrontierIntercept);

	s.towns[0].garrison = Army{};
	s.towns[0].tavernEmpty = true;
	s.places[0].guard = 65000;

	WavePlanner plannerBasicTp([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> basicOrders = plannerBasicTp.planDay(s);
	for(const Order & ord : basicOrders)
	{
		if(const auto * cast = std::get_if<Cast>(&ord))
		{
			EXPECT_FALSE(cast->spell == "townPortal" && cast->node == Atlas(s).seatNode(0));
		}
	}
}

TEST(WavePlannerTest, CashflowCoverageRhoAndAtomicEscrowPreventStarvationAndChurn)
{
	Start s = makeBaseStart(36, 24);
	s.day = 2;
	s.purse = Resources{};
	s.purse[Res::Gold] = 3500;
	s.purse[Res::Wood] = 12;
	s.purse[Res::Ore] = 12;
	s.towns[0].buildings[0].daily[Res::Gold] = 1000;

	BuildingSpec market;
	market.id = 14;
	market.name = "Marketplace";
	market.built = false;
	market.market = true;
	market.cost[Res::Gold] = 500;
	market.cost[Res::Wood] = 5;
	s.towns[0].buildings.push_back(market);

	BuildingSpec cityHall;
	cityHall.id = 15;
	cityHall.name = "City Hall";
	cityHall.built = false;
	cityHall.daily[Res::Gold] = 2000;
	cityHall.cost[Res::Gold] = 2500;
	cityHall.needs = {10, 14};
	s.towns[0].buildings.push_back(cityHall);

	BuildingSpec citadel;
	citadel.id = 12;
	citadel.name = "Citadel";
	citadel.built = false;
	citadel.fort = 2;
	citadel.cost[Res::Gold] = 2500;
	citadel.cost[Res::Ore] = 5;
	citadel.needs = {11};
	s.towns[0].buildings.push_back(citadel);

	BuildingSpec dw4;
	dw4.id = 33;
	dw4.name = "Mage Tower";
	dw4.built = true;
	dw4.level = 3;
	dw4.growth = 6;
	dw4.unitStrength = 600;
	dw4.unitCost[Res::Gold] = 600;
	dw4.kind = 2;
	s.towns[0].buildings.push_back(dw4);

	BuildingSpec dw6;
	dw6.id = 35;
	dw6.name = "Cloud Temple";
	dw6.built = true;
	dw6.level = 5;
	dw6.growth = 3;
	dw6.unitStrength = 2200;
	dw6.unitCost[Res::Gold] = 1800;
	dw6.kind = 3;
	s.towns[0].buildings.push_back(dw6);

	BuildingSpec autoCapitol;
	autoCapitol.id = 99;
	autoCapitol.name = "extraCapitol";
	autoCapitol.built = false;
	s.towns[0].buildings.push_back(autoCapitol);

	const Atlas atlas(s);
	const Position pos = first(atlas, 1);
	const Rulebook rulebook(atlas, RatioOdds{});
	const auto chains = WavePlanner::rankBuildingChains(s, pos, rulebook, 14.0, 0);
	ASSERT_FALSE(chains.empty());
	for(const auto & ch : chains)
		EXPECT_NE(ch.goalBuilding, 99);
	EXPECT_LT(chains.front().cashflowCoverageRho, 0.90);
	EXPECT_TRUE(chains.front().goalBuilding == 15 || chains.front().goalBuilding == 14);

	Resources shortPurse;
	shortPurse[Res::Gold] = 100;
	shortPurse[Res::Wood] = 10;
	Resources target;
	target[Res::Gold] = 2000;
	target[Res::Gems] = 4;
	const EscrowTradePlan failPlan = WavePlanner::tryAtomicEscrow(shortPurse, Resources{}, target, s.rules.sale, s.rules.price);
	EXPECT_FALSE(failPlan.solvable);
	EXPECT_EQ(failPlan.sellAmounts, Resources{});
	EXPECT_EQ(failPlan.buyAmounts, Resources{});

	Resources richPurse;
	richPurse[Res::Gold] = 2200;
	richPurse[Res::Wood] = 80;
	const EscrowTradePlan okPlan = WavePlanner::tryAtomicEscrow(richPurse, Resources{}, target, s.rules.sale, s.rules.price);
	EXPECT_TRUE(okPlan.solvable);
	EXPECT_GT(okPlan.sellAmounts[Res::Wood], 0);
	EXPECT_EQ(okPlan.buyAmounts[Res::Gems], 4);
}

TEST(WavePlannerTest, ShatteredOdysCorpusIdealPathAndLatency)
{
	std::filesystem::path viewsDir = "data/corpora/2026-12-19_13-32_Shattered_Odys/views";
	if(!std::filesystem::exists(viewsDir))
		viewsDir = "/work/data/corpora/2026-12-19_13-32_Shattered_Odys/views";
	if(!std::filesystem::exists(viewsDir))
		viewsDir = "/home/gabriel/Documents/workspace/vcmi-ai/data/corpora/2026-12-19_13-32_Shattered_Odys/views";
	if(!std::filesystem::exists(viewsDir))
		GTEST_SKIP();

	std::vector<std::filesystem::path> files;
	for(const auto & entry : std::filesystem::directory_iterator(viewsDir))
	{
		if(!entry.is_regular_file())
			continue;
		const std::string fname = entry.path().filename().string();
		if(fname.rfind("day-", 0) == 0 || fname.rfind("belief-0-", 0) == 0)
			files.push_back(entry.path());
	}
	if(files.empty())
		GTEST_SKIP();
	std::sort(files.begin(), files.end());

	const size_t stride = std::max<size_t>(1, files.size() / 24);
	double totalMs = 0.0;
	int sampled = 0;
	int multiZoneCount = 0;
	for(size_t i = 0; i < files.size(); i += stride)
	{
		std::ifstream in(files[i]);
		if(!in)
			continue;
		Start st = read(in);
		const Atlas atlas(st);
		WavePlanner planner([st]() { return st; }, std::make_shared<RatioOdds>());
		const auto t0 = std::chrono::steady_clock::now();
		const std::vector<Order> orders = planner.planDayWithAtlas(st, atlas, false);
		const auto t1 = std::chrono::steady_clock::now();
		totalMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
		++sampled;
		if(planner.lastDiagnostics().zones.size() >= 3)
			++multiZoneCount;

		int sellCount = 0;
		int buyCount = 0;
		int raiseCount = 0;
		for(const Order & ord : orders)
		{
			if(std::holds_alternative<Sell>(ord))
				++sellCount;
			if(std::holds_alternative<Buy>(ord))
				++buyCount;
			if(std::holds_alternative<Raise>(ord))
				++raiseCount;
		}
		if(sellCount > 0 || buyCount > 0)
		{
			EXPECT_GE(raiseCount, 1);
		}
	}
	ASSERT_GT(sampled, 0);
	const double meanMs = totalMs / static_cast<double>(sampled);
	EXPECT_LT(meanMs, 100.0);
	EXPECT_GT(multiZoneCount, sampled / 2);
}

TEST(WavePlannerTest, StandingInMageGuildTownLeviesStudiesAndMarchesOutboundInSameRound)
{
	Start s = makeBaseStart(32, 16);
	s.day = 24;
	s.purse[Res::Gold] = 6000;
	s.towns[0].waiting[0] = 30;
	join(s.towns[0].garrison, Troop{2, 8000});

	s.heroes[0].tile = s.towns[0].tile;
	s.heroes[0].book = false;
	s.heroes[0].points = 1600;
	s.heroes[0].daily = 1600;
	s.heroes[0].mana = 20;
	s.heroes[0].manaCap = 30;

	PlaceSpec mine;
	mine.id = 701;
	mine.tile = Tile{12, 2, 0};
	mine.kind = "mine";
	mine.seen = true;
	mine.guard = 4000;
	mine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(mine);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();

	EXPECT_NE(diag.chosenAction, WaveActionKind::BoundaryTownRefit);
	EXPECT_NE(diag.chosenAction, WaveActionKind::StageFrontierWave);

	bool sawLevy = false;
	bool sawKit = false;
	bool sawStudy = false;
	bool sawOutboundLeg = false;
	for(const Order & ord : orders)
	{
		if(std::holds_alternative<Levy>(ord))
			sawLevy = true;
		if(std::holds_alternative<Kit>(ord))
			sawKit = true;
		if(std::holds_alternative<Study>(ord))
			sawStudy = true;
		if(const auto * leg = std::get_if<Leg>(&ord))
			if(leg->captain == 0)
				sawOutboundLeg = true;
	}
	EXPECT_TRUE(sawLevy);
	EXPECT_TRUE(sawKit);
	EXPECT_TRUE(sawStudy);
	EXPECT_TRUE(sawOutboundLeg);
}

TEST(WavePlannerTest, Day1VillageHallBuildsTownHallAheadOfCitadelAndHiresSecondHero)
{
	Start s = makeBaseStart(72, 72);
	s.day = 1;
	s.purse = Resources{};
	s.purse[Res::Gold] = 10000;
	s.purse[Res::Wood] = 20;
	s.purse[Res::Ore] = 20;
	s.towns[0].buildings.clear();

	BuildingSpec villageHall;
	villageHall.id = 9;
	villageHall.name = "Village Hall";
	villageHall.built = true;
	villageHall.daily[Res::Gold] = 500;
	s.towns[0].buildings.push_back(villageHall);

	BuildingSpec townHall;
	townHall.id = 10;
	townHall.name = "Town Hall";
	townHall.built = false;
	townHall.replaces = 9;
	townHall.daily[Res::Gold] = 1000;
	townHall.cost[Res::Gold] = 2500;
	s.towns[0].buildings.push_back(townHall);

	BuildingSpec fort;
	fort.id = 11;
	fort.name = "Fort";
	fort.built = true;
	fort.fort = 1;
	s.towns[0].buildings.push_back(fort);

	BuildingSpec citadel;
	citadel.id = 12;
	citadel.name = "Citadel";
	citadel.built = false;
	citadel.replaces = 11;
	citadel.fort = 2;
	citadel.cost[Res::Gold] = 2500;
	citadel.cost[Res::Ore] = 5;
	s.towns[0].buildings.push_back(citadel);

	BuildingSpec dw1;
	dw1.id = 30;
	dw1.name = "Guardhouse";
	dw1.built = true;
	dw1.level = 0;
	dw1.growth = 14;
	dw1.unitStrength = 80;
	dw1.unitCost[Res::Gold] = 60;
	dw1.kind = 0;
	s.towns[0].buildings.push_back(dw1);
	s.towns[0].waiting.assign(8, 0);
	s.towns[0].waiting[0] = 35;

	s.heroes[0].tile = Tile{8, 2, 0};

	PlaceSpec goldPile;
	goldPile.id = 801;
	goldPile.tile = Tile{10, 2, 0};
	goldPile.kind = "pile";
	goldPile.seen = true;
	goldPile.gift.once[Res::Gold] = 1500;
	s.places.push_back(goldPile);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();

	EXPECT_EQ(diag.chosenBuildStep1, 10);
	bool raisedTownHall = false;
	bool calledSecondHero = false;
	for(const Order & ord : orders)
	{
		if(const auto * r = std::get_if<Raise>(&ord))
			if(s.towns[r->seat].buildings[r->building].id == 10)
				raisedTownHall = true;
		if(std::holds_alternative<Call>(ord))
			calledSecondHero = true;
	}
	EXPECT_TRUE(raisedTownHall);
	EXPECT_TRUE(calledSecondHero);
}

TEST(WavePlannerTest, OneTownFrontierCourierDeliversCohortToDistantLeadAndRivalKindTriggersDecap)
{
	Start s = makeBaseStart(72, 24);
	s.day = 22;
	s.purse[Res::Gold] = 6500;
	join(s.towns[0].garrison, Troop{2, 16000});

	s.heroes[0].tile = Tile{34, 2, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{2, 25000});
	s.heroes[0].might = 1.25;

	HeroSpec courier;
	courier.id = 2;
	courier.tile = s.towns[0].tile;
	join(courier.army, Troop{0, 120});
	courier.points = 1600;
	courier.daily = 1600;
	s.heroes.push_back(courier);

	PlaceSpec liveRival;
	liveRival.id = 850;
	liveRival.tile = Tile{38, 2, 0};
	liveRival.kind = "rival";
	liveRival.owner = Owner::Other;
	liveRival.seen = true;
	liveRival.guard = 18000;
	liveRival.reach = 1500;
	s.places.push_back(liveRival);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();

	EXPECT_EQ(diag.chosenAction, WaveActionKind::DecapitateRivalVector);
	bool kittedHome = false;
	bool carriedToLead = false;
	for(const Order & ord : orders)
	{
		if(const auto * k = std::get_if<Kit>(&ord))
			if(k->captain == 1 && k->seat == 0)
				kittedHome = true;
		if(const auto * c = std::get_if<Carry>(&ord))
			if(c->captain == 1 && c->with == 0)
				carriedToLead = true;
	}
	EXPECT_TRUE(kittedHome);
	EXPECT_TRUE(carriedToLead);
}

TEST(WavePlannerTest, Day2HeroRefusesCloseDeadEndMonsterAndTakesSafeTreasure)
{
	Start s = makeBaseStart(36, 16);
	s.day = 2;
	s.heroes[0].tile = Tile{4, 4, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{1, 9500});
	s.heroes[0].might = 1.12;

	PlaceSpec riskyMonster;
	riskyMonster.id = 901;
	riskyMonster.tile = Tile{6, 4, 0};
	riskyMonster.kind = "monster";
	riskyMonster.zone = true;
	riskyMonster.seen = true;
	riskyMonster.guard = 8400;
	s.places.push_back(riskyMonster);

	PlaceSpec safeChest;
	safeChest.id = 902;
	safeChest.tile = Tile{4, 8, 0};
	safeChest.kind = "chest";
	safeChest.seen = true;
	safeChest.gift.once[Res::Gold] = 1500;
	safeChest.gift.experience = 1000;
	safeChest.gift.either = true;
	s.places.push_back(safeChest);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	planner.planDay(s);
	const WaveDiagnostics & diag = planner.lastDiagnostics();
	ASSERT_FALSE(diag.primaryPlan.steps.empty());
	EXPECT_EQ(diag.primaryPlan.steps.front().tile, safeChest.tile);
}

TEST(WavePlannerTest, RouteEmissionAttacksIntermediateZoneGuardAndStickyLeadKeepsLeveledGeneral)
{
	Start s = makeBaseStart(36, 16);
	s.day = 16;
	s.heroes[0].id = 1762;
	s.heroes[0].tile = Tile{6, 5, 0};
	s.heroes[0].level = 3;
	s.heroes[0].might = 1.20;
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{1, 8000});
	s.heroes[0].spells.push_back(KnownSpell{"fly", 20, 2});
	s.heroes[0].mana = 45;
	s.heroes[0].manaCap = 45;

	PlaceSpec chokeGuard;
	chokeGuard.id = 950;
	chokeGuard.tile = Tile{10, 6, 0};
	chokeGuard.kind = "monster";
	chokeGuard.zone = true;
	chokeGuard.seen = true;
	chokeGuard.guard = 3200;
	s.places.push_back(chokeGuard);

	PlaceSpec guardedGoldMine;
	guardedGoldMine.id = 951;
	guardedGoldMine.tile = Tile{11, 5, 0};
	guardedGoldMine.kind = "mine";
	guardedGoldMine.seen = true;
	guardedGoldMine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(guardedGoldMine);

	addVerticalWallWithChoke(s.ground, 10, 5);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders1 = planner.planDay(s);
	EXPECT_EQ(planner.lastDiagnostics().primaryVectorHeroId, 1762);

	const Atlas atlas1(s);
	const Node guardNode = atlas1.placeNode(0);
	const Node mineNode = atlas1.placeNode(1);
	int guardOrderIdx = -1;
	int mineOrderIdx = -1;
	for(int idx = 0; idx < static_cast<int>(orders1.size()); ++idx)
	{
		if(const auto * c = std::get_if<Cast>(&orders1[idx]))
		{
			if(c->spell == "fly")
			{
				EXPECT_EQ(c->node, NoNode);
			}
		}
		if(const auto * leg = std::get_if<Leg>(&orders1[idx]))
		{
			if(leg->captain == 0 && leg->to == guardNode)
				guardOrderIdx = idx;
			if(leg->captain == 0 && leg->to == mineNode)
				mineOrderIdx = idx;
		}
	}
	EXPECT_GE(guardOrderIdx, 0);
	EXPECT_GT(mineOrderIdx, guardOrderIdx);

	HeroSpec freshCourier;
	freshCourier.id = 1788;
	freshCourier.tile = s.towns[0].tile;
	freshCourier.level = 1;
	freshCourier.might = 1.05;
	freshCourier.book = false;
	freshCourier.points = 1600;
	freshCourier.daily = 1600;
	join(freshCourier.army, Troop{2, 12500});
	s.heroes.push_back(freshCourier);

	const std::vector<Order> orders2 = planner.planDay(s);
	EXPECT_EQ(planner.lastDiagnostics().primaryVectorHeroId, 1762);
	bool courierDeliversToLead = false;
	for(const Order & ord : orders2)
	{
		if(const auto * carry = std::get_if<Carry>(&ord))
			if(carry->captain == 1 && carry->with == 0)
				courierDeliversToLead = true;
	}
	EXPECT_TRUE(courierDeliversToLead);
}

TEST(WavePlannerTest, MultiDayCapitolSavingLocksSeatAgainstFillerDwellingAndUnbuiltTavernBlocksDeadCall)
{
	Start s = makeBaseStart(48, 24);
	s.day = 9;
	s.purse = Resources{};
	s.purse[Res::Gold] = 4200;
	s.purse[Res::Wood] = 14;
	s.purse[Res::Ore] = 14;
	s.purse[Res::Gems] = 6;

	BuildingSpec tavern;
	tavern.id = 16;
	tavern.name = "core:tavern";
	tavern.built = false;
	tavern.cost[Res::Gold] = 5000;
	tavern.cost[Res::Wood] = 50;
	s.towns[0].buildings.push_back(tavern);

	BuildingSpec market;
	market.id = 14;
	market.name = "Marketplace";
	market.built = true;
	market.market = true;
	s.towns[0].buildings.push_back(market);

	BuildingSpec cityHall;
	cityHall.id = 15;
	cityHall.name = "City Hall";
	cityHall.built = true;
	cityHall.replaces = 10;
	cityHall.daily[Res::Gold] = 2000;
	s.towns[0].buildings.push_back(cityHall);

	BuildingSpec capitol;
	capitol.id = 17;
	capitol.name = "Capitol";
	capitol.built = false;
	capitol.replaces = 15;
	capitol.daily[Res::Gold] = 4000;
	capitol.cost[Res::Gold] = 10000;
	capitol.needs = {11, 15};
	s.towns[0].buildings.push_back(capitol);

	BuildingSpec fillerDwelling;
	fillerDwelling.id = 33;
	fillerDwelling.name = "Filler Dwelling";
	fillerDwelling.built = false;
	fillerDwelling.level = 2;
	fillerDwelling.growth = 4;
	fillerDwelling.unitStrength = 140;
	fillerDwelling.unitCost[Res::Gold] = 130;
	fillerDwelling.cost[Res::Gold] = 1500;
	fillerDwelling.cost[Res::Wood] = 5;
	s.towns[0].buildings.push_back(fillerDwelling);

	s.heroes[0].tile = Tile{18, 6, 0};

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	for(const Order & ord : orders)
	{
		EXPECT_FALSE(std::holds_alternative<Call>(ord));
		EXPECT_FALSE(std::holds_alternative<Raise>(ord));
		EXPECT_FALSE(std::holds_alternative<Sell>(ord));
		EXPECT_FALSE(std::holds_alternative<Buy>(ord));
	}
}

TEST(WavePlannerTest, FieldCourierFourDaysFromLeadContinuesDirectCarryAndNeverTurnsBackToHub)
{
	Start s = makeBaseStart(72, 24);
	s.day = 17;
	s.heroes[0].id = 1763;
	s.heroes[0].tile = Tile{64, 2, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{2, 18000});

	HeroSpec fieldCourier;
	fieldCourier.id = 1852;
	fieldCourier.tile = Tile{10, 2, 0};
	fieldCourier.points = 1500;
	fieldCourier.daily = 1500;
	join(fieldCourier.army, Troop{2, 9500});
	s.heroes.push_back(fieldCourier);

	PlaceSpec eastMine;
	eastMine.id = 990;
	eastMine.tile = Tile{68, 2, 0};
	eastMine.kind = "mine";
	eastMine.seen = true;
	eastMine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(eastMine);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	const Node homeNode = Atlas(s).seatNode(0);
	bool carriedToLead = false;
	bool walkedBackToHub = false;
	for(const Order & ord : orders)
	{
		if(const auto * c = std::get_if<Carry>(&ord))
			if(c->captain == 1 && c->with == 0)
				carriedToLead = true;
		if(const auto * leg = std::get_if<Leg>(&ord))
			if(leg->captain == 1 && leg->to == homeNode)
				walkedBackToHub = true;
	}
	EXPECT_TRUE(carriedToLead);
	EXPECT_FALSE(walkedBackToHub);
}

TEST(WavePlannerTest, MageGuild2To5RanksPositiveOnceCityHallIncomeIsOnlineAndStageWavePreLeviesTargetSeat)
{
	Start s = makeBaseStart(48, 24);
	s.day = 22;
	s.purse = Resources{};
	s.purse[Res::Gold] = 8000;
	s.purse[Res::Wood] = 20;
	s.purse[Res::Ore] = 20;
	s.purse[Res::Mercury] = 16;
	s.purse[Res::Sulfur] = 16;
	s.purse[Res::Crystal] = 16;
	s.purse[Res::Gems] = 16;

	BuildingSpec cityHall;
	cityHall.id = 15;
	cityHall.name = "City Hall";
	cityHall.built = true;
	cityHall.replaces = 10;
	cityHall.daily[Res::Gold] = 4000;
	s.towns[0].buildings.push_back(cityHall);

	BuildingSpec mg1;
	mg1.id = 1;
	mg1.name = "Mage Guild 1";
	mg1.built = true;
	mg1.guild = 1;
	s.towns[0].buildings.push_back(mg1);

	for(int d = 0; d < 4; ++d)
	{
		BuildingSpec dw;
		dw.id = 30 + d;
		dw.name = "Dwelling " + std::to_string(d + 1);
		dw.built = true;
		dw.level = d;
		dw.growth = 6;
		dw.unitStrength = 100 * (d + 1);
		dw.unitCost[Res::Gold] = 100 * (d + 1);
		s.towns[0].buildings.push_back(dw);
	}

	for(int lvl = 2; lvl <= 4; ++lvl)
	{
		BuildingSpec mg;
		mg.id = lvl;
		mg.name = "Mage Guild " + std::to_string(lvl);
		mg.built = false;
		mg.guild = lvl;
		mg.needs = {lvl - 1};
		mg.cost[Res::Gold] = 1000;
		mg.cost[Res::Wood] = 5;
		mg.cost[Res::Ore] = 5;
		const int rareNeed = 2 * lvl;
		mg.cost[Res::Mercury] = rareNeed;
		mg.cost[Res::Sulfur] = rareNeed;
		mg.cost[Res::Crystal] = rareNeed;
		mg.cost[Res::Gems] = rareNeed;
		s.towns[0].buildings.push_back(mg);
	}

	const Atlas atlas(s);
	const Position pos = first(atlas, 1);
	const Rulebook rulebook(atlas, RatioOdds{});
	const auto chains = WavePlanner::rankBuildingChains(s, pos, rulebook, 16.0, 0);

	bool foundMg2 = false;
	bool foundMg4 = false;
	for(const auto & opt : chains)
	{
		if(opt.goalBuilding == 2 && opt.npv > 1000.0)
			foundMg2 = true;
		if(opt.goalBuilding == 4 && opt.npv > 3000.0)
			foundMg4 = true;
	}
	EXPECT_TRUE(foundMg2);
	EXPECT_TRUE(foundMg4);

	TownSpec secondTown = s.towns[0];
	secondTown.id = 109;
	secondTown.tile = Tile{30, 2, 0};
	s.towns.push_back(secondTown);

	s.towns[0].waiting[0] = 60;
	s.purse[Res::Gold] = 3800;
	s.heroes[0].tile = Tile{14, 2, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{0, 6000});

	PlaceSpec heavyChoke;
	heavyChoke.id = 995;
	heavyChoke.tile = Tile{20, 2, 0};
	heavyChoke.kind = "monster";
	heavyChoke.zone = true;
	heavyChoke.seen = true;
	heavyChoke.guard = 9200;
	s.places.push_back(heavyChoke);

	PlaceSpec goldMine;
	goldMine.id = 996;
	goldMine.tile = Tile{24, 2, 0};
	goldMine.kind = "mine";
	goldMine.seen = true;
	goldMine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(goldMine);
	addVerticalWallWithChoke(s.ground, 20, 2);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	if(planner.lastDiagnostics().chosenAction == WaveActionKind::StageFrontierWave
		&& planner.lastDiagnostics().primaryPlan.interceptSeat == 0)
	{
		bool leviedTargetSeatFirst = false;
		for(const Order & ord : orders)
		{
			if(const auto * lv = std::get_if<Levy>(&ord))
			{
				if(lv->seat == 0)
					leviedTargetSeatFirst = true;
			}
			if(std::holds_alternative<Raise>(ord))
			{
				EXPECT_TRUE(leviedTargetSeatFirst);
			}
		}
		EXPECT_TRUE(leviedTargetSeatFirst);
	}
}

TEST(WavePlannerTest, AtomicEscrowRespectsGoldReserve)
{
	Start s = makeBaseStart(12, 1);
	Resources purse;
	purse[Res::Gold] = 2000;
	purse[Res::Wood] = 20;
	Resources reserved;
	reserved[Res::Gold] = 1500;
	Resources target;
	target[Res::Gold] = 1000;
	target[Res::Ore] = 2;

	const EscrowTradePlan blocked = WavePlanner::tryAtomicEscrow(purse, reserved, target, s.rules.sale, s.rules.price);
	EXPECT_FALSE(blocked.solvable);

	Resources lowReserve;
	lowReserve[Res::Gold] = 500;
	const EscrowTradePlan allowed = WavePlanner::tryAtomicEscrow(purse, lowReserve, target, s.rules.sale, s.rules.price);
	EXPECT_TRUE(allowed.solvable);
	EXPECT_GE(allowed.postPurse[Res::Gold], lowReserve[Res::Gold]);
}

TEST(WavePlannerTest, CondenseChokeZonesDeterministicAndCanonical)
{
	Start s = makeBaseStart(40, 10);
	PlaceSpec p1;
	p1.id = 901;
	p1.tile = Tile{30, 5, 0};
	p1.kind = "mine";
	p1.seen = true;
	p1.gift.daily[Res::Gold] = 1000;
	s.places.push_back(p1);
	PlaceSpec p2 = p1;
	p2.id = 902;
	p2.tile = Tile{6, 5, 0};
	s.places.push_back(p2);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const Position pos = first(atlas, 1);

	std::vector<int> n2zA, n2zB;
	std::vector<std::vector<ZoneEdge>> adjA, adjB;
	const auto zA = WavePlanner::condenseChokeZones(atlas, pos, rules, n2zA, adjA);
	const auto zB = WavePlanner::condenseChokeZones(atlas, pos, rules, n2zB, adjB);
	ASSERT_EQ(zA.size(), zB.size());
	EXPECT_EQ(n2zA, n2zB);
	for(size_t i = 0; i < zA.size(); ++i)
		EXPECT_EQ(zA[i].nodes, zB[i].nodes);
}

TEST(WavePlannerTest, TakeTurnStopsAfterFailedStationWithoutSpinningRounds)
{
	class FailingStationStage : public Stage
	{
	public:
		using Stage::Stage;
		int stationCalls = 0;
		bool setGarrisoned(ObjectId, ObjectId, bool) override
		{
			++stationCalls;
			return false;
		}
	};

	Start s = makeBaseStart(18, 6);
	s.purse = Resources{};
	s.towns[0].garrison = Army(12000);
	s.heroes[0].tile = Tile{14, 2, 0};
	s.heroes[0].points = 0;
	s.heroes[0].army = Army(15000);
	HeroSpec g;
	g.id = 55;
	g.tile = s.towns[0].tile;
	g.garrisoned = true;
	g.points = 1500;
	g.daily = 1500;
	g.army = Army(500);
	s.heroes.push_back(g);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position pos = first(atlas, 1);
	FailingStationStage stage(rules, pos);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const TurnReport rep = planner.takeTurn(stage);
	EXPECT_LE(rep.rounds, 3);
	EXPECT_LE(stage.stationCalls, 1);
	for(const Event & ev : rep.events)
	{
		if(const auto * stp = std::get_if<Step>(&ev))
		{
			if(stp->aim.kind == AimKind::Enlist && stp->aim.worth == 0.0)
			{
				EXPECT_EQ(stp->result, MoveResult::Stuck);
			}
		}
	}
}

TEST(WavePlannerTest, ScoutingCastDoesNotTrapWholePlanningTurn)
{
	Start s = makeBaseStart(20, 8);
	s.heroes[0].book = true;
	s.heroes[0].mana = 20;
	s.heroes[0].manaCap = 20;
	s.heroes[0].spells.push_back(KnownSpell{"viewEarth", 2, 1});
	PlaceSpec mine;
	mine.id = 881;
	mine.tile = Tile{6, 2, 0};
	mine.kind = "mine";
	mine.seen = true;
	mine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(mine);

	Atlas atlas(s);
	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDayWithAtlas(s, atlas, true);

	bool sawCast = false;
	bool sawOtherOrder = false;
	for(const Order & ord : orders)
	{
		if(const auto * c = std::get_if<Cast>(&ord))
		{
			if(c->spell == "viewEarth")
				sawCast = true;
		}
		else
		{
			sawOtherOrder = true;
		}
	}
	EXPECT_TRUE(sawCast);
	EXPECT_TRUE(sawOtherOrder);
}

TEST(WavePlannerTest, IdleGarrisonedSecondaryHeroReleasedWhenSafe)
{
	Start s = makeBaseStart(20, 8);
	s.purse = Resources{};
	s.towns[0].garrison = Army(500);
	s.heroes[0].tile = Tile{12, 2, 0};
	s.heroes[0].army = Army(15000);
	HeroSpec g;
	g.id = 77;
	g.tile = s.towns[0].tile;
	g.garrisoned = true;
	g.points = 1500;
	g.daily = 1500;
	g.army = Army(500);
	s.heroes.push_back(g);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	bool releasedHero = false;
	for(const Order & ord : orders)
	{
		if(const auto * st = std::get_if<Station>(&ord))
		{
			if(st->captain == 1 && !st->inside)
				releasedHero = true;
		}
	}
	EXPECT_TRUE(releasedHero);
}

TEST(WavePlannerTest, EscrowGuardBlocksMultiResourceDumpForMageGuild1)
{
	Start s = makeBaseStart(20, 8);
	s.day = 4;
	s.purse = Resources{};
	s.purse[Res::Gold] = 1000;
	s.purse[Res::Wood] = 5;
	s.purse[Res::Ore] = 7;
	s.purse[Res::Mercury] = 3;
	s.purse[Res::Sulfur] = 10;
	s.purse[Res::Crystal] = 2;
	s.purse[Res::Gems] = 6;

	BuildingSpec market;
	market.id = 14;
	market.name = "Marketplace";
	market.built = true;
	market.market = true;
	s.towns[0].buildings.push_back(market);

	BuildingSpec mg1;
	mg1.id = 0;
	mg1.name = "Mage Guild Level 1";
	mg1.guild = 1;
	mg1.cost[Res::Gold] = 2000;
	mg1.cost[Res::Wood] = 5;
	mg1.cost[Res::Ore] = 5;
	s.towns[0].buildings.push_back(mg1);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	int sellTypes = 0;
	for(const Order & ord : orders)
		if(std::holds_alternative<Sell>(ord))
			++sellTypes;
	EXPECT_LE(sellTypes, 2);
}

TEST(WavePlannerTest, SoleTownExtendsBastionHorizonToEta2)
{
	Start s = makeBaseStart(26, 8);
	s.towns[0].garrison = Army(12000);
	s.heroes[0].tile = Tile{18, 2, 0};
	s.heroes[0].army = Army(8000);

	PlaceSpec rp;
	rp.id = 500;
	rp.tile = Tile{22, 2, 0};
	rp.kind = "rival";
	rp.owner = Owner::Other;
	rp.seen = true;
	rp.guard = 10000;
	rp.reach = 1200;
	s.places.push_back(rp);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	planner.planDay(s);
	EXPECT_FALSE(planner.lastDiagnostics().bastionTownIds.empty());
}

TEST(WavePlannerTest, MageGuild2DiscountedBelowTownHallWhenIncomeLow)
{
	Start s = makeBaseStart(20, 8);
	s.day = 8;
	s.purse = Resources{};
	s.purse[Res::Gold] = 4000;
	s.purse[Res::Wood] = 20;
	s.purse[Res::Ore] = 20;
	s.purse[Res::Mercury] = 10;
	s.purse[Res::Sulfur] = 10;
	s.purse[Res::Crystal] = 10;
	s.purse[Res::Gems] = 10;

	BuildingSpec mg1;
	mg1.id = 0;
	mg1.name = "Mage Guild 1";
	mg1.built = true;
	mg1.guild = 1;
	s.towns[0].buildings.push_back(mg1);

	BuildingSpec mg2;
	mg2.id = 1;
	mg2.name = "Mage Guild 2";
	mg2.guild = 2;
	mg2.replaces = 0;
	mg2.cost[Res::Gold] = 1000;
	mg2.cost[Res::Wood] = 5;
	mg2.cost[Res::Ore] = 5;
	s.towns[0].buildings.push_back(mg2);

	BuildingSpec townHall;
	townHall.id = 12;
	townHall.name = "Town Hall";
	townHall.replaces = 10;
	townHall.daily[Res::Gold] = 2000;
	townHall.cost[Res::Gold] = 2500;
	s.towns[0].buildings.push_back(townHall);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const Position pos = first(atlas, 1);
	const auto options = WavePlanner::rankBuildingChains(s, pos, rules, 21.0, 0);
	ASSERT_FALSE(options.empty());
	EXPECT_EQ(options.front().goalBuilding, 12);
}

TEST(WavePlannerTest, TakeTurnStopsAfterRepeatedStuckVentureOnSameTile)
{
	class AlwaysStuckStage : public Stage
	{
	public:
		using Stage::Stage;
		int walkCalls = 0;
		MoveResult moveToward(ObjectId, Tile) override
		{
			++walkCalls;
			return MoveResult::Stuck;
		}
	};

	Start s = makeBaseStart(24, 8);
	s.purse = Resources{};
	s.heroes[0].tile = Tile{4, 2, 0};
	s.heroes[0].army = Army(5000);
	PlaceSpec mine;
	mine.id = 885;
	mine.tile = Tile{8, 2, 0};
	mine.kind = "mine";
	mine.seen = true;
	mine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(mine);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position pos = first(atlas, 1);
	AlwaysStuckStage stage(rules, pos);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const TurnReport rep = planner.takeTurn(stage);
	EXPECT_LE(rep.rounds, 3);
	EXPECT_LE(stage.walkCalls, 2);
}

TEST(WavePlannerTest, TakeTurnDoesNotRetryStuckLegTileWithinTwoDays)
{
	class StuckOnceStage : public Stage
	{
	public:
		using Stage::Stage;
		std::vector<std::pair<ObjectId, Tile>> visits;
		MoveResult moveToward(ObjectId hero, Tile tile) override
		{
			visits.emplace_back(hero, tile);
			return MoveResult::Stuck;
		}
	};

	Start s = makeBaseStart(24, 8);
	s.purse = Resources{};
	s.heroes[0].tile = Tile{4, 2, 0};
	s.heroes[0].army = Army(5000);
	PlaceSpec mine;
	mine.id = 890;
	mine.tile = Tile{8, 2, 0};
	mine.kind = "mine";
	mine.seen = true;
	mine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(mine);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position pos = first(atlas, 1);
	StuckOnceStage stage(rules, pos);

	WavePlanner planner([&s]() { return s; }, std::make_shared<RatioOdds>());
	planner.takeTurn(stage);
	const size_t day1Calls = stage.visits.size();
	ASSERT_EQ(day1Calls, 1u);

	s.day += 1;
	Atlas atlas2(s);
	Rulebook rules2(atlas2, odds);
	Position pos2 = first(atlas2, 1);
	StuckOnceStage stage2(rules2, pos2);
	planner.takeTurn(stage2);
	EXPECT_TRUE(stage2.visits.empty());
}

TEST(WavePlannerTest, TakeTurnSkipsTileAlreadyClaimedOnTheWaySameDay)
{
	class ClaimOnceStage : public Stage
	{
	public:
		using Stage::Stage;
		Tile blockedTile{8, 2, 0};
		std::map<Tile, int> callsByTile;
		int blockedCalls = 0;
		MoveResult moveToward(ObjectId, Tile tile) override
		{
			++callsByTile[tile];
			if(tile == blockedTile)
			{
				++blockedCalls;
				return MoveResult::OnTheWay;
			}
			return MoveResult::Stuck;
		}
	};

	Start s = makeBaseStart(32, 16);
	s.purse = Resources{};
	s.heroes[0].tile = Tile{2, 12, 0};
	s.heroes[0].army = Army(20000);
	s.heroes[0].level = 5;

	HeroSpec scout1;
	scout1.id = 101;
	scout1.tile = Tile{6, 2, 0};
	scout1.daily = 1500;
	scout1.points = 1500;
	scout1.army = Army(500);
	s.heroes.push_back(scout1);

	HeroSpec scout2;
	scout2.id = 102;
	scout2.tile = Tile{7, 3, 0};
	scout2.daily = 1500;
	scout2.points = 1500;
	scout2.army = Army(500);
	s.heroes.push_back(scout2);

	PlaceSpec richMine;
	richMine.id = 901;
	richMine.tile = Tile{8, 2, 0};
	richMine.kind = "mine";
	richMine.seen = true;
	richMine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(richMine);

	PlaceSpec altPile;
	altPile.id = 902;
	altPile.tile = Tile{10, 4, 0};
	altPile.kind = "gold";
	altPile.seen = true;
	altPile.gift.once[Res::Gold] = 500;
	s.places.push_back(altPile);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position pos = first(atlas, 1);
	ClaimOnceStage stage(rules, pos);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	planner.takeTurn(stage);
	EXPECT_EQ(stage.blockedCalls, 1);
}

TEST(WavePlannerTest, CityHallSaveLockShortensWhenCheaperBuildExists)
{
	Start s = makeBaseStart(48, 24);
	s.day = 8;
	s.purse = Resources{};
	s.purse[Res::Gold] = 1000;
	s.purse[Res::Wood] = 10;
	s.purse[Res::Ore] = 10;

	BuildingSpec expensiveDwelling;
	expensiveDwelling.id = 35;
	expensiveDwelling.name = "Expensive Dwelling";
	expensiveDwelling.built = false;
	expensiveDwelling.level = 5;
	expensiveDwelling.growth = 6;
	expensiveDwelling.unitStrength = 900;
	expensiveDwelling.unitCost[Res::Gold] = 400;
	expensiveDwelling.cost[Res::Gold] = 5000;
	expensiveDwelling.cost[Res::Wood] = 5;
	s.towns[0].buildings.push_back(expensiveDwelling);

	BuildingSpec cheapDwelling;
	cheapDwelling.id = 33;
	cheapDwelling.name = "Cheap Dwelling";
	cheapDwelling.built = false;
	cheapDwelling.level = 1;
	cheapDwelling.growth = 14;
	cheapDwelling.unitStrength = 220;
	cheapDwelling.unitCost[Res::Gold] = 80;
	cheapDwelling.cost[Res::Gold] = 1000;
	cheapDwelling.cost[Res::Wood] = 2;
	s.towns[0].buildings.push_back(cheapDwelling);

	s.heroes[0].tile = Tile{18, 6, 0};

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	bool builtCheap = false;
	for(const Order & ord : orders)
	{
		if(const auto * r = std::get_if<Raise>(&ord))
		{
			if(s.towns[r->seat].buildings[r->building].id == 33)
				builtCheap = true;
		}
	}
	EXPECT_TRUE(builtCheap);
}

TEST(WavePlannerTest, LowIncomeRushesCityHallAheadOfTavernAndMg1)
{
	Start s = makeBaseStart(36, 24);
	s.day = 6;
	s.towns[0].guild = 0;
	s.purse = Resources{};
	s.purse[Res::Gold] = 6000;
	s.purse[Res::Wood] = 20;
	s.purse[Res::Ore] = 20;

	BuildingSpec tavern;
	tavern.id = 16;
	tavern.name = "core:tavern";
	tavern.built = false;
	tavern.cost[Res::Gold] = 500;
	tavern.cost[Res::Wood] = 5;
	s.towns[0].buildings.push_back(tavern);

	BuildingSpec mg1;
	mg1.id = 17;
	mg1.name = "Mage Guild 1";
	mg1.built = false;
	mg1.guild = 1;
	mg1.cost[Res::Gold] = 2000;
	mg1.cost[Res::Wood] = 5;
	mg1.cost[Res::Ore] = 5;
	s.towns[0].buildings.push_back(mg1);

	BuildingSpec cityHall;
	cityHall.id = 12;
	cityHall.name = "City Hall";
	cityHall.built = false;
	cityHall.replaces = 10;
	cityHall.daily[Res::Gold] = 2000;
	cityHall.cost[Res::Gold] = 5000;
	cityHall.needs = {10};
	s.towns[0].buildings.push_back(cityHall);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const Position pos = first(atlas, 1);
	const auto options = WavePlanner::rankBuildingChains(s, pos, rules, 21.0, 0);
	ASSERT_FALSE(options.empty());
	EXPECT_EQ(options.front().goalBuilding, 12);
}

TEST(WavePlannerTest, ScoutDay14PrefersDistantFrontierOverExploredHomePile)
{
	Start s = makeBaseStart(64, 32);
	s.day = 16;
	s.purse = Resources{};
	s.heroes[0].tile = Tile{2, 2, 0};
	s.heroes[0].army = Army(20000);
	s.heroes[0].level = 6;

	HeroSpec secHero;
	secHero.id = 200;
	secHero.tile = Tile{20, 2, 0};
	secHero.daily = 1600;
	secHero.points = 1600;
	secHero.army = Army(12000);
	secHero.level = 4;
	s.heroes.push_back(secHero);

	HeroSpec scout;
	scout.id = 201;
	scout.tile = Tile{10, 10, 0};
	scout.daily = 2000;
	scout.points = 2000;
	scout.army = Army(500);
	s.heroes.push_back(scout);

	PlaceSpec homePile;
	homePile.id = 950;
	homePile.tile = Tile{12, 10, 0};
	homePile.kind = "gold";
	homePile.seen = true;
	homePile.gift.once[Res::Gold] = 500;
	s.places.push_back(homePile);

	s.ground.seen.assign(s.ground.seen.size(), 1);
	for(int y = 0; y < 32; ++y)
	{
		for(int x = 34; x < 64; ++x)
		{
			const size_t idx = s.ground.index(Tile{x, y, 0});
			s.ground.seen[idx] = 0;
			if(x >= 35)
				s.ground.step[idx] = 0;
		}
	}

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	bool movedTowardFrontier = false;
	for(const Order & ord : orders)
	{
		if(const auto * v = std::get_if<Venture>(&ord))
		{
			if(v->captain == 2 && v->to.x > 15)
				movedTowardFrontier = true;
		}
		else if(const auto * l = std::get_if<Leg>(&ord))
		{
			if(l->captain == 2)
			{
				Atlas a(s);
				if(a.node(l->to).tile.x > 15)
					movedTowardFrontier = true;
			}
		}
	}
	EXPECT_TRUE(movedTowardFrontier);
}

TEST(WavePlannerTest, EarlyLeadSkipsHighAttritionNonCriticalNeutralFight)
{
	Start s = makeBaseStart(32, 16);
	s.day = 12;
	s.purse = Resources{};
	s.heroes[0].tile = Tile{4, 4, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{2, 13000});
	s.heroes[0].might = 1.0;

	PlaceSpec costlyPile;
	costlyPile.id = 960;
	costlyPile.tile = Tile{8, 4, 0};
	costlyPile.kind = "gold";
	costlyPile.seen = true;
	costlyPile.gift.once[Res::Gold] = 1000;
	costlyPile.guard = 9500;
	s.places.push_back(costlyPile);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	Atlas atlas(s);
	bool attackedCostlyPile = false;
	for(const Order & ord : orders)
	{
		if(const auto * l = std::get_if<Leg>(&ord))
		{
			if(l->captain == 0 && atlas.node(l->to).tile == Tile{8, 4, 0})
				attackedCostlyPile = true;
		}
	}
	EXPECT_FALSE(attackedCostlyPile);
}

TEST(WavePlannerTest, LeadWithoutBookBuysSpellbookEvenWithBuildReserve)
{
	Start s = makeBaseStart(32, 16);
	s.day = 8;
	s.purse = Resources{};
	s.purse[Res::Gold] = 500;
	s.rules.bookCost = 500;
	s.heroes[0].tile = s.towns[0].tile;
	s.heroes[0].book = false;

	BuildingSpec cityHall;
	cityHall.id = 12;
	cityHall.name = "City Hall";
	cityHall.built = false;
	cityHall.replaces = 10;
	cityHall.daily[Res::Gold] = 2000;
	cityHall.cost[Res::Gold] = 3000;
	cityHall.needs = {10};
	s.towns[0].buildings.push_back(cityHall);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	bool boughtBook = false;
	for(const Order & ord : orders)
	{
		if(std::holds_alternative<Study>(ord))
			boughtBook = true;
	}
	EXPECT_TRUE(boughtBook);
}

TEST(WavePlannerTest, CapitolSaveLockPreservedForFiveDaysWhenIncomeIsLow)
{
	Start s = makeBaseStart(48, 24);
	s.day = 13;
	s.purse = Resources{};
	s.purse[Res::Gold] = 2000;
	s.purse[Res::Wood] = 14;
	s.purse[Res::Ore] = 14;

	s.towns[0].buildings[0].id = 12;
	s.towns[0].buildings[0].name = "City Hall";
	s.towns[0].buildings[0].built = true;
	s.towns[0].buildings[0].daily[Res::Gold] = 2000;

	BuildingSpec capitol;
	capitol.id = 13;
	capitol.name = "Capitol";
	capitol.built = false;
	capitol.replaces = 12;
	capitol.daily[Res::Gold] = 4000;
	capitol.cost[Res::Gold] = 10000;
	capitol.needs = {12};
	s.towns[0].buildings.push_back(capitol);

	BuildingSpec cheapDwelling;
	cheapDwelling.id = 33;
	cheapDwelling.name = "Cheap Dwelling";
	cheapDwelling.built = false;
	cheapDwelling.level = 1;
	cheapDwelling.growth = 14;
	cheapDwelling.unitStrength = 220;
	cheapDwelling.unitCost[Res::Gold] = 80;
	cheapDwelling.cost[Res::Gold] = 1000;
	cheapDwelling.cost[Res::Wood] = 2;
	s.towns[0].buildings.push_back(cheapDwelling);

	s.heroes[0].tile = Tile{18, 6, 0};

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	for(const Order & ord : orders)
		EXPECT_FALSE(std::holds_alternative<Raise>(ord));
}

TEST(WavePlannerTest, LowIncomeReservesTownHallGoldBeforeThirdHeroHire)
{
	Start s = makeBaseStart(36, 24);
	s.day = 1;
	s.purse = Resources{};
	s.purse[Res::Gold] = 4000;
	s.purse[Res::Wood] = 10;
	s.purse[Res::Ore] = 10;
	s.rules.hireCost[Res::Gold] = 2500;

	s.towns[0].buildings[0].name = "Village Hall";
	s.towns[0].buildings[0].daily[Res::Gold] = 500;

	BuildingSpec tavern;
	tavern.id = 16;
	tavern.name = "core:tavern";
	tavern.built = true;
	s.towns[0].buildings.push_back(tavern);

	s.heroes[0].tile = Tile{10, 4, 0};
	HeroSpec h2;
	h2.id = 2;
	h2.tile = Tile{12, 4, 0};
	h2.daily = 1500;
	h2.points = 1500;
	h2.army = Army(500);
	s.heroes.push_back(h2);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	for(const Order & ord : orders)
		EXPECT_FALSE(std::holds_alternative<Call>(ord));
}

TEST(WavePlannerTest, CapitolSaveLockBlocksPreBuildRecruitingAndResourceSilo)
{
	Start s = makeBaseStart(48, 24);
	s.day = 22;
	s.purse = Resources{};
	s.purse[Res::Gold] = 4000;
	s.purse[Res::Wood] = 20;
	s.purse[Res::Ore] = 20;

	s.towns[0].buildings[0].id = 12;
	s.towns[0].buildings[0].name = "City Hall";
	s.towns[0].buildings[0].built = true;
	s.towns[0].buildings[0].daily[Res::Gold] = 2000;

	s.towns[0].buildings[1].id = 9;
	s.towns[0].buildings[1].name = "Castle";
	s.towns[0].buildings[1].built = true;
	s.towns[0].buildings[1].fort = 3;

	BuildingSpec capitol;
	capitol.id = 13;
	capitol.name = "Capitol";
	capitol.built = false;
	capitol.replaces = 12;
	capitol.daily[Res::Gold] = 4000;
	capitol.cost[Res::Gold] = 10000;
	capitol.needs = {9, 12};
	s.towns[0].buildings.push_back(capitol);

	BuildingSpec silo;
	silo.id = 15;
	silo.name = "Resource Silo";
	silo.built = false;
	silo.daily[Res::Wood] = 1;
	silo.cost[Res::Gold] = 2000;
	silo.cost[Res::Ore] = 5;
	s.towns[0].buildings.push_back(silo);

	s.towns[0].waiting.assign(8, 0);
	s.towns[0].waiting[0] = 20;
	s.heroes[0].tile = s.towns[0].tile;

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	for(const Order & ord : orders)
	{
		EXPECT_FALSE(std::holds_alternative<Raise>(ord));
		EXPECT_FALSE(std::holds_alternative<Levy>(ord));
	}
}

TEST(WavePlannerTest, TakeTurnFiltersFailedKitAndStationSameDay)
{
	class FailKitStage : public Stage
	{
	public:
		using Stage::Stage;
		int kitCalls = 0;
		int stationCalls = 0;
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override
		{
			++kitCalls;
			return false;
		}
		bool setGarrisoned(ObjectId, ObjectId, bool) override
		{
			++stationCalls;
			return false;
		}
	};

	Start s = makeBaseStart(24, 12);
	s.day = 35;
	s.purse = Resources{};
	s.heroes[0].tile = s.towns[0].tile;
	join(s.towns[0].garrison, Troop{2, 8000});

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position pos = first(atlas, 1);
	FailKitStage stage(rules, pos);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	planner.takeTurn(stage);
	EXPECT_LE(stage.kitCalls, 1);
	EXPECT_LE(stage.stationCalls, 1);
}

TEST(WavePlannerTest, ScoutSkipsThreatenedUnguardedTarget)
{
	Start s = makeBaseStart(32, 16);
	s.day = 16;
	s.purse = Resources{};
	s.heroes[0].tile = Tile{2, 2, 0};
	s.heroes[0].army = Army(20000);
	s.heroes[0].level = 6;

	HeroSpec secHero;
	secHero.id = 200;
	secHero.tile = Tile{2, 12, 0};
	secHero.daily = 1600;
	secHero.points = 1600;
	secHero.army = Army(12000);
	secHero.level = 4;
	s.heroes.push_back(secHero);

	HeroSpec scout;
	scout.id = 201;
	scout.tile = Tile{10, 8, 0};
	scout.daily = 2000;
	scout.points = 2000;
	scout.army = Army(500);
	s.heroes.push_back(scout);

	PlaceSpec dangerMine;
	dangerMine.id = 901;
	dangerMine.tile = Tile{13, 8, 0};
	dangerMine.kind = "mine";
	dangerMine.seen = true;
	dangerMine.gift.daily[Res::Gold] = 1000;
	s.places.push_back(dangerMine);

	PlaceSpec rival;
	rival.id = 902;
	rival.tile = Tile{20, 8, 0};
	rival.kind = "rival";
	rival.owner = Owner::Other;
	rival.seen = true;
	rival.guard = 50000;
	rival.reach = 500;
	s.places.push_back(rival);

	s.ground.seen.assign(s.ground.seen.size(), 1);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	for(const Order & ord : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&ord))
		{
			if(leg->captain == 2)
			{
				Atlas atlas(s);
				EXPECT_NE(atlas.node(leg->to).tile, dangerMine.tile);
			}
		}
	}
}

TEST(WavePlannerTest, KitFullMobilizeBlockedForScoutAndThreatenedHome)
{
	Start s = makeBaseStart(28, 12);
	s.day = 18;
	s.purse = Resources{};
	s.purse[Res::Gold] = 6000;
	s.towns[0].garrison = Army(9000);
	s.heroes[0].tile = Tile{18, 2, 0};
	s.heroes[0].army = Army(20000);
	s.heroes[0].level = 6;

	HeroSpec secHero;
	secHero.id = 200;
	secHero.tile = Tile{12, 8, 0};
	secHero.daily = 1600;
	secHero.points = 1600;
	secHero.army = Army(12000);
	secHero.level = 4;
	s.heroes.push_back(secHero);

	HeroSpec scout;
	scout.id = 201;
	scout.tile = s.towns[0].tile;
	scout.daily = 2000;
	scout.points = 2000;
	scout.army = Army(500);
	s.heroes.push_back(scout);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);
	for(const Order & ord : orders)
	{
		if(const auto * k = std::get_if<Kit>(&ord))
		{
			if(k->captain == 2)
			{
				EXPECT_FALSE(k->fullMobilize);
			}
		}
	}

	Start threatened = makeBaseStart(28, 12);
	threatened.day = 18;
	threatened.purse = Resources{};
	threatened.towns[0].garrison = Army(9000);
	threatened.heroes[0].tile = threatened.towns[0].tile;
	threatened.heroes[0].army = Army(15000);
	threatened.heroes[0].level = 6;

	PlaceSpec rp;
	rp.id = 950;
	rp.tile = Tile{threatened.towns[0].tile.x + 12, threatened.towns[0].tile.y, 0};
	rp.kind = "rival";
	rp.owner = Owner::Other;
	rp.seen = true;
	rp.guard = 10000;
	rp.reach = 800;
	threatened.places.push_back(rp);

	WavePlanner planner2([threatened]() { return threatened; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders2 = planner2.planDay(threatened);
	for(const Order & ord : orders2)
	{
		if(const auto * k = std::get_if<Kit>(&ord))
		{
			if(k->captain == 0 && k->seat == 0)
			{
				EXPECT_FALSE(k->fullMobilize);
			}
		}
	}
}

TEST(WavePlannerTest, HeroHireCooldownAfterLossNearHome)
{
	Start day1 = makeBaseStart(32, 16);
	day1.day = 20;
	day1.purse = Resources{};
	day1.purse[Res::Gold] = 10000;
	day1.heroes[0].tile = Tile{2, 8, 0};
	day1.heroes[0].army = Army(20000);

	BuildingSpec capitol;
	capitol.id = 13;
	capitol.name = "Capitol";
	capitol.built = true;
	capitol.daily[Res::Gold] = 4000;
	day1.towns[0].buildings.push_back(capitol);

	BuildingSpec tavern;
	tavern.id = 5;
	tavern.name = "Tavern";
	tavern.built = true;
	day1.towns[0].buildings.push_back(tavern);
	day1.towns[0].tavernEmpty = false;

	HeroSpec doomedScout;
	doomedScout.id = 301;
	doomedScout.tile = Tile{day1.towns[0].tile.x + 5, day1.towns[0].tile.y, 0};
	doomedScout.daily = 1600;
	doomedScout.points = 1600;
	doomedScout.army = Army(500);
	day1.heroes.push_back(doomedScout);

	PlaceSpec enemy;
	enemy.id = 960;
	enemy.tile = Tile{day1.towns[0].tile.x + 12, day1.towns[0].tile.y, 0};
	enemy.kind = "rival";
	enemy.owner = Owner::Other;
	enemy.seen = true;
	enemy.guard = 50000;
	enemy.reach = 500;
	day1.places.push_back(enemy);

	WavePlanner planner([day1]() { return day1; }, std::make_shared<RatioOdds>());
	(void)planner.planDay(day1);

	Start day2 = day1;
	day2.day = 21;
	day2.heroes.pop_back();
	const std::vector<Order> ordersDay2 = planner.planDay(day2);

	bool hiredReplacement = false;
	for(const Order & ord : ordersDay2)
	{
		if(std::holds_alternative<Call>(ord))
			hiredReplacement = true;
	}
	EXPECT_FALSE(hiredReplacement);

	Start day5 = day2;
	day5.day = 24;
	const std::vector<Order> ordersDay5 = planner.planDay(day5);
	bool hiredAfterCooldown = false;
	for(const Order & ord : ordersDay5)
	{
		if(std::holds_alternative<Call>(ord))
			hiredAfterCooldown = true;
	}
	EXPECT_TRUE(hiredAfterCooldown);
}

TEST(WavePlannerTest, DwellingOutranksMageGuild2WhenPostCapitolUnderFourDwellings)
{
	Start s = makeBaseStart(20, 8);
	s.day = 25;
	s.purse = Resources{};
	s.purse[Res::Gold] = 10000;

	BuildingSpec capitol;
	capitol.id = 13;
	capitol.name = "Capitol";
	capitol.built = true;
	capitol.daily[Res::Gold] = 4000;
	s.towns[0].buildings.push_back(capitol);
	s.purse[Res::Wood] = 20;
	s.purse[Res::Ore] = 20;
	s.purse[Res::Mercury] = 10;
	s.purse[Res::Sulfur] = 10;
	s.purse[Res::Crystal] = 10;
	s.purse[Res::Gems] = 10;

	BuildingSpec mg1;
	mg1.id = 0;
	mg1.name = "Mage Guild 1";
	mg1.built = true;
	mg1.guild = 1;
	s.towns[0].buildings.push_back(mg1);

	BuildingSpec mg2;
	mg2.id = 1;
	mg2.name = "Mage Guild 2";
	mg2.guild = 2;
	mg2.replaces = 0;
	mg2.cost[Res::Gold] = 1000;
	mg2.cost[Res::Wood] = 5;
	mg2.cost[Res::Ore] = 5;
	s.towns[0].buildings.push_back(mg2);

	BuildingSpec dw1;
	dw1.id = 30;
	dw1.name = "Level 1 Dwelling";
	dw1.built = true;
	dw1.level = 0;
	dw1.growth = 14;
	dw1.unitStrength = 60;
	dw1.unitCost[Res::Gold] = 60;
	s.towns[0].buildings.push_back(dw1);

	BuildingSpec dw4;
	dw4.id = 33;
	dw4.name = "Level 4 Dwelling";
	dw4.built = false;
	dw4.level = 3;
	dw4.growth = 4;
	dw4.unitStrength = 700;
	dw4.unitCost[Res::Gold] = 400;
	dw4.cost[Res::Gold] = 2000;
	dw4.cost[Res::Wood] = 5;
	dw4.cost[Res::Ore] = 5;
	s.towns[0].buildings.push_back(dw4);

	Atlas atlas(s);
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const Position pos = first(atlas, 1);
	const auto options = WavePlanner::rankBuildingChains(s, pos, rules, 21.0, 0);
	ASSERT_FALSE(options.empty());
	EXPECT_EQ(options.front().goalBuilding, 33);
}

TEST(WavePlannerTest, Day30LeadSkipsHighAttritionNonCriticalNeutralFight)
{
	Start s = makeBaseStart(32, 16);
	s.day = 30;
	s.purse = Resources{};
	s.heroes[0].tile = Tile{4, 4, 0};
	s.heroes[0].army = Army{};
	join(s.heroes[0].army, Troop{2, 13000});
	s.heroes[0].might = 1.0;

	PlaceSpec bloodyPile;
	bloodyPile.id = 970;
	bloodyPile.tile = Tile{8, 4, 0};
	bloodyPile.kind = "gold";
	bloodyPile.seen = true;
	bloodyPile.guard = 9500;
	bloodyPile.gift.once[Res::Gold] = 1000;
	s.places.push_back(bloodyPile);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	(void)planner.planDay(s);
	for(const WaveStep & st : planner.lastDiagnostics().primaryPlan.steps)
	{
		EXPECT_NE(st.tile, bloodyPile.tile);
	}
}

TEST(WavePlannerTest, LeadHoldsWalledTownWhenHomeThreatExceedsOneAndHalfForce)
{
	Start s = makeBaseStart(32, 16);
	s.day = 39;
	s.purse = Resources{};
	s.heroes[0].tile = s.towns[0].tile;
	s.heroes[0].army = Army(20000);
	s.heroes[0].might = 1.0;
	s.heroes[0].daily = 2000;
	s.heroes[0].points = 2000;

	BuildingSpec fort;
	fort.id = 8;
	fort.name = "Fort";
	fort.built = true;
	fort.fort = 1;
	s.towns[0].buildings.push_back(fort);

	PlaceSpec nearbyPile;
	nearbyPile.id = 980;
	nearbyPile.tile = Tile{s.towns[0].tile.x + 2, s.towns[0].tile.y, 0};
	nearbyPile.kind = "gold";
	nearbyPile.seen = true;
	nearbyPile.gift.once[Res::Gold] = 5000;
	s.places.push_back(nearbyPile);

	PlaceSpec rival;
	rival.id = 981;
	rival.tile = Tile{s.towns[0].tile.x + 10, s.towns[0].tile.y, 0};
	rival.kind = "rival";
	rival.owner = Owner::Other;
	rival.seen = true;
	rival.guard = 90000;
	rival.reach = 800;
	s.places.push_back(rival);

	WavePlanner planner([s]() { return s; }, std::make_shared<RatioOdds>());
	const std::vector<Order> orders = planner.planDay(s);

	bool leadLeftHome = false;
	for(const Order & ord : orders)
	{
		if(const auto * leg = std::get_if<Leg>(&ord))
		{
			if(leg->captain == 0)
				leadLeftHome = true;
		}
	}
	EXPECT_FALSE(leadLeftHome);
}

}
