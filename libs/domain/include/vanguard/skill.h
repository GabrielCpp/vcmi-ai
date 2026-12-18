#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace vanguard
{

struct SkillContext
{
	bool isGeneral = false;
	bool magicClass = false;
	bool hasWater = false;
	bool undead = false;
	double shooterShare = 0.0;
	int heroLevel = 1;
	int knownSkills = 0;
};

struct SkillOffer
{
	std::string key;
	int currentLevel = 0;
};

double scoreSkill(const SkillContext & context, const SkillOffer & offer);
size_t pickBestSkill(const SkillContext & context, const std::vector<SkillOffer> & offers);

}
