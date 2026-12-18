#include "StdInc.h"
#include "Mechanics.h"

#include "vanguard/sim/growth.h"

#include "lib/CSkillHandler.h"
#include "lib/bonuses/Bonus.h"
#include "lib/bonuses/BonusCustomTypes.h"
#include "lib/constants/Enumerations.h"
#include "lib/constants/NumericConstants.h"
#include "lib/entities/hero/CHeroClass.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/army/CStackInstance.h"
#include "lib/spells/CSpellHandler.h"

namespace
{

constexpr double PointsPerTile = 120.0;
constexpr int MostReduction = 90;

struct Fighting
{
	int melee = 0;
	int ranged = 0;
	int reduction = 0;
};

Fighting fightingOf(const CGHeroInstance & hero)
{
	Fighting out;
	out.melee = hero.valOfBonuses(BonusType::PERCENTAGE_DAMAGE_BOOST, BonusCustomSubtype::damageTypeMelee);
	out.ranged = hero.valOfBonuses(BonusType::PERCENTAGE_DAMAGE_BOOST, BonusCustomSubtype::damageTypeRanged);
	out.reduction = hero.valOfBonuses(BonusType::GENERAL_DAMAGE_REDUCTION, BonusCustomSubtype::damageTypeAll);
	return out;
}

double shooterShare(const CGHeroInstance & hero)
{
	double shooters = 0.0;
	double all = 0.0;
	for(const auto & [slot, stack] : hero.Slots())
	{
		const double power = static_cast<double>(stack->getPower());
		all += power;
		if(stack->hasBonusOfType(BonusType::SHOOTER))
			shooters += power;
	}
	return all > 0.0 ? shooters / all : 0.0;
}

double mightOf(const Fighting & fighting, double shooters)
{
	const double damage = 1.0 + ((1.0 - shooters) * fighting.melee + shooters * fighting.ranged) / 100.0;
	const double toughness = 1.0 / (1.0 - std::clamp(fighting.reduction, 0, MostReduction) / 100.0);
	return std::sqrt(std::max(damage, 0.1) * toughness);
}

double chargeOf(const CGHeroInstance & hero)
{
	if(!hero.hasSpellbook() || hero.manaLimit() <= 0)
		return 0.0;
	for(const SpellID & spell : hero.getSpellsInSpellbook())
		if(spell.toSpell()->isCombat())
			return static_cast<double>(hero.mana) / hero.manaLimit();
	return 0.0;
}

bool knowsCombatSpell(const CGHeroInstance & hero)
{
	if(!hero.hasSpellbook())
		return false;
	for(const SpellID & spell : hero.getSpellsInSpellbook())
		if(spell.toSpell()->isCombat())
			return true;
	return false;
}

int effectOf(SecondarySkill skill, int level, BonusType type, const BonusSubtypeID & subtype, BonusValueType valueType)
{
	if(level < MasteryLevel::BASIC || level > MasteryLevel::EXPERT)
		return 0;
	int total = 0;
	for(const auto & bonus : skill.toSkill()->at(level).effects)
		if(bonus->type == type && bonus->subtype == subtype && bonus->valType == valueType)
			total += bonus->val;
	return total;
}

int gainOf(const CGHeroInstance & hero, SecondarySkill skill, BonusType type, const BonusSubtypeID & subtype, BonusValueType valueType)
{
	const int level = hero.getSecSkillLevel(skill);
	return effectOf(skill, level + 1, type, subtype, valueType) - effectOf(skill, level, type, subtype, valueType);
}

}

const std::array<ArtifactID, 3> & warMachines()
{
	static const std::array<ArtifactID, 3> machines{ArtifactID(ArtifactID::BALLISTA), ArtifactID(ArtifactID::AMMO_CART), ArtifactID(ArtifactID::FIRST_AID_TENT)};
	return machines;
}

double castMightOf(const CGHeroInstance & hero)
{
	const auto held = [&](PrimarySkill skill)
	{
		return 1.0 + 0.05 * hero.getPrimSkillLevel(skill);
	};
	return std::sqrt(held(PrimarySkill::KNOWLEDGE) * held(PrimarySkill::SPELL_POWER));
}

bool castsOf(const CGHeroInstance & hero)
{
	return knowsCombatSpell(hero);
}

vanguard::Traits traitsOf(const CGHeroInstance & hero)
{
	vanguard::Traits out;
	out.pace = hero.movementPointsLimit(true) / PointsPerTile;
	out.might = hero.getHeroStrength() * mightOf(fightingOf(hero), shooterShare(hero));
	return out;
}

int64_t strengthOf(const CGHeroInstance & hero)
{
	return static_cast<int64_t>(static_cast<double>(hero.getTotalStrength()) * mightOf(fightingOf(hero), shooterShare(hero)));
}

double mightPerArmy(const CGHeroInstance & hero)
{
	const int64_t army = static_cast<int64_t>(hero.getArmyStrength());
	if(army <= 0)
		return 1.0;
	return static_cast<double>(strengthOf(hero)) / static_cast<double>(army);
}

double levelGainOf(const CGHeroInstance & hero)
{
	const CHeroClass & kind = *hero.getHeroClass();
	const std::vector<int> & chances = hero.level < GameConstants::HERO_HIGH_LEVEL ? kind.primarySkillLowLevel : kind.primarySkillHighLevel;
	const auto chance = [&](PrimarySkill skill)
	{
		const size_t index = static_cast<size_t>(skill.getNum());
		return index < chances.size() ? chances[index] : 0;
	};
	const auto held = [&](PrimarySkill skill)
	{
		return hero.getPrimSkillLevel(skill);
	};

	const vanguard::sim::Skills skills{held(PrimarySkill::ATTACK), held(PrimarySkill::DEFENSE), held(PrimarySkill::SPELL_POWER), held(PrimarySkill::KNOWLEDGE)};
	const vanguard::sim::ClassOdds odds{chance(PrimarySkill::ATTACK), chance(PrimarySkill::DEFENSE), chance(PrimarySkill::SPELL_POWER), chance(PrimarySkill::KNOWLEDGE)};
	return vanguard::sim::levelGain(skills, odds, chargeOf(hero));
}

double shooterShareOf(const CGHeroInstance & hero)
{
	return shooterShare(hero);
}

vanguard::Boon boonOf(const CGHeroInstance & hero, SecondarySkill skill)
{
	vanguard::Boon out;

	const int level = hero.getSecSkillLevel(skill);
	const int paceBefore = effectOf(skill, level, BonusType::MOVEMENT, BonusCustomSubtype::heroMovementLand, BonusValueType::PERCENT_TO_BASE);
	const int paceAfter = effectOf(skill, level + 1, BonusType::MOVEMENT, BonusCustomSubtype::heroMovementLand, BonusValueType::PERCENT_TO_BASE);
	out.pace = (100.0 + paceAfter) / (100.0 + paceBefore);

	const Fighting before = fightingOf(hero);
	Fighting after = before;
	after.melee += gainOf(hero, skill, BonusType::PERCENTAGE_DAMAGE_BOOST, BonusCustomSubtype::damageTypeMelee, BonusValueType::BASE_NUMBER);
	after.ranged += gainOf(hero, skill, BonusType::PERCENTAGE_DAMAGE_BOOST, BonusCustomSubtype::damageTypeRanged, BonusValueType::BASE_NUMBER);
	after.reduction += gainOf(hero, skill, BonusType::GENERAL_DAMAGE_REDUCTION, BonusCustomSubtype::damageTypeAll, BonusValueType::BASE_NUMBER);
	const double shooters = shooterShare(hero);
	out.might = mightOf(after, shooters) / mightOf(before, shooters);

	out.dailyGold = gainOf(hero, skill, BonusType::GENERATE_RESOURCE, GameResID(GameResID::GOLD), BonusValueType::BASE_NUMBER);
	return out;
}
