#include "vanguard/skill.h"

#include <algorithm>

namespace vanguard
{

namespace
{

std::string stripNamespace(const std::string & key)
{
	const size_t colon = key.rfind(':');
	return colon == std::string::npos ? key : key.substr(colon + 1);
}

double generalScore(const SkillContext & context, const std::string & name)
{
	if(name == "earthMagic")
		return 100.0;
	if(name == "logistics")
		return 96.0;
	if(name == "wisdom")
		return context.magicClass ? 95.0 : 92.0;
	if(name == "airMagic")
		return 88.0;
	if(name == "necromancy")
		return context.undead ? 94.0 : 52.0;
	if(name == "offence")
		return context.magicClass ? 74.0 : 85.0;
	if(name == "armorer")
		return 83.0;
	if(name == "intelligence")
		return context.magicClass ? 82.0 : 72.0;
	if(name == "waterMagic")
		return 78.0;
	if(name == "fireMagic")
		return 76.0;
	if(name == "tactics")
		return 74.0;
	if(name == "diplomacy")
		return 72.0;
	if(name == "pathfinding")
		return 71.0;
	if(name == "archery")
		return 48.0 + 38.0 * std::clamp(context.shooterShare, 0.0, 1.0);
	if(name == "leadership")
		return context.undead ? 5.0 : 66.0;
	if(name == "luck")
		return 64.0;
	if(name == "sorcery")
		return context.magicClass ? 64.0 : 42.0;
	if(name == "resistance")
		return 56.0;
	if(name == "mysticism")
		return context.magicClass ? 48.0 : 32.0;
	if(name == "ballistics")
		return 40.0;
	if(name == "estates")
		return 36.0;
	if(name == "artillery")
		return 28.0;
	if(name == "scholar")
		return 24.0;
	if(name == "scouting")
		return 22.0;
	if(name == "interference")
		return 20.0;
	if(name == "navigation")
		return context.hasWater ? 44.0 : 4.0;
	if(name == "learning")
		return 14.0;
	if(name == "firstAid")
		return 12.0;
	if(name == "eagleEye")
		return 4.0;
	return 25.0;
}

double scoutScore(const SkillContext & context, const std::string & name)
{
	if(name == "logistics")
		return 100.0;
	if(name == "pathfinding")
		return 92.0;
	if(name == "estates")
		return 90.0;
	if(name == "scouting")
		return 86.0;
	if(name == "earthMagic")
		return 82.0;
	if(name == "wisdom")
		return 76.0;
	if(name == "airMagic")
		return 70.0;
	if(name == "scholar")
		return 66.0;
	if(name == "diplomacy")
		return 64.0;
	if(name == "necromancy")
		return context.undead ? 78.0 : 30.0;
	if(name == "navigation")
		return context.hasWater ? 68.0 : 4.0;
	return generalScore(context, name) * 0.75;
}

}

double scoreSkill(const SkillContext & context, const SkillOffer & offer)
{
	const std::string name = stripNamespace(offer.key);
	const double base = context.isGeneral ? generalScore(context, name) : scoutScore(context, name);
	double bonus = 0.0;
	if(offer.currentLevel == 1 && base >= 55.0)
		bonus = 18.0;
	else if(offer.currentLevel == 2 && base >= 55.0)
		bonus = 28.0;
	else if(offer.currentLevel > 0 && base >= 30.0)
		bonus = 6.0;
	return base + bonus;
}

size_t pickBestSkill(const SkillContext & context, const std::vector<SkillOffer> & offers)
{
	if(offers.empty())
		return 0;
	size_t best = 0;
	double bestScore = scoreSkill(context, offers[0]);
	for(size_t i = 1; i < offers.size(); ++i)
	{
		const double score = scoreSkill(context, offers[i]);
		if(score > bestScore)
		{
			bestScore = score;
			best = i;
		}
	}
	return best;
}

}
