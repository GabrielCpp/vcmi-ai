#include "world.h"

#include "vanguard/bred/breeder.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/worth.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

constexpr int Fortnight = 14;

BuildingSpec lair(bool built)
{
	BuildingSpec spec = building(2, 1000);
	spec.built = built;
	spec.level = 0;
	spec.growth = 10;
	spec.kind = 3;
	spec.unitStrength = 50;
	spec.unitCost[Res::Gold] = 60;
	return spec;
}

Start village(bool lairBuilt)
{
	Start start = townStart();
	start.towns[0].buildings = {lair(lairBuilt)};
	start.towns[0].waiting = {0};
	return start;
}

double gained(const World & world, int days = Fortnight)
{
	return OutputWorth(days).of(world.rules, world.position) - OutputWorth(0).of(world.rules, world.position);
}

}

TEST(Output, NoDaysAheadCountsEveryHeroAndEveryGarrison)
{
	Start start = village(true);
	start.towns[0].garrison = Army(300);
	World world(start);
	EXPECT_DOUBLE_EQ(OutputWorth(0).of(world.rules, world.position), MusterWorth(0).of(world.position));
}

TEST(Output, TheTroopsThatGrowInTheDaysAheadCountOnceBought)
{
	World world(village(true));
	EXPECT_DOUBLE_EQ(gained(world, 6), 0.0);
	EXPECT_DOUBLE_EQ(gained(world, 7), 500.0);
	EXPECT_DOUBLE_EQ(gained(world, Fortnight), 1000.0);
}

TEST(Output, GoldTheSeatsCannotSpendAddsNothing)
{
	Start rich = village(true);
	rich.purse[Res::Gold] = 1000000;
	World wealthy(rich);
	World modest(village(true));
	wealthy.position.income[Res::Gold] = 50000;
	EXPECT_DOUBLE_EQ(gained(wealthy), gained(modest));
}

TEST(Output, TroopsTheGoldCannotCoverAddNothing)
{
	Start start = village(true);
	start.purse[Res::Gold] = 300;
	World world(start);
	EXPECT_DOUBLE_EQ(gained(world, 7), 250.0);
}

TEST(Output, ADwellingTheSeatCanAffordAddsItsTroops)
{
	World world(village(false));
	EXPECT_DOUBLE_EQ(gained(world, 1), 500.0);
	EXPECT_DOUBLE_EQ(gained(world, Fortnight), 1500.0);
}

TEST(Output, ADwellingShortOfAResourceAddsNothing)
{
	Start start = village(false);
	start.towns[0].buildings[0].cost[Res::Crystal] = 2;
	World world(start);
	EXPECT_DOUBLE_EQ(gained(world), 0.0);
}

TEST(Output, AnIncomeThatBringsTheMissingResourceAddsTheDwelling)
{
	Start start = village(false);
	start.towns[0].buildings[0].cost[Res::Crystal] = 2;
	World world(start);
	world.position.income[Res::Crystal] = 1;
	EXPECT_DOUBLE_EQ(gained(world, 1), 0.0);
	EXPECT_DOUBLE_EQ(gained(world, 2), 500.0);
}

TEST(Output, TheHeroesStandStill)
{
	World world(village(true));
	const Position later = seatsAlone(world.rules, world.position, Fortnight);
	EXPECT_EQ(later.day, world.position.day + Fortnight);
	ASSERT_EQ(later.captains.size(), world.position.captains.size());
	EXPECT_EQ(later.captains[0].at, world.position.captains[0].at);
	EXPECT_EQ(later.captains[0].army.total(), world.position.captains[0].army.total());
}

TEST(Output, AHeroLostCostsWhatItsHireCosts)
{
	World world(townStart());
	world.position.captains[0].army = Army();
	const double living = OutputWorth(0).of(world.rules, world.position);
	world.position.captains[0].alive = false;
	const double fallen = OutputWorth(0).of(world.rules, world.position);
	EXPECT_DOUBLE_EQ(living - fallen, 2500 / Habits{}.armyGold);
}

TEST(Output, AHeroLostCostsTheMusterWhatItsHireCosts)
{
	World world(townStart());
	world.position.captains[0].army = Army();
	const double living = MusterWorth(0).of(world.rules, world.position);
	world.position.captains[0].alive = false;
	EXPECT_DOUBLE_EQ(living - MusterWorth(0).of(world.rules, world.position), 2500 / Habits{}.armyGold);
}

TEST(Output, TailWorthCreditsMightPastTheHorizon)
{
	World world(townStart());
	World stronger(townStart());
	const double stretch = 3.0;
	stronger.position.captains[0].might = 1.1;
	const auto inner = std::make_shared<const OutputWorth>(Fortnight);
	const TailWorth tail(inner, stretch, Fortnight);
	const double army = static_cast<double>(stronger.position.captains[0].army.total());
	EXPECT_DOUBLE_EQ(tail.of(world.rules, world.position), inner->of(world.rules, world.position));
	EXPECT_NEAR(tail.of(stronger.rules, stronger.position) - inner->of(stronger.rules, stronger.position), army * 0.1 * stretch, 1e-6);
}

TEST(Output, TailWorthCreditsTheGeneralsLevelsOnEveryTroop)
{
	Start start = townStart();
	addHero(start, 1, 0);
	World world(start);
	World stronger(start);
	const double stretch = 3.0;
	for(World * each : {&world, &stronger})
	{
		each->position.captains[1].army = Army(700);
		each->position.seats[0].garrison = Army(1000);
		each->position.lead = 0;
	}
	stronger.position.captains[0].might = 1.1;
	const auto inner = std::make_shared<const OutputWorth>(Fortnight);
	const TailWorth tail(inner, stretch, Fortnight);
	const double whole = static_cast<double>(stronger.position.captains[0].army.total() + stronger.position.captains[1].army.total() + 1000);
	EXPECT_NEAR(tail.of(stronger.rules, stronger.position) - inner->of(stronger.rules, stronger.position), whole * 0.1 * stretch, 1e-6);
}

TEST(Output, TailWorthCreditsAnotherHerosLevelsOnItsOwnTroops)
{
	Start start = townStart();
	addHero(start, 1, 0);
	World world(start);
	const double stretch = 3.0;
	world.position.captains[1].army = Army(700);
	world.position.seats[0].garrison = Army(1000);
	world.position.lead = 0;
	world.position.captains[1].might = 1.1;
	const auto inner = std::make_shared<const OutputWorth>(Fortnight);
	const TailWorth tail(inner, stretch, Fortnight);
	EXPECT_NEAR(tail.of(world.rules, world.position) - inner->of(world.rules, world.position), 700 * 0.1 * stretch, 1e-6);
}

TEST(Output, TailWorthCreditsGoldIncomePastTheHorizon)
{
	World world(village(true));
	World earning(village(true));
	world.position.purse[Res::Gold] = 1000000;
	earning.position.purse[Res::Gold] = 1000000;
	earning.position.income[Res::Gold] += 1000;
	const TailWorth tail(std::make_shared<const OutputWorth>(Fortnight), 5.0, Fortnight);
	const double inner = OutputWorth(Fortnight).of(earning.rules, earning.position) - OutputWorth(Fortnight).of(world.rules, world.position);
	EXPECT_NEAR(tail.of(earning.rules, earning.position) - tail.of(world.rules, world.position) - inner, 5.0 * Fortnight * 1000 / Habits{}.armyGold, 1e-6);
}

namespace
{

Start fogged()
{
	Start start = grass(11, 11);
	std::fill(start.ground.seen.begin(), start.ground.seen.end(), 0);
	addHero(start, 0, 0);
	return start;
}

Node lookoutOf(const World & world)
{
	return world.atlas.size() - 1;
}

}

TEST(Output, RevealCountsTheUnseenTilesOfASightedLookout)
{
	AtlasOptions options;
	options.lookoutGap = 11;
	World world(fogged(), options);
	const Node lookout = lookoutOf(world);
	ASSERT_EQ(world.atlas.node(lookout).kind, NodeKind::Lookout);
	EXPECT_EQ(revealed(world.atlas, world.position), 0);
	world.position.marks[lookout] |= Taken;
	EXPECT_EQ(revealed(world.atlas, world.position), 81);
}

TEST(Output, RevealCapsALookoutAtItsCell)
{
	AtlasOptions options;
	options.lookoutGap = 5;
	World world(fogged(), options);
	const Node lookout = lookoutOf(world);
	ASSERT_EQ(world.atlas.node(lookout).kind, NodeKind::Lookout);
	ASSERT_GT(world.atlas.node(lookout).unseen, 25);
	world.position.marks[lookout] |= Taken;
	EXPECT_EQ(revealed(world.atlas, world.position), 25);
}

TEST(Output, RevealWorthAddsThePriceOfTheSightedTiles)
{
	AtlasOptions options;
	options.lookoutGap = 11;
	World world(fogged(), options);
	const auto inner = std::make_shared<const ArmyWorth>();
	const RevealWorth priced(inner, 25.0);
	const double before = priced.of(world.rules, world.position);
	world.position.marks[lookoutOf(world)] |= Taken;
	EXPECT_NEAR(priced.of(world.rules, world.position) - before, 25.0 * 81 / Habits{}.armyGold, 1e-6);
}

TEST(Play, ARevealPriceRanksAWalkIntoTheFogAboveStandingStill)
{
	Start start = grass(24, 12);
	for(int y = 0; y < 12; ++y)
		for(int x = 12; x < 24; ++x)
			start.ground.seen[static_cast<size_t>(y) * 24 + x] = 0;
	addHero(start, 0, 6);
	AtlasOptions options;
	options.lookoutGap = 6;
	World world(start, options);
	Plan still;
	still.habits.explore = 0;
	Plan walk;
	const ArmyWorth army;
	const RevealWorth priced(std::make_shared<const ArmyWorth>(), 25.0);
	const EveryEvening reckoning;
	const Season plain{world.rules, army, reckoning, world.position, 7, {0}, {}};
	const Season revealing{world.rules, priced, reckoning, world.position, 7, {0}, {}};
	EXPECT_DOUBLE_EQ(plain.score(still), plain.score(walk));
	EXPECT_GT(revealing.score(walk), revealing.score(still));
}

double keptAfterAWeek(const World & world)
{
	return SurplusShare * static_cast<double>(seatsAlone(world.rules, world.position, 7).purse[Res::Gold]) / Habits{}.armyGold;
}

TEST(Potential, ADwellingCountsItsGrowthForEveryWeekAhead)
{
	World world(village(true));
	const double now = MusterWorth::mustered(world.position);
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10).of(world.rules, world.position), now + 500.0 + 500.0 * 10 + keptAfterAWeek(world));
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 0).of(world.rules, world.position), OutputWorth(7).of(world.rules, world.position) + keptAfterAWeek(world));
}

TEST(Potential, NoGrowthLeavesOnlyTheTroopsHeld)
{
	Start start = village(false);
	start.purse[Res::Gold] = 0;
	World world(start);
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10).of(world.rules, world.position), MusterWorth::mustered(world.position));
}

TEST(Potential, TroopsAtHomeCountAtTheHomeWeight)
{
	Start start = village(false);
	start.purse[Res::Gold] = 0;
	World delivered(start);
	World home(start);
	const int64_t carried = delivered.position.captains[0].army.total();
	delivered.position.captains[0].army = Army(carried + 1000);
	delivered.position.seats[0].garrison = Army();
	home.position.captains[0].army = Army(carried);
	home.position.seats[0].garrison = Army(1000);
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10).of(delivered.rules, delivered.position), PotentialWorth(0, 10, 1.0).of(delivered.rules, delivered.position));
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10, 1.0).of(home.rules, home.position), PotentialWorth(0, 10, 1.0).of(delivered.rules, delivered.position));
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10, 0.5).of(delivered.rules, delivered.position) - PotentialWorth(0, 10, 0.5).of(home.rules, home.position), 500.0);
}

TEST(Potential, TheGrowthAheadJoinsAtTheMightOfTheLead)
{
	World world(village(true));
	world.position.captains[0].might = 2.0;
	world.position.lead = 0;
	const double held = MusterWorth::mustered(world.position);
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10).of(world.rules, world.position) - held, 500.0 + 500.0 * 10 * 2.0 + keptAfterAWeek(world));
}

TEST(Potential, IncomeBeyondWhatTheGrowthCostsCountsAsArmyAhead)
{
	World poor(village(true));
	World rich(village(true));
	poor.position.income[Res::Gold] = 0;
	rich.position.income[Res::Gold] = 4000;
	const double gain = PotentialWorth(0, 10).of(rich.rules, rich.position) - PotentialWorth(0, 10).of(poor.rules, poor.position);
	EXPECT_DOUBLE_EQ(gain, SurplusShare * 10 * (4000.0 * 7 / Habits{}.armyGold - 500.0) + keptAfterAWeek(rich) - keptAfterAWeek(poor));
}

TEST(Potential, GoldLeftOverCountsAsArmyAhead)
{
	Start start = village(true);
	start.purse[Res::Gold] = 1000000;
	World modest(start);
	start.purse[Res::Gold] += 7000;
	World rich(start);
	const double gain = PotentialWorth(0, 10).of(rich.rules, rich.position) - PotentialWorth(0, 10).of(modest.rules, modest.position);
	EXPECT_DOUBLE_EQ(gain, SurplusShare * 7000.0 / Habits{}.armyGold);
}

namespace
{

Start dwellingStart(int64_t gold)
{
	Start start = village(false);
	start.purse[Res::Gold] = gold;
	const int dwelling = addPlace(start, 9, 6);
	start.places[dwelling].kind = "dwelling";
	start.places[dwelling].renewal = Renewal::Weekly;
	Units units;
	units.growth = 10;
	units.unitStrength = 50;
	units.unitCost[Res::Gold] = 60;
	units.kind = 4;
	start.places[dwelling].gift.units = {units};
	return start;
}

void takeDwelling(World & world, bool held)
{
	const Node node = world.atlas.placeNode(static_cast<int>(world.atlas.start().places.size()) - 1);
	world.position.marks[node] |= Taken;
	if(held)
		world.position.marks[node] |= Ours;
}

}

TEST(Potential, AHeldDwellingSellsItsWeeklyStockToTheNearestTownWhileTheSeatsPlayAlone)
{
	World world(dwellingStart(5000));
	takeDwelling(world, true);
	const Position without = seatsAlone(world.rules, world.position, 7);
	const Position with = seatsAlone(world.rules, world.position, 7, true);
	EXPECT_EQ(with.seats[0].garrison.total() - without.seats[0].garrison.total(), 500);
	EXPECT_EQ(without.purse[Res::Gold] - with.purse[Res::Gold], 600);
	EXPECT_EQ(with.tally.troopGold - without.tally.troopGold, 600);
	EXPECT_GE(PotentialWorth(0, 10, 1.0, true).of(world.rules, world.position) - PotentialWorth(0, 10).of(world.rules, world.position), 500.0 * 10);
}

TEST(Potential, AHeldDwellingSellsNothingToASeatWithNoGold)
{
	World world(dwellingStart(0));
	takeDwelling(world, true);
	EXPECT_EQ(seatsAlone(world.rules, world.position, 7, true), seatsAlone(world.rules, world.position, 7));
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10, 1.0, true).of(world.rules, world.position), PotentialWorth(0, 10).of(world.rules, world.position));
}

TEST(Potential, ADwellingTheSeatDoesNotHoldSellsNothing)
{
	World world(dwellingStart(5000));
	takeDwelling(world, false);
	EXPECT_EQ(seatsAlone(world.rules, world.position, 7, true), seatsAlone(world.rules, world.position, 7));
	EXPECT_DOUBLE_EQ(PotentialWorth(0, 10, 1.0, true).of(world.rules, world.position), PotentialWorth(0, 10).of(world.rules, world.position));
}
