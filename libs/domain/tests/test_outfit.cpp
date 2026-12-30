#include "vanguard/outfit.h"

#include <gtest/gtest.h>

using namespace vanguard;

namespace
{

constexpr int Weapon = 1;
constexpr int LeftRing = 2;
constexpr int RightRing = 3;

}

TEST(Outfit, APieceTakesAFreeSlot)
{
	EXPECT_EQ(outfit({}, {{7, 10, {Weapon}}}), (std::vector<Wear>{{7, Weapon}}));
}

TEST(Outfit, ABetterPieceReplacesAWorseOne)
{
	EXPECT_EQ(outfit({{Weapon, 5}}, {{7, 10, {Weapon}}}), (std::vector<Wear>{{7, Weapon}}));
}

TEST(Outfit, AWorsePieceLeavesTheWornOneOn)
{
	EXPECT_TRUE(outfit({{Weapon, 50}}, {{7, 10, {Weapon}}}).empty());
}

TEST(Outfit, TheBestPieceIsPlacedFirst)
{
	EXPECT_EQ(outfit({}, {{7, 10, {Weapon}}, {8, 30, {Weapon}}}), (std::vector<Wear>{{8, Weapon}}));
}

TEST(Outfit, APieceTakesAFreeSlotBeforeReplacingAWornOne)
{
	EXPECT_EQ(outfit({{LeftRing, 1}}, {{7, 10, {LeftRing, RightRing}}}), (std::vector<Wear>{{7, RightRing}}));
}

TEST(Outfit, APieceReplacesTheWeakestOfItsSlots)
{
	EXPECT_EQ(outfit({{LeftRing, 4}, {RightRing, 2}}, {{7, 10, {LeftRing, RightRing}}}), (std::vector<Wear>{{7, RightRing}}));
}

TEST(Outfit, TwoPiecesFillTwoSlotsOfOneKind)
{
	EXPECT_EQ(outfit({}, {{7, 10, {LeftRing, RightRing}}, {8, 20, {LeftRing, RightRing}}}), (std::vector<Wear>{{8, LeftRing}, {7, RightRing}}));
}

TEST(Outfit, ANonPositivePieceNeverTakesASlot)
{
	EXPECT_TRUE(outfit({}, {{7, 0, {Weapon}}, {8, -500, {LeftRing}}}).empty());
}
