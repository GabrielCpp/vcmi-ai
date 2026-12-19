#include "vanguard/retreat.h"

#include <gtest/gtest.h>

namespace vanguard
{
namespace
{

TEST(Retreat, FightsWhenEvenOrAhead)
{
	BattleSituation situation;
	situation.ourStrength = 50000;
	situation.enemyStrength = 80000;
	situation.hasEnemyHero = true;
	situation.canRetreat = true;
	situation.canSurrender = true;
	situation.surrenderCost = 5000;
	situation.gold = 20000;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Fight);
}

TEST(Retreat, RetreatsFromStrongerEnemyHero)
{
	BattleSituation situation;
	situation.ourStrength = 4000;
	situation.enemyStrength = 60000;
	situation.heroLevel = 1;
	situation.hasEnemyHero = true;
	situation.canRetreat = true;
	situation.canSurrender = true;
	situation.surrenderCost = 3000;
	situation.gold = 10000;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Retreat);
}

TEST(Retreat, SurrendersToSaveLargeArmy)
{
	BattleSituation situation;
	situation.ourStrength = 45000;
	situation.enemyStrength = 120000;
	situation.heroLevel = 8;
	situation.artifacts = 6;
	situation.hasEnemyHero = true;
	situation.canRetreat = true;
	situation.canSurrender = true;
	situation.surrenderCost = 12000;
	situation.gold = 20000;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Surrender);
}

TEST(Retreat, DoesNotPaySurrenderRansomForLevelOneCourier)
{
	BattleSituation situation;
	situation.ourStrength = 50000;
	situation.enemyStrength = 250000;
	situation.heroLevel = 1;
	situation.artifacts = 1;
	situation.hasEnemyHero = true;
	situation.canRetreat = true;
	situation.canSurrender = true;
	situation.surrenderCost = 18000;
	situation.gold = 40000;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Fight);
}

TEST(Retreat, BleedsEnemyInsteadOfDeletingMajorArmyWhenSurrenderTooCostly)
{
	BattleSituation situation;
	situation.ourStrength = 45000;
	situation.enemyStrength = 120000;
	situation.hasEnemyHero = true;
	situation.canRetreat = true;
	situation.canSurrender = true;
	situation.surrenderCost = 30000;
	situation.gold = 10000;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Fight);
}

TEST(Retreat, BleedsEnemyInsteadOfDeletingLargeArmyEvenWhenOutnumbered)
{
	BattleSituation situation;
	situation.ourStrength = 45000;
	situation.enemyStrength = 600000;
	situation.heroLevel = 1;
	situation.hasEnemyHero = true;
	situation.canRetreat = true;
	situation.canSurrender = false;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Fight);
}

TEST(Retreat, RetreatsLeveledHeroOnceRemainingArmyIsSmall)
{
	BattleSituation situation;
	situation.ourStrength = 10000;
	situation.enemyStrength = 200000;
	situation.heroLevel = 8;
	situation.hasEnemyHero = true;
	situation.canRetreat = true;
	situation.canSurrender = false;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Retreat);
}

TEST(Retreat, SavesLeveledHeroFromHopelessNeutralFight)
{
	BattleSituation situation;
	situation.ourStrength = 5000;
	situation.enemyStrength = 30000;
	situation.heroLevel = 5;
	situation.hasEnemyHero = false;
	situation.canRetreat = true;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Retreat);
}

TEST(Retreat, FightsWhenCannotRetreatOrSurrender)
{
	BattleSituation situation;
	situation.ourStrength = 1000;
	situation.enemyStrength = 100000;
	situation.hasEnemyHero = true;
	situation.canRetreat = false;
	situation.canSurrender = false;

	EXPECT_EQ(decideRetreat(situation), RetreatVerdict::Fight);
}

}
}
