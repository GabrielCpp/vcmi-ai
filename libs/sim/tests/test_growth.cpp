#include "vanguard/sim/growth.h"

#include <gtest/gtest.h>

using namespace vanguard::sim;

namespace
{

constexpr Skills Barbarian{4, 0, 1, 1};
constexpr ClassOdds BarbarianOdds{60, 30, 5, 5};
constexpr Skills Wizard{0, 0, 2, 3};
constexpr ClassOdds WizardOdds{5, 5, 40, 50};

}

TEST(Growth, StrengthFollowsAttackAndDefence)
{
	EXPECT_DOUBLE_EQ(fightingStrength(Skills{}, 0.0), 1.0);
	EXPECT_NEAR(fightingStrength(Skills{20, 20, 0, 0}, 0.0), 2.0, 1e-9);
	EXPECT_DOUBLE_EQ(fightingStrength(Wizard, 0.0), 1.0);
}

TEST(Growth, StrengthCountsMagicByTheManaLeft)
{
	EXPECT_NEAR(fightingStrength(Skills{0, 0, 20, 20}, 1.0), 2.0, 1e-9);
	EXPECT_NEAR(fightingStrength(Skills{0, 0, 20, 20}, 0.5), 1.5, 1e-9);
}

TEST(Growth, AMightHeroGainsAboutFourAndAHalfPercentALevel)
{
	EXPECT_NEAR(levelGain(Barbarian, BarbarianOdds, 0.0), 0.0468, 0.0005);
}

TEST(Growth, AMagicHeroWithNoCombatSpellGainsFromItsSkillsAlone)
{
	const double gain = levelGain(Wizard, WizardOdds, 0.0);
	EXPECT_GT(gain, 0.027);
	EXPECT_LT(gain, 0.032);
}

TEST(Growth, AMagicHeroWithACombatSpellGainsFromItsMagic)
{
	EXPECT_GT(levelGain(Wizard, WizardOdds, 1.0), 0.047);
	EXPECT_LT(levelGain(Wizard, WizardOdds, 0.5), levelGain(Wizard, WizardOdds, 1.0));
}

TEST(Growth, ALevelAddsLessToASkilledHero)
{
	EXPECT_LT(levelGain(Skills{24, 20, 1, 1}, BarbarianOdds, 0.0), levelGain(Barbarian, BarbarianOdds, 0.0));
}

TEST(Growth, AClassWithNoOddsGainsNothing)
{
	EXPECT_DOUBLE_EQ(levelGain(Barbarian, ClassOdds{}, 0.0), 0.0);
}
