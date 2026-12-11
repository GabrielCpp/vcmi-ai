#include "vanguard/bestiary.h"

#include <gtest/gtest.h>

using namespace vanguard;

namespace
{

constexpr int Minotaur = 1;
constexpr int King = 2;
constexpr int Black = 3;
constexpr int Pikeman = 4;

Bestiary dungeon()
{
	Bestiary bestiary;
	bestiary.declare(Minotaur, 835);
	bestiary.declare(King, 1068);
	bestiary.declare(Black, 292);
	bestiary.declare(Pikeman, 80);
	bestiary.upgrade(Minotaur, King);
	bestiary.upgrade(King, Black);
	return bestiary;
}

}

TEST(Bestiary, ReadsACreatureAtItsDeclaredWorth)
{
	const Bestiary bestiary = dungeon();
	EXPECT_EQ(bestiary.worth(King), 1068);
	EXPECT_EQ(bestiary.worth(Pikeman), 80);
	EXPECT_EQ(bestiary.worth(99), 0);
	EXPECT_EQ(bestiary.worth({{King, 2}, {Pikeman, 10}}), 2936);
}

TEST(Bestiary, AnUpgradeIsWorthAtLeastItsBase)
{
	const Bestiary bestiary = dungeon();
	EXPECT_EQ(bestiary.worth(Black), 1068);
	EXPECT_EQ(bestiary.worth(Minotaur), 835);
}

TEST(Bestiary, TheFloorPassesDownAChainDeclaredInAnyOrder)
{
	Bestiary bestiary;
	bestiary.upgrade(King, Black);
	bestiary.upgrade(Minotaur, King);
	bestiary.declare(Black, 292);
	bestiary.declare(King, 100);
	bestiary.declare(Minotaur, 835);
	EXPECT_EQ(bestiary.worth(King), 835);
	EXPECT_EQ(bestiary.worth(Black), 835);
}

TEST(Bestiary, AnUpgradeLoopSettles)
{
	Bestiary bestiary;
	bestiary.declare(Minotaur, 835);
	bestiary.declare(King, 1068);
	bestiary.upgrade(Minotaur, King);
	bestiary.upgrade(King, Minotaur);
	EXPECT_EQ(bestiary.worth(Minotaur), 1068);
	EXPECT_EQ(bestiary.worth(King), 1068);
}

TEST(Bestiary, ALostAttackRaisesTheVictorsToWhatWeBrought)
{
	Bestiary bestiary = dungeon();
	const std::vector<Troop> guard{{King, 4}};
	ASSERT_EQ(bestiary.worth(guard), 4272);

	EXPECT_DOUBLE_EQ(bestiary.defeat(8544, guard), 2.0);

	EXPECT_EQ(bestiary.worth(guard), 8544);
	EXPECT_EQ(bestiary.worth(King), 2136);
	EXPECT_EQ(bestiary.worth(Pikeman), 80);
	EXPECT_EQ(bestiary.worth(Minotaur), 835);
}

TEST(Bestiary, ALessonAboutABaseReachesItsUpgrade)
{
	Bestiary bestiary = dungeon();
	bestiary.defeat(8544, {{King, 4}});
	EXPECT_EQ(bestiary.worth(Black), 2136);
}

TEST(Bestiary, AMixedArmySharesTheLesson)
{
	Bestiary bestiary = dungeon();
	const std::vector<Troop> guard{{King, 1}, {Pikeman, 10}};
	ASSERT_EQ(bestiary.worth(guard), 1868);

	bestiary.defeat(3736, guard);

	EXPECT_EQ(bestiary.worth(King), 2136);
	EXPECT_EQ(bestiary.worth(Pikeman), 160);
}

TEST(Bestiary, ADefeatByAStrongerArmyTeachesNothing)
{
	Bestiary bestiary = dungeon();
	EXPECT_DOUBLE_EQ(bestiary.defeat(1000, {{King, 4}}), 1.0);
	EXPECT_EQ(bestiary.worth(King), 1068);
	EXPECT_DOUBLE_EQ(bestiary.defeat(1000, {}), 1.0);
	EXPECT_DOUBLE_EQ(bestiary.defeat(1000, {{99, 5}}), 1.0);
}

TEST(Bestiary, ASecondDefeatCompounds)
{
	Bestiary bestiary = dungeon();
	const std::vector<Troop> guard{{King, 4}};
	bestiary.defeat(8544, guard);
	EXPECT_DOUBLE_EQ(bestiary.defeat(12816, guard), 1.5);
	EXPECT_EQ(bestiary.worth(guard), 12816);
}

TEST(Bestiary, AShooterReadsAboveAMeleeCreatureOfEqualValue)
{
	Bestiary bestiary;
	bestiary.declare(Pikeman, 100);
	bestiary.declare(Minotaur, 100, true);
	EXPECT_EQ(bestiary.worth(Pikeman), 100);
	EXPECT_EQ(bestiary.worth(Minotaur), 140);
	EXPECT_EQ(bestiary.worth({{Minotaur, 10}}), 1400);
}
