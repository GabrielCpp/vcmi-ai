#include "world.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start arena()
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	return start;
}

int64_t gold(const Position & position)
{
	return position.purse[Res::Gold];
}

BuildingSpec dwelling(int id, int level, int growth, int64_t gold, int64_t strength, int64_t unitGold)
{
	BuildingSpec spec = building(id, gold);
	spec.level = level;
	spec.growth = growth;
	spec.unitStrength = strength;
	spec.unitCost[Res::Gold] = unitGold;
	return spec;
}

}

TEST(Rulebook, ASaleTurnsSpareResourcesIntoGold)
{
	Start start = choice();
	start.rules.sale[Res::Wood] = 25;
	start.rules.sale[Res::Gems] = 50;
	start.purse[Res::Wood] = 12;
	start.purse[Res::Gems] = 4;
	start.purse[Res::Ore] = 9;
	World world(start);
	const Resources sold = world.rules.sell(world.position);
	EXPECT_EQ(sold[Res::Wood], 12);
	EXPECT_EQ(sold[Res::Gems], 4);
	EXPECT_EQ(sold[Res::Ore], 0);
	EXPECT_EQ(world.position.purse[Res::Wood], 0);
	EXPECT_EQ(world.position.purse[Res::Ore], 9);
	EXPECT_EQ(world.position.purse[Res::Gold], 1000 + 12 * 25 + 4 * 50);
	EXPECT_EQ(world.position.tally.soldGold, 500);
}

TEST(Rulebook, BuyChargesTheMarketPrice)
{
	Start start = choice();
	start.rules.price[Res::Ore] = 4;
	start.purse[Res::Ore] = 2;
	World world(start);
	EXPECT_TRUE(world.rules.buy(world.position, Res::Ore, 5));
	EXPECT_EQ(world.position.purse[Res::Ore], 7);
	EXPECT_EQ(world.position.purse[Res::Gold], 1000 - 5 * 4);
}

TEST(Rulebook, BuyRefusesWithoutAPriceOrTheGold)
{
	Start start = choice();
	start.rules.price[Res::Ore] = 400;
	World world(start);
	EXPECT_FALSE(world.rules.buy(world.position, Res::Ore, 3));
	EXPECT_FALSE(world.rules.buy(world.position, Res::Wood, 1));
	EXPECT_EQ(world.position.purse[Res::Gold], 1000);
	EXPECT_EQ(world.position.purse[Res::Ore], 0);
}

TEST(Rulebook, ASaleKeepsWhatAnUnbuiltBuildingCosts)
{
	Start start = choice();
	start.rules.sale[Res::Wood] = 25;
	start.towns[0].buildings[0].cost[Res::Wood] = 10;
	start.purse[Res::Wood] = 12;
	World world(start);
	EXPECT_EQ(world.rules.sell(world.position)[Res::Wood], 2);
	EXPECT_EQ(world.position.purse[Res::Wood], 10);
}

TEST(Rulebook, ASaleSellsWhatARaisedBuildingCost)
{
	Start start = choice();
	start.rules.sale[Res::Wood] = 25;
	start.towns[0].buildings[0].cost[Res::Wood] = 10;
	start.towns[0].buildings[0].built = true;
	start.purse[Res::Wood] = 12;
	World world(start);
	EXPECT_EQ(world.rules.sell(world.position)[Res::Wood], 12);
}

TEST(Rulebook, ASaleKeepsWhatTheWaitingUnitsCost)
{
	Start start = choice();
	start.rules.sale[Res::Sulfur] = 50;
	start.towns[0].buildings[1].built = true;
	start.towns[0].buildings[1].unitCost[Res::Sulfur] = 1;
	start.towns[0].waiting = {3};
	start.purse[Res::Sulfur] = 5;
	World world(start);
	EXPECT_EQ(world.rules.sell(world.position)[Res::Sulfur], 2);
}

Start stocked()
{
	Start start = choice();
	start.rules.sale[Res::Wood] = 25;
	start.towns[0].buildings[0].cost[Res::Gold] = 100;
	start.towns[0].buildings[0].cost[Res::Wood] = 10;
	start.towns[0].buildings[1].cost[Res::Gold] = 100;
	start.towns[0].buildings[1].cost[Res::Wood] = 10;
	start.purse[Res::Wood] = 25;
	return start;
}

TEST(Rulebook, ASaleWithAHorizonKeepsOnlyTheNextBuilds)
{
	World world(stocked());
	EXPECT_EQ(world.rules.sell(world.position, {{0, 1}}, 1)[Res::Wood], 15);
	EXPECT_EQ(world.position.purse[Res::Wood], 10);
}

TEST(Rulebook, ASaleWithAHorizonKeepsOnlyWhatTheGoldReaches)
{
	Start start = stocked();
	start.towns[0].buildings[0].cost[Res::Gold] = 600;
	start.towns[0].buildings[1].cost[Res::Gold] = 600;
	World world(start);
	world.position.income = Resources{};
	EXPECT_EQ(world.rules.sell(world.position, {{0, 1}}, 2)[Res::Wood], 15);
}

TEST(Rulebook, ASaleWithAHorizonKeepsAGoalsUnbuiltNeeds)
{
	Start start = stocked();
	start.towns[0].buildings[1].needs = {start.towns[0].buildings[0].id};
	World one(start);
	EXPECT_EQ(one.rules.sell(one.position, {{1}}, 1)[Res::Wood], 15);
	World two(start);
	EXPECT_EQ(two.rules.sell(two.position, {{1}}, 2)[Res::Wood], 5);
}

TEST(Rulebook, ASaleWithAHorizonStillKeepsWhatWaitingUnitsCost)
{
	Start start = stocked();
	start.rules.sale[Res::Sulfur] = 50;
	start.towns[0].buildings[1].built = true;
	start.towns[0].buildings[1].unitCost[Res::Sulfur] = 1;
	start.towns[0].waiting = {3};
	start.purse[Res::Sulfur] = 5;
	World world(start);
	const Resources sold = world.rules.sell(world.position, {{0}}, 1);
	EXPECT_EQ(sold[Res::Sulfur], 2);
	EXPECT_EQ(sold[Res::Wood], 15);
}

TEST(Rulebook, ASaleWithNoHorizonKeepsEveryUnbuiltBuilding)
{
	World plain(stocked());
	World listed(stocked());
	const Resources sold = plain.rules.sell(plain.position);
	EXPECT_EQ(listed.rules.sell(listed.position, {{0, 1}}, 0), sold);
	EXPECT_EQ(sold[Res::Wood], 5);
}

TEST(Rulebook, ASeatWithNoMarketSellsNothing)
{
	Start start = choice();
	start.purse[Res::Wood] = 12;
	World world(start);
	EXPECT_EQ(world.rules.sell(world.position), Resources{});
	EXPECT_EQ(world.position.purse[Res::Wood], 12);
}

TEST(Rulebook, AMarchTakesTwoDaysWhenTheWayIsLongerThanADay)
{
	Start start = arena();
	int far = addPlace(start, 11, 0);
	start.heroes[0].tile = {0, 11, 0};
	start.places[far].tile = {11, 11, 0};
	start.places[far].gift.once[Res::Gold] = 100;
	start.heroes[0].points = 700;
	start.heroes[0].daily = 700;
	World world(start);
	Node to = world.place(far);
	ASSERT_TRUE(world.rules.go(world.position, 0, to, false));
	EXPECT_TRUE(world.rules.march(world.position, 0));
	EXPECT_NE(world.position.captains[0].at, to);
	EXPECT_EQ(world.position.captains[0].points, 0);
	EXPECT_FALSE(world.rules.march(world.position, 0));
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.rules.march(world.position, 0));
	EXPECT_EQ(world.position.captains[0].at, to);
	EXPECT_EQ(world.position.captains[0].to, NoNode);
	EXPECT_EQ(gold(world.position), 100);
}

TEST(Rulebook, AWonFightShrinksTheArmyAndEarnsExperience)
{
	Start start = arena();
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 500;
	start.places[monster].guardExperience = 300;
	World world(start);
	world.travel(0, world.place(monster));
	const Captain & hero = world.position.captains[0];
	EXPECT_TRUE(hero.alive);
	EXPECT_EQ(hero.army.total(), 1000 - static_cast<int64_t>(std::llround(1000 * (1.0 - std::sqrt(0.75)))));
	EXPECT_EQ(hero.experience, 300);
	EXPECT_EQ(world.position.won, 1);
	EXPECT_TRUE(world.position.marks[world.place(monster)] & Fallen);
}

TEST(Rulebook, ALostFightKillsTheCaptain)
{
	Start start = arena();
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 5000;
	World world(start);
	world.travel(0, world.place(monster));
	const Captain & hero = world.position.captains[0];
	EXPECT_FALSE(hero.alive);
	EXPECT_EQ(hero.army.total(), 0);
	EXPECT_EQ(world.position.lost, 1);
	EXPECT_EQ(hero.to, NoNode);
}

TEST(Rulebook, AGuardOnTheWayIsFoughtBeforeThePlaceBeyond)
{
	Start start = corridor();
	int monster = addPlace(start, 5, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 400;
	start.places[monster].guardExperience = 50;
	int prize = addPlace(start, 10, 1);
	start.places[prize].gift.once[Res::Gold] = 70;
	World world(start);
	world.travel(0, world.place(prize));
	EXPECT_EQ(world.position.won, 1);
	EXPECT_EQ(gold(world.position), 70);
	EXPECT_TRUE(world.position.marks[world.place(monster)] & Taken);
	EXPECT_EQ(world.position.captains[0].experience, 50);
}

TEST(Rulebook, ANeverPlaceGivesOnce)
{
	Start start = arena();
	int pile = addPlace(start, 2, 0);
	int other = addPlace(start, 2, 3);
	start.places[pile].gift.once[Res::Gold] = 100;
	World world(start);
	world.travel(0, world.place(pile));
	EXPECT_EQ(gold(world.position), 100);
	world.travel(0, world.place(other));
	world.travel(0, world.place(pile));
	EXPECT_EQ(gold(world.position), 100);
}

TEST(Rulebook, APerHeroPlaceGivesOncePerCaptain)
{
	Start start = arena();
	addHero(start, 0, 1);
	int hut = addPlace(start, 3, 0);
	int other = addPlace(start, 3, 3);
	start.places[hut].renewal = Renewal::PerHero;
	start.places[hut].gift.once[Res::Gold] = 100;
	World world(start);
	world.travel(0, world.place(hut));
	EXPECT_EQ(gold(world.position), 100);
	world.travel(0, world.place(other));
	world.travel(0, world.place(hut));
	EXPECT_EQ(gold(world.position), 100);
	world.travel(1, world.place(hut));
	EXPECT_EQ(gold(world.position), 200);
}

TEST(Rulebook, AWeeklyPlaceGivesAgainAfterANewWeek)
{
	Start start = arena();
	int mill = addPlace(start, 2, 0);
	int other = addPlace(start, 2, 3);
	start.places[mill].renewal = Renewal::Weekly;
	start.places[mill].gift.once[Res::Wood] = 5;
	World world(start);
	world.travel(0, world.place(mill));
	EXPECT_EQ(world.position.purse[Res::Wood], 5);
	world.travel(0, world.place(other));
	world.travel(0, world.place(mill));
	EXPECT_EQ(world.position.purse[Res::Wood], 5);
	while(world.position.day < 8)
		world.rules.dawn(world.position);
	world.travel(0, world.place(other));
	world.travel(0, world.place(mill));
	EXPECT_EQ(world.position.purse[Res::Wood], 10);
}

TEST(Rulebook, VisitingADwellingOwnsItPastTheWeek)
{
	Start start = arena();
	int dwelling = addPlace(start, 2, 0);
	start.places[dwelling].kind = "dwelling";
	start.places[dwelling].renewal = Renewal::Weekly;
	World world(start);
	world.travel(0, world.place(dwelling));
	EXPECT_TRUE(world.position.marks[world.place(dwelling)] & Ours);
	while(world.position.day < 8)
		world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.marks[world.place(dwelling)] & Taken);
	EXPECT_TRUE(world.position.marks[world.place(dwelling)] & Ours);
}

TEST(Rulebook, VisitingASellerLeavesItUnownedAndPaysOncePerWeek)
{
	Start start = arena();
	int seller = addPlace(start, 2, 0);
	int other = addPlace(start, 2, 3);
	start.places[seller].kind = "seller";
	start.places[seller].renewal = Renewal::Weekly;
	start.places[seller].gift.once[Res::Gold] = 100;
	World world(start);
	world.travel(0, world.place(seller));
	world.travel(0, world.place(other));
	world.travel(0, world.place(seller));
	EXPECT_EQ(gold(world.position), 100);
	EXPECT_FALSE(world.position.marks[world.place(seller)] & Ours);
}

TEST(Rulebook, ASpentWeeklyPlaceGivesNothingUntilANewWeek)
{
	Start start = arena();
	int mill = addPlace(start, 2, 0);
	int other = addPlace(start, 2, 3);
	start.places[mill].renewal = Renewal::Weekly;
	start.places[mill].gift.once[Res::Wood] = 5;
	start.places[mill].spent = true;
	World world(start);
	world.travel(0, world.place(mill));
	EXPECT_EQ(world.position.purse[Res::Wood], 0);
	while(world.position.day < 8)
		world.rules.dawn(world.position);
	world.travel(0, world.place(other));
	world.travel(0, world.place(mill));
	EXPECT_EQ(world.position.purse[Res::Wood], 5);
}

TEST(Rulebook, ASpentPlaceThatNeverRenewsGivesNothing)
{
	Start start = arena();
	int pile = addPlace(start, 2, 0);
	start.places[pile].gift.once[Res::Gold] = 100;
	start.places[pile].spent = true;
	World world(start);
	world.travel(0, world.place(pile));
	EXPECT_EQ(gold(world.position), 0);
}

TEST(Rulebook, APerHeroPlaceAHeroUsedGivesOnlyToTheOtherCaptain)
{
	Start start = arena();
	addHero(start, 0, 1);
	start.heroes[0].id = 40;
	start.heroes[1].id = 41;
	int hut = addPlace(start, 3, 0);
	start.places[hut].renewal = Renewal::PerHero;
	start.places[hut].gift.once[Res::Gold] = 100;
	start.places[hut].usedBy = {40};
	World world(start);
	world.travel(0, world.place(hut));
	EXPECT_EQ(gold(world.position), 0);
	world.travel(1, world.place(hut));
	EXPECT_EQ(gold(world.position), 100);
}

TEST(Rulebook, ASpentPerHeroPlaceGivesToNoCaptain)
{
	Start start = arena();
	addHero(start, 0, 1);
	int hut = addPlace(start, 3, 0);
	start.places[hut].renewal = Renewal::PerHero;
	start.places[hut].gift.once[Res::Gold] = 100;
	start.places[hut].spent = true;
	World world(start);
	world.travel(0, world.place(hut));
	world.travel(1, world.place(hut));
	EXPECT_EQ(gold(world.position), 0);
}

TEST(Rulebook, AnOwnedPlaceRaisesIncomeAtDawnAndNotTwice)
{
	Start start = arena();
	int mine = addPlace(start, 2, 0);
	int other = addPlace(start, 2, 3);
	start.places[mine].renewal = Renewal::Owned;
	start.places[mine].gift.once[Res::Gold] = 50;
	start.places[mine].gift.daily[Res::Gold] = 1000;
	World world(start);
	world.travel(0, world.place(mine));
	EXPECT_EQ(world.position.income[Res::Gold], 1000);
	EXPECT_EQ(gold(world.position), 50);
	EXPECT_TRUE(world.position.marks[world.place(mine)] & Ours);
	int64_t before = gold(world.position);
	world.rules.dawn(world.position);
	EXPECT_EQ(gold(world.position), before + 1000);
	world.travel(0, world.place(other));
	world.travel(0, world.place(mine));
	EXPECT_EQ(world.position.income[Res::Gold], 1000);
}

TEST(Rulebook, AChestGivesGoldOrExperienceByLearn)
{
	Start start = arena();
	int chest = addPlace(start, 2, 0);
	start.places[chest].gift.either = true;
	start.places[chest].gift.once[Res::Gold] = 1500;
	start.places[chest].gift.experience = 1000;
	start.heroes[0].gain = 0.1;
	World gold1(start);
	gold1.travel(0, gold1.place(chest));
	EXPECT_EQ(gold(gold1.position), 1500);
	EXPECT_EQ(gold1.position.captains[0].experience, 0);

	World learned(start);
	learned.position.captains[0].learn = true;
	learned.travel(0, learned.place(chest));
	EXPECT_EQ(gold(learned.position), 0);
	EXPECT_EQ(learned.position.captains[0].experience, 1000);
	EXPECT_EQ(learned.position.captains[0].level, 2);
	EXPECT_DOUBLE_EQ(learned.position.captains[0].might, 1.1);
}

TEST(Rulebook, AGiftBuysUnitsBestStrengthPerGoldFirst)
{
	Start start = arena();
	start.purse[Res::Gold] = 1000;
	int dwelling = addPlace(start, 2, 0);
	start.places[dwelling].renewal = Renewal::Weekly;
	Units cheap;
	cheap.available = 10;
	cheap.unitStrength = 50;
	cheap.unitCost[Res::Gold] = 100;
	Units strong;
	strong.available = 4;
	strong.unitStrength = 400;
	strong.unitCost[Res::Gold] = 200;
	start.places[dwelling].gift.units = {cheap, strong};
	World world(start);
	world.travel(0, world.place(dwelling));
	EXPECT_EQ(gold(world.position), 0);
	EXPECT_EQ(world.position.captains[0].army.total(), 1000 + 4 * 400 + 2 * 50);
	EXPECT_EQ(world.position.stock[0], 8);
	EXPECT_EQ(world.position.stock[1], 0);
}

TEST(Rulebook, AGiftOfMightRaisesTheHeroAndAddsNoGold)
{
	Start start = arena();
	int artifact = addPlace(start, 2, 0);
	start.places[artifact].gift.might = 1.05;
	World world(start);
	const int64_t before = gold(world.position);
	world.travel(0, world.place(artifact));
	EXPECT_DOUBLE_EQ(world.position.captains[0].might, 1.05);
	EXPECT_EQ(gold(world.position), before);
	EXPECT_EQ(world.position.tally.foundGold, 0);
}

TEST(Rulebook, ALevelGainedRaisesMight)
{
	Start start = arena();
	int guard = addPlace(start, 2, 0);
	start.places[guard].guard = 100;
	start.places[guard].guardExperience = 2100;
	start.heroes[0].gain = 0.05;
	World world(start);
	world.travel(0, world.place(guard));
	EXPECT_EQ(world.position.captains[0].level, 3);
	EXPECT_NEAR(world.position.captains[0].might, 1.05 * 1.05, 1e-12);
}

TEST(Rulebook, LevelsPastTheTableCostTwentyPercentMoreEachStep)
{
	for(auto [experience, level] : {std::pair<int64_t, int>{4639, 4}, {4640, 5}, {6367, 5}, {6368, 6}})
	{
		Start start = arena();
		int guard = addPlace(start, 2, 0);
		start.places[guard].guard = 100;
		start.places[guard].guardExperience = experience;
		World world(start);
		world.travel(0, world.place(guard));
		EXPECT_EQ(world.position.captains[0].level, level) << experience;
	}
}

TEST(Rulebook, AnUnknownTargetIsRefused)
{
	Start start = arena();
	int hidden = addPlace(start, 4, 0);
	start.places[hidden].seen = false;
	start.ground.seen.assign(start.ground.seen.size(), 0);
	World world(start);
	Position before = world.position;
	EXPECT_FALSE(world.rules.go(world.position, 0, world.place(hidden), false));
	EXPECT_EQ(world.position, before);
	EXPECT_FALSE(world.rules.go(world.position, 0, world.atlas.campNode(0), false));
}

TEST(Rulebook, AnUnseenLookoutCanBeAimedAt)
{
	Start start = grass(14, 1);
	for(int x = 7; x < 14; ++x)
		start.ground.seen[start.ground.index({x, 0, 0})] = 0;
	addHero(start, 0, 0);
	World world(start, gapped(7));
	Node lookout = lookoutAt(world.atlas, {10, 0, 0});
	ASSERT_NE(lookout, NoNode);
	EXPECT_FALSE(world.position.marks[lookout] & Known);
	Position aimed = world.position;
	EXPECT_TRUE(world.rules.go(aimed, 0, lookout, false));
	world.travel(0, lookout);
	EXPECT_TRUE(world.position.marks[lookout] & Known);
	EXPECT_TRUE(world.position.marks[lookout] & Taken);
}

TEST(Rulebook, ArrivalMakesSightedNodesKnown)
{
	Start start = arena();
	int goal = addPlace(start, 10, 0);
	int beside = addPlace(start, 5, 3);
	start.places[beside].seen = false;
	World world(start);
	EXPECT_FALSE(world.position.marks[world.place(beside)] & Known);
	world.travel(0, world.place(goal));
	EXPECT_TRUE(world.position.marks[world.place(beside)] & Known);
}

TEST(Rulebook, BuildingNeedsItsNeedsTheGoldAndOncePerDay)
{
	Start start = townStart();
	start.purse[Res::Gold] = 50;
	TownSpec & town = start.towns[0];
	town.buildings.push_back(building(10, 100));
	BuildingSpec second = building(20, 40);
	second.needs = {10};
	town.buildings.push_back(second);
	town.buildings.push_back(building(30, 10));
	World world(start);
	EXPECT_FALSE(world.rules.needsMet(world.position, 0, 1));
	EXPECT_FALSE(world.rules.canBuild(world.position, 0, 0));
	EXPECT_FALSE(world.rules.build(world.position, 0, 0));
	world.position.purse[Res::Gold] = 1000;
	EXPECT_FALSE(world.rules.build(world.position, 0, 1));
	EXPECT_TRUE(world.rules.build(world.position, 0, 0));
	EXPECT_EQ(gold(world.position), 900);
	EXPECT_FALSE(world.rules.build(world.position, 0, 2));
	EXPECT_FALSE(world.rules.build(world.position, 0, 0));
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.rules.needsMet(world.position, 0, 1));
	EXPECT_TRUE(world.rules.build(world.position, 0, 1));
	EXPECT_FALSE(world.rules.build(world.position, 0, 7));
}

TEST(Rulebook, ALoneBuildingStandsInOneSeatOnly)
{
	Start start = townStart();
	addTown(start, 2, 2);
	BuildingSpec capitol = building(13, 100);
	capitol.lone = true;
	start.towns[0].buildings = {capitol, building(20, 100)};
	start.towns[1].buildings = {building(20, 100), capitol};
	World world(start);
	EXPECT_TRUE(world.rules.canBuild(world.position, 1, 1));
	EXPECT_TRUE(world.rules.build(world.position, 0, 0));
	EXPECT_FALSE(world.rules.canBuild(world.position, 1, 1));
	EXPECT_TRUE(world.rules.build(world.position, 1, 0));
	world.rules.dawn(world.position);
	EXPECT_TRUE(world.rules.build(world.position, 0, 1));
	EXPECT_FALSE(world.rules.build(world.position, 1, 1));
}

TEST(Rulebook, AnUpgradesIncomeReplacesTheBases)
{
	Start start = townStart();
	TownSpec & town = start.towns[0];
	BuildingSpec base = building(1, 100);
	base.daily[Res::Gold] = 100;
	BuildingSpec upgrade = building(2, 100);
	upgrade.daily[Res::Gold] = 300;
	upgrade.replaces = 1;
	upgrade.needs = {1};
	town.buildings = {base, upgrade};
	World world(start);
	ASSERT_TRUE(world.rules.build(world.position, 0, 0));
	EXPECT_EQ(world.position.income[Res::Gold], 100);
	world.rules.dawn(world.position);
	ASSERT_TRUE(world.rules.build(world.position, 0, 1));
	EXPECT_EQ(world.position.income[Res::Gold], 300);
}

TEST(Rulebook, AStartCountsOnlyTheIncomeOfTheBuiltUpgrade)
{
	Start start = townStart();
	TownSpec & town = start.towns[0];
	BuildingSpec base = building(1, 100);
	base.daily[Res::Gold] = 100;
	base.built = true;
	BuildingSpec upgrade = building(2, 100);
	upgrade.daily[Res::Gold] = 300;
	upgrade.replaces = 1;
	upgrade.built = true;
	BuildingSpec last = building(3, 100);
	last.daily[Res::Gold] = 900;
	last.replaces = 2;
	town.buildings = {base, upgrade, last};
	World world(start);
	EXPECT_EQ(world.position.income[Res::Gold], 300);
}

TEST(Rulebook, ADwellingAddsItsGrowthAtOnce)
{
	Start start = townStart();
	start.towns[0].waiting = {0};
	start.towns[0].buildings = {dwelling(1, 0, 14, 100, 60, 50)};
	World world(start);
	ASSERT_TRUE(world.rules.build(world.position, 0, 0));
	EXPECT_EQ(world.position.seats[0].waiting[0], 14);
}

TEST(Rulebook, AnUpgradeOfADwellingAddsNoGrowth)
{
	Start start = townStart();
	BuildingSpec base = dwelling(1, 0, 14, 100, 60, 50);
	base.built = true;
	BuildingSpec upgraded = dwelling(2, 0, 14, 150, 90, 50);
	upgraded.replaces = 1;
	start.towns[0].buildings = {base, upgraded};
	start.towns[0].waiting = {3};
	World world(start);
	ASSERT_TRUE(world.rules.build(world.position, 0, 1));
	EXPECT_EQ(world.position.seats[0].waiting[0], 3);
}

TEST(Rulebook, RecruitsGoToTheGarrisonWhenNoCaptainStandsThere)
{
	Start start = townStart();
	BuildingSpec built = dwelling(1, 0, 10, 100, 60, 50);
	built.built = true;
	start.towns[0].buildings = {built};
	start.towns[0].waiting = {10};
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 600);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 600);
	EXPECT_EQ(world.position.captains[0].army.total(), 1000);
	EXPECT_EQ(gold(world.position), 4500);
	EXPECT_EQ(world.position.seats[0].waiting[0], 0);
}

TEST(Rulebook, ACaptainOnTheSeatTakesTheRecruits)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	BuildingSpec built = dwelling(1, 0, 10, 100, 60, 50);
	built.built = true;
	start.towns[0].buildings = {built};
	start.towns[0].waiting = {10};
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 600);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
	EXPECT_EQ(world.position.captains[0].army.total(), 1600);
}

TEST(Rulebook, RecruitingKeepsTheReserveAndTakesTheBestValueFirst)
{
	Start start = townStart();
	start.purse[Res::Gold] = 700;
	BuildingSpec poor = dwelling(1, 0, 10, 0, 40, 100);
	poor.built = true;
	BuildingSpec rich = dwelling(2, 1, 10, 0, 300, 100);
	rich.built = true;
	start.towns[0].buildings = {poor, rich};
	start.towns[0].waiting = {10, 10};
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 200), 5 * 300);
	EXPECT_EQ(gold(world.position), 200);
	EXPECT_EQ(world.position.seats[0].waiting[0], 10);
	EXPECT_EQ(world.position.seats[0].waiting[1], 5);
}

TEST(Rulebook, AnUpgradedDwellingSuppliesTheTroop)
{
	Start start = townStart();
	BuildingSpec base = dwelling(1, 0, 10, 0, 40, 100);
	base.built = true;
	BuildingSpec upgraded = dwelling(2, 0, 10, 0, 90, 150);
	upgraded.built = true;
	upgraded.replaces = 1;
	start.towns[0].buildings = {base, upgraded};
	start.towns[0].waiting = {2};
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 180);
	EXPECT_EQ(gold(world.position), 5000 - 300);
}

TEST(Rulebook, AHordeBuildingLeavesItsDwellingSelling)
{
	Start start = townStart();
	BuildingSpec lair = dwelling(1, 0, 10, 0, 40, 100);
	lair.built = true;
	BuildingSpec horde = building(2, 0);
	horde.built = true;
	horde.replaces = 1;
	horde.hordeLevel = 0;
	horde.hordeGrowth = 2;
	start.towns[0].buildings = {lair, horde};
	start.towns[0].waiting = {2};
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 80);
	EXPECT_EQ(world.position.seats[0].waiting[0], 0);
}

TEST(Rulebook, TheWeekBringsGrowthWithFortAndHorde)
{
	Start start = townStart();
	BuildingSpec lair = dwelling(1, 0, 10, 0, 40, 100);
	lair.built = true;
	BuildingSpec fort = building(2, 0);
	fort.built = true;
	fort.fort = 50;
	BuildingSpec horde = building(3, 0);
	horde.built = true;
	horde.hordeLevel = 0;
	horde.hordeGrowth = 2;
	BuildingSpec idle = dwelling(4, 1, 8, 0, 40, 100);
	start.towns[0].buildings = {lair, fort, horde, idle};
	start.towns[0].waiting = {3, 0};
	World world(start);
	for(int i = 0; i < 6; ++i)
		world.rules.dawn(world.position);
	EXPECT_EQ(world.position.seats[0].waiting[0], 3);
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.day, 8);
	EXPECT_EQ(world.position.seats[0].waiting[0], 3 + 17);
	EXPECT_EQ(world.position.seats[0].waiting[1], 0);
}

TEST(Rulebook, AWeeklyPlaceRefillsItsStockWithTheWeek)
{
	Start start = arena();
	int dwelling = addPlace(start, 2, 0);
	start.places[dwelling].renewal = Renewal::Weekly;
	Units units;
	units.available = 3;
	units.growth = 8;
	units.unitStrength = 100;
	units.unitCost[Res::Gold] = 10;
	start.places[dwelling].gift.units = {units};
	World world(start);
	EXPECT_EQ(world.position.stock[0], 3);
	for(int i = 0; i < 7; ++i)
		world.rules.dawn(world.position);
	EXPECT_EQ(world.position.stock[0], 11);
}

TEST(Rulebook, DawnPaysIncomeAndRestoresPoints)
{
	Start start = arena();
	start.purse[Res::Gold] = 10;
	World world(start);
	world.position.income[Res::Gold] = 700;
	world.position.captains[0].points = 0;
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.day, 2);
	EXPECT_EQ(gold(world.position), 710);
	EXPECT_EQ(world.position.captains[0].points, 1500);
}

TEST(Rulebook, HiringNeedsGoldAndRoom)
{
	Start start = townStart();
	start.purse[Res::Gold] = 1000;
	start.rules.heroCap = 2;
	World world(start);
	EXPECT_FALSE(world.rules.hire(world.position, 0));
	world.position.purse[Res::Gold] = 5000;
	EXPECT_TRUE(world.rules.hire(world.position, 0));
	ASSERT_EQ(world.position.captains.size(), 2u);
	EXPECT_EQ(world.position.captains[1].at, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[1].army.total(), 300);
	EXPECT_EQ(world.position.captains[1].points, 1500);
	EXPECT_EQ(gold(world.position), 2500);
	EXPECT_FALSE(world.rules.hire(world.position, 0));
}

TEST(Rulebook, ASeatGarrisonJoinsTheCaptainWhoVisits)
{
	Start start = townStart();
	start.towns[0].garrison = Army(700);
	World world(start);
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.total(), 1700);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Rulebook, TheSameStartAndSeedGiveTheSameMarch)
{
	Start start = arena();
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 900;
	RatioOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Position a = first(atlas, 5);
	Position b = first(atlas, 5);
	for(Position * position : {&a, &b})
	{
		rules.go(*position, 0, atlas.placeNode(monster), false);
		rules.march(*position, 0);
	}
	EXPECT_EQ(a, b);
	EXPECT_NE(a.random, 5u);
}

namespace
{

Start recruiting(int waiting)
{
	Start start = townStart();
	BuildingSpec built = dwelling(1, 0, 10, 100, 60, 50);
	built.built = true;
	start.towns[0].buildings = {built};
	start.towns[0].waiting = {waiting};
	return start;
}

}

TEST(Rulebook, RecruitingCountsItsGoldAsTroopGold)
{
	World world(recruiting(10));
	world.rules.recruit(world.position, 0, 0);
	EXPECT_EQ(world.position.tally.troopGold, 500);
}

TEST(Rulebook, AnOutsideDwellingCountsItsGoldAsTroopGold)
{
	Start start = arena();
	start.purse[Res::Gold] = 1000;
	int lair = addPlace(start, 2, 0);
	start.places[lair].renewal = Renewal::Weekly;
	Units units;
	units.available = 4;
	units.unitStrength = 100;
	units.unitCost[Res::Gold] = 30;
	start.places[lair].gift.units = {units};
	World world(start);
	world.travel(0, world.place(lair));
	EXPECT_EQ(world.position.tally.troopGold, 120);
}

TEST(Rulebook, BuildingCountsItsGoldAsBuildGold)
{
	Start start = townStart();
	BuildingSpec spec = building(10, 300);
	spec.cost[Res::Wood] = 5;
	start.towns[0].buildings = {spec};
	start.purse[Res::Wood] = 5;
	World world(start);
	ASSERT_TRUE(world.rules.build(world.position, 0, 0));
	EXPECT_EQ(world.position.tally.buildGold, 300);
	EXPECT_EQ(world.position.tally.troopGold, 0);
}

TEST(Rulebook, HiringCountsItsGoldAsHireGold)
{
	World world(townStart());
	ASSERT_TRUE(world.rules.hire(world.position, 0));
	EXPECT_EQ(world.position.tally.hireGold, 2500);
}

TEST(Rulebook, AGiftsGoldCountsAsFoundGoldUnlessTheChestTeaches)
{
	Start start = arena();
	int chest = addPlace(start, 2, 0);
	start.places[chest].gift.either = true;
	start.places[chest].gift.once[Res::Gold] = 1500;
	start.places[chest].gift.experience = 1000;
	int pile = addPlace(start, 2, 3);
	start.places[pile].gift.once[Res::Gold] = 40;
	World gold1(start);
	gold1.travel(0, gold1.place(chest));
	gold1.travel(0, gold1.place(pile));
	EXPECT_EQ(gold1.position.tally.foundGold, 1540);

	World learned(start);
	learned.position.captains[0].learn = true;
	learned.travel(0, learned.place(chest));
	EXPECT_EQ(learned.position.tally.foundGold, 0);
}

TEST(Rulebook, AWonFightCountsTheArmyItCostAsFallen)
{
	Start start = arena();
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 500;
	World world(start);
	world.travel(0, world.place(monster));
	EXPECT_EQ(world.position.tally.fallen, static_cast<int64_t>(std::llround(1000 * (1.0 - std::sqrt(0.75)))));
}

TEST(Rulebook, ALostFightCountsTheWholeArmyAsFallen)
{
	Start start = arena();
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 5000;
	World world(start);
	world.travel(0, world.place(monster));
	EXPECT_EQ(world.position.tally.fallen, 1000);
}

TEST(Rulebook, EnlistingIsBoundedByTheStock)
{
	World world(recruiting(4));
	EXPECT_EQ(world.rules.enlist(world.position, 0, 0, 10), 4);
	EXPECT_EQ(world.position.seats[0].waiting[0], 0);
	EXPECT_EQ(gold(world.position), 5000 - 200);
	EXPECT_EQ(world.position.tally.troopGold, 200);
}

TEST(Rulebook, EnlistingIsBoundedByThePurseAboveTheReserve)
{
	World world(recruiting(10));
	world.position.purse[Res::Gold] = 260;
	EXPECT_EQ(world.rules.enlist(world.position, 0, 0, 10, 100), 3);
	EXPECT_EQ(gold(world.position), 110);
	EXPECT_EQ(world.rules.enlist(world.position, 0, 0, 10), 2);
	EXPECT_EQ(gold(world.position), 10);
}

TEST(Rulebook, EnlistingBuysOnlyTheCountAsked)
{
	World world(recruiting(10));
	EXPECT_EQ(world.rules.enlist(world.position, 0, 0, 3), 3);
	EXPECT_EQ(world.position.seats[0].waiting[0], 7);
	EXPECT_EQ(world.rules.enlist(world.position, 0, 1, 3), 0);
	EXPECT_EQ(world.rules.enlist(world.position, 0, 0, 0), 0);
}

TEST(Rulebook, EnlistedTroopsJoinTheCaptainOnTheSeatOtherwiseTheGarrison)
{
	World away(recruiting(10));
	away.rules.enlist(away.position, 0, 0, 5);
	EXPECT_EQ(away.position.seats[0].garrison.total(), 300);
	EXPECT_EQ(away.position.captains[0].army.total(), 1000);

	Start start = recruiting(10);
	start.heroes[0].tile = {6, 6, 0};
	World home(start);
	home.rules.enlist(home.position, 0, 0, 5);
	EXPECT_EQ(home.position.seats[0].garrison.total(), 0);
	EXPECT_EQ(home.position.captains[0].army.total(), 1300);
}

TEST(Rulebook, AHireTakesTheBestOfferAndLeavesATokenHero)
{
	Start start = townStart();
	start.purse[Res::Gold] = 20000;
	start.rules.heroCap = 8;
	start.rules.tavern = {Army(300), Army(450)};
	start.rules.hireToken = 40;
	World world(start);
	ASSERT_TRUE(world.rules.hire(world.position, 0));
	ASSERT_TRUE(world.rules.hire(world.position, 0));
	ASSERT_TRUE(world.rules.hire(world.position, 0));
	EXPECT_EQ(world.position.captains[1].army.total(), 450);
	EXPECT_EQ(world.position.captains[2].army.total(), 300);
	EXPECT_EQ(world.position.captains[3].army.total(), 40);
}

TEST(Rulebook, ANewWeekBringsTwoFullOffers)
{
	Start start = townStart();
	start.purse[Res::Gold] = 20000;
	start.rules.heroCap = 8;
	start.rules.hireToken = 40;
	World world(start);
	ASSERT_TRUE(world.rules.hire(world.position, 0));
	ASSERT_TRUE(world.rules.hire(world.position, 0));
	for(int day = 2; day <= 7; ++day)
		world.rules.dawn(world.position);
	EXPECT_EQ(world.position.tavern, (std::vector<Army>{Army(40), Army(40)}));
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.tavern, (std::vector<Army>{Army(300), Army(300)}));
}

TEST(Rulebook, ACaptainStandingAtASeatMustersItsGarrison)
{
	World world(townStart());
	world.travel(0, world.atlas.seatNode(0));
	world.position.seats[0].garrison = Army(700);
	EXPECT_TRUE(world.rules.muster(world.position, 0));
	EXPECT_EQ(world.position.captains[0].army.total(), 1700);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Rulebook, ACaptainAwayFromASeatMustersNothing)
{
	Start start = townStart();
	start.towns[0].garrison = Army(700);
	World world(start);
	EXPECT_FALSE(world.rules.muster(world.position, 0));
	EXPECT_EQ(world.position.captains[0].army.total(), 1000);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 700);
}

TEST(Rulebook, AFightLeavesItsClash)
{
	Start start = arena();
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 500;
	World world(start);
	world.travel(0, world.place(monster));
	EXPECT_EQ(world.position.clash, (Clash{world.place(monster), 1000, 500, true}));
}

TEST(Rulebook, AWanderingGuardGrowsEachWeekAndAStandingOneDoesNot)
{
	Start start = arena();
	start.rules.guardGrowth = 10;
	int monster = addPlace(start, 3, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 500;
	start.places[monster].guardExperience = 300;
	int bank = addPlace(start, 9, 9);
	start.places[bank].guard = 500;
	World world(start);
	EXPECT_EQ(world.rules.guardAt(world.position, world.place(monster)), 500);
	world.position.day = 15;
	EXPECT_EQ(world.rules.guardAt(world.position, world.place(bank)), 500);
	world.travel(0, world.place(monster));
	EXPECT_EQ(world.position.clash, (Clash{world.place(monster), 1000, 605, true}));
	EXPECT_EQ(world.position.captains[0].experience, 363);
}

TEST(Handover, ACaptainThatIsNotTheGeneralLeavesItsTroopsInTheSeat)
{
	Start start = townStart();
	addHero(start, 11, 11);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 960);
	world.travel(1, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[1].army.total(), 1960);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Handover, TheGeneralInTheSeatTakesWhatAnotherCaptainBrings)
{
	Start start = townStart();
	addHero(start, 6, 6);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.captains[1].army.total(), 1960);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Handover, AHiredHeroLeavesItsArmyForTheGeneral)
{
	Start start = townStart();
	start.rules.hireToken = 40;
	World away(start);
	away.position.lead = 0;
	ASSERT_TRUE(away.rules.hire(away.position, 0));
	EXPECT_EQ(away.position.captains[1].army.total(), 40);
	EXPECT_EQ(away.position.seats[0].garrison.total(), 260);
	EXPECT_EQ(away.position.captains[0].army.total(), 1000);

	start.heroes[0].tile = {6, 6, 0};
	World home(start);
	home.position.lead = 0;
	ASSERT_TRUE(home.rules.hire(home.position, 0));
	EXPECT_EQ(home.position.captains[1].army.total(), 40);
	EXPECT_EQ(home.position.captains[0].army.total(), 1260);
	EXPECT_EQ(home.position.seats[0].garrison.total(), 0);
}

TEST(Handover, RecruitsWaitInTheSeatForTheGeneral)
{
	Start start = recruiting(10);
	start.heroes[0].tile = {6, 6, 0};
	addHero(start, 0, 0);
	World world(start);
	world.position.lead = 1;
	world.rules.enlist(world.position, 0, 0, 5);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 300);
	EXPECT_EQ(world.position.captains[0].army.total(), 1000);
}

TEST(Handover, ACaptainWalksToTheGeneralInTheFieldAndLeavesItsTroops)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	addHero(start, 3, 0);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	EXPECT_EQ(world.rules.apart(world.position, 0), 300);
	ASSERT_TRUE(world.rules.deliver(world.position, 0));
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.captains[1].army.total(), 1960);
	EXPECT_EQ(world.position.captains[0].at, world.position.captains[1].at);
	EXPECT_EQ(world.position.captains[0].points, 1200);
	EXPECT_FALSE(world.rules.deliver(world.position, 0));
}

TEST(Handover, ACaptainInASeatTakesItsGarrisonAlongToTheGeneral)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	addHero(start, 9, 6);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.position.seats[0].garrison = Army(500);
	ASSERT_TRUE(world.rules.deliver(world.position, 0));
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.captains[1].army.total(), 2460);
}

TEST(Handover, ACaptainADayAwayFromTheGeneralHandsNothingOver)
{
	Start start = grass(30, 1);
	addHero(start, 0, 0);
	addHero(start, 20, 0);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	EXPECT_EQ(world.rules.apart(world.position, 0), 2000);
	EXPECT_FALSE(world.rules.deliver(world.position, 0));
	EXPECT_EQ(world.position.captains[0].army.total(), 1000);
	EXPECT_EQ(world.position.captains[1].army.total(), 1000);
}

TEST(Handover, NobodyCarriesTroopsWithoutAGeneral)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	addHero(start, 3, 0);
	World world(start);
	EXPECT_EQ(world.rules.apart(world.position, 0), -1);
	EXPECT_FALSE(world.rules.deliver(world.position, 0));
	EXPECT_FALSE(world.rules.carry(world.position, 0));
	world.position.lead = 1;
	EXPECT_FALSE(world.rules.carry(world.position, 1));
}

TEST(Handover, ACarrierSetsOutWithTheGarrisonAndKeepsItThroughARally)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	addHero(start, 11, 11);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.position.seats[0].garrison = Army(500);
	ASSERT_TRUE(world.rules.carry(world.position, 0));
	EXPECT_TRUE(world.position.captains[0].carries);
	EXPECT_EQ(world.position.captains[0].aim, world.position.captains[1].at);
	EXPECT_EQ(world.position.captains[0].army.total(), 1500);
	world.rules.rally(world.position);
	EXPECT_EQ(world.position.captains[0].army.total(), 1500);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Handover, ACarrierThatArrivesCarriesNoLonger)
{
	Start start = grass(30, 1);
	addHero(start, 0, 0);
	addHero(start, 20, 0);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	ASSERT_TRUE(world.rules.carry(world.position, 0));
	for(int i = 0; i < 4 && world.position.captains[0].to != NoNode; ++i)
		if(!world.rules.march(world.position, 0))
			world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].at, world.position.captains[1].at);
	EXPECT_FALSE(world.position.captains[0].carries);
	ASSERT_TRUE(world.rules.deliver(world.position, 0));
	EXPECT_EQ(world.position.captains[1].army.total(), 1960);
}

TEST(Handover, ARallyMovesEveryTroopInASeatToTheGeneral)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	addHero(start, 6, 6);
	addHero(start, 0, 0);
	start.towns[0].garrison = Army(700);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.rules.rally(world.position);
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.captains[1].army.total(), 2660);
	EXPECT_EQ(world.position.captains[2].army.total(), 1000);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Handover, TwoHeroesWithEqualSharesLeaveATownWithHalfEach)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	addHero(start, 6, 6);
	start.towns[0].garrison = Army(700);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.position.shares = {1, 1};
	world.rules.rally(world.position);
	EXPECT_EQ(world.position.captains[0].army.total(), 1350);
	EXPECT_EQ(world.position.captains[1].army.total(), 1350);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

TEST(Handover, AHeroGivenAShareWinsAGuardItsTokenWouldLose)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	addHero(start, 6, 6);
	int monster = addPlace(start, 9, 6);
	start.places[monster].guard = 500;
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.position.shares = {1, 1};
	world.rules.rally(world.position);
	world.travel(0, world.place(monster));
	EXPECT_TRUE(world.position.captains[0].alive);
	EXPECT_EQ(world.position.won, 1);
}

TEST(Handover, AHeroWithNoShareLeavesItsTroopsForTheGarrisonShare)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	addHero(start, 6, 6);
	start.towns[0].garrison = Army(700);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.position.shares = {0, 1};
	world.position.hold = 1;
	world.rules.rally(world.position);
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.captains[1].army.total(), 1330);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 1330);
}

TEST(Handover, AMeetingHandsTheArmyToTheNamedHeroNotTheGeneral)
{
	Start start = grass(30, 1);
	addHero(start, 0, 0);
	addHero(start, 20, 0);
	addHero(start, 1, 0);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.position.shares = {0, 1, 1};
	ASSERT_TRUE(world.rules.carry(world.position, 0, 2));
	world.rules.march(world.position, 0);
	ASSERT_TRUE(world.rules.deliver(world.position, 0));
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.captains[1].army.total(), 1000);
	EXPECT_EQ(world.position.captains[2].army.total(), 1960);
	EXPECT_EQ(world.position.captains[0].with, -1);
}

TEST(Handover, AMeetingOfTwoWeightedHeroesSplitsThePoolByWeight)
{
	Start start = grass(30, 1);
	addHero(start, 0, 0);
	addHero(start, 1, 0);
	start.heroes[0].army = Army(3000);
	World world(start);
	world.position.lead = 1;
	world.position.shares = {1, 3};
	ASSERT_TRUE(world.rules.carry(world.position, 0));
	world.rules.march(world.position, 0);
	ASSERT_TRUE(world.rules.deliver(world.position, 0));
	EXPECT_EQ(world.position.captains[0].army.total(), 1000);
	EXPECT_EQ(world.position.captains[1].army.total(), 3000);
}

TEST(Handover, ARallyWithNoGeneralMovesNothing)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	start.towns[0].garrison = Army(700);
	World world(start);
	Position before = world.position;
	world.rules.rally(world.position);
	EXPECT_EQ(world.position, before);
}

TEST(Handover, AFallenGeneralCountsAsNone)
{
	Start start = townStart();
	addHero(start, 11, 11);
	start.towns[0].garrison = Army(700);
	World world(start);
	world.position.lead = 1;
	world.position.captains[1].alive = false;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.total(), 1700);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

namespace
{

Army kinds(int count, int64_t scale = 1)
{
	Army army;
	for(int slot = 0; slot < count; ++slot)
		army.troops[slot] = Troop{10 + slot, 100 * scale * (slot + 1)};
	return army;
}

Start barracks(int kind)
{
	Start start = townStart();
	BuildingSpec built = dwelling(1, 0, 10, 100, 60, 50);
	built.built = true;
	built.kind = kind;
	start.towns[0].buildings = {built};
	start.towns[0].waiting = {10};
	return start;
}

}

TEST(Kinds, AFullGeneralLeavesTheWeakestKindsInTheSeat)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	start.heroes[0].army = kinds(7);
	start.towns[0].garrison.troops[0] = Troop{50, 250};
	start.towns[0].garrison.troops[1] = Troop{51, 60};
	World world(start);
	EXPECT_TRUE(world.rules.muster(world.position, 0));
	EXPECT_EQ(world.position.captains[0].army.total(), 2800 - 100 + 250);
	EXPECT_EQ(world.position.captains[0].army.troops[0], (Troop{50, 250}));
	EXPECT_EQ(world.position.seats[0].garrison.troops[0], (Troop{10, 100}));
	EXPECT_EQ(world.position.seats[0].garrison.troops[1], (Troop{51, 60}));
}

TEST(Kinds, APurchaseAFullGarrisonWouldRefuseCostsNothing)
{
	Start start = barracks(60);
	start.towns[0].garrison = kinds(7, 10);
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 0);
	EXPECT_EQ(world.position.seats[0].garrison, kinds(7, 10));
	EXPECT_EQ(gold(world.position), 5000);
	EXPECT_EQ(world.position.seats[0].waiting[0], 10);
}

TEST(Kinds, APurchaseWorthMoreThanTheWeakestKindDismissesIt)
{
	Start start = barracks(60);
	start.towns[0].garrison = kinds(7);
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 600);
	EXPECT_EQ(world.position.seats[0].garrison.troops[0], (Troop{60, 600}));
	EXPECT_EQ(world.position.seats[0].garrison.total(), 2800 - 100 + 600);
	EXPECT_EQ(gold(world.position), 4500);
}

TEST(Kinds, APurchaseOfAKindTheGarrisonHoldsJoinsIt)
{
	Start start = barracks(12);
	start.towns[0].garrison = kinds(7, 10);
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 600);
	EXPECT_EQ(world.position.seats[0].garrison.troops[2], (Troop{12, 3000 + 600}));
}

TEST(Kinds, AFullGeneralLeavesWeakerRecruitsInTheSeat)
{
	Start start = barracks(60);
	start.heroes[0].tile = {6, 6, 0};
	start.heroes[0].army = kinds(7, 10);
	World world(start);
	EXPECT_EQ(world.rules.recruit(world.position, 0, 0), 600);
	EXPECT_EQ(world.position.captains[0].army, kinds(7, 10));
	EXPECT_EQ(world.position.seats[0].garrison.troops[0], (Troop{60, 600}));
}

TEST(Kinds, ACaptainThatLeavesItsTroopsKeepsATokenOfItsWeakestKind)
{
	Start start = townStart();
	start.heroes[0].army = kinds(3);
	addHero(start, 11, 11);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.troops[0], (Troop{10, 40}));
	EXPECT_EQ(world.position.captains[0].army.total(), 40);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 560);
}

TEST(Kinds, ACaptainThatLeavesItsTroopsKeepsOneCreatureOfItsWeakestKind)
{
	Start start = townStart();
	start.heroes[0].army = kinds(3);
	addHero(start, 11, 11);
	start.rules.hireToken = 40;
	start.rules.heads.assign(11, 0);
	start.rules.heads[10] = 25;
	World world(start);
	world.position.lead = 1;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.troops[0], (Troop{10, 25}));
	EXPECT_EQ(world.position.captains[0].army.total(), 25);
	EXPECT_EQ(world.position.seats[0].garrison.total(), 575);
}

TEST(Kinds, ACaptainWithOneCreatureLeavesNothingInTheSeat)
{
	Start start = townStart();
	start.heroes[0].army = Army();
	start.heroes[0].army.troops[0] = Troop{46, 357};
	addHero(start, 11, 11);
	start.rules.hireToken = 59;
	start.rules.heads.assign(47, 0);
	start.rules.heads[46] = 357;
	World world(start);
	world.position.lead = 1;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.troops[0], (Troop{46, 357}));
	EXPECT_EQ(world.position.seats[0].garrison.total(), 0);
}

Start paced()
{
	Start start = townStart();
	start.heroes[0].army = Army();
	start.heroes[0].army.troops[0] = Troop{4, 800};
	start.heroes[0].army.troops[1] = Troop{9, 300};
	start.heroes[0].strides = {1500, 1500, 1500, 1500, 1560, 1630, 1700, 1760, 1830, 1900};
	start.rules.speeds.assign(10, 0);
	start.rules.speeds[4] = 4;
	start.rules.speeds[9] = 9;
	start.rules.heads.assign(10, 0);
	start.rules.heads[4] = 10;
	start.rules.heads[9] = 30;
	return start;
}

TEST(Kinds, ACaptainWalksADayAtThePaceOfItsSlowestTroop)
{
	World world(paced());
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].points, 1560);
	EXPECT_EQ(world.position.captains[0].daily, 1560);
}

TEST(Kinds, ACaptainThatLeftItsTroopsKeepsItsFastestAndWalksAtItsPace)
{
	Start start = paced();
	addHero(start, 11, 11);
	World world(start);
	world.position.lead = 1;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.troops[0], (Troop{9, 30}));
	EXPECT_EQ(world.position.seats[0].garrison.total(), 1070);
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].points, 1900);
}

TEST(Kinds, ACaptainThatTakesTheTroopsOfItsSeatWalksAtTheirPace)
{
	Start start = paced();
	start.towns[0].garrison = start.heroes[0].army;
	start.heroes[0].army = Army();
	start.heroes[0].army.troops[0] = Troop{9, 30};
	World world(start);
	world.travel(0, world.atlas.seatNode(0));
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].points, 1560);
}

TEST(Kinds, ACaptainWithATroopOfUnknownSpeedKeepsItsMeasuredPace)
{
	Start start = paced();
	start.heroes[0].army.troops[2] = Troop{7, 100};
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].points, 1500);
}

TEST(Kinds, AHiredCaptainWalksAtThePaceOfItsTroops)
{
	Start start = paced();
	start.heroes[0].tile = start.towns[0].tile;
	start.rules.tavern = {start.heroes[0].army};
	start.rules.hireStrides = {1400, 1400, 1400, 1400, 1460, 1530, 1600, 1660, 1730, 1800};
	World world(start);
	ASSERT_TRUE(world.rules.hire(world.position, 0));
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[1].points, 1460);
}

TEST(Kinds, AFullSeatLeavesAWeakerKindWithItsCaptain)
{
	Start start = townStart();
	start.heroes[0].army = Army();
	start.heroes[0].army.troops[0] = Troop{50, 60};
	start.towns[0].garrison = kinds(7);
	addHero(start, 11, 11);
	start.rules.hireToken = 40;
	World world(start);
	world.position.lead = 1;
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_EQ(world.position.captains[0].army.troops[0], (Troop{50, 60}));
	EXPECT_EQ(world.position.seats[0].garrison, kinds(7));
}

TEST(Kinds, AWonFightTakesTheSameShareFromEveryKind)
{
	Start start = arena();
	start.heroes[0].army = Army();
	start.heroes[0].army.troops[0] = Troop{1, 600};
	start.heroes[0].army.troops[1] = Troop{2, 400};
	int monster = addPlace(start, 3, 0);
	start.places[monster].guard = 500;
	World world(start);
	world.travel(0, world.place(monster));
	const double share = 1.0 - std::sqrt(0.75);
	const Army & army = world.position.captains[0].army;
	EXPECT_EQ(army.troops[0], (Troop{1, 600 - static_cast<int64_t>(std::llround(600 * share))}));
	EXPECT_EQ(army.troops[1], (Troop{2, 400 - static_cast<int64_t>(std::llround(400 * share))}));
}

TEST(Kinds, AFullArmyBuysNoWeakerKindAtADwelling)
{
	Start start = arena();
	start.heroes[0].army = kinds(7, 10);
	start.purse[Res::Gold] = 1000;
	int lair = addPlace(start, 2, 0);
	start.places[lair].renewal = Renewal::Weekly;
	Units weak;
	weak.available = 10;
	weak.unitStrength = 50;
	weak.unitCost[Res::Gold] = 100;
	weak.kind = 60;
	start.places[lair].gift.units = {weak};
	World world(start);
	world.travel(0, world.place(lair));
	EXPECT_EQ(gold(world.position), 1000);
	EXPECT_EQ(world.position.captains[0].army, kinds(7, 10));
	EXPECT_EQ(world.position.stock[0], 10);
}

TEST(Rulebook, ManaGrowsEachDawnUpToTheCap)
{
	Start start = arena();
	start.heroes[0].mana = 10;
	start.heroes[0].manaCap = 20;
	start.heroes[0].manaDaily = 4;
	World world(start);
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].mana, 14);
	for(int day = 0; day < 3; ++day)
		world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].mana, 20);
}

TEST(Rulebook, AGuildTownRefillsMana)
{
	Start start = townStart();
	start.towns[0].guild = 1;
	start.heroes[0].manaCap = 30;
	World world(start);
	world.travel(0, world.atlas.seatNode(0));
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].mana, 30);
}

TEST(Rulebook, ATownWithoutAGuildRefillsNoMana)
{
	Start start = townStart();
	start.heroes[0].manaCap = 30;
	World world(start);
	world.travel(0, world.atlas.seatNode(0));
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].mana, 0);
}

TEST(Rulebook, AGuildBuiltInTheMonthCountsForTheRefill)
{
	Start start = townStart();
	BuildingSpec guild = building(3, 100);
	guild.guild = 1;
	start.towns[0].buildings = {guild};
	start.heroes[0].manaCap = 30;
	World world(start);
	ASSERT_TRUE(world.rules.build(world.position, 0, 0));
	world.travel(0, world.atlas.seatNode(0));
	world.rules.dawn(world.position);
	EXPECT_EQ(world.position.captains[0].mana, 30);
}

namespace
{

Start guildStart(int guild, int level, bool combat, int guildCap)
{
	Start start = townStart();
	start.towns[0].guild = guild;
	start.towns[0].spells = {GuildSpell{"magicArrow", level, combat, !combat}};
	start.heroes[0].tile = start.towns[0].tile;
	start.heroes[0].castMight = 1.5;
	start.heroes[0].guildCap = guildCap;
	return start;
}

}

TEST(Rulebook, ABookBoughtInAGuildTownTeachesItsSpells)
{
	World world(guildStart(1, 1, true, 2));
	const int64_t gold = world.position.purse[Res::Gold];
	const double might = world.position.captains[0].might;
	ASSERT_FALSE(world.position.captains[0].book);
	ASSERT_TRUE(world.rules.bindBook(world.position, 0));
	EXPECT_TRUE(world.position.captains[0].book);
	EXPECT_TRUE(world.position.captains[0].casts);
	EXPECT_EQ(world.position.purse[Res::Gold], gold - 500);
	EXPECT_DOUBLE_EQ(world.position.captains[0].might, might * 1.5);
}

TEST(Rulebook, ABookIsNotBoughtWithoutAGuildOrTwice)
{
	World bare(guildStart(0, 1, true, 2));
	EXPECT_FALSE(bare.rules.bindBook(bare.position, 0));
	World world(guildStart(1, 1, true, 2));
	ASSERT_TRUE(world.rules.bindBook(world.position, 0));
	const int64_t gold = world.position.purse[Res::Gold];
	EXPECT_FALSE(world.rules.bindBook(world.position, 0));
	EXPECT_EQ(world.position.purse[Res::Gold], gold);
}

TEST(Rulebook, GuildCapBoundsTheLevelLearned)
{
	World capped(guildStart(3, 3, true, 2));
	ASSERT_TRUE(capped.rules.bindBook(capped.position, 0));
	EXPECT_FALSE(capped.position.captains[0].casts);
	World wise(guildStart(3, 3, true, 3));
	ASSERT_TRUE(wise.rules.bindBook(wise.position, 0));
	EXPECT_TRUE(wise.position.captains[0].casts);
}

TEST(Rulebook, TheFirstCombatSpellRaisesMight)
{
	World world(guildStart(1, 1, true, 2));
	const double might = world.position.captains[0].might;
	ASSERT_TRUE(world.rules.bindBook(world.position, 0));
	world.rules.study(world.position, 0);
	EXPECT_DOUBLE_EQ(world.position.captains[0].might, might * 1.5);
	World plain(guildStart(1, 1, false, 2));
	ASSERT_TRUE(plain.rules.bindBook(plain.position, 0));
	EXPECT_FALSE(plain.position.captains[0].casts);
	EXPECT_DOUBLE_EQ(plain.position.captains[0].might, might);
}

TEST(Rulebook, AVisitToAGuildTownTeachesAHeroWithABook)
{
	Start start = guildStart(1, 1, true, 2);
	start.heroes[0].book = true;
	start.heroes[0].tile = {0, 0, 0};
	World world(start);
	ASSERT_FALSE(world.position.captains[0].casts);
	world.travel(0, world.atlas.seatNode(0));
	EXPECT_TRUE(world.position.captains[0].casts);
}

namespace
{

Start forgeStart()
{
	Start start = arena();
	const int seat = addTown(start, 6, 6);
	start.towns[seat].machines = {Machine{"ballista", 2500, 300.0}, Machine{"firstAidTent", 750, 100.0}};
	start.heroes[0].tile = start.towns[seat].tile;
	const int monster = addPlace(start, 9, 6);
	start.places[monster].guard = 500;
	start.purse[Res::Gold] = 5000;
	return start;
}

}

TEST(Rulebook, AMachineAddsToTheFight)
{
	World world(forgeStart());
	const int64_t gold = world.position.purse[Res::Gold];
	ASSERT_TRUE(world.rules.forge(world.position, 0, 0, 0));
	EXPECT_EQ(world.position.purse[Res::Gold], gold - 2500);
	EXPECT_DOUBLE_EQ(world.position.captains[0].extra, 300.0);
	world.travel(0, world.place(0));
	EXPECT_EQ(world.position.clash.ours, 1300);
}

TEST(Rulebook, AMachineIsBoughtOnceAndOnlyWhereTheHeroStands)
{
	World world(forgeStart());
	ASSERT_TRUE(world.rules.forge(world.position, 0, 0, 1));
	EXPECT_FALSE(world.rules.forge(world.position, 0, 0, 1));
	EXPECT_FALSE(world.rules.forge(world.position, 0, 0, 5));
	World away(forgeStart());
	away.position.captains[0].at = away.place(0);
	EXPECT_FALSE(away.rules.forge(away.position, 0, 0, 0));
	Start poor = forgeStart();
	poor.purse[Res::Gold] = 2000;
	World broke(poor);
	EXPECT_FALSE(broke.rules.forge(broke.position, 0, 0, 0));
}

namespace
{

Start shopStart()
{
	Start start = arena();
	const int merchant = addPlace(start, 3, 3);
	start.places[merchant].kind = "merchant";
	start.places[merchant].offers = {Offer{"sword", 1000, 1.2}, Offer{"ring", 400, 1.05}};
	start.purse[Res::Gold] = 2000;
	return start;
}

}

TEST(Rulebook, ShopRaisesMightAndCharges)
{
	World world(shopStart());
	const double might = world.position.captains[0].might;
	world.travel(0, world.place(0));
	ASSERT_TRUE(world.rules.shop(world.position, 0, 0, 0));
	EXPECT_EQ(world.position.purse[Res::Gold], 1000);
	EXPECT_DOUBLE_EQ(world.position.captains[0].might, might * 1.2);
	EXPECT_FALSE(world.rules.shop(world.position, 0, 0, 0));
	EXPECT_FALSE(world.rules.shop(world.position, 0, 0, 7));
	ASSERT_TRUE(world.rules.shop(world.position, 0, 0, 1));
	EXPECT_EQ(world.position.purse[Res::Gold], 600);
	EXPECT_DOUBLE_EQ(world.position.captains[0].might, might * 1.2 * 1.05);
}

TEST(Rulebook, ShopNeedsTheGeneralAtTheMerchantAndGold)
{
	World away(shopStart());
	EXPECT_FALSE(away.rules.shop(away.position, 0, 0, 0));
	Start poor = shopStart();
	poor.purse[Res::Gold] = 900;
	World broke(poor);
	broke.travel(0, broke.place(0));
	EXPECT_FALSE(broke.rules.shop(broke.position, 0, 0, 0));
	EXPECT_TRUE(broke.rules.shop(broke.position, 0, 0, 1));
}

TEST(Rulebook, AVisitToAMerchantLeavesItOpen)
{
	World world(shopStart());
	world.travel(0, world.place(0));
	EXPECT_FALSE(world.position.marks[world.place(0)] & Taken);
}

namespace
{

Start portalStart(int mastery)
{
	Start start = grass(30, 4);
	addTown(start, 0, 0);
	addTown(start, 29, 3);
	const int hero = addHero(start, 20, 0);
	bless(start, hero, 20, std::vector<KnownSpell>{KnownSpell{"townPortal", 8, mastery}});
	return start;
}

}

TEST(Rulebook, PortalTakesTheGeneralHome)
{
	World world(portalStart(1));
	ASSERT_TRUE(world.rules.portal(world.position, 0, 1));
	const Captain & hero = world.position.captains[0];
	EXPECT_EQ(hero.at, world.atlas.seatNode(1));
	EXPECT_EQ(hero.mana, 12);
	EXPECT_EQ(hero.points, 1200);
}

TEST(Rulebook, BelowAdvancedThePortalGoesToTheNearestSeatOnly)
{
	World basic(portalStart(1));
	EXPECT_FALSE(basic.rules.portal(basic.position, 0, 0));
	EXPECT_EQ(basic.position.captains[0].mana, 20);
	World advanced(portalStart(2));
	EXPECT_TRUE(advanced.rules.portal(advanced.position, 0, 0));
	EXPECT_EQ(advanced.position.captains[0].at, advanced.atlas.seatNode(0));
}

TEST(Rulebook, PortalNeedsManaAndPoints)
{
	World dry(portalStart(1));
	dry.position.captains[0].mana = 7;
	EXPECT_FALSE(dry.rules.portal(dry.position, 0, 1));
	World tired(portalStart(1));
	tired.position.captains[0].points = 299;
	EXPECT_FALSE(tired.rules.portal(tired.position, 0, 1));
	World unlearned(portalStart(1));
	unlearned.position.captains[0].spells.clear();
	EXPECT_FALSE(unlearned.rules.portal(unlearned.position, 0, 1));
	World expert(portalStart(3));
	expert.position.captains[0].points = 200;
	EXPECT_TRUE(expert.rules.portal(expert.position, 0, 1));
	EXPECT_EQ(expert.position.captains[0].points, 0);
}

TEST(Rulebook, PortalFailsOnATownAnotherHeroHolds)
{
	Start start = portalStart(1);
	addHero(start, 29, 3);
	World world(start);
	EXPECT_FALSE(world.rules.portal(world.position, 0, 1));
}

namespace
{

Start doorStart(int mastery)
{
	Start start = grass(30, 1);
	const int hero = addHero(start, 0, 0);
	bless(start, hero, 40, std::vector<KnownSpell>{KnownSpell{"dimensionDoor", 15, mastery}, KnownSpell{"fly", 10, 3}});
	const int guard = addPlace(start, 4, 0);
	start.places[guard].zone = true;
	start.places[guard].guard = 100000;
	addPlace(start, 8, 0);
	addPlace(start, 20, 0);
	return start;
}

}

TEST(Rulebook, DoorJumpsPastAGuard)
{
	World world(doorStart(0));
	const Node goal = world.place(1);
	ASSERT_TRUE(world.rules.door(world.position, 0, goal));
	const Captain & hero = world.position.captains[0];
	EXPECT_EQ(hero.at, goal);
	EXPECT_EQ(hero.mana, 25);
	EXPECT_EQ(hero.points, 1200);
	EXPECT_FALSE(world.position.marks[world.place(0)] & Fallen);
	EXPECT_FALSE(world.rules.door(world.position, 0, world.place(0)));
}

TEST(Rulebook, ADoorHasARangeAndACountPerDay)
{
	World world(doorStart(0));
	EXPECT_FALSE(world.rules.door(world.position, 0, world.place(2)));
	ASSERT_TRUE(world.rules.door(world.position, 0, world.place(1)));
	EXPECT_FALSE(world.rules.door(world.position, 0, world.place(0)));
	World twice(doorStart(1));
	ASSERT_TRUE(twice.rules.door(twice.position, 0, twice.place(1)));
	EXPECT_TRUE(twice.rules.door(twice.position, 0, twice.place(0)));
	EXPECT_FALSE(twice.rules.door(twice.position, 0, twice.place(1)));
}

TEST(Rulebook, FlightCutsTheWay)
{
	Start start = grass(30, 4);
	for(int y = 0; y < 4; ++y)
		start.ground.step[start.ground.index({5, y, 0})] = 300;
	const int hero = addHero(start, 0, 0);
	bless(start, hero, 20, std::vector<KnownSpell>{KnownSpell{"fly", 10, 3}});
	addPlace(start, 10, 0);
	World world(start);
	const Way * way = world.atlas.way(world.position.captains[0].at, world.place(0));
	ASSERT_NE(way, nullptr);
	EXPECT_EQ(way->flight, 1000);
	EXPECT_EQ(world.rules.cost(world.position.captains[0], *way), way->cost);
	ASSERT_TRUE(world.rules.fly(world.position, 0));
	EXPECT_EQ(world.rules.cost(world.position.captains[0], *way), 1000);
	EXPECT_LT(1000, way->cost);
	EXPECT_EQ(world.position.captains[0].mana, 10);
	EXPECT_FALSE(world.rules.fly(world.position, 0));
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].flying);
}

namespace
{

Start channel(bool boats, const std::string & spell)
{
	Start start = strait();
	const int hero = addHero(start, 4, 1);
	bless(start, hero, 20, std::vector<KnownSpell>{KnownSpell{spell, 5, 1}});
	start.heroes[0].points = 3000;
	start.heroes[0].daily = 3000;
	start.rules.boats = boats ? 1 : 0;
	const int far = addPlace(start, 10, 1);
	start.places[far].gift.once[Res::Gold] = 100;
	return start;
}

}

TEST(Rulebook, ABoatCarriesTheGeneralAcross)
{
	World world(channel(true, "summonBoat"));
	const Node far = world.place(0);
	ASSERT_TRUE(world.rules.go(world.position, 0, far, false));
	EXPECT_FALSE(world.rules.march(world.position, 0));
	ASSERT_TRUE(world.rules.go(world.position, 0, far, false));
	ASSERT_TRUE(world.rules.boat(world.position, 0));
	EXPECT_EQ(world.position.captains[0].mana, 15);
	EXPECT_TRUE(world.rules.march(world.position, 0));
	EXPECT_EQ(world.position.captains[0].at, far);
	world.rules.dawn(world.position);
	EXPECT_FALSE(world.position.captains[0].afloat);
}

TEST(Rulebook, ABoatNeedsAShoreAndABoatOnTheMap)
{
	World bare(channel(false, "summonBoat"));
	EXPECT_FALSE(bare.rules.boat(bare.position, 0));
	Start inland = channel(true, "summonBoat");
	inland.heroes[0].tile = {0, 1, 0};
	World far(inland);
	EXPECT_FALSE(far.rules.boat(far.position, 0));
}

TEST(Rulebook, WaterWalkLetsTheGeneralCrossAndAnotherSpellDoesNot)
{
	World walker(channel(false, "waterWalk"));
	const Node far = walker.place(0);
	ASSERT_TRUE(walker.rules.waterWalk(walker.position, 0));
	ASSERT_TRUE(walker.rules.go(walker.position, 0, far, false));
	EXPECT_TRUE(walker.rules.march(walker.position, 0));
	EXPECT_EQ(walker.position.captains[0].at, far);
	World other(channel(false, "fly"));
	EXPECT_FALSE(other.rules.waterWalk(other.position, 0));
	EXPECT_FALSE(other.rules.boat(other.position, 0));
}
