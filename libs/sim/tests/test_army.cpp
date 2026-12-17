#include "vanguard/sim/army.h"

#include <gtest/gtest.h>

using namespace vanguard::sim;

namespace
{

Army sevenKinds()
{
	Army army;
	for(int slot = 0; slot < ArmySlots; ++slot)
		army.troops[slot] = Troop{10 + slot, 100 * (slot + 1)};
	return army;
}

}

TEST(Army, AStrengthAloneIsOneTroopOfNoKind)
{
	const Army army(640);
	EXPECT_EQ(army.troops[0], (Troop{NoKind, 640}));
	EXPECT_EQ(army.total(), 640);
	EXPECT_TRUE(Army(0).empty());
	EXPECT_EQ(Army(0), Army());
}

TEST(Army, TroopsOfOneKindJoinInOneSlot)
{
	Army giver(300);
	Army receiver(1000);
	pass(giver, receiver);
	EXPECT_TRUE(giver.empty());
	EXPECT_EQ(receiver, Army(1300));
}

TEST(Army, AReceiverWithRoomTakesEveryKind)
{
	Army giver;
	giver.troops[0] = Troop{1, 200};
	giver.troops[1] = Troop{2, 500};
	Army receiver(1000);
	pass(giver, receiver);
	EXPECT_TRUE(giver.empty());
	EXPECT_EQ(receiver.total(), 1700);
	EXPECT_EQ(receiver.troops[1], (Troop{2, 500}));
	EXPECT_EQ(receiver.troops[2], (Troop{1, 200}));
}

TEST(Army, AFullReceiverLeavesTheWeakestKindWithTheGiver)
{
	Army giver;
	giver.troops[0] = Troop{50, 250};
	Army receiver = sevenKinds();
	pass(giver, receiver);
	EXPECT_EQ(giver.troops[0], (Troop{10, 100}));
	EXPECT_EQ(receiver.troops[0], (Troop{50, 250}));
	EXPECT_EQ(receiver.total(), 2800 - 100 + 250);
}

TEST(Army, AFullReceiverKeepsItsTroopsAgainstAWeakerKind)
{
	Army giver;
	giver.troops[0] = Troop{50, 60};
	Army receiver = sevenKinds();
	pass(giver, receiver);
	EXPECT_EQ(giver.troops[0], (Troop{50, 60}));
	EXPECT_EQ(receiver, sevenKinds());
}

TEST(Army, ATroopJoinsAnArmyWithRoomOrOfItsKind)
{
	Army army = sevenKinds();
	EXPECT_TRUE(join(army, Troop{12, 40}));
	EXPECT_EQ(army.troops[2], (Troop{12, 340}));

	Army roomy(500);
	EXPECT_TRUE(join(roomy, Troop{3, 40}));
	EXPECT_EQ(roomy.total(), 540);
}

TEST(Army, AFullArmyRefusesAWeakerKindAndDismissesForAStrongerOne)
{
	Army army = sevenKinds();
	EXPECT_FALSE(join(army, Troop{50, 60}));
	EXPECT_EQ(army, sevenKinds());

	EXPECT_TRUE(join(army, Troop{50, 250}));
	EXPECT_EQ(army.troops[0], (Troop{50, 250}));
	EXPECT_EQ(army.total(), 2800 - 100 + 250);
}

TEST(Army, ATroopOfNoStrengthJoinsNothing)
{
	Army army(500);
	EXPECT_FALSE(join(army, Troop{3, 0}));
	EXPECT_EQ(army, Army(500));
}

TEST(Army, ALossTakesTheSameShareFromEveryKind)
{
	Army army = sevenKinds();
	EXPECT_EQ(army.lose(0.25), 700);
	for(int slot = 0; slot < ArmySlots; ++slot)
		EXPECT_EQ(army.troops[slot], (Troop{10 + slot, 75 * (slot + 1)}));
}

TEST(Army, AWholeLossLeavesNoKindBehind)
{
	Army army = sevenKinds();
	EXPECT_EQ(army.lose(1.0), 2800);
	EXPECT_EQ(army, Army());
}

TEST(Army, TakingFromAKindLeavesTheRest)
{
	Army army = sevenKinds();
	EXPECT_EQ(army.take(12, 40), (Troop{12, 40}));
	EXPECT_EQ(army.troops[2], (Troop{12, 260}));
	EXPECT_EQ(army.take(10, 500), (Troop{10, 100}));
	EXPECT_EQ(army.troops[0], Troop{});
	EXPECT_EQ(army.take(99, 10), Troop{});
}

TEST(Army, TheWeakestIsTheLeastTroopThatStands)
{
	Army army;
	EXPECT_EQ(army.weakest(), Troop{});
	army.troops[3] = Troop{4, 90};
	army.troops[5] = Troop{6, 30};
	EXPECT_EQ(army.weakest(), (Troop{6, 30}));
}
