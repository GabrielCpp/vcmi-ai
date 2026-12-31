#include "vanguard/htn/profile.h"

#include <algorithm>

namespace vanguard::sim
{

HeroHtnProfile buildHeroHtnProfile(const HeroSpec & hero, const HtnProfileWeights & base)
{
	HeroHtnProfile p;
	p.effective = base;

	const double paceRatio = std::clamp(static_cast<double>(hero.daily) / 1500.0, 0.7, 2.0);
	p.mobilityFactor = paceRatio;
	p.scoutingBonus = std::clamp((paceRatio - 1.0) * 0.5 + (hero.casts ? 0.15 : 0.0), 0.0, 0.8);

	double spellScore = 0.0;
	for(const KnownSpell & sp : hero.spells)
	{
		if(sp.key == "townPortal")
		{
			p.hasTownPortal = true;
			spellScore += 0.45 + 0.15 * static_cast<double>(sp.mastery);
		}
		else if(sp.key == "dimensionDoor")
		{
			p.hasDimensionDoor = true;
			spellScore += 0.40 + 0.12 * static_cast<double>(sp.mastery);
		}
		else if(sp.key == "fly" || sp.key == "waterWalk")
		{
			p.hasFly = p.hasFly || (sp.key == "fly");
			spellScore += 0.30 + 0.10 * static_cast<double>(sp.mastery);
		}
		else
		{
			spellScore += 0.06 * (1.0 + 0.3 * static_cast<double>(sp.mastery));
		}
	}
	if(hero.book)
		spellScore += 0.12;
	spellScore += std::clamp(static_cast<double>(hero.artifacts) * 0.04, 0.0, 0.35);
	p.spellLeverage = std::clamp(spellScore, 0.0, 1.5);
	p.necroLift = std::clamp(hero.gain, 0.0, 0.5);

	p.effective.wTempo *= 1.0 + 0.35 * (p.mobilityFactor - 1.0) + 0.25 * p.spellLeverage;
	p.effective.wSpell *= 1.0 + 0.60 * p.spellLeverage;
	p.effective.wExplore *= 1.0 + 0.50 * p.scoutingBonus;
	p.effective.wArmy *= 1.0 + 0.25 * std::max(0.0, hero.might - 1.0) + 0.40 * p.necroLift;
	return p;
}

}
