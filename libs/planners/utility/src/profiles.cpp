#include "vanguard/utility/profiles.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace vanguard::sim
{
namespace
{

std::string lowerKey(const std::string & in)
{
	std::string out = in;
	for(char & ch : out)
		ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return out;
}

int spellMasteryOf(const HeroSpec & hero, const char * needle)
{
	int best = 0;
	for(const KnownSpell & sp : hero.spells)
	{
		const std::string k = lowerKey(sp.key);
		if(k.find(needle) != std::string::npos)
			best = std::max(best, std::max(1, sp.mastery));
	}
	return best;
}

}

HeroProfile buildHeroProfile(const HeroSpec & hero, const HeroProfileWeights & weights)
{
	HeroProfile p;
	const double paceFactor = std::clamp(static_cast<double>(hero.daily) / 1500.0, 0.5, 2.0);
	p.travelDecayScale = 1.0 + 0.35 * (paceFactor - 1.0) * std::max(0.0, weights.logisticsWeight);
	p.travelDecayScale = std::clamp(p.travelDecayScale, 0.6, 2.2);

	const int tpMastery = spellMasteryOf(hero, "townportal");
	const int tpMasteryAlt = spellMasteryOf(hero, "town portal");
	const int tp = std::max(tpMastery, tpMasteryAlt);
	const int dd = std::max(spellMasteryOf(hero, "dimensiondoor"), spellMasteryOf(hero, "dimension door"));
	const int fly = spellMasteryOf(hero, "fly");
	p.hasTownPortal = tp > 0;
	p.hasDimensionDoor = dd > 0;
	p.hasFly = fly > 0;
	p.townPortalMastery = tp;

	const double manaHeadroom = std::clamp(static_cast<double>(hero.mana) / 40.0, 0.0, 1.5);
	double spellBase = 0.0;
	if(tp > 0)
		spellBase += 0.35 * static_cast<double>(tp) * std::max(0.0, weights.townPortalWeight) * std::max(0.0, weights.earthMagicWeight);
	if(dd > 0)
		spellBase += 0.25 * static_cast<double>(dd);
	if(fly > 0)
		spellBase += 0.20 * static_cast<double>(fly);
	p.spellLeverage = std::clamp(spellBase * (0.4 + 0.6 * manaHeadroom), 0.0, 1.0);

	p.necromancyLift = std::clamp(0.08 * std::max(0.0, weights.necromancyWeight) * std::clamp(static_cast<double>(hero.level) / 10.0, 0.0, 1.5), 0.0, 0.35);

	const double artFactor = std::clamp(1.0 + 0.15 * static_cast<double>(hero.artifacts), 0.5, 2.5);
	p.scoutingBonus = std::clamp(0.15 * std::max(0.0, weights.scoutingWeight) * (0.7 + 0.3 * paceFactor), 0.0, 0.45);

	const double mightDelta = std::max(0.0, hero.might - 1.0);
	p.artifactSynergy = std::clamp((0.20 * mightDelta + 0.05 * (artFactor - 1.0)) * std::max(0.0, weights.artifactWeight), 0.0, 0.50);
	return p;
}

FactionProfile buildFactionProfile(const TownSpec & town, double urgencyWeight)
{
	FactionProfile f;
	int builtCount = 0;
	for(const BuildingSpec & b : town.buildings)
		if(b.built)
			++builtCount;
	const double growthScale = std::clamp(static_cast<double>(builtCount) / 10.0, 0.2, 1.5);
	const double w = std::clamp(urgencyWeight, 0.1, 3.0);
	f.dwellingUrgency = std::clamp(0.75 + 0.25 * w * (1.0 / growthScale), 0.5, 2.5);
	f.fortUrgency = std::clamp(0.70 + 0.30 * w, 0.5, 2.2);
	return f;
}

}
