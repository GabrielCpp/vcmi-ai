#include "StdInc.h"
#include "Outfit.h"

#include "vanguard/outfit.h"

#include "lib/bonuses/BonusCustomTypes.h"
#include "lib/callback/CCallback.h"
#include "lib/entities/artifact/CArtifact.h"
#include "lib/entities/artifact/CArtifactInstance.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/networkPacks/ArtifactLocation.h"

#include <limits>

namespace
{

constexpr int64_t PointWorth = 100000;

int64_t worthOf(const CArtifact & artifact)
{
	int64_t points = 0;
	for(const auto & bonus : artifact.getExportedBonusList())
	{
		if(bonus->type != BonusType::PRIMARY_SKILL)
			continue;
		const bool fighting = bonus->subtype == PrimarySkill::ATTACK || bonus->subtype == PrimarySkill::DEFENSE;
		points += (fighting ? 2 : 1) * bonus->val;
	}
	return points * PointWorth + artifact.getPrice();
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
	std::map<int, int64_t> worn;
	for(const auto & [slot, info] : receiver.artifactsWorn)
	{
		if(info.locked || !movable(slot))
			worn[slot.num] = std::numeric_limits<int64_t>::max();
		else if(info.getArt())
			worn[slot.num] = worthOf(*info.getArt()->getType());
	}

	std::vector<Source> sources;
	std::vector<vanguard::Piece> offered;
	auto offer = [&](const CGHeroInstance & holder, const ArtifactPosition & at, const CArtifactInstance * artifact, int backpack)
	{
		if(!artifact)
			return;
		const auto & possible = artifact->getType()->getPossibleSlots();
		const auto kinds = possible.find(receiver.bearerType());
		if(kinds == possible.end())
			return;
		vanguard::Piece piece;
		piece.id = static_cast<int>(sources.size());
		piece.worth = worthOf(*artifact->getType());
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
	return static_cast<int>(wears.size());
}
