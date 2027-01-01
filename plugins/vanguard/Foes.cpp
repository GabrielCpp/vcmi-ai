#include "StdInc.h"
#include "Foes.h"
#include "Mechanics.h"

#include "lib/CCreatureHandler.h"
#include "lib/bonuses/Bonus.h"
#include "lib/bonuses/BonusCustomTypes.h"
#include "lib/GameLibrary.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/army/CCreatureSet.h"
#include "lib/mapObjects/army/CStackInstance.h"

std::vector<vanguard::Troop> Foes::troops(const CCreatureSet & army)
{
	std::vector<vanguard::Troop> out;
	for(const auto & slot : army.Slots())
	{
		const CCreature * type = slot.second->getCreature();
		if(type)
			out.push_back(vanguard::Troop{type->getId().getNum(), slot.second->getCount()});
	}
	return out;
}

void Foes::load()
{
	std::lock_guard lock(mx);
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(creature)
			bestiary.declare(creature->getId().getNum(), creature->getAIValue(), creature->hasBonusOfType(BonusType::SHOOTER));
	}
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature)
			continue;
		for(const CreatureID & next : creature->upgrades)
			bestiary.upgrade(creature->getId().getNum(), next.getNum());
	}
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature)
			continue;
		const int64_t declared = creature->getAIValue();
		const int64_t read = bestiary.worth(creature->getId().getNum());
		if(read > declared)
			logAi->info("Vanguard reads %s at %d, not %d: the creature it upgrades from is worth that",
				creature->getJsonKey(), static_cast<int>(read), static_cast<int>(declared));
	}
}

int64_t Foes::strength(const CCreatureSet & army) const
{
	return strength(troops(army));
}

int64_t Foes::strength(const std::vector<vanguard::Troop> & held) const
{
	std::lock_guard lock(mx);
	return bestiary.worth(held);
}

int64_t Foes::force(const CGHeroInstance & hero) const
{
	return static_cast<int64_t>(static_cast<double>(strength(hero)) * mightPerArmy(hero));
}

double Foes::defeat(int64_t ours, const std::vector<vanguard::Troop> & theirs)
{
	std::lock_guard lock(mx);
	return bestiary.defeat(ours, theirs);
}
