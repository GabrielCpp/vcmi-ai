#include "vanguard/rhea/profile.h"

#include <algorithm>
#include <cmath>

namespace vanguard::sim
{

HeroRheaProfile buildHeroRheaProfile(const HeroSpec & hero, const RheaProfileWeights & base)
{
	HeroRheaProfile p;
	p.effectiveWeights = base;

	int earthMastery = 0;
	for(const KnownSpell & sp : hero.spells)
	{
		if(sp.key.find("townPortal") != std::string::npos || sp.key.find("town_portal") != std::string::npos)
		{
			p.hasTownPortal = true;
			earthMastery = std::max(earthMastery, sp.mastery + 1);
		}
		else if(sp.key.find("dimensionDoor") != std::string::npos || sp.key.find("dimension_door") != std::string::npos)
		{
			p.hasDimensionDoor = true;
		}
		else if(sp.key.find("fly") != std::string::npos)
		{
			p.hasFly = true;
		}
	}

	const double dailyNorm = std::clamp(static_cast<double>(std::max(1000, hero.daily)) / 1500.0, 0.7, 2.0);
	p.mobilityFactor = dailyNorm;
	if(p.hasTownPortal)
		p.mobilityFactor += 0.25 + 0.12 * static_cast<double>(earthMastery);
	if(p.hasDimensionDoor)
		p.mobilityFactor += 0.20;
	if(p.hasFly)
		p.mobilityFactor += 0.15;

	p.artifactValue = std::clamp(static_cast<double>(std::max(0, hero.artifacts)) * 0.08, 0.0, 1.0);
	p.spellLeverage = std::clamp(
		(hero.book ? 0.15 : 0.0)
		+ (std::max(0.0, hero.castMight - 1.0) * 0.25)
		+ (static_cast<double>(hero.spellTier) * 0.08)
		+ (p.hasTownPortal ? 0.25 : 0.0)
		+ (p.hasDimensionDoor ? 0.20 : 0.0),
		0.0, 1.5);

	p.combatMultiplier = std::clamp(std::max(0.5, hero.might) * (1.0 + 0.15 * p.spellLeverage + 0.1 * p.artifactValue), 0.5, 5.0);
	p.necroLift = std::clamp(std::max(0.0, hero.gain) * 0.12, 0.0, 0.45);
	p.scoutingBonus = std::clamp((dailyNorm - 1.0) * 0.35 + (p.hasFly ? 0.15 : 0.0), 0.0, 0.6);

	p.effectiveWeights.wTempo *= (1.0 + 0.4 * p.spellLeverage + 0.2 * (p.mobilityFactor - 1.0));
	p.effectiveWeights.wMap *= (1.0 + 0.3 * p.scoutingBonus + (p.hasTownPortal ? 0.25 : 0.0));
	p.effectiveWeights.wNecro *= (1.0 + 2.0 * p.necroLift);
	p.effectiveWeights.wArmy *= (1.0 + 0.15 * p.artifactValue);
	return p;
}

RheaProfileWeights buildTownRheaWeights(const TownSpec & town, const RheaProfileWeights & base)
{
	RheaProfileWeights w = base;
	double growthRatioSum = 0.0;
	int dwellingCount = 0;
	for(const BuildingSpec & b : town.buildings)
	{
		if(b.level >= 0 && b.growth > 0)
		{
			const double cost = std::max(1.0, static_cast<double>(goldValue(b.cost)));
			const double power = static_cast<double>(b.growth) * static_cast<double>(std::max<int64_t>(1, b.unitStrength));
			growthRatioSum += power / cost;
			++dwellingCount;
		}
	}
	if(dwellingCount > 0)
	{
		const double avgEff = growthRatioSum / static_cast<double>(dwellingCount);
		w.wGrowth *= std::clamp(0.8 + 0.6 * avgEff, 0.5, 2.0);
	}
	return w;
}

}
