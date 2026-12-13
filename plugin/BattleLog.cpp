#include "StdInc.h"

#include "BattleLog.h"

#include "lib/CSkillHandler.h"
#include "lib/entities/artifact/CArtifact.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/MiscObjects.h"

void logBattleHeroes(const PlayerColor & player, const CGHeroInstance * attacker, const CGHeroInstance * defender)
{
	for(const CGHeroInstance * hero : {attacker, defender})
	{
		if(!hero)
			continue;
		logAi->info("Vanguard %s battle hero %d of %s: level %d attack %d defence %d power %d knowledge %d mana %d of %d book %d spells %d fighting %.2f magic %.2f",
			player.toString(), hero->id.getNum(), hero->getOwner().toString(), hero->level,
			hero->getPrimSkillLevel(PrimarySkill::ATTACK), hero->getPrimSkillLevel(PrimarySkill::DEFENSE),
			hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER), hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE),
			hero->mana, hero->manaLimit(), hero->hasSpellbook() ? 1 : 0, static_cast<int>(hero->getSpellsInSpellbook().size()),
			hero->getFightingStrength(), hero->getMagicStrength());
		std::string worn;
		for(const auto & slot : hero->artifactsWorn)
			if(slot.second.getArt() && !slot.second.locked)
				worn += " " + slot.second.getArt()->getType()->getJsonKey();
		std::string skills;
		for(const auto & skill : hero->secSkills)
			skills += " " + skill.first.toSkill()->getJsonKey() + ":" + std::to_string(skill.second);
		logAi->info("Vanguard %s battle hero %d wears%s; skills%s", player.toString(), hero->id.getNum(), worn, skills);
		std::string spirits;
		for(const auto & slot : hero->Slots())
			spirits += " " + std::to_string(slot.first.getNum()) + ":" + std::to_string(slot.second->moraleVal()) + "/" + std::to_string(slot.second->luckVal());
		logAi->info("Vanguard %s battle hero %d morale/luck%s", player.toString(), hero->id.getNum(), spirits);
	}
}

void logVisit(const PlayerColor & player, const CGHeroInstance * visitor, const CGObjectInstance * visited)
{
	if(!visitor || !visited || visitor->getOwner() != player)
		return;
	std::string artifact;
	if(const auto * item = dynamic_cast<const CGArtifact *>(visited); item && item->getArtifactType().hasValue())
		artifact = " artifact " + item->getArtifactType().toArtifact()->getJsonKey();
	logAi->info("Vanguard %s visit hero %d level %d attack %d defence %d object %s:%s at %d,%d,%d%s",
		player.toString(), visitor->id.getNum(), visitor->level,
		visitor->getPrimSkillLevel(PrimarySkill::ATTACK), visitor->getPrimSkillLevel(PrimarySkill::DEFENSE),
		visited->getTypeName(), visited->getSubtypeName(), visited->visitablePos().x, visited->visitablePos().y, visited->visitablePos().z, artifact);
}
