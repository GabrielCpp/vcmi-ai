#pragma once

#include "vanguard/sim/start.h"

namespace vanguard::sim
{

struct HtnProfileWeights
{
	double wEconomy = 1.0;
	double wGrowth = 1.0;
	double wArmy = 1.0;
	double wMap = 1.0;
	double wExplore = 1.0;
	double wSpell = 1.0;
	double wTempo = 1.0;
	double wSafety = 1.0;
};

struct HeroHtnProfile
{
	double mobilityFactor = 1.0;
	double spellLeverage = 0.0;
	double necroLift = 0.0;
	double scoutingBonus = 0.0;
	bool hasTownPortal = false;
	bool hasDimensionDoor = false;
	bool hasFly = false;
	HtnProfileWeights effective;
};

HeroHtnProfile buildHeroHtnProfile(const HeroSpec & hero, const HtnProfileWeights & base);

}
