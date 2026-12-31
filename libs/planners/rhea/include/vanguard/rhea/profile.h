#pragma once

#include "vanguard/sim/start.h"

namespace vanguard::sim
{

struct RheaProfileWeights
{
	double wArmy = 1.0;
	double wIncome = 1.2;
	double wGrowth = 0.9;
	double wMap = 0.8;
	double wTempo = 0.7;
	double wNecro = 0.6;
	double wLoss = 1.4;
	double wRival = 0.5;
};

struct HeroRheaProfile
{
	double mobilityFactor = 1.0;
	double combatMultiplier = 1.0;
	double spellLeverage = 0.0;
	double necroLift = 0.0;
	double scoutingBonus = 0.0;
	double artifactValue = 0.0;
	bool hasTownPortal = false;
	bool hasDimensionDoor = false;
	bool hasFly = false;
	RheaProfileWeights effectiveWeights;
};

HeroRheaProfile buildHeroRheaProfile(const HeroSpec & hero, const RheaProfileWeights & base);
RheaProfileWeights buildTownRheaWeights(const TownSpec & town, const RheaProfileWeights & base);

}
