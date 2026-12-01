#include "vanguard/regroup.h"

#include <gtest/gtest.h>

using namespace vanguard;

namespace
{

constexpr int Slots = 7;
constexpr int Pikeman = 1;
constexpr int Archer = 2;
constexpr int Griffin = 3;
constexpr int Angel = 9;

std::vector<Stack> fullArmy()
{
	std::vector<Stack> army;
	for(int slot = 0; slot < Slots; ++slot)
		army.push_back({slot, 20 + slot, 10, 100 + 100 * slot});
	return army;
}

}

TEST(Regroup, AReceiverWithRoomTakesEveryStackStrongestFirst)
{
	const std::vector<Stack> giver{{0, Pikeman, 10, 80}, {1, Griffin, 5, 350}};
	const std::vector<Stack> receiver{{0, Archer, 4, 120}};

	EXPECT_EQ(regroup(giver, receiver, Slots, NoSlot), (std::vector<Shift>{{1, 1, 5, false}, {0, 2, 10, false}}));
}

TEST(Regroup, AStackJoinsTheStackOfItsKind)
{
	const std::vector<Stack> giver{{3, Archer, 6, 120}};
	const std::vector<Stack> receiver{{0, Pikeman, 4, 80}, {5, Archer, 4, 120}};

	EXPECT_EQ(regroup(giver, receiver, Slots, NoSlot), (std::vector<Shift>{{3, 5, 6, false}}));
}

TEST(Regroup, TwoStacksOfOneKindLandInOneSlot)
{
	const std::vector<Stack> giver{{0, Archer, 6, 120}, {1, Archer, 2, 120}};

	EXPECT_EQ(regroup(giver, {}, Slots, NoSlot), (std::vector<Shift>{{0, 0, 6, false}, {1, 0, 2, false}}));
}

TEST(Regroup, AFullReceiverSwapsItsWeakestStackForAStrongerOne)
{
	const std::vector<Stack> giver{{2, Angel, 3, 5000}};

	EXPECT_EQ(regroup(giver, fullArmy(), Slots, NoSlot), (std::vector<Shift>{{2, 0, 3, true}}));
}

TEST(Regroup, AFullReceiverSwapsItsWeakestStacksForTheStrongestOnOffer)
{
	const std::vector<Stack> giver{{0, Pikeman, 30, 80}, {1, Angel, 3, 5000}, {2, Griffin, 1, 350}};

	EXPECT_EQ(regroup(giver, fullArmy(), Slots, NoSlot), (std::vector<Shift>{{1, 0, 3, true}, {0, 1, 30, true}}));
}

TEST(Regroup, AFullReceiverKeepsItsStacksAgainstAWeakerOne)
{
	const std::vector<Stack> giver{{2, Pikeman, 5, 80}};

	EXPECT_TRUE(regroup(giver, fullArmy(), Slots, NoSlot).empty());
}

TEST(Regroup, AJoinedStackCountsBeforeTheWeakestIsChosen)
{
	std::vector<Stack> receiver = fullArmy();
	receiver[0].count = 1;
	const std::vector<Stack> giver{{0, Angel, 1, 5000}, {1, receiver[0].kind, 90, receiver[0].worth}};

	EXPECT_EQ(regroup(giver, receiver, Slots, NoSlot), (std::vector<Shift>{{1, 0, 90, false}, {0, 1, 1, true}}));
}

TEST(Regroup, AHeroThatGivesEverythingKeepsOneCreature)
{
	const std::vector<Stack> giver{{0, Pikeman, 10, 80}, {1, Griffin, 5, 350}};

	EXPECT_EQ(regroup(giver, {}, Slots, 0), (std::vector<Shift>{{1, 0, 5, false}, {0, 1, 9, false}}));
}

TEST(Regroup, AHeroDownToOneCreatureGivesNothing)
{
	const std::vector<Stack> giver{{4, Pikeman, 1, 80}};

	EXPECT_TRUE(regroup(giver, {}, Slots, 4).empty());
}

TEST(Regroup, AHeroThatGetsAStackBackGivesItsWholeStack)
{
	const std::vector<Stack> giver{{2, Angel, 3, 5000}};

	EXPECT_EQ(regroup(giver, fullArmy(), Slots, 2), (std::vector<Shift>{{2, 0, 3, true}}));
}
