#pragma once

#include "vanguard/sim/start.h"

namespace vanguard::sim
{

struct HeroProfileWeights
{
	double townPortalWeight = 1.0;
	double earthMagicWeight = 1.0;
	double logisticsWeight = 1.0;
	double necromancyWeight = 1.0;
	double scoutingWeight = 1.0;
	double artifactWeight = 1.0;
};

struct HeroProfile
{
	double travelDecayScale = 1.0;
	double spellLeverage = 0.0;
	double necromancyLift = 0.0;
	double scoutingBonus = 0.0;
	double artifactSynergy = 0.0;
	bool hasTownPortal = false;
	bool hasDimensionDoor = false;
	bool hasFly = false;
	int townPortalMastery = 0;
};

struct FactionProfile
{
	double dwellingUrgency = 1.0;
	double fortUrgency = 1.0;
};

HeroProfile buildHeroProfile(const HeroSpec & hero, const HeroProfileWeights & weights);
FactionProfile buildFactionProfile(const TownSpec & town, double urgencyWeight);

}
