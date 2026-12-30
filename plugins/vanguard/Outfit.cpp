#include "StdInc.h"
#include "Outfit.h"

#include "vanguard/outfit.h"

#include "lib/bonuses/BonusCustomTypes.h"
#include "lib/bonuses/Limiters.h"
#include "lib/callback/CCallback.h"
#include "lib/entities/artifact/CArtifact.h"
#include "lib/entities/artifact/CArtifactInstance.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/networkPacks/ArtifactLocation.h"

#include <limits>

namespace
{

constexpr int64_t PointWorth = 100000;

bool hasOppositeSideLimiter(const TLimiterPtr & limiter)
{
	if(!limiter)
		return false;
	if(std::dynamic_pointer_cast<const OppositeSideLimiter>(limiter))
		return true;
	if(const auto aggregate = std::dynamic_pointer_cast<const AggregateLimiter>(limiter))
	{
		for(const TLimiterPtr & sub : aggregate->limiters)
			if(hasOppositeSideLimiter(sub))
				return true;
	}
	return false;
}

int64_t worthOf(const CArtifact & artifact, const CGHeroInstance & receiver)
{
	int64_t total = 0;
	for(const auto & bonus : artifact.getExportedBonusList())
	{
		if(hasOppositeSideLimiter(bonus->limiter))
		{
			switch(bonus->type)
			{
			case BonusType::SPELL_AFTER_ATTACK:
			case BonusType::SPELL_BEFORE_ATTACK:
			case BonusType::SPELL_LIKE_ATTACK:
			case BonusType::OPENING_BATTLE_SPELL:
				total -= 2000000;
				continue;
			case BonusType::PRIMARY_SKILL:
			case BonusType::STACKS_SPEED:
			case BonusType::STACK_HEALTH:
			case BonusType::MORALE:
			case BonusType::LUCK:
				if(bonus->val > 0)
				{
					total -= 2000000;
					continue;
				}
				break;
			default:
				break;
			}
		}

		switch(bonus->type)
		{
		case BonusType::PRIMARY_SKILL:
		{
			const bool fighting = bonus->subtype == PrimarySkill::ATTACK || bonus->subtype == PrimarySkill::DEFENSE;
			total += (fighting ? 2 : 1) * static_cast<int64_t>(bonus->val) * PointWorth;
			break;
		}
		case BonusType::MOVEMENT:
			total += static_cast<int64_t>(bonus->val) * 1500;
			break;
		case BonusType::FLYING_MOVEMENT:
			total += 1500000;
			break;
		case BonusType::WATER_WALKING:
			total += 600000;
			break;
		case BonusType::SPELLS_OF_LEVEL:
			total += 500000;
			break;
		case BonusType::STACKS_SPEED:
			total += static_cast<int64_t>(bonus->val) * 400000;
			break;
		case BonusType::STACK_HEALTH:
			total += static_cast<int64_t>(bonus->val) * 150000;
			break;
		case BonusType::MORALE:
		case BonusType::LUCK:
			total += static_cast<int64_t>(bonus->val) * 120000;
			break;
		case BonusType::NO_DISTANCE_PENALTY:
		case BonusType::NO_WALL_PENALTY:
			total += 500000;
			break;
		case BonusType::MIND_IMMUNITY:
		case BonusType::SPELL_IMMUNITY:
		case BonusType::FREE_SHOOTING:
		case BonusType::OPENING_BATTLE_SPELL:
			total += 400000;
			break;
		case BonusType::BLOCK_ALL_MAGIC:
			total += (receiver.hasSpellbook() && receiver.manaLimit() >= 30) ? -1000000 : 250000;
			break;
		case BonusType::NEGATE_ALL_NATURAL_IMMUNITIES:
			total -= 1000000;
			break;
		case BonusType::GENERATE_RESOURCE:
			if(bonus->subtype == BonusSubtypeID(GameResID(EGameResID::GOLD)))
				total += static_cast<int64_t>(bonus->val) * 500;
			else
				total += static_cast<int64_t>(bonus->val) * 150000;
			break;
		default:
			break;
		}
	}
	return total + artifact.getPrice();
}

bool movable(const ArtifactPosition & slot)
{
	return slot != ArtifactPosition::MACH4 && slot != ArtifactPosition::SPELLBOOK;
}

struct Source
{
	ArtifactLocation location;
	int backpack = -1;
	const CArtifactInstance * artifact = nullptr;
};

}

int dress(CCallback & cb, const CGHeroInstance & receiver, const CGHeroInstance * giver)
{
	int removed = 0;
	std::vector<ArtifactPosition> cursedSlots;
	for(const auto & [slot, info] : receiver.artifactsWorn)
	{
		if(info.locked || !movable(slot) || !info.getArt())
			continue;
		if(worthOf(*info.getArt()->getType(), receiver) <= 0)
			cursedSlots.push_back(slot);
	}
	for(const ArtifactPosition & slot : cursedSlots)
	{
		const ArtifactPosition packSlot(ArtifactPosition::BACKPACK_START + static_cast<int>(receiver.artifactsInBackpack.size()));
		cb.swapArtifacts(ArtifactLocation(receiver.id, slot), ArtifactLocation(receiver.id, packSlot));
		++removed;
	}

	std::map<int, int64_t> worn;
	for(const auto & [slot, info] : receiver.artifactsWorn)
	{
		if(info.locked || !movable(slot))
			worn[slot.num] = std::numeric_limits<int64_t>::max();
		else if(info.getArt())
			worn[slot.num] = worthOf(*info.getArt()->getType(), receiver);
	}

	std::vector<Source> sources;
	std::vector<vanguard::Piece> offered;
	auto offer = [&](const CGHeroInstance & holder, const ArtifactPosition & at, const CArtifactInstance * artifact, int backpack)
	{
		if(!artifact)
			return;
		const int64_t worth = worthOf(*artifact->getType(), receiver);
		if(worth <= 0)
			return;
		const auto & possible = artifact->getType()->getPossibleSlots();
		const auto kinds = possible.find(receiver.bearerType());
		if(kinds == possible.end())
			return;
		vanguard::Piece piece;
		piece.id = static_cast<int>(sources.size());
		piece.worth = worth;
		for(const ArtifactPosition & slot : kinds->second)
			if(movable(slot) && receiver.isPositionFree(slot, true) && artifact->canBePutAt(&receiver, slot, true))
				piece.slots.push_back(slot.num);
		if(piece.slots.empty())
			return;
		sources.push_back({ArtifactLocation(holder.id, at), backpack, artifact});
		offered.push_back(piece);
	};

	auto offerBackpack = [&](const CGHeroInstance & holder)
	{
		for(size_t index = 0; index < holder.artifactsInBackpack.size(); ++index)
		{
			const int at = ArtifactPosition::BACKPACK_START + static_cast<int>(index);
			offer(holder, ArtifactPosition(at), holder.artifactsInBackpack[index].getArt(), at);
		}
	};

	if(giver)
	{
		for(const auto & [slot, info] : giver->artifactsWorn)
			if(!info.locked && movable(slot))
				offer(*giver, slot, info.getArt(), -1);
		offerBackpack(*giver);
	}
	offerBackpack(receiver);

	std::vector<vanguard::Wear> wears = vanguard::outfit(worn, offered);
	auto order = [&sources](const vanguard::Wear & wear)
	{
		const int backpack = sources[wear.piece].backpack;
		return backpack < 0 ? std::numeric_limits<int>::max() : backpack;
	};
	std::stable_sort(wears.begin(), wears.end(), [&order](const vanguard::Wear & one, const vanguard::Wear & other) { return order(one) > order(other); });

	for(const vanguard::Wear & wear : wears)
	{
		const Source & source = sources[wear.piece];
		logAi->info("Vanguard outfit: hero %d wears %s in slot %d, from hero %d", receiver.id.getNum(), source.artifact->getType()->getJsonKey(), wear.slot, source.location.artHolder.getNum());
		cb.swapArtifacts(source.location, ArtifactLocation(receiver.id, ArtifactPosition(wear.slot)));
	}
	return removed + static_cast<int>(wears.size());
}
