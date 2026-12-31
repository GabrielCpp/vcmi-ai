#include "vanguard/sim/odds.h"

#include <gtest/gtest.h>

#include <cmath>

using namespace vanguard::sim;

TEST(Odds, RatioChanceIsHalfAtEqualStrength)
{
	RatioOdds odds;
	EXPECT_DOUBLE_EQ(odds.chance(1000, 1000), 0.5);
}

TEST(Odds, RatioChanceRisesWithTheRatio)
{
	RatioOdds odds;
	EXPECT_LT(odds.chance(500, 1000), odds.chance(900, 1000));
	EXPECT_LT(odds.chance(900, 1000), odds.chance(1100, 1000));
	EXPECT_GT(odds.chance(2000, 1000), 0.98);
	EXPECT_LT(odds.chance(500, 1000), 0.02);
	EXPECT_NEAR(odds.chance(1550, 1000), 0.93, 0.01);
}

TEST(Odds, NoGuardIsAFreeWin)
{
	RatioOdds ratio;
	FixedOdds fixed;
	EXPECT_EQ(ratio.chance(10, 0), 1.0);
	EXPECT_EQ(ratio.loss(10, 0), 0.0);
	EXPECT_EQ(fixed.chance(0, 0), 1.0);
	Result result = ratio.meet(10, 0, ~0ULL);
	EXPECT_TRUE(result.win);
	EXPECT_EQ(result.lossShare, 0.0);
}

TEST(Odds, NoArmyAgainstAGuardLoses)
{
	RatioOdds ratio;
	FixedOdds fixed;
	EXPECT_EQ(ratio.chance(0, 100), 0.0);
	EXPECT_EQ(fixed.chance(0, 100), 0.0);
}

TEST(Odds, FixedOddsFollowTheMargin)
{
	FixedOdds odds(1.5);
	EXPECT_EQ(odds.chance(1499, 1000), 0.0);
	EXPECT_EQ(odds.chance(1500, 1000), 1.0);
}

TEST(Odds, ALossCostsTheWholeArmyAndAWinCostsTheCurveShare)
{
	FixedOdds odds(1.0);
	Result lost = odds.meet(500, 1000, 0);
	EXPECT_FALSE(lost.win);
	EXPECT_EQ(lost.lossShare, 1.0);
	Result won = odds.meet(1000, 500, 0);
	EXPECT_TRUE(won.win);
	EXPECT_NEAR(won.lossShare, 1.0 - std::sqrt(0.75), 1e-12);
}

TEST(Odds, TheTollScalesWhatAWinCostsAndNeverPassesTheWholeArmy)
{
	FixedOdds tolled(1.0, 2.0);
	EXPECT_NEAR(tolled.meet(1000, 500, 0).lossShare, 2.0 * (1.0 - std::sqrt(0.75)), 1e-12);
	EXPECT_EQ(tolled.meet(1000, 990, 0).lossShare, 1.0);
	RatioOdds measured;
	EXPECT_NEAR(measured.loss(1000, 500), MeasuredToll * (1.0 - std::sqrt(0.75)), 1e-12);
}

TEST(Odds, TheDrawDecidesTheRatioFight)
{
	RatioOdds odds;
	EXPECT_TRUE(odds.meet(1000, 1000, 0).win);
	EXPECT_FALSE(odds.meet(1000, 1000, ~0ULL).win);
}

TEST(Odds, TheSameStateGivesTheSameDraws)
{
	uint64_t a = 7;
	uint64_t b = 7;
	for(int i = 0; i < 5; ++i)
		EXPECT_EQ(splitmix(a), splitmix(b));
	EXPECT_NE(splitmix(a), splitmix(a));
}

TEST(Odds, VcmiOddsMatchSafeAttackRatioAndSquaredLoss)
{
	VcmiOdds odds;
	EXPECT_EQ(odds.chance(1000, 0), 1.0);
	EXPECT_EQ(odds.chance(0, 100), 0.0);
	EXPECT_EQ(odds.chance(1100, 1000), 0.0);
	EXPECT_EQ(odds.chance(1101, 1000), 1.0);
	EXPECT_EQ(odds.loss(1000, 0), 0.0);
	EXPECT_EQ(odds.loss(0, 100), 1.0);
	EXPECT_NEAR(odds.loss(2000, 1000), 0.25, 1e-12);
	EXPECT_NEAR(odds.loss(1000, 1500), 1.0, 1e-12);
}
