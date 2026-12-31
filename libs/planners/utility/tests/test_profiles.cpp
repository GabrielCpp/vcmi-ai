#include <gtest/gtest.h>

#include "vanguard/utility/profiles.h"

namespace vanguard::sim
{

TEST(UtilityProfilesTest, TownPortalAndEarthMagicRaiseSpellLeverage)
{
	HeroSpec plain;
	plain.daily = 1500;
	plain.mana = 30;
	plain.level = 5;

	HeroSpec caster = plain;
	caster.spells.push_back({"townPortal", 16, 3});

	HeroProfileWeights w;
	const HeroProfile pPlain = buildHeroProfile(plain, w);
	const HeroProfile pCaster = buildHeroProfile(caster, w);
	EXPECT_FALSE(pPlain.hasTownPortal);
	EXPECT_TRUE(pCaster.hasTownPortal);
	EXPECT_GT(pCaster.spellLeverage, pPlain.spellLeverage);

	HeroProfileWeights boosted = w;
	boosted.earthMagicWeight = 2.0;
	EXPECT_GT(buildHeroProfile(caster, boosted).spellLeverage, pCaster.spellLeverage);
}

TEST(UtilityProfilesTest, LogisticsAndNecromancyWeightsScaleContinuously)
{
	HeroSpec hero;
	hero.daily = 2250;
	hero.level = 8;
	hero.might = 1.6;
	hero.artifacts = 3;

	HeroProfileWeights low;
	low.logisticsWeight = 0.2;
	low.necromancyWeight = 0.2;
	low.artifactWeight = 0.2;

	HeroProfileWeights high;
	high.logisticsWeight = 1.8;
	high.necromancyWeight = 1.8;
	high.artifactWeight = 1.8;

	const HeroProfile pLow = buildHeroProfile(hero, low);
	const HeroProfile pHigh = buildHeroProfile(hero, high);
	EXPECT_GT(pHigh.travelDecayScale, pLow.travelDecayScale);
	EXPECT_GT(pHigh.necromancyLift, pLow.necromancyLift);
	EXPECT_GT(pHigh.artifactSynergy, pLow.artifactSynergy);
}

}
