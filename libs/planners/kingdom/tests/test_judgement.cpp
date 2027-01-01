#include "scripted_game.h"
#include "vanguard/kingdom/judgement.h"

#include <gtest/gtest.h>

#include <cmath>

using namespace vanguard;

namespace
{

ScriptedGame twoGates(int sight)
{
	ScriptedOptions options;
	options.sight = sight;
	return ScriptedGame({
		"##############",
		"......g......#",
		"....2...H.2..#",
		".............#",
		"##############",
	}, options);
}

}

TEST(Forecast, WinsOnlyWithTheMargin)
{
	const StrengthForecast forecast(1.3);
	EXPECT_TRUE(forecast.meet(1300, 1000).win);
	EXPECT_FALSE(forecast.meet(1299, 1000).win);
	EXPECT_NEAR(forecast.meet(2000, 1000).lossShare, 1.0 - std::sqrt(0.75), 1e-9);
	EXPECT_DOUBLE_EQ(forecast.meet(500, 1000).lossShare, 1.0);
	EXPECT_DOUBLE_EQ(forecast.meet(1000, 1000).lossShare, 1.0);
}

TEST(Forecast, DefaultMarginIsOneAndAHalf)
{
	const StrengthForecast forecast;
	EXPECT_FALSE(forecast.meet(1400, 1000).win);
	EXPECT_TRUE(forecast.meet(1500, 1000).win);
}

TEST(Forecast, NothingToFightIsAFreeWin)
{
	const StrengthForecast forecast;
	const Outcome free = forecast.meet(0, 0);
	EXPECT_TRUE(free.win);
	EXPECT_DOUBLE_EQ(free.lossShare, 0.0);
	const Outcome helpless = forecast.meet(0, 10);
	EXPECT_FALSE(helpless.win);
	EXPECT_DOUBLE_EQ(helpless.lossShare, 1.0);
}

TEST(Forecast, SiegeStrengthMatchesVcmiFortFormula)
{
	Hero melee;
	melee.strength = 9000;
	melee.stacks = {{0, 1, 90, 100, false, false}};
	EXPECT_EQ(siegeStrength(melee, 0), 9000);
	EXPECT_EQ(siegeStrength(melee, 1), 9000);
	EXPECT_EQ(siegeStrength(melee, 2), 2250);
	EXPECT_EQ(siegeStrength(melee, 3), 1000);

	Hero shooter;
	shooter.strength = 9000;
	shooter.stacks = {{0, 2, 90, 100, false, true}};
	EXPECT_EQ(siegeStrength(shooter, 3), 3000);

	Hero flyer;
	flyer.strength = 9000;
	flyer.stacks = {{0, 3, 90, 100, true, false}};
	EXPECT_EQ(siegeStrength(flyer, 3), 9000);

	Hero mixed;
	mixed.strength = 18000;
	mixed.stacks = {
		{0, 1, 90, 100, false, false},
		{1, 2, 90, 100, false, true},
		{2, 3, 90, 100, true, false},
	};
	EXPECT_EQ(siegeStrength(mixed, 3), static_cast<int64_t>(18000.0 * (1000.0 + 3000.0 + 9000.0) / 27000.0));

	Hero noStacks;
	noStacks.strength = 9000;
	EXPECT_EQ(siegeStrength(noStacks, 3), 9000);

	const StrengthForecast forecast;
	EXPECT_FALSE(forecast.meet(siegeStrength(melee, 3), 2000).win);
	EXPECT_TRUE(forecast.meet(siegeStrength(flyer, 3), 2000).win);
	EXPECT_TRUE(forecast.meet(siegeStrength(melee, 3), 0).win);
}

TEST(Judgement, GoldValuePricesEachResource)
{
	Resources r;
	r[Res::Gold] = 10;
	r[Res::Wood] = 2;
	r[Res::Ore] = 1;
	r[Res::Gems] = 3;
	EXPECT_EQ(goldValue(r), 10 + 500 + 250 + 1500);
}

TEST(Judgement, PrizeWorthRunsOverTheHorizon)
{
	Yield yield;
	yield.horizonDays = 28;
	Prize mine;
	mine.kind = PrizeKind::Mine;
	mine.daily[Res::Ore] = 1;
	EXPECT_DOUBLE_EQ(yield.prize(mine, 4), 250.0 * 24);
	EXPECT_DOUBLE_EQ(yield.prize(mine, 40), 0.0);

	Prize pile;
	pile.once[Res::Gold] = 1000;
	EXPECT_DOUBLE_EQ(yield.prize(pile, 9), 1000.0);

	Prize boost;
	boost.kind = PrizeKind::Boost;
	EXPECT_DOUBLE_EQ(yield.prize(boost, 3), 500.0);
	boost.once[Res::Gold] = 50;
	EXPECT_DOUBLE_EQ(yield.prize(boost, 3), 50.0);

	Prize xpBoost;
	xpBoost.kind = PrizeKind::Boost;
	xpBoost.experience = 1000;
	EXPECT_DOUBLE_EQ(yield.prize(xpBoost, 3), 1500.0);

	Prize statBoost;
	statBoost.kind = PrizeKind::Boost;
	statBoost.primaryPoints = 2;
	EXPECT_DOUBLE_EQ(yield.prize(statBoost, 3), 0.0);

	Prize neutralTown;
	neutralTown.kind = PrizeKind::Town;
	neutralTown.owner = Owner::None;
	neutralTown.daily[Res::Gold] = 1000;
	Prize enemyTown = neutralTown;
	enemyTown.owner = Owner::Other;
	EXPECT_DOUBLE_EQ(yield.prize(neutralTown, 4), 24000.0);
	EXPECT_DOUBLE_EQ(yield.prize(enemyTown, 4), 48000.0);
}

TEST(Judgement, UnseenFarSideIsWorthMoreThanSeenEmptyFarSide)
{
	ScriptedGame game = twoGates(5);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const Yield yield;
	const int home = land.territoryAt({8, 2, 0});
	ASSERT_GE(home, 0);

	const Gate * unseenSide = land.gate(game.idAt({4, 2, 0}));
	const Gate * seenSide = land.gate(game.idAt({10, 2, 0}));
	ASSERT_NE(unseenSide, nullptr);
	ASSERT_NE(seenSide, nullptr);
	EXPECT_GT(unseenSide->frontier, 0);
	EXPECT_EQ(seenSide->frontier, 0);
	ASSERT_EQ(seenSide->territories.size(), 2u);

	const double unseen = yield.behind(*unseenSide, home, land, prizes, 1, {home});
	const double seen = yield.behind(*seenSide, home, land, prizes, 1, {home});
	EXPECT_GT(unseen, 0.0);
	EXPECT_GT(unseen, seen);
	EXPECT_DOUBLE_EQ(seen, 0.0);
}

TEST(Judgement, FarSideAlreadyReachableIsWorthNothing)
{
	ScriptedOptions options;
	options.sight = 20;
	ScriptedGame game({
		"#########",
		"#H.2..M.#",
		"#########",
	}, options);
	const Land land = survey(game);
	const std::vector<Prize> prizes = game.prizes();
	const Yield yield;
	const Gate * gate = land.gate(game.idAt({3, 1, 0}));
	ASSERT_NE(gate, nullptr);
	const int home = land.territoryAt({1, 1, 0});
	const int far = land.territoryAt({6, 1, 0});
	ASSERT_NE(home, far);
	EXPECT_GT(yield.behind(*gate, home, land, prizes, 0, {home}), 0.0);
	EXPECT_DOUBLE_EQ(yield.behind(*gate, home, land, prizes, 0, {home, far}), 0.0);
}

TEST(Judgement, DensityCountsOnlyPrizesInATerritory)
{
	ScriptedGame game = twoGates(5);
	const Land land = survey(game);
	const Yield yield;
	EXPECT_DOUBLE_EQ(yield.density(land, game.prizes()), 1000.0 / land.openTiles);
}

TEST(Judgement, DensityOfEmptyLandIsTheUnseenFloor)
{
	ScriptedGame game = twoGates(5);
	const Land land = survey(game);
	const Yield yield;
	EXPECT_DOUBLE_EQ(yield.density(land, {}), yield.unseenPerTile);
}

TEST(Purse, PayRefusesWhatItDoesNotCoverAndStaysUnchanged)
{
	Purse purse;
	purse.free[Res::Gold] = 100;
	purse.free[Res::Wood] = 2;

	Resources tooMuchWood;
	tooMuchWood[Res::Gold] = 50;
	tooMuchWood[Res::Wood] = 3;
	const Resources before = purse.free;
	EXPECT_FALSE(purse.pay(tooMuchWood));
	EXPECT_EQ(purse.free, before);

	Resources fits;
	fits[Res::Gold] = 60;
	EXPECT_TRUE(purse.pay(fits));
	EXPECT_EQ(purse.free[Res::Gold], 40);
	EXPECT_FALSE(purse.pay(fits));
	EXPECT_EQ(purse.free[Res::Gold], 40);
}

TEST(Purse, HoldMovesAtMostWhatIsFree)
{
	Purse purse;
	purse.free[Res::Gold] = 100;
	purse.free[Res::Wood] = 2;

	Resources cost;
	cost[Res::Gold] = 150;
	cost[Res::Wood] = 1;
	cost[Res::Ore] = 4;
	purse.hold(cost);
	EXPECT_EQ(purse.free[Res::Gold], 0);
	EXPECT_EQ(purse.held[Res::Gold], 100);
	EXPECT_EQ(purse.free[Res::Wood], 1);
	EXPECT_EQ(purse.held[Res::Wood], 1);
	EXPECT_EQ(purse.free[Res::Ore], 0);
	EXPECT_EQ(purse.held[Res::Ore], 0);
}
