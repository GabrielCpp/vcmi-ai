#include "scripted_game.h"
#include "vanguard/kingdom/intent.h"

#include <gtest/gtest.h>

using namespace vanguard;

namespace
{

const std::vector<Dwelling> NoDwellings;

Aim aim(AimKind kind, ObjectId hero, ObjectId target, Tile tile, int days, double worth)
{
	Aim a;
	a.kind = kind;
	a.hero = hero;
	a.target = target;
	a.tile = tile;
	a.days = days;
	a.worth = worth;
	return a;
}

Resources gold(int64_t amount)
{
	Resources r;
	r[Res::Gold] = amount;
	return r;
}

Town townWith(ObjectId id)
{
	Town town;
	town.id = id;
	town.canBuildToday = true;
	return town;
}

BuildOption income(int id, int64_t cost, int64_t daily)
{
	BuildOption b;
	b.id = id;
	b.kind = BuildKind::Income;
	b.cost = gold(cost);
	b.dailyGold = daily;
	return b;
}

}

TEST(Ranking, OrdersByRateAndDropsNonPositive)
{
	const Aim slow = aim(AimKind::Collect, 1, 5, {0, 0, 0}, 3, 400);
	const Aim quick = aim(AimKind::Collect, 1, 6, {1, 0, 0}, 0, 300);
	const Aim useless = aim(AimKind::Collect, 1, 7, {2, 0, 0}, 0, 0);
	const std::vector<Aim> ranked = rank({slow, useless, quick});
	ASSERT_EQ(ranked.size(), 2u);
	EXPECT_EQ(ranked[0].target, 6);
	EXPECT_EQ(ranked[1].target, 5);
}

TEST(Ranking, TiesGoToTheSmallerTargetThenTileThenHero)
{
	const Aim a = aim(AimKind::Collect, 2, 9, {0, 0, 0}, 0, 100);
	const Aim b = aim(AimKind::Collect, 2, 4, {5, 5, 0}, 0, 100);
	const Aim c = aim(AimKind::Collect, 2, 4, {1, 5, 0}, 0, 100);
	const Aim d = aim(AimKind::Collect, 1, 4, {1, 5, 0}, 0, 100);
	const std::vector<Aim> ranked = rank({a, b, c, d});
	ASSERT_EQ(ranked.size(), 4u);
	EXPECT_EQ(ranked[0], d);
	EXPECT_EQ(ranked[1], c);
	EXPECT_EQ(ranked[2], b);
	EXPECT_EQ(ranked[3], a);
}

TEST(Posting, OneAimPerHeroAndNoSharedTarget)
{
	const Aim first = aim(AimKind::Collect, 1, 5, {3, 3, 0}, 0, 900);
	const Aim sameHero = aim(AimKind::Collect, 1, 6, {4, 3, 0}, 0, 800);
	const Aim sameTarget = aim(AimKind::Collect, 2, 5, {3, 3, 0}, 0, 700);
	const Aim other = aim(AimKind::Collect, 2, 7, {6, 6, 0}, 0, 600);
	const std::vector<Aim> posted = post(rank({first, sameHero, sameTarget, other}));
	ASSERT_EQ(posted.size(), 2u);
	EXPECT_EQ(posted[0], first);
	EXPECT_EQ(posted[1], other);
}

TEST(Outlay, BuysOnlyOneOfTwoBuildsTheGoldCovers)
{
	Town a = townWith(1);
	a.builds = {income(10, 1000, 200)};
	Town b = townWith(2);
	b.builds = {income(10, 1000, 200)};
	Purse purse;
	purse.free = gold(1500);
	const std::vector<Purchase> plan = Outlay::plan({b, a}, 1, purse, Yield{});
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan[0], Purchase(Build{1, 10}));
	EXPECT_EQ(purse.free[Res::Gold], 0);
	EXPECT_EQ(purse.held[Res::Gold], 500);
}

TEST(Outlay, EnlistCapsEachLevelByThePurseHighestLevelFirst)
{
	Town town = townWith(3);
	RecruitOption low;
	low.level = 1;
	low.available = 10;
	low.unitCost = gold(100);
	low.unitStrength = 50;
	RecruitOption high;
	high.level = 2;
	high.available = 5;
	high.unitCost = gold(300);
	high.unitStrength = 200;
	town.recruits = {low, high};
	Purse purse;
	purse.free = gold(1000);
	const Enlistment enlistment = Outlay::enlist(town, purse);
	ASSERT_EQ(enlistment.recruits.size(), 2u);
	EXPECT_EQ(enlistment.recruits[0], (Recruit{3, 2, 3}));
	EXPECT_EQ(enlistment.recruits[1], (Recruit{3, 1, 1}));
	EXPECT_EQ(enlistment.strength, 3 * 200 + 50);
	EXPECT_EQ(purse.free[Res::Gold], 0);
}

TEST(Outlay, PlanNeverRecruits)
{
	Town town = townWith(3);
	RecruitOption option;
	option.available = 10;
	option.unitCost = gold(100);
	option.unitStrength = 50;
	town.recruits = {option};
	Purse purse;
	purse.free = gold(1000);
	EXPECT_TRUE(Outlay::plan({town}, 1, purse, Yield{}).empty());
	EXPECT_EQ(purse.free[Res::Gold], 1000);
}

TEST(Outlay, UncoveredIncomeBuildIsHeldAndTheDwellingComesFromTheRest)
{
	Town town = townWith(1);
	BuildOption bigIncome = income(10, 1000, 200);
	bigIncome.cost[Res::Wood] = 5;
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.cost = gold(500);
	town.builds = {bigIncome, dwelling};
	Purse purse;
	purse.free = gold(1500);
	purse.free[Res::Wood] = 2;
	const std::vector<Purchase> plan = Outlay::plan({town}, 1, purse, Yield{});
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan[0], Purchase(Build{1, 20}));
	EXPECT_EQ(purse.held[Res::Gold], 1000);
	EXPECT_EQ(purse.held[Res::Wood], 2);
	EXPECT_EQ(purse.free[Res::Gold], 0);
}

TEST(Outlay, UncoveredIncomeBuildLeavesTooLittleForTheDwelling)
{
	Town town = townWith(1);
	BuildOption bigIncome = income(10, 1000, 200);
	bigIncome.cost[Res::Wood] = 5;
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.cost = gold(600);
	town.builds = {bigIncome, dwelling};
	Purse purse;
	purse.free = gold(1500);
	purse.free[Res::Wood] = 2;
	EXPECT_TRUE(Outlay::plan({town}, 1, purse, Yield{}).empty());
}

TEST(Outlay, BuildThatOpensIncomeBeatsADwellingWhenNoIncomeBuildIsListed)
{
	Town town = townWith(1);
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.level = 3;
	dwelling.cost = gold(500);
	BuildOption opener;
	opener.id = 30;
	opener.cost = gold(1000);
	opener.opensDailyGold = 100;
	town.builds = {dwelling, opener};
	Purse purse;
	purse.free = gold(5000);
	const std::vector<Purchase> plan = Outlay::plan({town}, 1, purse, Yield{});
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan[0], Purchase(Build{1, 30}));
}

TEST(Outlay, HighestOpensLevelBeatsAFortWhenNoDwellingIsAffordable)
{
	Town town = townWith(1);
	BuildOption fort;
	fort.id = 22;
	fort.kind = BuildKind::Fort;
	fort.cost = gold(100);
	BuildOption low;
	low.id = 31;
	low.cost = gold(200);
	low.opensLevel = 2;
	BuildOption high = low;
	high.id = 32;
	high.opensLevel = 4;
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.cost = gold(5000);
	town.builds = {fort, low, high, dwelling};
	Purse purse;
	purse.free = gold(1000);
	const std::vector<Purchase> plan = Outlay::plan({town}, 1, purse, Yield{});
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan[0], Purchase(Build{1, 32}));
}

TEST(Outlay, HiresWhileTheHeroCountIsUnderTheCap)
{
	Town town = townWith(1);
	town.canBuildToday = false;
	town.canHire = true;
	town.hireCost = gold(500);
	Purse purse;
	purse.free = gold(2000);
	const std::vector<Purchase> plan = Outlay::plan({town}, 2, purse, Yield{});
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan[0], Purchase(Hire{1}));
	EXPECT_EQ(purse.free[Res::Gold], 1500);
}

TEST(Outlay, DoesNotHireAtTheCap)
{
	Town town = townWith(1);
	town.canBuildToday = false;
	town.canHire = true;
	town.hireCost = gold(500);
	Purse purse;
	purse.free = gold(2000);
	EXPECT_TRUE(Outlay::plan({town}, 4, purse, Yield{}).empty());
	EXPECT_EQ(purse.free[Res::Gold], 2000);
}

TEST(Outlay, ASeatUnderTheCapHiresBeforeItBuilds)
{
	Town town = townWith(1);
	town.canHire = true;
	town.hireCost = gold(1000);
	town.builds = {income(10, 1000, 200)};
	Purse purse;
	purse.free = gold(1000);
	const std::vector<Purchase> plan = Outlay::plan({town}, 3, purse, Yield{});
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan[0], Purchase(Hire{1}));
}

TEST(Outlay, IncomeBuildBeatsDwellingOnlyWhenItPaysBackInTheHorizon)
{
	Town town = townWith(1);
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.level = 3;
	dwelling.cost = gold(500);
	BuildOption lowerDwelling = dwelling;
	lowerDwelling.id = 21;
	lowerDwelling.level = 1;
	BuildOption fort;
	fort.id = 22;
	fort.kind = BuildKind::Fort;
	fort.cost = gold(100);

	town.builds = {income(10, 5000, 100), dwelling, lowerDwelling, fort};
	Purse rich;
	rich.free = gold(6000);
	EXPECT_EQ(Outlay::plan({town}, 1, rich, Yield{})[0], Purchase(Build{1, 20}));

	town.builds = {income(10, 2000, 100), dwelling, lowerDwelling, fort};
	Purse again;
	again.free = gold(6000);
	EXPECT_EQ(Outlay::plan({town}, 1, again, Yield{})[0], Purchase(Build{1, 10}));

	town.builds = {fort};
	Purse poor;
	poor.free = gold(100);
	EXPECT_EQ(Outlay::plan({town}, 1, poor, Yield{})[0], Purchase(Build{1, 22}));
}

TEST(Sources, OpenSkipsAGuardTheHeroLoses)
{
	ScriptedOptions options;
	options.sight = 20;
	options.heroStrength = 1000;
	ScriptedGame game({
		"##########",
		"#H..3..M.#",
		"##########",
	}, options);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const std::vector<Guard> guards = game.guards();
	const std::vector<Town> towns = game.towns();
	const std::vector<Hero> heroes = game.heroes();
	const Resources liquid;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, liquid, forecast, yield, banned};
	const Hero hero = game.heroes().front();
	EXPECT_TRUE(OpenSource().propose(hero, situation).empty());
	EXPECT_TRUE(CollectSource().propose(hero, situation).empty());
}

TEST(Sources, GatherProposesSmallGarrisonForAStrongHero)
{
	ScriptedOptions options;
	options.sight = 20;
	options.heroStrength = 4000;
	options.garrison = 900;
	ScriptedGame game({
		"#####",
		"#HT.#",
		"#####",
	}, options);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const std::vector<Guard> guards = game.guards();
	const std::vector<Town> towns = game.towns();
	const std::vector<Hero> heroes = game.heroes();
	const Resources liquid;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, liquid, forecast, yield, banned};
	Hero hero = game.heroes().front();
	EXPECT_EQ(GatherSource().propose(hero, situation).size(), 1u);
	hero.strength = 3600;
	EXPECT_EQ(GatherSource().propose(hero, situation).size(), 1u);
	hero.strength = 0;
	EXPECT_EQ(GatherSource().propose(hero, situation).size(), 1u);
}

TEST(Sources, OnlyTheStrongestHeroGathers)
{
	ScriptedOptions options;
	options.sight = 20;
	options.heroStrength = 1000;
	options.garrison = 900;
	ScriptedGame game({
		"#######",
		"#HT..H#",
		"#######",
	}, options);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const std::vector<Guard> guards = game.guards();
	const std::vector<Town> towns = game.towns();
	std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 2u);
	heroes[0].strength = 1000;
	heroes[1].strength = 800;
	const Resources liquid;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, liquid, forecast, yield, banned};
	EXPECT_EQ(GatherSource().propose(heroes[0], situation).size(), 1u);
	EXPECT_TRUE(GatherSource().propose(heroes[1], situation).empty());
}

TEST(Sources, AWeakerHeroGathersWhenTheStrongestIsDaysAway)
{
	ScriptedOptions options;
	options.sight = 20;
	options.heroStrength = 1000;
	options.garrison = 900;
	options.tilesPerDay = 1;
	ScriptedGame game({
		"###########",
		"#H.....T.H#",
		"###########",
	}, options);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const std::vector<Guard> guards = game.guards();
	const std::vector<Town> towns = game.towns();
	std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 2u);
	heroes[0].strength = 1000;
	heroes[1].strength = 800;
	const Resources liquid;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, liquid, forecast, yield, banned};
	EXPECT_TRUE(GatherSource().propose(heroes[0], situation).empty());
	EXPECT_EQ(GatherSource().propose(heroes[1], situation).size(), 1u);
}

namespace
{

double gatherWorth(char gate, int64_t garrison)
{
	ScriptedOptions options;
	options.sight = 20;
	options.heroStrength = 1000;
	options.garrison = garrison;
	ScriptedGame game({
		"###########",
		std::string("#HT.") + gate + "..g.#",
		"###########",
	}, options);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const std::vector<Guard> guards = game.guards();
	const std::vector<Town> towns = game.towns();
	const std::vector<Hero> heroes = game.heroes();
	const Resources liquid;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, liquid, forecast, yield, banned};
	const std::vector<Aim> aims = GatherSource().propose(heroes.front(), situation);
	return aims.size() == 1 ? aims.front().worth : -1.0;
}

}

TEST(Sources, GatherWorthRisesWhenTheMusterOpensAGate)
{
	const double opens = gatherWorth('2', 2000);
	const double tooStrong = gatherWorth('9', 2000);
	EXPECT_DOUBLE_EQ(tooStrong, 1000.0);
	EXPECT_GT(opens, tooStrong);
}

TEST(Sources, GatherGainCountsOnlyRecruitsThePurseCanPay)
{
	ScriptedOptions options;
	options.sight = 20;
	options.heroStrength = 1000;
	RecruitOption recruit;
	recruit.available = 10;
	recruit.unitCost = gold(100);
	recruit.unitStrength = 400;
	options.recruits = {recruit};
	ScriptedGame game({
		"#####",
		"#HT.#",
		"#####",
	}, options);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const std::vector<Guard> guards = game.guards();
	const std::vector<Town> towns = game.towns();
	const std::vector<Hero> heroes = game.heroes();
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;

	const Resources poor = gold(500);
	const Situation modest{game, land, prizes, guards, towns, NoDwellings, heroes, poor, forecast, yield, banned};
	const std::vector<Aim> aims = GatherSource().propose(heroes.front(), modest);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_DOUBLE_EQ(aims.front().worth, 5 * 400 * GoldPerStrength);

	const Resources none;
	const Situation broke{game, land, prizes, guards, towns, NoDwellings, heroes, none, forecast, yield, banned};
	EXPECT_TRUE(GatherSource().propose(heroes.front(), broke).empty());
}

TEST(Outlay, TroopsOnOfferAreSetAsideBeforeADwelling)
{
	Town town = townWith(1);
	RecruitOption pikes;
	pikes.level = 0;
	pikes.available = 10;
	pikes.unitCost = gold(100);
	pikes.unitStrength = 80;
	town.recruits = {pikes};
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.cost = gold(500);
	town.builds = {dwelling};
	Purse purse;
	purse.free = gold(1200);
	const std::vector<Purchase> plan = Outlay::plan({town}, 4, purse, Yield{});
	EXPECT_TRUE(plan.empty());
	EXPECT_EQ(purse.free[Res::Gold], 1200);
}

TEST(Outlay, ADwellingIsBuiltFromWhatTheTroopsOnOfferLeave)
{
	Town town = townWith(1);
	RecruitOption pikes;
	pikes.level = 0;
	pikes.available = 10;
	pikes.unitCost = gold(100);
	pikes.unitStrength = 80;
	town.recruits = {pikes};
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.cost = gold(500);
	town.builds = {dwelling};
	Purse purse;
	purse.free = gold(1500);
	const std::vector<Purchase> plan = Outlay::plan({town}, 4, purse, Yield{});
	ASSERT_EQ(plan.size(), 1u);
	EXPECT_EQ(plan[0], Purchase(Build{1, 20}));
	EXPECT_EQ(purse.free[Res::Gold], 1000);
}

TEST(Outlay, TroopsOnOfferInAnotherTownAreSetAsideToo)
{
	Town first = townWith(1);
	BuildOption dwelling;
	dwelling.id = 20;
	dwelling.kind = BuildKind::Dwelling;
	dwelling.cost = gold(500);
	first.builds = {dwelling};
	Town second = townWith(2);
	second.canBuildToday = false;
	RecruitOption pikes;
	pikes.level = 0;
	pikes.available = 10;
	pikes.unitCost = gold(100);
	pikes.unitStrength = 80;
	second.recruits = {pikes};
	Purse purse;
	purse.free = gold(1200);
	const std::vector<Purchase> plan = Outlay::plan({first, second}, 6, purse, Yield{});
	EXPECT_TRUE(plan.empty());
}

TEST(Outlay, SellsWhatTheTownsWillNeverSpend)
{
	Town town;
	town.stillToBuild[Res::Wood] = 10;
	Resources stock;
	stock[Res::Wood] = 30;
	stock[Res::Gems] = 4;
	stock[Res::Gold] = 900;
	Resources prices;
	prices[Res::Wood] = 25;
	prices[Res::Gems] = 50;

	const std::vector<Sale> sales = Outlay::sales({town}, NoDwellings, stock, prices);

	EXPECT_EQ(sales, (std::vector<Sale>{Sale{Res::Wood, 20}, Sale{Res::Gems, 4}}));
}

TEST(Outlay, SellsNothingWithoutAPrice)
{
	Town town;
	Resources stock;
	stock[Res::Wood] = 30;

	EXPECT_TRUE(Outlay::sales({town}, NoDwellings, stock, Resources{}).empty());
}

TEST(Outlay, KeepsWhatTheCreaturesOnSaleCost)
{
	RecruitOption angel;
	angel.available = 3;
	angel.unitCost[Res::Gems] = 1;
	angel.unitCost[Res::Gold] = 3000;
	Town town;
	town.recruits = {angel};
	RecruitOption giant;
	giant.available = 2;
	giant.unitCost[Res::Gems] = 2;
	Dwelling dwelling;
	dwelling.recruits = {giant};
	Resources stock;
	stock[Res::Gems] = 10;
	Resources prices;
	prices[Res::Gems] = 50;

	const std::vector<Sale> sales = Outlay::sales({town}, {dwelling}, stock, prices);

	EXPECT_EQ(sales, (std::vector<Sale>{Sale{Res::Gems, 3}}));
}

namespace
{

UpgradeOption upgradeOf(ObjectId holder, int slot, int64_t cost, int64_t gain)
{
	UpgradeOption option;
	option.holder = holder;
	option.slot = slot;
	option.count = 10;
	option.cost = gold(cost);
	option.gain = gain;
	return option;
}

}

TEST(Outlay, MusterBuysTheCheapestStrengthAmongUpgradesThenRecruits)
{
	Town town = townWith(3);
	RecruitOption pikes;
	pikes.level = 1;
	pikes.available = 10;
	pikes.unitCost = gold(100);
	pikes.unitStrength = 80;
	town.recruits = {pikes};
	town.upgrades = {upgradeOf(7, 0, 400, 300), upgradeOf(7, 1, 200, 600), upgradeOf(NoObject, 2, 100, 100)};
	Purse purse;
	purse.free = gold(1000);

	const Muster muster = Outlay::muster(town, 7, purse);

	ASSERT_EQ(muster.purchases.size(), 4u);
	EXPECT_EQ(muster.purchases[0], Purchase(Upgrade{3, 7, 1}));
	EXPECT_EQ(muster.purchases[1], Purchase(Upgrade{3, NoObject, 2}));
	EXPECT_EQ(muster.purchases[2], Purchase(Upgrade{3, 7, 0}));
	EXPECT_EQ(muster.purchases[3], Purchase(Recruit{3, 1, 3}));
	EXPECT_EQ(muster.strength, 600 + 100 + 300 + 3 * 80);
	EXPECT_EQ(purse.free[Res::Gold], 0);
}

TEST(Outlay, MusterLeavesAnotherHerosTroopsAndWhatThePurseCannotPay)
{
	Town town = townWith(3);
	town.upgrades = {upgradeOf(8, 0, 100, 900), upgradeOf(7, 1, 600, 500), upgradeOf(7, 2, 300, 200)};
	Purse purse;
	purse.free = gold(500);

	const Muster muster = Outlay::muster(town, 7, purse);

	ASSERT_EQ(muster.purchases.size(), 1u);
	EXPECT_EQ(muster.purchases[0], Purchase(Upgrade{3, 7, 2}));
	EXPECT_EQ(muster.strength, 200);
	EXPECT_EQ(purse.free[Res::Gold], 200);
}

TEST(Outlay, KeepsWhatTheUpgradesCost)
{
	Town town;
	UpgradeOption option;
	option.cost[Res::Gems] = 3;
	town.upgrades = {option};
	Resources stock;
	stock[Res::Gems] = 5;
	Resources prices;
	prices[Res::Gems] = 50;

	EXPECT_EQ(Outlay::sales({town}, NoDwellings, stock, prices), (std::vector<Sale>{Sale{Res::Gems, 2}}));
}

TEST(Sources, GatherGainCountsAnUpgradeThePurseCanPay)
{
	ScriptedOptions options;
	options.sight = 20;
	options.heroStrength = 1000;
	ScriptedGame game({
		"#####",
		"#HT.#",
		"#####",
	}, options);
	const ObjectId hero = game.idAt({1, 1, 0});
	game.offerUpgrade(game.idAt({2, 1, 0}), upgradeOf(hero, 0, 400, 900));
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const std::vector<Guard> guards = game.guards();
	const std::vector<Town> towns = game.towns();
	const std::vector<Hero> heroes = game.heroes();
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;

	const Resources rich = gold(400);
	const Situation able{game, land, prizes, guards, towns, NoDwellings, heroes, rich, forecast, yield, banned};
	const std::vector<Aim> aims = GatherSource().propose(heroes.front(), able);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_DOUBLE_EQ(aims.front().worth, 900 * GoldPerStrength);

	const Resources poor = gold(399);
	const Situation unable{game, land, prizes, guards, towns, NoDwellings, heroes, poor, forecast, yield, banned};
	EXPECT_TRUE(GatherSource().propose(heroes.front(), unable).empty());
}

namespace
{

RecruitOption pikes(int available)
{
	RecruitOption option;
	option.level = 1;
	option.available = available;
	option.unitCost = gold(100);
	option.unitStrength = 80;
	return option;
}

}

TEST(Outlay, GarrisonsBuyTheTroopsInTownAndLeaveAHerosUpgrade)
{
	Town town = townWith(3);
	town.recruits = {pikes(10)};
	town.upgrades = {upgradeOf(7, 0, 100, 900), upgradeOf(NoObject, 1, 300, 500)};
	Purse purse;
	purse.free = gold(1000);

	const std::vector<Purchase> bought = Outlay::garrisons({town}, 4, purse);

	ASSERT_EQ(bought.size(), 2u);
	EXPECT_EQ(bought[0], Purchase(Upgrade{3, NoObject, 1}));
	EXPECT_EQ(bought[1], Purchase(Recruit{3, 1, 7}));
	EXPECT_EQ(purse.free[Res::Gold], 0);
}

TEST(Outlay, GarrisonsLeaveTheHirePriceOnlyWhenNoHeroesRemain)
{
	Town town = townWith(3);
	town.recruits = {pikes(10)};
	town.canHire = true;
	town.hireCost = gold(2500);
	Purse empty;
	empty.free = gold(3000);

	const std::vector<Purchase> saved = Outlay::garrisons({town}, 0, empty);

	ASSERT_EQ(saved.size(), 1u);
	EXPECT_EQ(saved[0], Purchase(Recruit{3, 1, 5}));
	EXPECT_EQ(empty.held[Res::Gold], 2500);

	Purse active;
	active.free = gold(3000);
	EXPECT_EQ(Outlay::garrisons({town}, 1, active), (std::vector<Purchase>{Recruit{3, 1, 10}}));

	Purse hireSpare;
	hireSpare.free = gold(3000);
	EXPECT_TRUE(Outlay::hires({town}, 1, hireSpare).empty());

	Purse hireEnough;
	hireEnough.free = gold(3500);
	EXPECT_EQ(Outlay::hires({town}, 1, hireEnough), (std::vector<Purchase>{Hire{3}}));
}

TEST(Outlay, GarrisonsFrontlineAndHiresSafestTownFirst)
{
	Town safe = townWith(1);
	safe.tile = {0, 0, 0};
	safe.canHire = true;
	safe.hireCost = gold(2500);
	safe.recruits = {pikes(10)};
	safe.garrisonStrength = 6000;

	Town front = townWith(2);
	front.tile = {10, 0, 0};
	front.canHire = true;
	front.hireCost = gold(2500);
	front.recruits = {pikes(10)};

	Prize enemy;
	enemy.id = 99;
	enemy.kind = PrizeKind::Hero;
	enemy.owner = Owner::Other;
	enemy.tile = {11, 0, 0};
	enemy.ownGuard = 5000;

	Purse hirePurse;
	hirePurse.free = gold(4500);
	EXPECT_EQ(Outlay::hires({safe, front}, 1, hirePurse, {enemy}), (std::vector<Purchase>{Hire{1}}));

	Purse garrisonPurse;
	garrisonPurse.free = gold(1000);
	EXPECT_EQ(Outlay::garrisons({safe, front}, 8, garrisonPurse, {enemy}), (std::vector<Purchase>{Recruit{2, 1, 10}}));

	Purse onlyFrontPurse;
	onlyFrontPurse.free = gold(4500);
	EXPECT_TRUE(Outlay::hires({front}, 1, onlyFrontPurse, {enemy}).empty());

	Purse zeroHeroPurse;
	zeroHeroPurse.free = gold(4500);
	EXPECT_EQ(Outlay::hires({front}, 0, zeroHeroPurse, {enemy}), (std::vector<Purchase>{Hire{2}}));
}

TEST(CarrySource, CarriesFromWeakerHeroToStrongestLeaderOnly)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"########",
		"#H..H..#",
		"########",
	}, options);
	const std::vector<Hero> base = game.heroes();
	ASSERT_EQ(base.size(), 2u);
	std::vector<Hero> heroes = base;
	heroes[0].strength = 10000;
	heroes[1].strength = 4000;
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};

	EXPECT_TRUE(CarrySource().propose(heroes[0], situation).empty());
	const std::vector<Aim> aims = CarrySource().propose(heroes[1], situation);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_EQ(aims[0].kind, AimKind::Carry);
	EXPECT_EQ(aims[0].hero, heroes[1].id);
	EXPECT_EQ(aims[0].target, heroes[0].id);
	EXPECT_NEAR(aims[0].worth, 4000.0 * GoldPerStrength, 1e-6);

	banned.insert(Ban{heroes[1].id, heroes[0].id, heroes[0].tile});
	EXPECT_TRUE(CarrySource().propose(heroes[1], situation).empty());
}

TEST(CarrySource, ScalesWorthContinuouslyWithStrengthShare)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"########",
		"#H..H..#",
		"########",
	}, options);
	const std::vector<Hero> base = game.heroes();
	ASSERT_EQ(base.size(), 2u);
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;

	std::vector<Hero> scout = base;
	scout[0].strength = 10000;
	scout[1].strength = 200;
	const Situation scoutSit{game, land, prizes, guards, towns, NoDwellings, scout, gold(0), forecast, yield, banned};
	const auto scoutAims = CarrySource().propose(scout[1], scoutSit);
	ASSERT_EQ(scoutAims.size(), 1u);

	std::vector<Hero> courier = base;
	courier[0].strength = 10000;
	courier[1].strength = 5000;
	const Situation courierSit{game, land, prizes, guards, towns, NoDwellings, courier, gold(0), forecast, yield, banned};
	const auto courierAims = CarrySource().propose(courier[1], courierSit);
	ASSERT_EQ(courierAims.size(), 1u);

	EXPECT_LT(scoutAims[0].worth, 200.0);
	EXPECT_GT(courierAims[0].worth, 2000.0);
}

TEST(CarrySource, SkipsEmptyCargoAndValuesTransferableStrength)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"########",
		"#H..H..#",
		"########",
	}, options);
	const std::vector<Hero> base = game.heroes();
	ASSERT_EQ(base.size(), 2u);
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;

	std::vector<Hero> empty = base;
	empty[0].strength = 10000;
	empty[1].strength = 500;
	empty[1].cargoStrength = 0;
	empty[1].carriesArtifacts = false;
	const Situation emptySit{game, land, prizes, guards, towns, NoDwellings, empty, gold(0), forecast, yield, banned};
	EXPECT_TRUE(CarrySource().propose(empty[1], emptySit).empty());

	std::vector<Hero> relic = empty;
	relic[1].carriesArtifacts = true;
	const Situation relicSit{game, land, prizes, guards, towns, NoDwellings, relic, gold(0), forecast, yield, banned};
	const auto relicAims = CarrySource().propose(relic[1], relicSit);
	ASSERT_EQ(relicAims.size(), 1u);
	EXPECT_GT(relicAims[0].worth, 0.0);

	std::vector<Hero> partial = base;
	partial[0].strength = 10000;
	partial[1].strength = 5000;
	partial[1].cargoStrength = 2000;
	const Situation partialSit{game, land, prizes, guards, towns, NoDwellings, partial, gold(0), forecast, yield, banned};
	const auto partialAims = CarrySource().propose(partial[1], partialSit);
	ASSERT_EQ(partialAims.size(), 1u);
	EXPECT_NEAR(partialAims[0].worth, 2000.0 * GoldPerStrength, 1e-6);
}

TEST(CarrySource, PrefersHigherLevelHeroOverStrongerCourier)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"########",
		"#H..H..#",
		"########",
	}, options);
	const std::vector<Hero> base = game.heroes();
	ASSERT_EQ(base.size(), 2u);
	std::vector<Hero> heroes = base;
	heroes[0].level = 5;
	heroes[0].strength = 3000;
	heroes[1].level = 1;
	heroes[1].strength = 10000;
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};

	EXPECT_TRUE(CarrySource().propose(heroes[0], situation).empty());
	const std::vector<Aim> aims = CarrySource().propose(heroes[1], situation);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_EQ(aims[0].hero, heroes[1].id);
	EXPECT_EQ(aims[0].target, heroes[0].id);
}

TEST(CarrySource, SkipsCarryWhenLeaderSlotsAreFullOfStrongerStacks)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"########",
		"#H.H...#",
		"########",
	}, options);
	std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 2u);
	heroes[0].level = 10;
	heroes[0].strength = 70000;
	heroes[0].armySlots = 7;
	for(int i = 0; i < 7; ++i)
		heroes[0].stacks.push_back({i, 100 + i, 10, 1000});
	heroes[1].level = 1;
	heroes[1].strength = 5000;
	heroes[1].cargoStrength = 4900;
	heroes[1].keepSlot = 0;
	heroes[1].stacks = {{0, 200, 10, 500}};
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};

	EXPECT_TRUE(CarrySource().propose(heroes[1], situation).empty());
}

TEST(CarrySource, ValuesCarryByActualNetRegroupGain)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"########",
		"#H.H...#",
		"########",
	}, options);
	std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 2u);
	heroes[0].level = 10;
	heroes[0].strength = 70000;
	heroes[0].armySlots = 7;
	for(int i = 0; i < 7; ++i)
		heroes[0].stacks.push_back({i, 100 + i, 10, 1000});
	heroes[1].level = 1;
	heroes[1].strength = 18000;
	heroes[1].cargoStrength = 17900;
	heroes[1].keepSlot = 1;
	heroes[1].stacks = {{0, 200, 15, 1000}, {1, 201, 6, 500}};
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};

	const std::vector<Aim> aims = CarrySource().propose(heroes[1], situation);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_NEAR(aims[0].worth, 5000.0 * GoldPerStrength, 1e-6);
}

TEST(CarrySource, CarriesToNextRankedHeroWhenLeaderSlotsAreFull)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"#########",
		"#H.H..H.#",
		"#########",
	}, options);
	std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 3u);
	heroes[0].level = 10;
	heroes[0].strength = 70000;
	heroes[0].armySlots = 7;
	for(int i = 0; i < 7; ++i)
		heroes[0].stacks.push_back({i, 100 + i, 10, 1000});
	heroes[1].level = 5;
	heroes[1].strength = 10000;
	heroes[1].armySlots = 7;
	heroes[1].stacks = {{0, 300, 10, 1000}};
	heroes[2].level = 1;
	heroes[2].strength = 5000;
	heroes[2].cargoStrength = 4900;
	heroes[2].keepSlot = 0;
	heroes[2].stacks = {{0, 200, 10, 500}};
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};

	const std::vector<Aim> aims = CarrySource().propose(heroes[2], situation);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_EQ(aims[0].target, heroes[1].id);
	EXPECT_NEAR(aims[0].worth, 4500.0 * GoldPerStrength, 1e-6);
}

TEST(CarrySource, PicksHighestRateReceiverForChaining)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"###############",
		"#H..........HH#",
		"###############",
	}, options);
	std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 3u);
	heroes[0].level = 10;
	heroes[0].strength = 40000;
	heroes[1].level = 5;
	heroes[1].strength = 20000;
	heroes[2].level = 1;
	heroes[2].strength = 10000;
	heroes[2].cargoStrength = 9000;
	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};

	const std::vector<Aim> aims = CarrySource().propose(heroes[2], situation);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_EQ(aims[0].target, heroes[1].id);
}

TEST(ExploreSource, CapsInflatedStartingDensity)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 3;
	ScriptedGame game({
		"##########",
		"#H..M....#",
		"#........#",
		"##########",
	}, options);
	const std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 1u);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	ASSERT_FALSE(prizes.empty());
	Yield yield;
	yield.unseenPerTile = 25.0;
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	const StrengthForecast forecast;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};
	const auto aims = ExploreSource().propose(heroes[0], situation);
	ASSERT_FALSE(aims.empty());
	EXPECT_GT(yield.density(land, prizes), yield.unseenPerTile * 2.0);
	EXPECT_LE(aims[0].worth, yield.unseenPerTile * 2.0 * 121.0);
	EXPECT_LT(aims[0].worth, yield.density(land, prizes) * 10.0);
}

TEST(ExploreSource, ValuesRemainingFogWhenNoEnemyTownVisible)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 2;
	ScriptedGame game({
		"##########",
		"#HT......#",
		"#........#",
		"##########",
	}, options);
	const std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 1u);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	Yield yield;
	yield.horizonDays = 28;
	yield.unseenPerTile = 25.0;
	const std::vector<Guard> guards;
	Town ours;
	ours.id = 100;
	ours.tile = Tile{2, 1, 0};
	const std::vector<Town> towns{ours};
	const StrengthForecast forecast;
	const std::set<Ban> banned;
	const Situation hiddenSituation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};
	const auto hiddenAims = ExploreSource().propose(heroes[0], hiddenSituation);
	ASSERT_FALSE(hiddenAims.empty());
	const auto expectedDays = game.daysTo(heroes[0].id, hiddenAims[0].tile);
	ASSERT_TRUE(expectedDays.has_value());
	EXPECT_DOUBLE_EQ(hiddenAims[0].days, *expectedDays);

	std::vector<Prize> withEnemyTown = prizes;
	Prize enemyTown;
	enemyTown.id = 200;
	enemyTown.kind = PrizeKind::Town;
	enemyTown.owner = Owner::Other;
	enemyTown.tile = Tile{8, 1, 0};
	withEnemyTown.push_back(enemyTown);
	const Situation visibleSituation{game, land, withEnemyTown, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};
	const auto visibleAims = ExploreSource().propose(heroes[0], visibleSituation);
	ASSERT_FALSE(visibleAims.empty());
	EXPECT_GT(hiddenAims[0].worth, visibleAims[0].worth);
}

TEST(CollectSource, ValuesEnemyHeroThreateningUnguardedTown)
{
	ScriptedOptions options;
	options.tilesPerDay = 8;
	ScriptedGame game({
		"##########",
		"#H...T...#",
		"#........#",
		"##########",
	}, options);
	const std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 1u);
	const std::vector<Town> towns = game.towns();
	ASSERT_EQ(towns.size(), 1u);
	Land land = survey(game);
	Prize nearEnemy;
	nearEnemy.id = 9001;
	nearEnemy.kind = PrizeKind::Hero;
	nearEnemy.owner = Owner::Other;
	nearEnemy.tile = Tile{towns[0].tile.x + 1, towns[0].tile.y, towns[0].tile.z};
	nearEnemy.ownGuard = 100;
	nearEnemy.once[Res::Gold] = 50;
	Prize farEnemy = nearEnemy;
	farEnemy.id = 9002;
	farEnemy.tile = Tile{towns[0].tile.x + 3, towns[0].tile.y, towns[0].tile.z};
	land.placed.push_back(9001);
	land.placed.push_back(9002);
	std::sort(land.placed.begin(), land.placed.end());
	const std::vector<Prize> prizes{nearEnemy, farEnemy};
	const std::vector<Guard> guards;
	Yield yield;
	const StrengthForecast forecast;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};
	const std::vector<Aim> aims = CollectSource().propose(heroes[0], situation);
	auto findWorth = [&](ObjectId id) {
		for(const Aim & a : aims)
			if(a.target == id)
				return a.worth;
		return 0.0;
	};
	EXPECT_GT(findWorth(9001), 10000.0);
	EXPECT_GT(findWorth(9001), findWorth(9002));
}

TEST(CollectSource, ValuesDestroyingEnemyHeroArmy)
{
	ScriptedOptions options;
	options.heroStrength = 50000;
	options.tilesPerDay = 8;
	options.sight = 20;
	ScriptedGame game({
		"##########",
		"#H.......#",
		"#........#",
		"##########",
	}, options);
	const std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 1u);
	Land land = survey(game);
	Prize foe;
	foe.id = 9101;
	foe.kind = PrizeKind::Hero;
	foe.owner = Owner::Other;
	foe.tile = Tile{heroes[0].tile.x + 4, heroes[0].tile.y, heroes[0].tile.z};
	foe.ownGuard = 10000;
	land.placed.push_back(9101);
	std::sort(land.placed.begin(), land.placed.end());
	const std::vector<Prize> prizes{foe};
	const std::vector<Guard> guards;
	const std::vector<Town> towns;
	Yield yield;
	const StrengthForecast forecast(2.0);
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};
	const std::vector<Aim> aims = CollectSource().propose(heroes[0], situation);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_DOUBLE_EQ(aims[0].worth, static_cast<double>(foe.ownGuard) * GoldPerStrength);
	EXPECT_GT(aims[0].rate(), 0.0);
}

TEST(GatherSource, IgnoresGarrisonThatDoesNotImproveFullArmy)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"########",
		"#H..T..#",
		"########",
	}, options);
	std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 1u);
	heroes[0].level = 10;
	heroes[0].strength = 70000;
	heroes[0].armySlots = 7;
	for(int i = 0; i < 7; ++i)
		heroes[0].stacks.push_back({i, 100 + i, 10, 1000});

	Town town = game.towns().front();
	town.garrisonStrength = 5000;
	town.garrisonStacks = {{0, 200, 10, 500}};
	const std::vector<Town> towns{town};

	const Land land = survey(game);
	const std::vector<Prize> prizes;
	const std::vector<Guard> guards;
	const StrengthForecast forecast;
	const Yield yield;
	const std::set<Ban> banned;
	const Situation situation{game, land, prizes, guards, towns, NoDwellings, heroes, gold(0), forecast, yield, banned};

	EXPECT_TRUE(GatherSource().propose(heroes[0], situation).empty());

	town.garrisonStacks.push_back({1, 201, 15, 1000});
	const std::vector<Town> betterTowns{town};
	const Situation betterSituation{game, land, prizes, guards, betterTowns, NoDwellings, heroes, gold(0), forecast, yield, banned};
	const auto aims = GatherSource().propose(heroes[0], betterSituation);
	ASSERT_EQ(aims.size(), 1u);
	EXPECT_NEAR(aims[0].worth, 5000.0 * GoldPerStrength, 1e-6);
}
