#include "vanguard/skill.h"

#include <gtest/gtest.h>

namespace vanguard
{
namespace
{

TEST(Skill, GeneralTakesEarthMagicOverBallistics)
{
	SkillContext ctx;
	ctx.isGeneral = true;
	const std::vector<SkillOffer> offers{{"core:ballistics", 0}, {"core:earthMagic", 0}};
	EXPECT_EQ(pickBestSkill(ctx, offers), 1u);
}

TEST(Skill, GeneralAdvancesEarthMagicToExpertOverNewBasic)
{
	SkillContext ctx;
	ctx.isGeneral = true;
	const std::vector<SkillOffer> offers{{"core:offence", 0}, {"core:earthMagic", 2}};
	EXPECT_EQ(pickBestSkill(ctx, offers), 1u);
}

TEST(Skill, GeneralAvoidsNavigationOnLandMap)
{
	SkillContext ctx;
	ctx.isGeneral = true;
	ctx.hasWater = false;
	const std::vector<SkillOffer> offers{{"core:navigation", 0}, {"core:airMagic", 0}};
	EXPECT_EQ(pickBestSkill(ctx, offers), 1u);
}

TEST(Skill, ScoutPrefersLogisticsAndEstatesOverCombat)
{
	SkillContext ctx;
	ctx.isGeneral = false;
	const std::vector<SkillOffer> offers{{"core:offence", 0}, {"core:estates", 0}};
	EXPECT_EQ(pickBestSkill(ctx, offers), 1u);
}

TEST(Skill, UndeadGeneralAvoidsLeadershipAndPicksNecromancy)
{
	SkillContext ctx;
	ctx.isGeneral = true;
	ctx.undead = true;
	const std::vector<SkillOffer> offers{{"core:leadership", 0}, {"core:necromancy", 0}};
	EXPECT_EQ(pickBestSkill(ctx, offers), 1u);
}

}
}
