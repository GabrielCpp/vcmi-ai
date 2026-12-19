#include "vanguard/marshal/marshal.h"

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"

#include <gtest/gtest.h>

#include <algorithm>

namespace vanguard::sim
{
namespace
{

Start makeBaseStart(int width = 18, int height = 10)
{
	Start start;
	start.day = 1;
	start.ground.size = Tile{width, height, 1};
	const size_t cells = static_cast<size_t>(width) * height;
	start.ground.step.assign(cells, 100);
	start.ground.road.assign(cells, 0);
	start.ground.seen.assign(cells, 1);
	start.ground.sides.assign(cells, EverySide);
	start.ground.water.assign(cells, 0);
	start.rules.heroCap = 8;
	start.rules.hireCost[Res::Gold] = 2500;
	start.rules.hireDaily = 1500;
	start.rules.hireArmy = 500;
	start.rules.hireToken = 50;
	start.rules.bookCost = 500;
	start.rules.sale[Res::Wood] = 100;
	start.rules.sale[Res::Ore] = 100;
	start.rules.sale[Res::Mercury] = 200;
	start.rules.sale[Res::Sulfur] = 200;
	start.rules.sale[Res::Crystal] = 200;
	start.rules.sale[Res::Gems] = 200;
	start.rules.price[Res::Wood] = 500;
	start.rules.price[Res::Ore] = 500;
	start.rules.price[Res::Mercury] = 1000;
	start.rules.price[Res::Sulfur] = 1000;
	start.rules.price[Res::Crystal] = 1000;
	start.rules.price[Res::Gems] = 1000;
	return start;
}

TownSpec makeTown(int id, Tile tile)
{
	TownSpec town;
	town.id = id;
	town.tile = tile;
	town.held = true;
	town.waiting = {10, 6, 4, 2, 1, 0, 0};

	BuildingSpec village;
	village.id = 10;
	village.name = "villageHall";
	village.built = true;
	village.daily[Res::Gold] = 500;
	town.buildings.push_back(village);

	BuildingSpec townHall;
	townHall.id = 11;
	townHall.name = "townHall";
	townHall.replaces = 10;
	townHall.daily[Res::Gold] = 1000;
	townHall.cost[Res::Gold] = 2500;
	town.buildings.push_back(townHall);

	BuildingSpec market;
	market.id = 14;
	market.name = "marketplace";
	market.market = true;
	market.cost[Res::Gold] = 500;
	market.cost[Res::Wood] = 5;
	town.buildings.push_back(market);

	BuildingSpec guild1;
	guild1.id = 0;
	guild1.name = "mageGuild1";
	guild1.guild = 1;
	guild1.cost[Res::Gold] = 2000;
	guild1.cost[Res::Wood] = 5;
	guild1.cost[Res::Ore] = 5;
	town.buildings.push_back(guild1);

	BuildingSpec junk;
	junk.id = 99;
	junk.name = "tavernExtra";
	junk.cost[Res::Gold] = 2000;
	town.buildings.push_back(junk);

	BuildingSpec dw0;
	dw0.id = 30;
	dw0.name = "tier1";
	dw0.built = true;
	dw0.level = 0;
	dw0.growth = 12;
	dw0.unitStrength = 80;
	dw0.unitCost[Res::Gold] = 60;
	dw0.kind = 1;
	town.buildings.push_back(dw0);

	BuildingSpec dw6;
	dw6.id = 36;
	dw6.name = "tier7";
	dw6.level = 6;
	dw6.growth = 1;
	dw6.unitStrength = 5000;
	dw6.unitCost[Res::Gold] = 3000;
	dw6.kind = 7;
	dw6.cost[Res::Gold] = 10000;
	dw6.cost[Res::Gems] = 10;
	town.buildings.push_back(dw6);

	return town;
}

HeroSpec makeHero(int id, Tile tile, int64_t army, int points = 1500)
{
	HeroSpec hero;
	hero.id = id;
	hero.tile = tile;
	hero.army = Army(army);
	hero.points = points;
	hero.daily = points;
	hero.level = 1;
	hero.might = 1.0;
	hero.mana = 30;
	hero.manaCap = 30;
	return hero;
}

TEST(Marshal, TradesSurplusToFundPriorityTownHall)
{
	Start start = makeBaseStart();
	start.purse[Res::Gold] = 1500;
	start.purse[Res::Crystal] = 10;
	start.towns.push_back(makeTown(100, Tile{2, 2, 0}));
	start.heroes.push_back(makeHero(1, Tile{2, 2, 0}, 6000));

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool sold = std::any_of(orders.begin(), orders.end(), [](const Order & o) { return std::holds_alternative<Sell>(o); });
	const bool raisedHall = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * r = std::get_if<Raise>(&o);
		return r && start.towns[r->seat].buildings[r->building].id == 11;
	});
	EXPECT_TRUE(sold);
	EXPECT_TRUE(raisedHall);
}

TEST(Marshal, StopsBuildingJunkOnceCoreBuildingsAreDone)
{
	Start start = makeBaseStart();
	start.day = 25;
	start.purse[Res::Gold] = 5000;
	TownSpec town = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : town.buildings)
		if(b.id != 99)
			b.built = true;
	start.towns.push_back(town);
	start.heroes.push_back(makeHero(1, Tile{2, 2, 0}, 30000));

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool builtJunk = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * r = std::get_if<Raise>(&o);
		return r && start.towns[r->seat].buildings[r->building].id == 99;
	});
	EXPECT_FALSE(builtJunk);
}

TEST(Marshal, CastsTownPortalToDefendThreatenedTown)
{
	Start start = makeBaseStart(28, 10);
	start.day = 30;
	TownSpec town = makeTown(100, Tile{2, 2, 0});
	town.guild = 4;
	town.garrison = Army(5000);
	for(BuildingSpec & b : town.buildings)
		b.built = true;
	start.towns.push_back(town);

	HeroSpec gen = makeHero(1, Tile{25, 2, 0}, 80000, 1500);
	gen.book = true;
	gen.mana = 50;
	gen.manaCap = 50;
	gen.spells.push_back(KnownSpell{"townPortal", 16, 3});
	start.heroes.push_back(gen);

	PlaceSpec rival;
	rival.id = 500;
	rival.tile = Tile{8, 2, 0};
	rival.kind = "rival";
	rival.seen = true;
	rival.guard = 40000;
	rival.reach = 1500;
	start.places.push_back(rival);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool portaled = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * c = std::get_if<Cast>(&o);
		return c && c->spell == "townPortal";
	});
	EXPECT_TRUE(portaled);
}

TEST(Marshal, RelaysTroopsAcrossTwoCouriersToGeneral)
{
	Start start = makeBaseStart(30, 6);
	start.day = 20;
	TownSpec town = makeTown(100, Tile{1, 2, 0});
	town.garrison = Army(12000);
	for(BuildingSpec & b : town.buildings)
		b.built = true;
	start.towns.push_back(town);

	start.heroes.push_back(makeHero(1, Tile{24, 2, 0}, 40000, 1500));
	start.heroes.push_back(makeHero(2, Tile{2, 2, 0}, 200, 1500));
	start.heroes.push_back(makeHero(3, Tile{13, 2, 0}, 200, 1500));

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	int carries = 0;
	bool handoffToMid = false;
	bool handoffToGen = false;
	for(const Order & o : orders)
	{
		if(const auto * c = std::get_if<Carry>(&o))
		{
			++carries;
			if(c->captain == 1 && c->with == 2)
				handoffToMid = true;
			if(c->captain == 2 && c->with == 0)
				handoffToGen = true;
		}
	}
	EXPECT_GE(carries, 2);
	EXPECT_TRUE(handoffToMid);
	EXPECT_TRUE(handoffToGen);
}

TEST(Marshal, CapturesNeutralTownAndSkipsSuicideNeutralGuard)
{
	Start start = makeBaseStart(20, 10);
	start.day = 5;
	TownSpec town = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : town.buildings)
		b.built = true;
	start.towns.push_back(town);
	start.heroes.push_back(makeHero(1, Tile{3, 2, 0}, 12000, 1500));

	PlaceSpec suicide;
	suicide.id = 200;
	suicide.tile = Tile{5, 2, 0};
	suicide.kind = "monster";
	suicide.seen = true;
	suicide.zone = true;
	suicide.guard = 9000;
	suicide.guardExperience = 5000;
	start.places.push_back(suicide);

	PlaceSpec freeTown;
	freeTown.id = 201;
	freeTown.tile = Tile{3, 7, 0};
	freeTown.kind = "town";
	freeTown.seen = true;
	freeTown.owner = Owner::None;
	freeTown.guard = 2000;
	start.places.push_back(freeTown);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node townNode = atlas.placeNode(1);
	const Node suicideNode = atlas.placeNode(0);
	const bool wentTown = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->to == townNode;
	});
	const bool attackedSuicide = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->to == suicideNode;
	});
	EXPECT_TRUE(wentTown);
	EXPECT_FALSE(attackedSuicide);
}

TEST(Marshal, DoesNotRevisitPerHeroBoostAlreadyUsedByGeneral)
{
	Start start = makeBaseStart(16, 10);
	start.day = 26;
	TownSpec town = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : town.buildings)
		b.built = true;
	start.towns.push_back(town);
	start.heroes.push_back(makeHero(1, Tile{4, 2, 0}, 30000, 1500));

	PlaceSpec tower;
	tower.id = 1366;
	tower.tile = Tile{7, 2, 0};
	tower.kind = "boost";
	tower.seen = true;
	tower.renewal = Renewal::PerHero;
	tower.gift.might = 1.04;
	tower.usedBy.push_back(1);
	start.places.push_back(tower);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node towerNode = atlas.placeNode(0);
	const bool revisited = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->to == towerNode;
	});
	EXPECT_FALSE(revisited);
}

TEST(Marshal, DoesNotHireSuicideScoutAtCampedEmptyTownAndAvoidsThreatZone)
{
	Start start = makeBaseStart(20, 10);
	start.day = 16;
	start.purse[Res::Gold] = 8000;
	TownSpec town = makeTown(100, Tile{2, 2, 0});
	town.garrison = Army(0);
	for(BuildingSpec & b : town.buildings)
		b.built = true;
	start.towns.push_back(town);
	start.heroes.push_back(makeHero(1, Tile{15, 8, 0}, 30000, 1500));
	start.heroes.push_back(makeHero(2, Tile{2, 2, 0}, 200, 1500));

	PlaceSpec rival;
	rival.id = 600;
	rival.tile = Tile{5, 2, 0};
	rival.kind = "rival";
	rival.seen = true;
	rival.guard = 50000;
	rival.reach = 1500;
	start.places.push_back(rival);

	PlaceSpec bait;
	bait.id = 601;
	bait.tile = Tile{6, 3, 0};
	bait.kind = "pile";
	bait.seen = true;
	bait.gift.once[Res::Gold] = 2000;
	start.places.push_back(bait);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool hired = std::any_of(orders.begin(), orders.end(), [](const Order & o) { return std::holds_alternative<Call>(o); });
	const bool scoutLeft = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->captain == 1;
	});
	EXPECT_FALSE(hired);
	EXPECT_FALSE(scoutLeft);
}

TEST(Marshal, MarchesAcrossMapToConquerBeatableEnemyCapital)
{
	Start start = makeBaseStart(40, 10);
	start.day = 50;
	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);
	start.heroes.push_back(makeHero(1, Tile{3, 2, 0}, 120000, 1500));

	PlaceSpec enemyTown;
	enemyTown.id = 700;
	enemyTown.tile = Tile{38, 8, 0};
	enemyTown.kind = "town";
	enemyTown.owner = Owner::Other;
	enemyTown.seen = true;
	enemyTown.guard = 30000;
	start.places.push_back(enemyTown);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool marched = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->captain == 0;
	});
	EXPECT_TRUE(marched);
	EXPECT_EQ(state.goalObject, 700);
}

TEST(Marshal, DoesNotYoyoBackToMageGuildAfterLearningSpells)
{
	Start start = makeBaseStart(20, 10);
	start.day = 21;
	TownSpec home = makeTown(100, Tile{2, 2, 0});
	home.guild = 2;
	home.spells.push_back(GuildSpell{"core:slow", 1, true, false});
	home.spells.push_back(GuildSpell{"core:blind", 2, true, false});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	HeroSpec gen = makeHero(1, Tile{6, 2, 0}, 40000, 1500);
	gen.book = true;
	gen.casts = true;
	gen.spellTier = 2;
	gen.guildCap = 2;
	gen.mana = 30;
	gen.manaCap = 30;
	start.heroes.push_back(gen);

	PlaceSpec guard;
	guard.id = 800;
	guard.tile = Tile{11, 2, 0};
	guard.kind = "monster";
	guard.seen = true;
	guard.zone = true;
	guard.guard = 10000;
	guard.guardExperience = 4000;
	start.places.push_back(guard);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node homeNode = atlas.seatNode(0);
	const bool wentHome = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->captain == 0 && l->to == homeNode;
	});
	EXPECT_FALSE(wentHome);
}

TEST(Marshal, RetakesNearestTownImmediatelyWhenZeroTownsRemain)
{
	Start start = makeBaseStart(30, 10);
	start.day = 73;
	start.heroes.push_back(makeHero(1, Tile{3, 2, 0}, 300000, 1500));

	PlaceSpec pile;
	pile.id = 810;
	pile.tile = Tile{5, 2, 0};
	pile.kind = "pile";
	pile.seen = true;
	pile.gift.once[Res::Gold] = 5000;
	start.places.push_back(pile);

	PlaceSpec lostTown;
	lostTown.id = 811;
	lostTown.tile = Tile{26, 2, 0};
	lostTown.kind = "town";
	lostTown.owner = Owner::Other;
	lostTown.seen = true;
	lostTown.guard = 150000;
	start.places.push_back(lostTown);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node townNode = atlas.placeNode(1);
	const bool headedTown = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->captain == 0 && l->to == townNode;
	});
	EXPECT_TRUE(headedTown);
}

TEST(Marshal, RefillsCriticallyLowManaAtMagicWell)
{
	Start start = makeBaseStart(20, 10);
	start.day = 40;
	TownSpec home = makeTown(100, Tile{1, 1, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	HeroSpec gen = makeHero(1, Tile{6, 5, 0}, 100000, 1500);
	gen.book = true;
	gen.casts = true;
	gen.spellTier = 2;
	gen.mana = 3;
	gen.manaCap = 80;
	start.heroes.push_back(gen);

	PlaceSpec well;
	well.id = 820;
	well.tile = Tile{10, 5, 0};
	well.kind = "well";
	well.seen = true;
	start.places.push_back(well);

	PlaceSpec mine;
	mine.id = 821;
	mine.tile = Tile{8, 5, 0};
	mine.kind = "mine";
	mine.seen = true;
	mine.gift.daily[Res::Wood] = 2;
	start.places.push_back(mine);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node wellNode = atlas.placeNode(0);
	const bool visitedWell = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->captain == 0 && l->to == wellNode;
	});
	EXPECT_TRUE(visitedWell);
}

TEST(Marshal, ScoutDeliversArtifactsToGeneral)
{
	Start start = makeBaseStart(20, 10);
	start.day = 30;
	TownSpec home = makeTown(100, Tile{1, 1, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	start.heroes.push_back(makeHero(1, Tile{10, 5, 0}, 80000, 1500));
	HeroSpec scout = makeHero(2, Tile{6, 5, 0}, 200, 1500);
	scout.artifacts = 3;
	start.heroes.push_back(scout);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool delivered = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * c = std::get_if<Carry>(&o);
		return c && c->captain == 1 && c->with == 0;
	});
	EXPECT_TRUE(delivered);
}

TEST(Marshal, KeepsLeveledGeneralInsteadOfPromotingLevelOneCourier)
{
	Start start = makeBaseStart(20, 10);
	start.day = 60;
	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	HeroSpec gen = makeHero(1, Tile{14, 5, 0}, 65000, 1500);
	gen.level = 13;
	start.heroes.push_back(gen);

	HeroSpec courier = makeHero(2, Tile{3, 2, 0}, 120000, 1500);
	courier.level = 1;
	start.heroes.push_back(courier);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	EXPECT_EQ(state.general, 1);
	const bool carriedToGen = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * c = std::get_if<Carry>(&o);
		return c && c->captain == 1 && c->with == 0;
	});
	EXPECT_TRUE(carriedToGen);
}

TEST(Marshal, SkipsStuckCarryAndStuckObjectOnReplan)
{
	Start start = makeBaseStart(20, 10);
	start.day = 12;
	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	start.heroes.push_back(makeHero(1, Tile{12, 2, 0}, 30000, 1500));
	start.heroes.push_back(makeHero(2, Tile{4, 2, 0}, 4000, 1500));

	PlaceSpec blockedMine;
	blockedMine.id = 700;
	blockedMine.tile = Tile{14, 2, 0};
	blockedMine.kind = "mine";
	blockedMine.seen = true;
	blockedMine.gift.daily[Res::Gold] = 1000;
	start.places.push_back(blockedMine);

	PlaceSpec altMine;
	altMine.id = 701;
	altMine.tile = Tile{12, 5, 0};
	altMine.kind = "mine";
	altMine.seen = true;
	altMine.gift.daily[Res::Ore] = 2;
	start.places.push_back(altMine);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	state.stuckCarries[{2, 1}] = 12;
	state.stuckObjects[{1, 700}] = 12;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool retriedCarry = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * c = std::get_if<Carry>(&o);
		return c && c->captain == 1 && c->with == 0;
	});
	const Node blockedNode = atlas.placeNode(0);
	const Node altNode = atlas.placeNode(1);
	const bool wentBlocked = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->captain == 0 && l->to == blockedNode;
	});
	const bool wentAlt = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->captain == 0 && l->to == altNode;
	});
	EXPECT_FALSE(retriedCarry);
	EXPECT_FALSE(wentBlocked);
	EXPECT_TRUE(wentAlt);
}

TEST(Marshal, HiresHeroesBeforeSecondaryTownBuildingStarvesRoster)
{
	Start start = makeBaseStart(20, 10);
	start.day = 8;
	start.purse[Res::Gold] = 5500;
	start.purse[Res::Wood] = 20;
	start.purse[Res::Ore] = 20;

	TownSpec cap = makeTown(100, Tile{2, 2, 0});
	cap.builtToday = true;
	start.towns.push_back(cap);

	TownSpec second = makeTown(101, Tile{12, 2, 0});
	start.towns.push_back(second);

	start.heroes.push_back(makeHero(1, Tile{3, 2, 0}, 15000, 1500));
	start.heroes.push_back(makeHero(2, Tile{4, 2, 0}, 500, 1500));

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool hired = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		return std::holds_alternative<Call>(o);
	});
	EXPECT_TRUE(hired);
}

TEST(Marshal, CourierWithLargeArmyDoesNotEndTurnInsideEnemyAmbushRange)
{
	Start start = makeBaseStart(30, 8);
	start.day = 35;
	TownSpec home = makeTown(100, Tile{2, 4, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	start.heroes.push_back(makeHero(1, Tile{28, 4, 0}, 120000, 1500));
	start.heroes.push_back(makeHero(2, Tile{2, 4, 0}, 30000, 1000));

	PlaceSpec rival;
	rival.id = 800;
	rival.tile = Tile{14, 4, 0};
	rival.kind = "rival";
	rival.seen = true;
	rival.guard = 150000;
	rival.reach = 1500;
	start.places.push_back(rival);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool walkedIntoAmbush = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * c = std::get_if<Carry>(&o);
		return c && c->captain == 1 && c->with == 0;
	});
	EXPECT_FALSE(walkedIntoAmbush);
}

TEST(Marshal, PioneerScoutPrioritizesFogLookoutOverSmallPileInWeekOne)
{
	Start start = makeBaseStart(24, 12);
	start.day = 3;
	for(int y = 0; y < 12; ++y)
		for(int x = 14; x < 24; ++x)
			start.ground.seen[y * 24 + x] = 0;

	TownSpec home = makeTown(100, Tile{2, 6, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	start.heroes.push_back(makeHero(1, Tile{4, 6, 0}, 15000, 1500));
	start.heroes.push_back(makeHero(2, Tile{8, 6, 0}, 300, 1500));

	PlaceSpec pile;
	pile.id = 900;
	pile.tile = Tile{6, 6, 0};
	pile.kind = "pile";
	pile.seen = true;
	pile.gift.once[Res::Gold] = 500;
	start.places.push_back(pile);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool venturedToFog = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		if(const auto * v = std::get_if<Venture>(&o))
			return v->captain == 1;
		if(const auto * l = std::get_if<Leg>(&o))
			return l->captain == 1 && atlas.node(l->to).kind == NodeKind::Lookout;
		return false;
	});
	EXPECT_TRUE(venturedToFog);
}

TEST(Marshal, DoesNotCrashWhenHeroIsOffAtlasSuchAsOnBoat)
{
	Start start = makeBaseStart(16, 10);
	start.day = 40;
	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);
	start.heroes.push_back(makeHero(1, Tile{5, 5, 0}, 50000, 1500));

	PlaceSpec rival;
	rival.id = 910;
	rival.tile = Tile{6, 5, 0};
	rival.kind = "rival";
	rival.seen = true;
	rival.guard = 90000;
	rival.reach = 1500;
	start.places.push_back(rival);

	Atlas atlas(start);
	Position pos = first(atlas, 1);
	pos.captains[0].at = NoNode;
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	EXPECT_FALSE(rulebook.exposed(pos, pos.captains[0]));
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);
	EXPECT_TRUE(orders.empty() || !orders.empty());
}

TEST(Marshal, DoesNotCrashWhenZeroTownsExistInStart)
{
	Start start = makeBaseStart(16, 10);
	start.day = 60;
	start.purse[Res::Gold] = 10000;
	start.heroes.push_back(makeHero(1, Tile{5, 5, 0}, 50000, 1500));

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);
	const bool hired = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		return std::holds_alternative<Call>(o);
	});
	EXPECT_FALSE(hired);
}

TEST(Marshal, BuildsMageGuildFourBeforeUpgradingHighDwellings)
{
	Start start = makeBaseStart(16, 10);
	start.day = 22;
	start.purse[Res::Gold] = 12000;
	start.purse[Res::Wood] = 20;
	start.purse[Res::Ore] = 20;
	start.purse[Res::Mercury] = 20;
	start.purse[Res::Sulfur] = 20;
	start.purse[Res::Crystal] = 20;
	start.purse[Res::Gems] = 20;

	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;

	BuildingSpec mg4;
	mg4.id = 40;
	mg4.guild = 4;
	mg4.cost[Res::Gold] = 4000;
	mg4.cost[Res::Wood] = 5;
	mg4.cost[Res::Ore] = 5;
	home.buildings.push_back(mg4);

	BuildingSpec t7Up;
	t7Up.id = 41;
	t7Up.level = 6;
	t7Up.replaces = 36;
	t7Up.cost[Res::Gold] = 10000;
	home.buildings.push_back(t7Up);
	start.towns.push_back(home);
	start.heroes.push_back(makeHero(1, Tile{4, 2, 0}, 30000, 1500));

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	int builtId = -1;
	for(const Order & o : orders)
		if(const auto * r = std::get_if<Raise>(&o))
			builtId = start.towns[r->seat].buildings[r->building].id;
	EXPECT_EQ(builtId, 40);
}

TEST(Marshal, SkipsRecruitingInDoomedFrontlineTown)
{
	Start start = makeBaseStart(24, 10);
	start.day = 40;
	start.purse[Res::Gold] = 20000;

	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	home.garrison = Army(2000);
	home.waiting = {20, 10};
	start.towns.push_back(home);

	TownSpec safeBack = makeTown(101, Tile{22, 8, 0});
	for(BuildingSpec & b : safeBack.buildings)
		b.built = true;
	safeBack.waiting = {0, 0};
	start.towns.push_back(safeBack);
	start.heroes.push_back(makeHero(1, Tile{18, 8, 0}, 80000, 1500));

	PlaceSpec rival;
	rival.id = 920;
	rival.tile = Tile{6, 2, 0};
	rival.kind = "rival";
	rival.seen = true;
	rival.guard = 250000;
	rival.reach = 1500;
	start.places.push_back(rival);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool recruitedFront = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		const auto * l = std::get_if<Levy>(&o);
		return l && l->seat == 0;
	});
	EXPECT_FALSE(recruitedFront);
}

TEST(Marshal, HuntsRemainingFogLateGameWhenNoEnemyVisible)
{
	Start start = makeBaseStart(24, 12);
	start.day = 90;
	for(int y = 0; y < 12; ++y)
		for(int x = 16; x < 24; ++x)
			start.ground.seen[y * 24 + x] = 0;

	TownSpec home = makeTown(100, Tile{2, 6, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);
	start.heroes.push_back(makeHero(1, Tile{8, 6, 0}, 500000, 1500));

	PlaceSpec pile;
	pile.id = 930;
	pile.tile = Tile{5, 6, 0};
	pile.kind = "pile";
	pile.seen = true;
	pile.gift.once[Res::Gold] = 1000;
	start.places.push_back(pile);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool huntedFog = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		if(const auto * v = std::get_if<Venture>(&o))
			return v->captain == 0;
		if(const auto * l = std::get_if<Leg>(&o))
			return l->captain == 0 && atlas.node(l->to).kind == NodeKind::Lookout;
		return false;
	});
	EXPECT_TRUE(huntedFog);
}

TEST(Marshal, ImmediatelyRehiresSurrenderedHeroWithLargeArmyFromTavern)
{
	Start start = makeBaseStart(16, 10);
	start.day = 51;
	start.purse[Res::Gold] = 3000;
	start.rules.hireArmy = 120000;

	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);

	start.heroes.push_back(makeHero(1, Tile{4, 2, 0}, 1000, 1500));
	start.heroes.push_back(makeHero(2, Tile{5, 2, 0}, 1000, 1500));
	start.heroes.push_back(makeHero(3, Tile{6, 2, 0}, 1000, 1500));
	start.heroes.push_back(makeHero(4, Tile{7, 2, 0}, 1000, 1500));

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const bool rescued = std::any_of(orders.begin(), orders.end(), [](const Order & o)
	{
		return std::holds_alternative<Call>(o);
	});
	EXPECT_TRUE(rescued);
}

TEST(Marshal, HarvestsOwnedOutsideDwellingWithAffordableStock)
{
	Start start = makeBaseStart(20, 10);
	start.day = 15;
	start.purse[Res::Gold] = 10000;

	TownSpec home = makeTown(100, Tile{2, 2, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);
	start.heroes.push_back(makeHero(1, Tile{4, 2, 0}, 30000, 1500));
	start.heroes.push_back(makeHero(2, Tile{6, 2, 0}, 400, 1500));

	PlaceSpec ownedDwelling;
	ownedDwelling.id = 940;
	ownedDwelling.tile = Tile{9, 2, 0};
	ownedDwelling.kind = "dwelling";
	ownedDwelling.owner = Owner::Us;
	ownedDwelling.renewal = Renewal::Weekly;
	ownedDwelling.seen = true;
	Units u;
	u.available = 4;
	u.growth = 4;
	u.unitStrength = 900;
	u.unitCost[Res::Gold] = 500;
	ownedDwelling.gift.units.push_back(u);
	start.places.push_back(ownedDwelling);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node dwNode = atlas.placeNode(0);
	const bool visited = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->to == dwNode;
	});
	EXPECT_TRUE(visited);
}

TEST(Marshal, UsesOffensiveTownPortalToStrikeEnemyHeroThisTurn)
{
	Start start = makeBaseStart(36, 8);
	start.day = 45;
	start.rules.portalExpert.taken = 200;

	TownSpec back = makeTown(100, Tile{2, 4, 0});
	for(BuildingSpec & b : back.buildings)
		b.built = true;
	start.towns.push_back(back);

	TownSpec front = makeTown(101, Tile{30, 4, 0});
	for(BuildingSpec & b : front.buildings)
		b.built = true;
	start.towns.push_back(front);

	HeroSpec gen = makeHero(1, Tile{3, 4, 0}, 120000, 1500);
	gen.level = 12;
	gen.casts = true;
	gen.book = true;
	gen.mana = 60;
	gen.manaCap = 80;
	gen.spells.push_back(KnownSpell{"townPortal", 12, 3});
	start.heroes.push_back(gen);

	PlaceSpec rival;
	rival.id = 950;
	rival.tile = Tile{34, 4, 0};
	rival.kind = "rival";
	rival.seen = true;
	rival.guard = 80000;
	rival.reach = 1500;
	start.places.push_back(rival);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node frontNode = atlas.seatNode(1);
	const Node rivalNode = atlas.placeNode(0);
	const bool portaledFront = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * c = std::get_if<Cast>(&o);
		return c && c->spell == "townPortal" && c->node == frontNode;
	});
	const bool struckRival = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->to == rivalNode;
	});
	EXPECT_TRUE(portaledFront);
	EXPECT_TRUE(struckRival);
}

TEST(Marshal, GeneralDoesNotParkInEvenEnemyFirstStrikeRange)
{
	Start start = makeBaseStart(30, 8);
	start.day = 40;
	TownSpec home = makeTown(100, Tile{2, 4, 0});
	for(BuildingSpec & b : home.buildings)
		b.built = true;
	start.towns.push_back(home);
	start.heroes.push_back(makeHero(1, Tile{6, 4, 0}, 80000, 1500));

	PlaceSpec bait;
	bait.id = 960;
	bait.tile = Tile{14, 4, 0};
	bait.kind = "pile";
	bait.seen = true;
	bait.gift.once[Res::Gold] = 2000;
	start.places.push_back(bait);

	PlaceSpec rival;
	rival.id = 961;
	rival.tile = Tile{26, 4, 0};
	rival.kind = "rival";
	rival.seen = true;
	rival.guard = 78000;
	rival.reach = 1500;
	start.places.push_back(rival);

	Atlas atlas(start);
	const Position pos = first(atlas, 1);
	const RatioOdds odds;
	const Rulebook rulebook(atlas, odds);
	MarshalState state;
	state.general = 1;
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state);

	const Node baitNode = atlas.placeNode(0);
	const bool tookBait = std::any_of(orders.begin(), orders.end(), [&](const Order & o)
	{
		const auto * l = std::get_if<Leg>(&o);
		return l && l->to == baitNode;
	});
	EXPECT_FALSE(tookBait);
}

}
}
