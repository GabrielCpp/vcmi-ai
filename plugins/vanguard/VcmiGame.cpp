#include "StdInc.h"
#include "VcmiGame.h"

#include "Busy.h"
#include "Foes.h"
#include "Handover.h"
#include "Mechanics.h"
#include "Outfit.h"
#include "Troops.h"

#include "vanguard/passage.h"
#include "vanguard/regroup.h"

#include "lib/CCreatureHandler.h"
#include "lib/IGameSettings.h"
#include "lib/TerrainHandler.h"
#include "lib/UnlockGuard.h"
#include "lib/callback/CCallback.h"
#include "lib/constants/NumericConstants.h"
#include "lib/entities/artifact/CArtifact.h"
#include "lib/entities/building/CBuilding.h"
#include "lib/entities/faction/CTown.h"
#include "lib/gameState/CGameState.h"
#include "lib/mapObjects/CGCreature.h"
#include "lib/mapObjects/CGDwelling.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGResource.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/mapObjects/CQuest.h"
#include "lib/mapObjects/CRewardableObject.h"
#include "lib/mapObjects/IMarket.h"
#include "lib/spells/CSpellHandler.h"
#include "lib/mapObjects/MiscObjects.h"
#include "lib/mapping/TerrainTile.h"
#include "lib/pathfinder/CGPathNode.h"
#include "lib/pathfinder/PathfinderOptions.h"

namespace
{

constexpr int64_t ChestGold = 1500;
constexpr int64_t CampfireGold = 500;
constexpr int64_t MillGold = 750;
constexpr int64_t WheelGold = 1000;
constexpr int64_t GardenGold = 500;
constexpr int64_t TownDailyGold = 1000;
constexpr int RefugeChoices = 4;

vanguard::MoveResult stuck(vanguard::ObjectId hero, const int3 & target, const std::string & why)
{
	logAi->info("Vanguard stuck: hero %d toward %s: %s", hero, target.toString(), why);
	return vanguard::MoveResult::Stuck;
}

SlotID keptSlot(const CGHeroInstance & hero)
{
	SlotID keep;
	int speed = 0;
	int64_t value = 0;
	for(const auto & slot : hero.Slots())
	{
		const int pace = slot.second->getInitiative();
		const int64_t price = slot.second->getCreature()->getAIValue();
		if(keep.validSlot() && (pace < speed || (pace == speed && price >= value)))
			continue;
		keep = slot.first;
		speed = pace;
		value = price;
	}
	return keep;
}

int countTransferableArtifacts(const CGHeroInstance & hero)
{
	int count = 0;
	for(const auto & [slot, info] : hero.artifactsWorn)
		if(info.getArt() && !info.locked && slot != ArtifactPosition::SPELLBOOK && slot != ArtifactPosition::MACH1 && slot != ArtifactPosition::MACH2 && slot != ArtifactPosition::MACH3 && slot != ArtifactPosition::MACH4)
			++count;
	for(const auto & info : hero.artifactsInBackpack)
		if(info.getArt() && !info.locked)
			++count;
	return count;
}

bool hasTransferableArtifacts(const CGHeroInstance & hero)
{
	return countTransferableArtifacts(hero) > 0;
}

bool laden(const CGHeroInstance & hero)
{
	int64_t count = 0;
	for(const auto & slot : hero.Slots())
		count += slot.second->getCount();
	return count > 1;
}

int64_t cargoStrengthOf(const CGHeroInstance & hero)
{
	if(!laden(hero))
		return 0;
	const SlotID keep = keptSlot(hero);
	if(!keep.validSlot())
		return 0;
	const auto & stack = hero.getStack(keep);
	const int64_t keptUnit = stack.getCreature()->getAIValue();
	return std::max<int64_t>(0, static_cast<int64_t>(hero.getArmyStrength()) - keptUnit);
}

int3 posOf(const vanguard::Tile & at)
{
	return int3(at.x, at.y, at.z);
}

constexpr int MaxUpgradeSteps = 4;

std::vector<const CCreature *> upgradePath(const CGTownInstance & town, const CCreature * from)
{
	std::vector<const CCreature *> path;
	const CCreature * current = from;
	for(int step = 0; current && step < MaxUpgradeSteps; ++step)
	{
		const CCreature * best = nullptr;
		for(const auto & dwelling : town.creatures)
		{
			if(!vstd::contains(dwelling.second, current->getId()))
				continue;
			for(const CreatureID & id : dwelling.second)
			{
				const CCreature * next = id.toCreature();
				if(!next || !vstd::contains(current->upgrades, id) || next->getAIValue() <= current->getAIValue())
					continue;
				if(!best || next->getAIValue() > best->getAIValue())
					best = next;
			}
		}
		if(!best)
			break;
		path.push_back(best);
		current = best;
	}
	return path;
}

void addUpgrades(const CGTownInstance & town, const CCreatureSet & army, vanguard::ObjectId holder, std::vector<vanguard::UpgradeOption> & out)
{
	for(const auto & slot : army.Slots())
	{
		const CCreature * current = slot.second->getCreature();
		if(!current)
			continue;
		vanguard::UpgradeOption option;
		option.holder = holder;
		option.slot = slot.first.getNum();
		option.count = slot.second->getCount();
		option.kind = current->getId().getNum();
		for(const CCreature * next : upgradePath(town, current))
		{
			ResourceSet step = next->getFullRecruitCost() - current->getFullRecruitCost();
			step.positive();
			const vanguard::Resources unit = resourcesOf(step);
			for(int i = 0; i < vanguard::ResCount; ++i)
				option.cost.amount[i] += unit.amount[i] * option.count;
			option.gain += static_cast<int64_t>(next->getAIValue() - current->getAIValue()) * option.count;
			current = next;
		}
		if(option.gain > 0)
			out.push_back(option);
	}
}

std::vector<vanguard::RecruitOption> offersOf(const CGDwelling & dwelling)
{
	std::vector<vanguard::RecruitOption> offers;
	for(size_t level = 0; level < dwelling.creatures.size(); ++level)
	{
		const auto & offer = dwelling.creatures[level];
		const CCreature * creature = offer.second.empty() ? nullptr : offer.second.back().toCreature();
		const bool joinsFree = level == 0 && creature && creature->getLevel() == 1;
		if(creature && offer.first > 0)
		{
			vanguard::RecruitOption option;
			option.level = static_cast<int>(level);
			option.available = static_cast<int>(offer.first);
			if(!joinsFree)
				option.unitCost = resourcesOf(creature->getFullRecruitCost());
			option.unitStrength = creature->getAIValue();
			offers.push_back(option);
		}
		if(joinsFree)
			break;
	}
	return offers;
}

int64_t hallGain(BuildingID building)
{
	if(building == BuildingID::VILLAGE_HALL || building == BuildingID::TOWN_HALL)
		return 500;
	if(building == BuildingID::CITY_HALL)
		return 1000;
	if(building == BuildingID::CAPITOL)
		return 2000;
	return 0;
}

bool isFort(BuildingID building)
{
	return building == BuildingID::FORT || building == BuildingID::CITADEL || building == BuildingID::CASTLE;
}

bool isBoost(const CGObjectInstance * object)
{
	const auto * rewardable = dynamic_cast<const CRewardableObject *>(object);
	if(!rewardable || !rewardable->Slots().empty() || dynamic_cast<const CGSeerHut *>(object))
		return false;
	bool lasting = false;
	for(const auto & info : rewardable->configuration.info)
	{
		if(info.visitType != Rewardable::EEventType::EVENT_FIRST_VISIT)
			continue;
		const Rewardable::Reward & reward = info.reward;
		const bool primary = std::any_of(reward.primary.begin(), reward.primary.end(), [](si32 points) { return points > 0; });
		const bool resources = (object->ID == Obj::PANDORAS_BOX || !reward.guards.empty()) && std::any_of(reward.resources.begin(), reward.resources.end(), [](si32 amount) { return amount > 0; });
		lasting = lasting || primary || resources || reward.heroExperience > 0 || reward.heroLevel > 0 || !reward.secondary.empty() || !reward.spells.empty() || !reward.grantedArtifacts.empty() || !reward.creatures.empty();
	}
	return lasting;
}

int64_t repeatGold(const CGObjectInstance * object)
{
	if(object->ID == Obj::WINDMILL)
		return MillGold;
	if(object->ID == Obj::WATER_WHEEL)
		return WheelGold;
	if(object->ID == Obj::MYSTICAL_GARDEN)
		return GardenGold;
	return 0;
}

}

vanguard::Tile tileOf(const int3 & at)
{
	return vanguard::Tile{at.x, at.y, at.z};
}

vanguard::Resources resourcesOf(const ResourceSet & set)
{
	vanguard::Resources out;
	for(int i = 0; i < vanguard::ResCount; ++i)
		out.amount[i] = set[static_cast<size_t>(i)];
	return out;
}

std::vector<vanguard::Recruit> purchasesAt(const CGDwelling & dwelling, const ResourceSet & gold)
{
	vanguard::Resources purse = resourcesOf(gold);
	return vanguard::books::enlistOffers(dwelling.id.getNum(), offersOf(dwelling), purse).recruits;
}

struct VcmiGame::Look
{
	int3 size;
	std::vector<vanguard::TileView> tiles;
	std::vector<vanguard::Hero> heroes;
	std::vector<vanguard::Town> towns;
	std::vector<vanguard::Prize> prizes;
	std::vector<vanguard::Guard> guards;
	std::vector<vanguard::Dwelling> dwellings;
	std::map<int3, vanguard::ObjectId> guardAt;
	std::map<vanguard::ObjectId, std::shared_ptr<CPathsInfo>> paths;

	bool holds(const int3 & at) const
	{
		return at.x >= 0 && at.y >= 0 && at.z >= 0 && at.x < size.x && at.y < size.y && at.z < size.z;
	}

	size_t index(const int3 & at) const
	{
		return (static_cast<size_t>(at.z) * size.y + at.y) * size.x + at.x;
	}
};

VcmiGame::VcmiGame(CCallback & cb, PlayerColor player, Busy & busy, const Foes & foes, Handover & handover, Visited visited)
	: cb(cb)
	, player(player)
	, busy(busy)
	, foes(foes)
	, handover(handover)
	, visited(std::move(visited))
{
}

VcmiGame::~VcmiGame() = default;

VcmiGame::Look & VcmiGame::look() const
{
	if(!seen)
		seen = read();
	return *seen;
}

std::unique_ptr<VcmiGame::Look> VcmiGame::read() const
{
	auto out = std::make_unique<Look>();
	out->size = cb.getMapSize();
	out->tiles.assign(static_cast<size_t>(out->size.x) * out->size.y * out->size.z, vanguard::TileView{});

	std::set<int3> heroTiles;
	for(const CGHeroInstance * hero : cb.getHeroesInfo())
	{
		if(hero->isGarrisoned() && hero->getVisitedTown() && hero->getVisitedTown()->getVisitingHero())
			continue;

		vanguard::Hero entry;
		entry.id = hero->id.getNum();
		entry.tile = tileOf(hero->visitablePos());
		entry.strength = strengthOf(*hero);
		entry.cargoStrength = cargoStrengthOf(*hero);
		entry.carriesArtifacts = hasTransferableArtifacts(*hero);
		entry.keepSlot = keptSlot(*hero).getNum();
		entry.armySlots = GameConstants::ARMY_SIZE;
		for(const auto & slot : hero->Slots())
			entry.stacks.push_back({
				slot.first.getNum(),
				slot.second->getCreatureID().getNum(),
				slot.second->getCount(),
				static_cast<int64_t>(slot.second->getCreature()->getAIValue()),
				slot.second->hasBonusOfType(BonusType::FLYING),
				slot.second->hasBonusOfType(BonusType::SHOOTER)
			});
		entry.level = static_cast<int>(hero->level);
		entry.movePoints = hero->movementPointsRemaining();
		entry.traits = traitsOf(*hero);
		out->heroes.push_back(entry);
		heroTiles.insert(hero->visitablePos());
	}

	for(const CGTownInstance * town : cb.getTownsInfo())
		out->towns.push_back(townOf(town));

	std::set<int3> passableGarrisons;
	const auto addGuard = [&out, this](const CGObjectInstance * object)
	{
		vanguard::Guard guard;
		if(const auto * monster = dynamic_cast<const CGCreature *>(object))
		{
			guard.id = monster->id.getNum();
			guard.tile = tileOf(monster->visitablePos());
			guard.strength = foes.strength(*monster);
		}
		else if(object->ID == Obj::GARRISON || object->ID == Obj::GARRISON2)
		{
			if(object->getOwner() == player || allied(object->getOwner()))
				return;
			const auto * armed = dynamic_cast<const CArmedInstance *>(object);
			if(!armed || armed->getArmyStrength() <= 0)
				return;
			guard.id = object->id.getNum();
			guard.tile = tileOf(object->visitablePos());
			guard.strength = static_cast<int64_t>(armed->getArmyStrength());
		}
		else
			return;

		out->guards.push_back(guard);
		out->guardAt[object->visitablePos()] = guard.id;
	};

	for(const CGObjectInstance * object : cb.getAllVisitableObjs())
	{
		if(object->ID == Obj::MONSTER)
			addGuard(object);
		else if(object->ID == Obj::GARRISON || object->ID == Obj::GARRISON2)
		{
			const auto * armed = dynamic_cast<const CArmedInstance *>(object);
			if(object->getOwner() == player || allied(object->getOwner()) || !armed || armed->getArmyStrength() <= 0)
				passableGarrisons.insert(object->visitablePos());
			else
				addGuard(object);
		}
		else if(object->ID == Obj::CREATURE_GENERATOR1 || object->ID == Obj::CREATURE_GENERATOR4)
		{
			if(auto dwelling = dwellingOf(object))
				out->dwellings.push_back(*dwelling);
		}
		else if(auto prize = prizeOf(object))
			out->prizes.push_back(*prize);
	}

	for(int z = 0; z < out->size.z; ++z)
	{
		for(int y = 0; y < out->size.y; ++y)
		{
			for(int x = 0; x < out->size.x; ++x)
			{
				const int3 pos(x, y, z);
				const TerrainTile * ground = cb.getTile(pos, false);
				if(!ground)
					continue;

				vanguard::TileView & view = out->tiles[out->index(pos)];
				const bool walkable = !ground->blocked() && !ground->visitable() && ground->isLand() && ground->getTerrain()->isPassable();
				view.ground = walkable || heroTiles.count(pos) || passableGarrisons.count(pos) ? vanguard::Ground::Open : vanguard::Ground::Blocked;

				auto direct = out->guardAt.find(pos);
				if(direct != out->guardAt.end())
					view.guard = direct->second;

				const int3 watcher = cb.guardingCreaturePosition(pos);
				if(watcher.x < 0)
					continue;

				auto known = out->guardAt.find(watcher);
				if(known == out->guardAt.end())
				{
					for(const CGObjectInstance * object : cb.getGuardingCreatures(pos))
						if(object->visitablePos() == watcher)
							addGuard(object);
					known = out->guardAt.find(watcher);
				}
				if(known != out->guardAt.end())
					view.guard = known->second;
			}
		}
	}

	const auto byId = [](const auto & a, const auto & b)
	{
		return a.id < b.id;
	};
	std::sort(out->heroes.begin(), out->heroes.end(), byId);
	std::sort(out->towns.begin(), out->towns.end(), byId);
	std::sort(out->prizes.begin(), out->prizes.end(), byId);
	std::sort(out->guards.begin(), out->guards.end(), byId);
	std::sort(out->dwellings.begin(), out->dwellings.end(), byId);
	return out;
}

bool VcmiGame::allied(PlayerColor owner) const
{
	return owner.isValidPlayer() && owner != player && cb.getPlayerRelations(player, owner) == PlayerRelations::ALLIES;
}

std::optional<vanguard::Prize> VcmiGame::prizeOf(const CGObjectInstance * object) const
{
	if(allied(object->getOwner()))
		return std::nullopt;

	vanguard::Prize prize;
	prize.id = object->id.getNum();
	prize.tile = tileOf(object->visitablePos());

	const PlayerColor owner = object->getOwner();
	if(owner == player)
		prize.owner = vanguard::Owner::Us;
	else if(owner.isValidPlayer())
		prize.owner = vanguard::Owner::Other;

	if(object->ID == Obj::RESOURCE)
	{
		const auto * pile = dynamic_cast<const CGResource *>(object);
		if(!pile)
			return std::nullopt;
		const int index = pile->resourceID().getNum();
		if(index < 0 || index >= vanguard::ResCount)
			return std::nullopt;

		prize.kind = vanguard::PrizeKind::Pile;
		prize.once.amount[index] = pile->getAmount();
		prize.ownGuard = foes.strength(*pile);
		return prize;
	}

	if(object->ID == Obj::MINE || object->ID == Obj::ABANDONED_MINE)
	{
		const auto * mine = dynamic_cast<const CGMine *>(object);
		if(!mine)
			return std::nullopt;
		const int index = mine->producedResource.getNum();
		if(index < 0 || index >= vanguard::ResCount)
			return std::nullopt;

		const bool common = index == static_cast<int>(vanguard::Res::Wood) || index == static_cast<int>(vanguard::Res::Ore);
		prize.kind = vanguard::PrizeKind::Mine;
		prize.daily.amount[index] = index == static_cast<int>(vanguard::Res::Gold) ? 1000 : (common ? 2 : 1);
		prize.ownGuard = foes.strength(*mine);
		return prize;
	}

	if(object->ID == Obj::TREASURE_CHEST || object->ID == Obj::CAMPFIRE)
	{
		prize.kind = vanguard::PrizeKind::Treasure;
		prize.once[vanguard::Res::Gold] = object->ID == Obj::CAMPFIRE ? CampfireGold : ChestGold;
		return prize;
	}

	if(object->ID == Obj::ARTIFACT)
	{
		const auto * item = dynamic_cast<const CGArtifact *>(object);
		if(!item || !item->getArtifactType().hasValue())
			return std::nullopt;

		prize.kind = vanguard::PrizeKind::Artifact;
		prize.once[vanguard::Res::Gold] = item->getArtifactType().toArtifact()->getPrice();
		prize.ownGuard = foes.strength(*item);
		return prize;
	}

	if(object->ID == Obj::HERO)
	{
		const auto * enemy = dynamic_cast<const CGHeroInstance *>(object);
		if(!enemy || owner == player || !owner.isValidPlayer() || enemy->getVisitedTown())
			return std::nullopt;
		prize.kind = vanguard::PrizeKind::Hero;
		prize.ownGuard = foes.force(*enemy);
		prize.once[vanguard::Res::Gold] = prize.ownGuard / 2;
		return prize;
	}

	if(object->ID == Obj::TOWN)
	{
		const auto * town = dynamic_cast<const CGTownInstance *>(object);
		if(!town || owner == player)
			return std::nullopt;

		prize.kind = vanguard::PrizeKind::Town;
		prize.daily[vanguard::Res::Gold] = TownDailyGold;
		prize.fortLevel = static_cast<int>(town->fortLevel());
		const CGHeroInstance * inside = town->getGarrisonHero();
		prize.ownGuard = inside ? foes.force(*inside) : foes.strength(*town->getUpperArmy());
		if(town->getVisitingHero())
			prize.ownGuard += foes.force(*town->getVisitingHero());
		return prize;
	}

	if(visited(object->id))
		return std::nullopt;

	if(const int64_t gold = repeatGold(object))
	{
		prize.kind = vanguard::PrizeKind::Treasure;
		prize.once[vanguard::Res::Gold] = gold;
		return prize;
	}

	if(isBoost(object))
	{
		const auto * rewardable = dynamic_cast<const CRewardableObject *>(object);
		if(rewardable && rewardable->wasVisited(player))
			return std::nullopt;
		prize.kind = vanguard::PrizeKind::Boost;
		if(rewardable)
		{
			int primary = 0;
			int64_t xp = 0;
			int64_t goldBonus = 0;
			int64_t maxGuard = 0;
			int guardedEntries = 0;
			vanguard::Resources guardedRes;
			for(const auto & info : rewardable->configuration.info)
			{
				if(info.visitType != Rewardable::EEventType::EVENT_FIRST_VISIT)
					continue;
				const Rewardable::Reward & reward = info.reward;
				if(!reward.guards.empty())
				{
					std::vector<vanguard::Troop> held;
					held.reserve(reward.guards.size());
					for(const auto & stack : reward.guards)
						if(stack.getCreature() && stack.getCount() > 0)
							held.push_back(vanguard::Troop{stack.getCreature()->getId().getNum(), stack.getCount()});
					maxGuard = std::max(maxGuard, foes.strength(held));
					++guardedEntries;
					for(int i = 0; i < vanguard::ResCount && i < static_cast<int>(reward.resources.size()); ++i)
						if(reward.resources[i] > 0)
							guardedRes.amount[i] += reward.resources[i];
				}
				else if(object->ID == Obj::PANDORAS_BOX)
				{
					for(int i = 0; i < vanguard::ResCount && i < static_cast<int>(reward.resources.size()); ++i)
						if(reward.resources[i] > 0)
							prize.once.amount[i] = std::max<int64_t>(prize.once.amount[i], reward.resources[i]);
				}
				for(si32 points : reward.primary)
					if(points > 0)
						primary += points;
				if(reward.heroExperience > 0)
					xp += reward.heroExperience;
				if(reward.heroLevel > 0)
					xp += static_cast<int64_t>(reward.heroLevel) * 1000;
				for(const auto & artId : reward.grantedArtifacts)
					if(artId.hasValue())
						goldBonus += artId.toArtifact()->getPrice();
				for(const auto & stack : reward.creatures)
					if(stack.getCreature() && stack.getCount() > 0)
						goldBonus += static_cast<int64_t>(stack.getCount()) * static_cast<int64_t>(stack.getCreature()->getAIValue());
			}
			if(guardedEntries > 0)
			{
				primary /= guardedEntries;
				xp /= guardedEntries;
				goldBonus /= guardedEntries;
				for(int i = 0; i < vanguard::ResCount; ++i)
					prize.once.amount[i] += guardedRes.amount[i] / guardedEntries;
				prize.ownGuard = maxGuard;
			}
			prize.primaryPoints = primary;
			prize.experience = xp;
			prize.once[vanguard::Res::Gold] += goldBonus;
		}
		return prize;
	}

	return std::nullopt;
}

std::optional<vanguard::Dwelling> VcmiGame::dwellingOf(const CGObjectInstance * object) const
{
	const auto * dwelling = dynamic_cast<const CGDwelling *>(object);
	if(!dwelling)
		return std::nullopt;

	vanguard::Dwelling out;
	out.id = dwelling->id.getNum();
	out.tile = tileOf(dwelling->visitablePos());

	const PlayerColor owner = dwelling->getOwner();
	if(owner == player)
		out.owner = vanguard::Owner::Us;
	else if(allied(owner))
		return std::nullopt;
	else if(owner.isValidPlayer())
		out.owner = vanguard::Owner::Other;
	if(owner != player)
		out.ownGuard = foes.strength(*dwelling);
	out.recruits = offersOf(*dwelling);
	return out;
}

vanguard::Town VcmiGame::townOf(const CGTownInstance * town) const
{
	vanguard::Town out;
	out.id = town->id.getNum();
	out.tile = tileOf(town->visitablePos());
	out.garrisonStrength = town->getGarrisonHero() ? 0 : static_cast<int64_t>(town->getArmyStrength());
	if(!town->getGarrisonHero())
	{
		for(const auto & slot : town->Slots())
			if(slot.second && slot.second->getCreature() && slot.second->getCount() > 0)
				out.garrisonStacks.push_back({slot.first.getNum(), slot.second->getCreatureID().getNum(), slot.second->getCount(), static_cast<int64_t>(slot.second->getCreature()->getAIValue())});
	}

	bool closed = false;
	std::vector<BuildingID> wanted;
	for(const auto & [id, building] : town->getTown()->buildings)
	{
		const EBuildingState state = cb.canBuildStructure(town, id);
		if(state == EBuildingState::CANT_BUILD_TODAY)
			closed = true;
		if(state == EBuildingState::PREREQUIRES && (hallGain(id) > 0 || id.isDwelling()))
			wanted.push_back(id);
		if(state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES || state == EBuildingState::CANT_BUILD_TODAY
			|| state == EBuildingState::PREREQUIRES || state == EBuildingState::MISSING_BASE || state == EBuildingState::ADD_MAGES_GUILD)
			out.stillToBuild += resourcesOf(building->resources);
		if(state != EBuildingState::ALLOWED && state != EBuildingState::NO_RESOURCES)
			continue;

		vanguard::BuildOption option;
		option.id = id.getNum();
		option.cost = resourcesOf(building->resources);
		if(const int64_t gain = hallGain(id))
		{
			option.kind = vanguard::BuildKind::Income;
			option.dailyGold = gain;
		}
		else if(id.isDwelling())
		{
			option.kind = vanguard::BuildKind::Dwelling;
			option.level = BuildingID::getLevelIndexFromDwelling(id);
		}
		else if(isFort(id))
		{
			option.kind = vanguard::BuildKind::Fort;
		}
		out.builds.push_back(option);
	}
	out.canBuildToday = !closed;

	for(const BuildingID & target : wanted)
	{
		const auto missing = town->genBuildingRequirements(target, true).getFulfillmentCandidates([town](const BuildingID & built)
		{
			return town->hasBuilt(built);
		});
		for(const BuildingID & step : missing)
		{
			for(vanguard::BuildOption & option : out.builds)
			{
				if(option.id != step.getNum())
					continue;
				if(const int64_t gain = hallGain(target))
					option.opensDailyGold = std::max(option.opensDailyGold, gain);
				else
					option.opensLevel = std::max(option.opensLevel, BuildingID::getLevelIndexFromDwelling(target));
			}
		}
	}

	const auto & rules = cb.getSettings();
	out.canHire = town->hasBuilt(BuildingID::TAVERN)
		&& !town->getVisitingHero()
		&& !cb.getAvailableHeroes(town).empty()
		&& cb.howManyHeroes(false) < rules.getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP)
		&& cb.howManyHeroes(true) < rules.getInteger(EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP);
	out.hireCost[vanguard::Res::Gold] = GameConstants::HERO_GOLD_COST;

	for(size_t level = 0; level < town->creatures.size(); ++level)
	{
		const auto & offer = town->creatures[level];
		if(offer.first == 0 || offer.second.empty())
			continue;
		const CCreature * creature = offer.second.back().toCreature();
		if(!creature)
			continue;

		vanguard::RecruitOption option;
		option.level = static_cast<int>(level);
		option.available = static_cast<int>(offer.first);
		option.unitCost = resourcesOf(creature->getFullRecruitCost());
		option.unitStrength = creature->getAIValue();
		out.recruits.push_back(option);
	}

	if(!town->getGarrisonHero())
		addUpgrades(*town, *town, vanguard::NoObject, out.upgrades);
	for(const CGHeroInstance * hero : cb.getHeroesInfo())
		addUpgrades(*town, *hero, hero->id.getNum(), out.upgrades);
	return out;
}

std::shared_ptr<CPathsInfo> VcmiGame::pathsOf(const CGHeroInstance * hero) const
{
	auto paths = std::make_shared<CPathsInfo>(cb.getMapSize(), hero);
	auto config = std::make_shared<SingleHeroPathfinderConfig>(*paths, cb, hero);
	config->options.useTeleportTwoWay = true;
	config->options.useTeleportOneWay = true;
	config->options.useTeleportOneWayRandom = true;
	config->options.useTeleportWhirlpool = false;
	config->options.useCastleGate = false;
	config->options.useEmbarkAndDisembark = false;
	cb.calculatePaths(config);
	return paths;
}

const CGHeroInstance * VcmiGame::ourHero(vanguard::ObjectId id) const
{
	for(const CGHeroInstance * hero : cb.getHeroesInfo())
		if(hero->id.getNum() == id)
			return hero;
	return nullptr;
}

const CGTownInstance * VcmiGame::ourTown(vanguard::ObjectId id) const
{
	for(const CGTownInstance * town : cb.getTownsInfo())
		if(town->id.getNum() == id)
			return town;
	return nullptr;
}

bool VcmiGame::monsterAt(const int3 & at) const
{
	for(const CGObjectInstance * object : cb.getVisitableObjs(at, false))
	{
		if(object->ID == Obj::MONSTER)
			return true;
		if((object->ID == Obj::GARRISON || object->ID == Obj::GARRISON2) && object->getOwner() != player && !allied(object->getOwner()))
		{
			if(const auto * armed = dynamic_cast<const CArmedInstance *>(object); armed && armed->getArmyStrength() > 0)
				return true;
		}
	}
	return false;
}

void VcmiGame::makeRoomAt(const CGHeroInstance & buyer, const int3 & at)
{
	for(const CGObjectInstance * object : cb.getVisitableObjs(at, false))
	{
		const auto * dwelling = dynamic_cast<const CGDwelling *>(object);
		if(!dwelling || object->ID == Obj::TOWN)
			continue;
		for(const vanguard::Recruit & recruit : purchasesAt(*dwelling, cb.getResourceAmount()))
			makeRoom(cb, buyer, dwelling->creatures[recruit.level].second.back(), recruit.count, [this]() { settle(); });
	}
}

bool VcmiGame::atGate(const CGHeroInstance & walker, const CGTownInstance & town) const
{
	const int3 gate = town.visitablePos();
	const int3 stand = walker.visitablePos();
	if(walker.isGarrisoned() || stand.z != gate.z || stand.dist2dSQ(gate) > 2)
		return false;
	const std::shared_ptr<CPathsInfo> paths = pathsOf(&walker);
	const CGPathNode * node = paths->getPathInfo(gate);
	return node && node->reachable() && node->turns == 0;
}

bool VcmiGame::pass(vanguard::ObjectId fromId, vanguard::ObjectId toId, vanguard::ObjectId townId)
{
	const CGTownInstance * town = ourTown(townId);
	const CGHeroInstance * from = ourHero(fromId);
	const CGHeroInstance * to = ourHero(toId);
	if(!town || !from || !to || !laden(*from))
		return false;
	const CGHeroInstance * holder = town->getVisitingHero();
	if(holder != from && holder != to)
		return false;
	const CGHeroInstance * walker = holder == from ? to : from;
	if(!atGate(*walker, *town))
		return false;

	const ui64 before = from->getArmyStrength();
	handover.expect({from->id, to->id, keptSlot(*from)});
	seen.reset();
	cb.moveHero(walker, walker->convertFromVisitablePos(town->visitablePos()), false);
	settle();
	handover.forget();
	from = ourHero(fromId);
	const ui64 after = from ? from->getArmyStrength() : before;
	logAi->info("Vanguard handover: hero %d passes troops worth %d to hero %d at the gate of town %d", fromId, static_cast<int>(before - after), toId, townId);
	return after < before;
}

void VcmiGame::settle()
{
	auto unlock = vstd::makeUnlockSharedGuard(CGameState::mutex);
	busy.waitTillFree();
}

vanguard::Tile VcmiGame::mapSize() const
{
	return tileOf(cb.getMapSize());
}

vanguard::TileView VcmiGame::tile(vanguard::Tile at) const
{
	const Look & now = look();
	const int3 pos = posOf(at);
	if(!now.holds(pos))
		return vanguard::TileView{};
	return now.tiles[now.index(pos)];
}

int VcmiGame::day() const
{
	return cb.getDate(Date::DAY);
}

vanguard::Resources VcmiGame::purse() const
{
	return resourcesOf(cb.getResourceAmount());
}

const CGTownInstance * VcmiGame::marketTown() const
{
	for(const CGTownInstance * town : cb.getTownsInfo())
		if(town->hasBuiltResourceMarketplace())
			return town;
	return nullptr;
}

vanguard::Resources VcmiGame::marketPrices(bool selling) const
{
	vanguard::Resources prices;
	const CGTownInstance * town = marketTown();
	if(!town)
		return prices;

	const IMarket & market = *town;
	const int gold = static_cast<int>(vanguard::Res::Gold);
	for(int resource = 0; resource < gold; ++resource)
	{
		int given = 0;
		int got = 0;
		if(!market.getOffer(selling ? resource : gold, selling ? gold : resource, given, got, EMarketMode::RESOURCE_RESOURCE))
			continue;
		if(selling && given == 1)
			prices.amount[resource] = got;
		else if(!selling && got == 1)
			prices.amount[resource] = given;
	}
	return prices;
}

vanguard::Resources VcmiGame::salePrices() const
{
	return marketPrices(true);
}

vanguard::Resources VcmiGame::buyPrices() const
{
	return marketPrices(false);
}

std::vector<vanguard::Hero> VcmiGame::heroes() const
{
	return look().heroes;
}

std::vector<vanguard::Town> VcmiGame::towns() const
{
	return look().towns;
}

std::vector<vanguard::Prize> VcmiGame::prizes() const
{
	return look().prizes;
}

std::vector<vanguard::Guard> VcmiGame::guards() const
{
	return look().guards;
}

std::vector<vanguard::Dwelling> VcmiGame::dwellings() const
{
	return look().dwellings;
}

const CGPathNode * VcmiGame::pathNode(vanguard::ObjectId hero, vanguard::Tile to) const
{
	Look & now = look();
	const int3 target = posOf(to);
	if(!now.holds(target))
		return nullptr;

	std::shared_ptr<CPathsInfo> & paths = now.paths[hero];
	if(!paths)
	{
		const CGHeroInstance * walker = ourHero(hero);
		if(!walker)
		{
			now.paths.erase(hero);
			return nullptr;
		}
		paths = pathsOf(walker);
	}

	const CGPathNode * node = paths->getPathInfo(target);
	if(!node || !node->reachable())
		return nullptr;

	const vanguard::ObjectId watcher = now.tiles[now.index(target)].guard;
	if(watcher != vanguard::NoObject)
	{
		const auto own = now.guardAt.find(target);
		if(own == now.guardAt.end() || own->second != watcher)
			return nullptr;
	}
	return node;
}

std::optional<double> VcmiGame::daysTo(vanguard::ObjectId hero, vanguard::Tile to) const
{
	const CGPathNode * node = pathNode(hero, to);
	if(!node)
		return std::nullopt;
	return static_cast<double>(node->getCost());
}

std::optional<vanguard::Tile> VcmiGame::turnEndTile(vanguard::ObjectId hero, vanguard::Tile to) const
{
	const CGPathNode * node = pathNode(hero, to);
	if(!node)
		return std::nullopt;
	while(node && node->turns > 0)
		node = node->theNodeBefore;
	if(!node)
		return std::nullopt;
	return tileOf(node->coord);
}

bool VcmiGame::heldByFriend(const CGHeroInstance & walker, const int3 & target) const
{
	for(const CGHeroInstance * other : cb.getHeroesInfo())
		if(other != &walker && !other->isGarrisoned() && !other->getVisitedTown() && other->visitablePos() == target)
			return true;
	return false;
}

bool VcmiGame::stepAside(vanguard::ObjectId heroId, const std::vector<vanguard::Tile> & refuges, std::set<vanguard::Tile> & taken)
{
	const CGHeroInstance * mover = ourHero(heroId);
	if(!mover)
		return false;
	const std::shared_ptr<CPathsInfo> reach = pathsOf(mover);
	for(const vanguard::Tile & refuge : refuges)
	{
		const CGPathNode * node = reach->getPathInfo(posOf(refuge));
		if(taken.count(refuge) || !node || !node->reachable() || node->turns > 0 || node->accessible != EPathAccessibility::ACCESSIBLE)
			continue;
		walk(heroId, refuge, false);
		mover = ourHero(heroId);
		if(!mover || mover->visitablePos() != posOf(refuge))
			return false;
		taken.insert(refuge);
		logAi->info("Vanguard makes way: hero %d steps to %s", heroId, posOf(refuge).toString());
		return true;
	}
	return false;
}

VcmiGame::Cleared VcmiGame::clearWay(vanguard::ObjectId walkerId, const int3 & target, vanguard::ObjectId meetTarget)
{
	const CGHeroInstance * walker = ourHero(walkerId);
	if(!walker || walker->inBoat() || walker->visitablePos().z != target.z)
		return {};

	const int3 stand = walker->visitablePos();
	const int3 size = cb.getMapSize();
	const std::shared_ptr<CPathsInfo> paths = pathsOf(walker);
	vanguard::Floor floor;
	floor.width = size.x;
	floor.height = size.y;
	floor.open.reserve(static_cast<size_t>(size.x) * size.y);
	for(int y = 0; y < size.y; ++y)
		for(int x = 0; x < size.x; ++x)
		{
			const int3 at(x, y, stand.z);
			const EPathAccessibility rated = paths->getNode(at, EPathfindingLayer::LAND)->accessible;
			const bool underTarget = rated == EPathAccessibility::GUARDED && cb.guardingCreaturePosition(at) == target;
			floor.open.push_back(rated == EPathAccessibility::ACCESSIBLE || underTarget);
		}

	std::vector<vanguard::Bystander> friends;
	for(const CGHeroInstance * other : cb.getHeroesInfo())
	{
		const int3 at = other->visitablePos();
		if(other == walker || at.z != stand.z)
			continue;
		if(other->id.getNum() == meetTarget)
		{
			floor.open[floor.index(tileOf(at))] = true;
			continue;
		}
		floor.open[floor.index(tileOf(at))] = false;
		const bool housed = other->isGarrisoned() || other->getVisitedTown() || other->inBoat();
		if(housed || (at != target && cb.getVisitableObjs(at, false).size() > 1))
			continue;
		friends.push_back({other->id.getNum(), tileOf(at)});
	}

	vanguard::Crossing crossing{tileOf(stand), tileOf(target), {}};
	for(int dy = -1; dy <= 1; ++dy)
	{
		for(int dx = -1; dx <= 1; ++dx)
		{
			const int3 door = target + int3(dx, dy, 0);
			if(door != target && cb.isInTheMap(door) && cb.checkForVisitableDir(door, target))
				crossing.doors.push_back(tileOf(door));
		}
	}

	const std::vector<vanguard::Sidestep> sidesteps = vanguard::makeWay(floor, crossing, friends, RefugeChoices);
	Cleared cleared{sidesteps.empty() ? Way::Free : Way::Opened, stand};
	std::set<vanguard::Tile> taken;
	for(const vanguard::Sidestep & sidestep : sidesteps)
	{
		logAi->info("Vanguard asks hero %d to make way for hero %d from %s toward %s", sidestep.hero, walkerId, stand.toString(), target.toString());
		if(stepAside(sidestep.hero, sidestep.refuges, taken))
			continue;
		logAi->info("Vanguard cannot make way: hero %d has no tile to step to", sidestep.hero);
		cleared.way = Way::Barred;
		cleared.wait = posOf(vanguard::waitBehind(floor, crossing, friends, sidestep.hero));
		break;
	}
	return cleared;
}

vanguard::MoveResult VcmiGame::moveToward(vanguard::ObjectId heroId, vanguard::Tile to)
{
	return walk(heroId, to, true);
}

vanguard::MoveResult VcmiGame::walk(vanguard::ObjectId heroId, vanguard::Tile to, bool askFriends, vanguard::ObjectId meetTarget)
{
	const CGHeroInstance * hero = ourHero(heroId);
	if(!hero)
		return vanguard::MoveResult::HeroLost;

	const int3 target = posOf(to);
	if(!look().holds(target))
		return stuck(heroId, target, "the target is outside the known land");

	if(hero->isGarrisoned())
	{
		const CGTownInstance * town = hero->getVisitedTown();
		if(!town)
			return stuck(heroId, target, "garrisoned without a town");
		if(town->getVisitingHero() && town->getVisitingHero()->getOwner() != player)
			return stuck(heroId, target, "garrisoned behind a hero at the gate");
		if(!town->getVisitingHero())
		{
			const int mapCap = cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP);
			if(cb.howManyHeroes(false) >= mapCap)
				return stuck(heroId, target, "wandering hero cap reached");
		}
		seen.reset();
		cb.swapGarrisonHero(town);
		settle();
		hero = ourHero(heroId);
		if(!hero)
			return vanguard::MoveResult::HeroLost;
		if(hero->isGarrisoned())
			return stuck(heroId, target, "still garrisoned after the swap");
	}

	if(hero->visitablePos() == target)
	{
		seen.reset();
		makeRoomAt(*hero, target);
		hero = ourHero(heroId);
		if(!hero)
			return vanguard::MoveResult::HeroLost;
		cb.moveHero(hero, hero->convertFromVisitablePos(target), false);
		settle();
		return ourHero(heroId) ? vanguard::MoveResult::Arrived : vanguard::MoveResult::HeroLost;
	}

	CGPath path;
	bool found = pathsOf(hero)->getPath(path, target);
	seen.reset();
	if(askFriends && (!found || (meetTarget == vanguard::NoObject && heldByFriend(*hero, target))))
	{
		const Cleared cleared = clearWay(heroId, target, meetTarget);
		hero = ourHero(heroId);
		if(!hero)
			return vanguard::MoveResult::HeroLost;
		if(cleared.way == Way::Barred)
		{
			if(cleared.wait == hero->visitablePos())
				return stuck(heroId, target, "behind a hero that cannot step aside");
			logAi->info("Vanguard waits: hero %d walks to %s behind a hero that stays", heroId, cleared.wait.toString());
			const vanguard::MoveResult moved = walk(heroId, tileOf(cleared.wait), false);
			return moved == vanguard::MoveResult::Arrived ? vanguard::MoveResult::OnTheWay : moved;
		}
		if(cleared.way == Way::Opened)
		{
			path = CGPath();
			found = pathsOf(hero)->getPath(path, target);
			seen.reset();
		}
	}
	if(!found || path.nodes.size() < 2)
		return stuck(heroId, target, found ? std::string("the path has no step") : "no path from " + hero->visitablePos().toString());

	auto wakesGuard = [&](const int3 & tile)
	{
		const int3 watcher = cb.guardingCreaturePosition(tile);
		if(!vanguard::wakes(watcher.x < 0 ? std::nullopt : std::optional<vanguard::Tile>(tileOf(watcher)), to))
			return false;
		logAi->info("Vanguard halts: hero %d toward %s before the guard at %s", heroId, target.toString(), watcher.toString());
		return true;
	};

	for(size_t i = path.nodes.size() - 1; i > 0; --i)
	{
		const CGPathNode & next = path.nodes[i - 1];
		if(next.turns > 0)
			return vanguard::MoveResult::OnTheWay;

		const int3 before = hero->visitablePos();
		if(next.coord == before)
			continue;

		if(next.isTeleportAction())
		{
			if(before != path.nodes[i].coord || wakesGuard(next.coord))
				return vanguard::MoveResult::Halted;
			if(i == 1)
			{
				makeRoomAt(*hero, target);
				hero = ourHero(heroId);
				if(!hero)
					return vanguard::MoveResult::HeroLost;
			}
			handover.expectTeleport(next.coord);
			cb.moveHero(hero, hero->pos, false);
			settle();
			handover.forgetTeleport();
			hero = ourHero(heroId);
			if(!hero)
				return vanguard::MoveResult::HeroLost;
			if(hero->visitablePos() == before)
				return stuck(heroId, target, "the teleport from " + before.toString() + " to " + next.coord.toString() + " was refused");
			if(hero->visitablePos() != next.coord)
				return vanguard::MoveResult::Halted;
			continue;
		}

		if(i == 1)
		{
			makeRoomAt(*hero, target);
			hero = ourHero(heroId);
			if(!hero)
				return vanguard::MoveResult::HeroLost;
		}
		if(wakesGuard(next.coord))
			return vanguard::MoveResult::Halted;
		cb.moveHero(hero, hero->convertFromVisitablePos(next.coord), false);
		settle();

		hero = ourHero(heroId);
		if(!hero)
			return vanguard::MoveResult::HeroLost;
		if(hero->visitablePos() == before)
		{
			if(i - 1 > 0 || monsterAt(target))
				return stuck(heroId, target, "the step to " + next.coord.toString() + " was refused with " + std::to_string(i - 1) + " steps left and " + std::to_string(hero->movementPointsRemaining()) + " points");
			return vanguard::MoveResult::Arrived;
		}
	}
	return vanguard::MoveResult::Arrived;
}

vanguard::MoveResult VcmiGame::carry(vanguard::ObjectId fromId, vanguard::ObjectId toId)
{
	const CGHeroInstance * from = ourHero(fromId);
	const CGHeroInstance * to = ourHero(toId);
	if(!from)
		return vanguard::MoveResult::HeroLost;
	if(!to || from == to)
		return vanguard::MoveResult::Stuck;

	const CGTownInstance * town = from->getVisitedTown();
	if(town && from->isGarrisoned() && !town->getVisitingHero())
	{
		seen.reset();
		cb.swapGarrisonHero(town);
		settle();
		from = ourHero(fromId);
		to = ourHero(toId);
		if(!from || !to)
			return from ? vanguard::MoveResult::Stuck : vanguard::MoveResult::HeroLost;
		town = from->getVisitedTown();
	}
	if(town && !from->isGarrisoned())
	{
		takeGarrison(fromId, town->id.getNum());
		from = ourHero(fromId);
		to = ourHero(toId);
		if(!from || !to)
			return from ? vanguard::MoveResult::Stuck : vanguard::MoveResult::HeroLost;
	}
	if(!laden(*from) && !hasTransferableArtifacts(*from))
		return vanguard::MoveResult::Stuck;

	const ui64 before = from->getArmyStrength();
	const int artsBefore = countTransferableArtifacts(*from);
	const SlotID keep = keptSlot(*from);
	vanguard::MoveResult moved = vanguard::MoveResult::Arrived;
	if(town && to->getVisitedTown() == town)
	{
		seen.reset();
		regroup(cb, *from, *to, keep, [this]()
		{
			settle();
		});
		from = ourHero(fromId);
		to = ourHero(toId);
		if(from && to)
			dress(cb, *to, from);
	}
	else
	{
		handover.expect({from->id, to->id, keep});
		moved = walk(fromId, tileOf(to->visitablePos()), true, toId);
		handover.forget();
	}

	from = ourHero(fromId);
	if(!from)
		return vanguard::MoveResult::HeroLost;
	const ui64 after = from->getArmyStrength();
	const int artsAfter = countTransferableArtifacts(*from);
	logAi->info("Vanguard carry: hero %d hands troops worth %d and %d artifacts to hero %d", fromId, static_cast<int>(before - after), std::max(0, artsBefore - artsAfter), toId);
	if(moved != vanguard::MoveResult::Arrived)
		return moved;
	return (after < before || artsAfter < artsBefore) ? vanguard::MoveResult::Arrived : vanguard::MoveResult::Stuck;
}

bool VcmiGame::build(vanguard::ObjectId townId, int building)
{
	const CGTownInstance * town = ourTown(townId);
	const BuildingID id(building);
	if(!town || cb.canBuildStructure(town, id) != EBuildingState::ALLOWED)
		return false;

	seen.reset();
	cb.buildBuilding(town, id);
	settle();

	town = ourTown(townId);
	return town && town->hasBuilt(id);
}

int VcmiGame::recruit(vanguard::ObjectId townId, int level, int count)
{
	const CGTownInstance * town = ourTown(townId);
	if(!town || level < 0 || level >= static_cast<int>(town->creatures.size()) || count <= 0)
		return 0;

	const auto & offer = town->creatures[level];
	if(offer.second.empty())
		return 0;

	const CreatureID creature = offer.second.back();
	const int before = static_cast<int>(offer.first);
	const int amount = std::min(count, before);
	if(amount <= 0 || !cb.getResourceAmount().canAfford(creature.toCreature()->getFullRecruitCost() * amount))
		return 0;

	seen.reset();
	const bool room = makeRoom(cb, *town->getUpperArmy(), creature, amount, [this]()
	{
		settle();
	});
	if(!room)
		return 0;
	cb.recruitCreatures(town, town->getUpperArmy(), creature, amount, level);
	settle();

	town = ourTown(townId);
	if(!town || level >= static_cast<int>(town->creatures.size()))
		return 0;
	return before - static_cast<int>(town->creatures[level].first);
}

int VcmiGame::upgrade(vanguard::ObjectId townId, vanguard::ObjectId holderId, int slotNumber)
{
	const auto army = [&]() -> const CArmedInstance * {
		const CGTownInstance * town = ourTown(townId);
		if(!town)
			return nullptr;
		if(holderId == vanguard::NoObject)
			return town->getGarrisonHero() ? nullptr : town;
		const CGHeroInstance * hero = ourHero(holderId);
		return hero && (town->getVisitingHero() == hero || town->getGarrisonHero() == hero) ? hero : nullptr;
	};

	const SlotID slot(slotNumber);
	const CArmedInstance * holder = army();
	if(!holder || !holder->hasStackAtSlot(slot))
		return 0;

	const int count = holder->getStackCount(slot);
	const std::vector<const CCreature *> path = upgradePath(*ourTown(townId), holder->getCreature(slot));
	size_t done = 0;
	for(const CCreature * next : path)
	{
		const CCreature * current = holder->getCreature(slot);
		if(!current)
			break;
		ResourceSet step = next->getFullRecruitCost() - current->getFullRecruitCost();
		step.positive();
		if(!cb.getResourceAmount().canAfford(step * count))
			break;
		seen.reset();
		cb.upgradeCreature(holder, slot, next->getId());
		settle();
		holder = army();
		if(!holder || !holder->hasStackAtSlot(slot) || holder->getCreature(slot) != next)
			break;
		++done;
	}
	if(done == 0)
		return 0;
	if(done < path.size() || !holder)
		return count;

	std::vector<SlotID> twins;
	for(const auto & other : holder->Slots())
		if(other.first != slot && other.second->getCreature() == path.back())
			twins.push_back(other.first);
	for(const SlotID & twin : twins)
	{
		seen.reset();
		cb.mergeStacks(holder, holder, twin, slot);
		settle();
	}
	return count;
}

bool VcmiGame::sell(vanguard::Res resource, int64_t amount)
{
	const CGTownInstance * town = marketTown();
	if(!town || resource == vanguard::Res::Gold || amount <= 0)
		return false;

	const GameResID given(static_cast<int>(resource));
	const int before = cb.getResourceAmount(given);
	if(before < amount)
		return false;

	seen.reset();
	cb.trade(town->id, EMarketMode::RESOURCE_RESOURCE, given, GameResID(EGameResID::GOLD), static_cast<ui32>(amount));
	settle();
	return cb.getResourceAmount(given) < before;
}

bool VcmiGame::buy(vanguard::Res resource, int64_t amount)
{
	const CGTownInstance * town = marketTown();
	if(!town || resource == vanguard::Res::Gold || amount <= 0)
		return false;

	const int price = static_cast<int>(buyPrices().amount[static_cast<int>(resource)]);
	const GameResID gold(EGameResID::GOLD);
	const int before = cb.getResourceAmount(gold);
	if(price <= 0 || before < amount * price)
		return false;

	seen.reset();
	cb.trade(town->id, EMarketMode::RESOURCE_RESOURCE, gold, GameResID(static_cast<int>(resource)), static_cast<ui32>(amount * price));
	settle();
	return cb.getResourceAmount(gold) < before;
}

bool VcmiGame::hire(vanguard::ObjectId townId)
{
	const CGTownInstance * town = ourTown(townId);
	if(!town || !town->hasBuilt(BuildingID::TAVERN))
		return false;
	const auto & rules = cb.getSettings();
	if(cb.howManyHeroes(false) >= rules.getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP)
		|| cb.howManyHeroes(true) >= rules.getInteger(EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP))
		return false;
	if(town->getVisitingHero())
	{
		if(town->getVisitingHero()->getOwner() == player && !town->getGarrisonHero())
		{
			seen.reset();
			cb.swapGarrisonHero(town);
			settle();
			town = ourTown(townId);
		}
		if(!town || town->getVisitingHero())
			return false;
	}

	const CGHeroInstance * pick = nullptr;
	for(const CGHeroInstance * hero : cb.getAvailableHeroes(town))
		if(!pick || hero->getTotalStrength() > pick->getTotalStrength())
			pick = hero;
	if(!pick)
		return false;

	const int before = cb.howManyHeroes(true);
	seen.reset();
	cb.recruitHero(town, pick);
	settle();
	return cb.howManyHeroes(true) > before;
}

bool VcmiGame::buySpellbook(vanguard::ObjectId heroId)
{
	const CGHeroInstance * hero = ourHero(heroId);
	const CGTownInstance * town = hero ? hero->getVisitedTown() : nullptr;
	if(!town || hero->hasSpellbook() || !town->hasBuilt(BuildingID::MAGES_GUILD_1))
		return false;
	if(cb.getResourceAmount(GameResID(EGameResID::GOLD)) < GameConstants::SPELLBOOK_GOLD_COST)
		return false;

	seen.reset();
	cb.buyArtifact(hero, ArtifactID::SPELLBOOK);
	settle();
	const CGHeroInstance * after = ourHero(heroId);
	return after && after->hasSpellbook();
}

bool VcmiGame::buyWarMachine(vanguard::ObjectId heroId, const std::string & machine)
{
	const CGHeroInstance * hero = ourHero(heroId);
	const CGTownInstance * town = hero ? hero->getVisitedTown() : nullptr;
	if(!town)
		return false;
	for(const ArtifactID & id : warMachines())
	{
		const CArtifact * art = id.toArtifact();
		if(art->getJsonKey() != machine || hero->hasArt(id) || !town->isWarMachineAvailable(id))
			continue;
		if(cb.getResourceAmount(GameResID(EGameResID::GOLD)) < static_cast<int>(art->getPrice()))
			return false;
		seen.reset();
		cb.buyArtifact(hero, id);
		settle();
		const CGHeroInstance * after = ourHero(heroId);
		return after && after->hasArt(id);
	}
	return false;
}

bool VcmiGame::cast(vanguard::ObjectId heroId, const std::string & spell, vanguard::Tile target)
{
	const CGHeroInstance * hero = ourHero(heroId);
	if(!hero || !hero->hasSpellbook())
		return false;
	const si32 decoded = SpellID::decode(spell);
	if(decoded < 0)
		return false;
	const SpellID id(decoded);
	if(!hero->canCastThisSpell(id.toSpell()) || hero->mana < hero->getSpellCost(id.toSpell()))
		return false;

	int3 destination = posOf(target);
	bool portal = false;
	if(spell == "viewAir" || spell == "viewEarth" || spell == "visions")
		destination = int3(-1, -1, -1);
	else if(spell == "townPortal")
	{
		const int earthLevel = hero->getSecSkillLevel(SecondarySkill::EARTH_MAGIC);
		const int mpNeed = earthLevel >= 3 ? 200 : 300;
		if(static_cast<int>(hero->movementPointsRemaining()) < mpNeed)
			return false;
		const CGTownInstance * town = nullptr;
		for(const CGTownInstance * candidate : cb.getTownsInfo())
			if(candidate && candidate->getOwner() == player && tileOf(candidate->visitablePos()) == target)
			{
				town = candidate;
				break;
			}
		if(!town)
			return false;
		if(const CGHeroInstance * visitor = town->getVisitingHero())
		{
			if(visitor == hero)
				return false;
			if(visitor->getOwner() != player)
				return false;
			if(!town->getGarrisonHero())
			{
				seen.reset();
				cb.swapGarrisonHero(town);
				settle();
				town = ourTown(town->id.getNum());
				hero = ourHero(heroId);
			}
			else
			{
				clearWay(heroId, town->visitablePos());
				town = ourTown(town->id.getNum());
				hero = ourHero(heroId);
			}
			if(!town || !hero || town->getVisitingHero() != nullptr)
				return false;
		}
		handover.expectPortal(town->id);
		portal = true;
		destination = town->visitablePos();
	}
	else if(spell == "dimensionDoor")
	{
		const int airLevel = hero->getSecSkillLevel(SecondarySkill::AIR_MAGIC);
		const int mpNeed = airLevel >= 3 ? 200 : 300;
		if(static_cast<int>(hero->movementPointsRemaining()) <= mpNeed)
			return false;
		const int3 stand = hero->getSightCenter();
		const TerrainTile * curr = cb.getTile(stand, false);
		if(!curr || destination.z != stand.z)
			return false;
		const auto validLanding = [&](const int3 & p)
		{
			if(p.z != stand.z || std::abs(p.x - stand.x) > 9 || std::abs(p.y - stand.y) > 8)
				return false;
			const TerrainTile * dest = cb.getTile(p, false);
			return dest && !dest->blocked() && dest->isClear(curr) && !cb.isTileGuardedUnchecked(p);
		};
		if(!validLanding(destination))
		{
			int3 best(-1, -1, -1);
			int bestDist = 1000000;
			const int3 size = cb.getMapSize();
			for(int dy = -2; dy <= 2; ++dy)
				for(int dx = -2; dx <= 2; ++dx)
				{
					const int3 p(destination.x + dx, destination.y + dy, destination.z);
					if(p.x < 0 || p.y < 0 || p.x >= size.x || p.y >= size.y)
						continue;
					if(!validLanding(p))
						continue;
					const int dist = std::abs(dx) + std::abs(dy);
					if(dist < bestDist)
					{
						bestDist = dist;
						best = p;
					}
				}
			if(!best.isValid())
				return false;
			destination = best;
		}
	}

	const int mana = hero->mana;
	const int3 beforePos = hero->visitablePos();
	seen.reset();
	cb.castSpell(hero, id, destination);
	settle();
	if(portal)
		handover.forgetPortal();
	const CGHeroInstance * after = ourHero(heroId);
	return after && (after->mana < mana || after->visitablePos() != beforePos);
}

bool VcmiGame::buyArtifact(vanguard::ObjectId heroId, vanguard::ObjectId marketId, const std::string & artifact)
{
	const CGHeroInstance * hero = ourHero(heroId);
	const CGObjectInstance * object = cb.getObj(ObjectInstanceID(marketId), false);
	const auto * market = dynamic_cast<const IMarket *>(object);
	if(!hero || !market || !object->visitableAt(hero->visitablePos()))
		return false;
	const GameResID gold(EGameResID::GOLD);
	for(const auto & item : market->availableItemsIds(EMarketMode::RESOURCE_ARTIFACT))
	{
		if(!item.hasValue())
			continue;
		const ArtifactID id(item.getNum());
		if(id.toArtifact()->getJsonKey() != artifact)
			continue;
		int price = 0;
		int got = 0;
		if(!market->getOffer(gold, id.getNum(), price, got, EMarketMode::RESOURCE_ARTIFACT) || cb.getResourceAmount(gold) < price)
			return false;
		const int before = cb.getResourceAmount(gold);
		seen.reset();
		cb.trade(object->id, EMarketMode::RESOURCE_ARTIFACT, gold, id, 1, hero);
		settle();
		return cb.getResourceAmount(gold) < before;
	}
	return false;
}

bool VcmiGame::takeGarrison(vanguard::ObjectId heroId, vanguard::ObjectId townId)
{
	const CGTownInstance * town = ourTown(townId);
	const CGHeroInstance * hero = ourHero(heroId);
	if(!town || !hero)
		return false;
	if(const CGHeroInstance * garrisonHero = town->getGarrisonHero())
	{
		if(town->getVisitingHero() != hero || garrisonHero == hero)
			return false;
		const SlotID keep = keptSlot(*garrisonHero);
		if(!keep.validSlot())
			return false;
		const ui64 before = garrisonHero->getArmyStrength();
		seen.reset();
		regroup(cb, *garrisonHero, *hero, keep, [this]()
		{
			settle();
		});
		garrisonHero = town->getGarrisonHero();
		return garrisonHero && garrisonHero->getArmyStrength() < before;
	}
	if(town->getVisitingHero() != hero)
	{
		const CGHeroInstance * holder = town->getVisitingHero();
		if(!holder || holder->getOwner() != player || !atGate(*hero, *town))
			return false;
		const vanguard::ObjectId holderId = holder->id.getNum();
		takeGarrison(holderId, townId);
		return pass(holderId, heroId, townId);
	}

	const ui64 before = town->getArmyStrength();
	seen.reset();
	regroup(cb, *town, *hero, SlotID(), [this]()
	{
		settle();
	});
	return town->getArmyStrength() < before;
}

bool VcmiGame::leaveGarrison(vanguard::ObjectId heroId, vanguard::ObjectId townId)
{
	const CGTownInstance * town = ourTown(townId);
	const CGHeroInstance * hero = ourHero(heroId);
	if(!town || !hero)
		return false;
	if(town->getVisitingHero() != hero)
	{
		const CGHeroInstance * holder = town->getVisitingHero();
		return holder && holder->getOwner() == player && pass(heroId, holder->id.getNum(), townId);
	}

	const SlotID keep = keptSlot(*hero);
	if(!keep.validSlot())
		return false;

	const ui64 before = hero->getArmyStrength();
	seen.reset();
	regroup(cb, *hero, *town->getUpperArmy(), keep, [this]()
	{
		settle();
	});
	hero = ourHero(heroId);
	return hero && hero->getArmyStrength() < before;
}

bool VcmiGame::setGarrisoned(vanguard::ObjectId heroId, vanguard::ObjectId townId, bool inside)
{
	const CGTownInstance * town = ourTown(townId);
	const CGHeroInstance * hero = ourHero(heroId);
	if(!town || !hero || hero->getVisitedTown() != town)
		return false;
	if(inside)
	{
		if(town->getGarrisonHero() == hero)
			return true;
		if(town->getVisitingHero() != hero)
			return false;
		if(!town->getGarrisonHero())
		{
			takeGarrison(heroId, townId);
			town = ourTown(townId);
			hero = ourHero(heroId);
			if(!town || !hero || town->getVisitingHero() != hero)
				return false;
			if(!town->Slots().empty() && !hero->canBeMergedWith(*town))
				return false;
		}
		seen.reset();
		cb.swapGarrisonHero(town);
		settle();
		town = ourTown(townId);
		return town && town->getGarrisonHero() && town->getGarrisonHero()->id.getNum() == heroId;
	}
	if(town->getVisitingHero() == hero)
		return true;
	if(town->getGarrisonHero() != hero)
		return false;
	if(!town->getVisitingHero())
	{
		const int mapCap = cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP);
		if(cb.howManyHeroes(false) >= mapCap)
			return false;
	}
	seen.reset();
	cb.swapGarrisonHero(town);
	settle();
	town = ourTown(townId);
	return town && town->getVisitingHero() && town->getVisitingHero()->id.getNum() == heroId;
}

bool VcmiGame::fitExpedition(vanguard::ObjectId heroId, vanguard::ObjectId townId, int minSpeed, int primaryFaction, bool fullMobilize)
{
	const CGTownInstance * town = ourTown(townId);
	const CGHeroInstance * hero = ourHero(heroId);
	if(!town || !hero)
		return false;
	if(town->getGarrisonHero() == hero && !town->getVisitingHero())
	{
		if(!setGarrisoned(heroId, townId, false))
			return false;
		town = ourTown(townId);
		hero = ourHero(heroId);
		if(!town || !hero)
			return false;
	}
	if(town->getVisitingHero() != hero)
		return false;

	const bool gathered = takeGarrison(heroId, townId);
	if(fullMobilize)
	{
		town = ourTown(townId);
		return gathered || (town && town->getUpperArmy()->Slots().empty());
	}

	town = ourTown(townId);
	hero = ourHero(heroId);
	if(!town || !hero || town->getVisitingHero() != hero)
		return false;
	const CArmedInstance * upper = town->getUpperArmy();
	if(!upper || upper == hero)
		return false;

	const auto toKit = [](const CArmedInstance & armed)
	{
		std::vector<vanguard::KitStack> out;
		for(const auto & [slot, stack] : armed.Slots())
		{
			const CCreature * creature = stack->getCreature();
			if(!creature)
				continue;
			out.push_back(vanguard::KitStack{
				slot.getNum(),
				stack->getCreatureID().getNum(),
				stack->getCount(),
				static_cast<int64_t>(creature->getAIValue()),
				static_cast<int>(creature->getBaseSpeed()),
				creature->getFactionID().getNum(),
				stack->hasBonusOfType(BonusType::UNDEAD),
			});
		}
		return out;
	};

	const std::vector<vanguard::Shift> shifts = vanguard::expeditionPeel(
		toKit(*hero),
		toKit(*upper),
		GameConstants::ARMY_SIZE,
		minSpeed,
		primaryFaction);
	for(const vanguard::Shift & shift : shifts)
	{
		town = ourTown(townId);
		hero = ourHero(heroId);
		if(!town || !hero)
			return false;
		upper = town->getUpperArmy();
		const SlotID from(shift.from);
		const SlotID to(shift.to);
		if(hero->slotEmpty(from))
			continue;
		seen.reset();
		if(upper->slotEmpty(to))
			cb.swapCreatures(hero, upper, from, to);
		else if(upper->getCreature(to) == hero->getCreature(from))
			cb.mergeStacks(hero, upper, from, to);
		settle();
	}
	return gathered || !shifts.empty();
}
