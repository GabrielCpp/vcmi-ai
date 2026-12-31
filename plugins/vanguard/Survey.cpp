#include "StdInc.h"
#include "Survey.h"

#include "Busy.h"
#include "Foes.h"
#include "Handover.h"
#include "Mechanics.h"
#include "VcmiGame.h"

#include "lib/CCreatureHandler.h"
#include "lib/GameLibrary.h"
#include "lib/IGameSettings.h"
#include "lib/RoadHandler.h"
#include "lib/TerrainHandler.h"
#include "lib/bonuses/BonusCustomTypes.h"
#include "lib/bonuses/BonusSelector.h"
#include "lib/callback/CCallback.h"
#include "lib/constants/NumericConstants.h"
#include "lib/entities/artifact/CArtifact.h"
#include "lib/entities/building/CBuilding.h"
#include "lib/entities/faction/CTown.h"
#include "lib/entities/hero/CHeroHandler.h"
#include "lib/gameState/CGameState.h"
#include "lib/mapObjects/CGCreature.h"
#include "lib/mapObjects/CGDwelling.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/mapObjects/CRewardableObject.h"
#include "lib/mapObjects/IMarket.h"
#include "lib/mapObjects/MiscObjects.h"
#include "lib/mapping/CMap.h"
#include "lib/mapping/TerrainTile.h"
#include "lib/spells/CSpellHandler.h"

namespace sim = vanguard::sim;

namespace
{

constexpr double PointMight = 1.025;
constexpr int64_t StoneExperience = 1000;
constexpr int64_t ChestGold = 1500;
constexpr int64_t ChestExperience = 1000;
constexpr int LevelCount = 30;
constexpr int FortPercent = 50;
constexpr int CastlePercent = 100;

using Needs = std::set<int>;
using Expression = CBuilding::TRequired;

int64_t experienceOf(const CCreatureSet & army)
{
	int64_t total = 0;
	for(const auto & slot : army.Slots())
	{
		const CCreature * type = slot.second->getCreature();
		if(type)
			total += static_cast<int64_t>(slot.second->getCount()) * type->getBaseHitPoints();
	}
	return total;
}

bool roams(const CGHeroInstance & hero)
{
	return !hero.getVisitedTown() && !hero.isGarrisoned() && !hero.inBoat();
}

Needs expand(const CTown & type, BuildingID id, std::set<BuildingID> & path);

Needs choose(const CTown & type, const Expression::Variant & expression, std::set<BuildingID> & path)
{
	Needs out;
	if(const auto * all = std::get_if<Expression::OperatorAll>(&expression))
	{
		for(const auto & part : all->expressions)
		{
			const Needs sub = choose(type, part, path);
			out.insert(sub.begin(), sub.end());
		}
	}
	else if(const auto * any = std::get_if<Expression::OperatorAny>(&expression))
	{
		bool first = true;
		for(const auto & part : any->expressions)
		{
			Needs sub = choose(type, part, path);
			if(first || sub.size() < out.size())
				out = std::move(sub);
			first = false;
		}
	}
	else if(const auto * value = std::get_if<Expression::Value>(&expression))
		out = expand(type, *value, path);
	return out;
}

Needs before(const CTown & type, const CBuilding & building, std::set<BuildingID> & path)
{
	Needs out;
	if(building.upgrade != BuildingID::NONE)
		out = expand(type, building.upgrade, path);
	const Needs sub = choose(type, building.requirements.get(), path);
	out.insert(sub.begin(), sub.end());
	return out;
}

Needs expand(const CTown & type, BuildingID id, std::set<BuildingID> & path)
{
	Needs out{id.getNum()};
	const auto found = type.buildings.find(id);
	if(found == type.buildings.end() || path.count(id))
		return out;

	path.insert(id);
	const Needs sub = before(type, *found->second, path);
	out.insert(sub.begin(), sub.end());
	path.erase(id);
	return out;
}

std::vector<int> needsOf(const CTown & type, const CBuilding & building)
{
	std::set<BuildingID> path{building.bid};
	Needs out = before(type, building, path);
	out.erase(building.bid.getNum());
	return std::vector<int>(out.begin(), out.end());
}

const CCreature * creatureOf(const CTown & type, int level, int upgrade)
{
	if(level < 0 || level >= static_cast<int>(type.creatures.size()) || upgrade < 0 || upgrade >= static_cast<int>(type.creatures[level].size()))
		return nullptr;
	return type.creatures[level][upgrade].toCreature();
}

sim::BuildingSpec buildingOf(const CGTownInstance & town, const CBuilding & building)
{
	const CTown & type = *town.getTown();
	sim::BuildingSpec out;
	out.id = building.bid.getNum();
	out.name = building.getJsonKey();
	out.built = town.hasBuilt(building.bid);
	out.cost = resourcesOf(building.resources);
	out.daily = resourcesOf(building.produce);
	out.replaces = building.upgrade.getNum();
	out.needs = needsOf(type, building);

	if(building.bid.isDwelling())
	{
		out.level = BuildingID::getLevelIndexFromDwelling(building.bid);
		if(const CCreature * creature = creatureOf(type, out.level, BuildingID::getUpgradeNoFromDwelling(building.bid)))
		{
			out.growth = creature->getGrowth();
			out.unitStrength = creature->getAIValue();
			out.kind = creature->getId().getNum();
			out.unitCost = resourcesOf(creature->getFullRecruitCost());
		}
	}

	if(building.bid.getNum() >= BuildingID::MAGES_GUILD_1 && building.bid.getNum() <= BuildingID::MAGES_GUILD_5)
		out.guild = building.bid.getMagesGuildLevel();

	if(building.bid == BuildingID::CITADEL)
		out.fort = FortPercent;
	else if(building.bid == BuildingID::CASTLE)
		out.fort = CastlePercent;

	const int horde = building.bid == BuildingID::HORDE_1 ? 0 : (building.bid == BuildingID::HORDE_2 ? 1 : -1);
	if(horde >= 0)
	{
		const auto level = type.hordeLvl.find(horde);
		if(level != type.hordeLvl.end() && level->second >= 0 && level->second < static_cast<int>(type.creatures.size()) && !type.creatures[level->second].empty())
		{
			out.hordeLevel = level->second;
			out.hordeGrowth = type.creatures[level->second].back().toCreature()->getHorde();
		}
	}
	return out;
}

static_assert(sim::ArmySlots == GameConstants::ARMY_SIZE);

sim::Army armyOf(const CCreatureSet & army)
{
	sim::Army out;
	for(const auto & slot : army.Slots())
		sim::join(out, sim::Troop{slot.second->getCreatureID().getNum(), static_cast<int64_t>(slot.second->getPower())});
	return out;
}

bool neverBuilt(EBuildingState state)
{
	return state == EBuildingState::NO_WATER || state == EBuildingState::FORBIDDEN || state == EBuildingState::BUILDING_ERROR;
}

sim::TownSpec townSpecOf(CCallback & cb, const CGTownInstance & town, bool held)
{
	sim::TownSpec out;
	out.id = town.id.getNum();
	out.tile = tileOf(town.visitablePos());
	out.held = held;
	out.guild = held ? static_cast<int>(town.mageGuildLevel()) : 0;
	out.faction = town.getFactionID().getNum();
	if(held)
	{
		out.garrison = armyOf(town);
		out.builtToday = town.built > 0;
		out.tavernEmpty = town.hasBuilt(BuildingID::TAVERN) && cb.getAvailableHeroes(&town).empty();
	}

	for(const auto & [id, building] : town.getTown()->buildings)
	{
		if(vstd::contains(town.forbiddenBuildings, id))
			continue;
		const bool built = town.hasBuilt(id);
		if(!built && (building->mode == CBuilding::BUILD_SPECIAL || building->mode == CBuilding::BUILD_GRAIL || building->mode == CBuilding::BUILD_AUTO))
			continue;
		if(!built && held && neverBuilt(cb.canBuildStructure(&town, id)))
			continue;
		out.buildings.push_back(buildingOf(town, *building));
		out.buildings.back().lone = id == BuildingID::CAPITOL;
		out.buildings.back().market = id == BuildingID::MARKETPLACE;
	}

	if(held)
		for(int level = 1; level <= GameConstants::SPELL_LEVELS && level <= static_cast<int>(town.spells.size()); ++level)
		{
			const std::vector<SpellID> & offered = town.spells[level - 1];
			const int shown = std::min(town.spellsAtLevel(level, false), static_cast<int>(offered.size()));
			for(int i = 0; i < shown; ++i)
			{
				const CSpell * spell = offered[i].toSpell();
				if(spell)
					out.spells.push_back(sim::GuildSpell{spell->getJsonKey(), level, spell->isCombat(), spell->isAdventure()});
			}
		}

	if(held)
		for(const ArtifactID & id : warMachines())
			if(town.isWarMachineAvailable(id))
			{
				const CArtifact * art = id.toArtifact();
				const CCreature * creature = art->getWarMachine().toCreature();
				out.machines.push_back(sim::Machine{art->getJsonKey(), static_cast<int64_t>(art->getPrice()), static_cast<double>(creature->getAIValue())});
			}

	for(const auto & offer : town.creatures)
		out.waiting.push_back(static_cast<int>(offer.first));
	return out;
}

std::vector<int> stridesOf(const CGHeroInstance & hero)
{
	static const CSelector land = Selector::typeSubtype(BonusType::MOVEMENT, BonusCustomSubtype::heroMovementLand);
	const auto & table = hero.cb->getSettings().getValue(EGameSettings::HEROES_MOVEMENT_POINTS_LAND).Vector();
	const auto bonuses = hero.getBonuses(land);
	int shift = 0;
	if(!hero.Slots().empty())
	{
		const auto & first = hero.Slots().begin()->second;
		shift = first->getInitiative() - first->getCreature()->getBaseSpeed();
	}
	std::vector<int> out;
	for(int speed = 0; speed < static_cast<int>(table.size()); ++speed)
	{
		const int row = std::clamp(speed + shift, 0, static_cast<int>(table.size()) - 1);
		out.push_back(bonuses->valOfBonuses(Selector::days(0), static_cast<int>(table[row].Integer())));
	}
	return out;
}

sim::HeroSpec heroSpecOf(const CGHeroInstance & hero)
{
	sim::HeroSpec out;
	out.id = hero.id.getNum();
	const CGTownInstance * town = hero.getVisitedTown();
	out.tile = tileOf(town ? town->visitablePos() : hero.visitablePos());
	out.army = armyOf(hero);
	out.might = mightPerArmy(hero);
	out.gain = levelGainOf(hero);
	out.level = static_cast<int>(hero.level);
	out.experience = static_cast<int64_t>(hero.exp);
	out.points = static_cast<int>(hero.movementPointsRemaining());
	out.daily = hero.movementPointsLimit(true);
	out.strides = stridesOf(hero);
	out.mana = static_cast<int>(hero.mana);
	out.manaCap = static_cast<int>(hero.manaLimit());
	out.manaDaily = static_cast<int>(hero.manaRegain());
	out.book = hero.hasSpellbook();
	out.guildCap = hero.maxSpellLevel();
	out.castMight = castMightOf(hero);
	out.casts = castsOf(hero);
	out.faction = hero.getFactionID().getNum();
	out.garrisoned = hero.isGarrisoned();
	for(const auto & [slot, info] : hero.artifactsWorn)
		if(info.getArt() && !info.locked && slot != ArtifactPosition::SPELLBOOK && slot != ArtifactPosition::MACH1 && slot != ArtifactPosition::MACH2 && slot != ArtifactPosition::MACH3 && slot != ArtifactPosition::MACH4)
			++out.artifacts;
	for(const auto & info : hero.artifactsInBackpack)
		if(info.getArt() && !info.locked)
			++out.artifacts;
	for(const ArtifactID & id : warMachines())
		if(hero.hasArt(id))
			out.machines.push_back(id.toArtifact()->getJsonKey());
	if(out.book)
		for(const SpellID & id : hero.getSpellsInSpellbook())
		{
			const CSpell * spell = id.toSpell();
			out.spellTier = std::max(out.spellTier, static_cast<int>(spell->getLevel()));
			if(spell->isAdventure())
				out.spells.push_back(sim::KnownSpell{spell->getJsonKey().substr(spell->getJsonKey().find(':') + 1), static_cast<int>(hero.getSpellCost(spell)), static_cast<int>(hero.getSpellSchoolLevel(spell))});
		}
	return out;
}

double artifactMight(const CArtifact & artifact);

sim::Gift rewardGift(const Rewardable::Reward & reward, const CGHeroInstance * hero)
{
	sim::Gift gift;
	int points = 0;
	for(si32 primary : reward.primary)
		points += std::max(0, primary);
	for(const auto & skill : reward.secondary)
		points += std::max(0, skill.second);
	points += static_cast<int>(reward.spells.size());
	gift.might = std::pow(PointMight, points);
	for(const ArtifactID & artifact : reward.grantedArtifacts)
		gift.might *= artifactMight(*artifact.toArtifact());
	gift.experience = std::max(0, reward.heroExperience);
	if(reward.heroLevel > 0)
		gift.experience += hero ? static_cast<int64_t>(LIBRARY->heroh->reqExp(hero->level + reward.heroLevel) - LIBRARY->heroh->reqExp(hero->level)) : StoneExperience * reward.heroLevel;
	for(int index = 0; index < vanguard::ResCount; ++index)
		gift.once.amount[index] = std::max<int64_t>(0, reward.resources[index]);
	for(const auto & creature : reward.creatures)
		if(creature.getCreature())
			sim::join(gift.army, sim::Troop{creature.getId().getNum(), static_cast<int64_t>(creature.getCreature()->getAIValue()) * creature.getCount()});
	return gift;
}

double giftScale(const sim::Gift & gift)
{
	return std::log(gift.might) / std::log(PointMight) + static_cast<double>(gift.experience) / StoneExperience;
}

sim::Gift boostGift(const CGObjectInstance & object, const CGHeroInstance * hero)
{
	const auto * rewardable = dynamic_cast<const CRewardableObject *>(&object);
	if(!rewardable)
		return {};
	std::vector<ui32> offered = hero ? rewardable->getAvailableRewards(hero, Rewardable::EEventType::EVENT_FIRST_VISIT) : std::vector<ui32>{};
	if(!hero)
		for(ui32 index = 0; index < rewardable->configuration.info.size(); ++index)
			if(rewardable->configuration.info[index].visitType == Rewardable::EEventType::EVENT_FIRST_VISIT)
				offered.push_back(index);
	std::vector<sim::Gift> gifts;
	for(ui32 index : offered)
		gifts.push_back(rewardGift(rewardable->configuration.info[index].reward, hero));
	if(gifts.empty())
		return {};
	const Rewardable::ESelectMode mode = rewardable->configuration.selectMode;
	if(mode == Rewardable::SELECT_FIRST)
		return gifts.front();
	if(mode == Rewardable::SELECT_PLAYER)
		return *std::max_element(gifts.begin(), gifts.end(), [](const sim::Gift & left, const sim::Gift & right) { return giftScale(left) < giftScale(right); });
	sim::Gift out;
	const double share = mode == Rewardable::SELECT_ALL ? 1.0 : 1.0 / static_cast<double>(gifts.size());
	double logMight = 0.0;
	double experience = 0.0;
	std::array<double, vanguard::ResCount> once{};
	for(const sim::Gift & gift : gifts)
	{
		logMight += share * std::log(gift.might);
		experience += share * static_cast<double>(gift.experience);
		for(int index = 0; index < vanguard::ResCount; ++index)
			once[index] += share * static_cast<double>(gift.once.amount[index]);
		if(mode == Rewardable::SELECT_ALL)
			for(const sim::Troop & troop : gift.army.troops)
				if(troop.strength > 0)
					sim::join(out.army, troop);
	}
	out.might = std::exp(logMight);
	out.experience = static_cast<int64_t>(experience);
	for(int index = 0; index < vanguard::ResCount; ++index)
		out.once.amount[index] = static_cast<int64_t>(once[index]);
	return out;
}

double artifactMight(const CArtifact & artifact)
{
	int points = 0;
	for(const auto & bonus : artifact.getExportedBonusList())
	{
		switch(bonus->type)
		{
		case BonusType::PRIMARY_SKILL:
			points += (bonus->subtype == PrimarySkill::ATTACK || bonus->subtype == PrimarySkill::DEFENSE) ? bonus->val : std::max(0, bonus->val) / 2;
			break;
		case BonusType::MOVEMENT:
			points += bonus->val >= 600 ? 4 : (bonus->val >= 300 ? 2 : 1);
			break;
		case BonusType::FLYING_MOVEMENT:
			points += 6;
			break;
		case BonusType::WATER_WALKING:
			points += 3;
			break;
		case BonusType::SPELLS_OF_LEVEL:
			points += 4;
			break;
		case BonusType::STACKS_SPEED:
			points += std::max(0, bonus->val) * 3;
			break;
		case BonusType::STACK_HEALTH:
			points += std::max(0, bonus->val) * 2;
			break;
		case BonusType::MORALE:
		case BonusType::LUCK:
			points += std::max(0, bonus->val);
			break;
		case BonusType::NO_DISTANCE_PENALTY:
		case BonusType::NO_WALL_PENALTY:
		case BonusType::FREE_SHOOTING:
		case BonusType::BLOCK_ALL_MAGIC:
		case BonusType::MIND_IMMUNITY:
		case BonusType::SPELL_IMMUNITY:
			points += 3;
			break;
		default:
			break;
		}
	}
	return std::pow(PointMight, std::max(points, 1));
}

void readChest(const CRewardableObject & chest, sim::Gift & gift)
{
	bool gold = false;
	bool experience = false;
	for(const auto & info : chest.configuration.info)
	{
		if(info.visitType != Rewardable::EEventType::EVENT_FIRST_VISIT)
			continue;
		if(!gold && info.reward.resources[GameResID::GOLD] > 0)
		{
			gift.once = resourcesOf(info.reward.resources);
			gold = true;
		}
		if(!experience && info.reward.heroExperience > 0)
		{
			gift.experience = info.reward.heroExperience;
			experience = true;
		}
	}
	if(!gold)
		gift.once[vanguard::Res::Gold] = ChestGold;
	if(!experience)
		gift.experience = ChestExperience;
}

void readBank(const CRewardableObject & bank, sim::Gift & gift)
{
	std::array<double, vanguard::ResCount> resources{};
	double logMight = 0.0;
	double experience = 0.0;
	std::map<int, double> armyByKind;
	int count = 0;
	for(const auto & info : bank.configuration.info)
	{
		if(info.visitType != Rewardable::EEventType::EVENT_FIRST_VISIT)
			continue;
		++count;
		const vanguard::Resources res = resourcesOf(info.reward.resources);
		for(int i = 0; i < vanguard::ResCount; ++i)
			resources[i] += static_cast<double>(res.amount[i]);
		double entryMight = 1.0;
		for(const ArtifactID & artifact : info.reward.grantedArtifacts)
			entryMight *= artifactMight(*artifact.toArtifact());
		logMight += std::log(entryMight);
		experience += static_cast<double>(std::max(0, info.reward.heroExperience));
		for(const auto & creature : info.reward.creatures)
			if(creature.getCreature())
				armyByKind[creature.getId().getNum()] += static_cast<double>(creature.getCreature()->getAIValue()) * creature.getCount();
	}
	if(count <= 0)
		return;
	const double share = 1.0 / static_cast<double>(count);
	for(int i = 0; i < vanguard::ResCount; ++i)
		gift.once.amount[i] = static_cast<int64_t>(resources[i] * share);
	gift.might = std::exp(logMight * share);
	gift.experience = static_cast<int64_t>(experience * share);
	for(const auto & [kind, strength] : armyByKind)
	{
		const int64_t avg = static_cast<int64_t>(strength * share);
		if(avg > 0)
			sim::join(gift.army, sim::Troop{kind, avg});
	}
}

bool goodGeneralSkill(SecondarySkill skill)
{
	switch(skill)
	{
	case SecondarySkill::EARTH_MAGIC:
	case SecondarySkill::LOGISTICS:
	case SecondarySkill::WISDOM:
	case SecondarySkill::AIR_MAGIC:
	case SecondarySkill::OFFENCE:
	case SecondarySkill::ARMORER:
	case SecondarySkill::INTELLIGENCE:
	case SecondarySkill::WATER_MAGIC:
	case SecondarySkill::FIRE_MAGIC:
	case SecondarySkill::DIPLOMACY:
	case SecondarySkill::PATHFINDING:
	case SecondarySkill::TACTICS:
	case SecondarySkill::ARCHERY:
	case SecondarySkill::NECROMANCY:
	case SecondarySkill::SORCERY:
		return true;
	default:
		return false;
	}
}

struct Reader
{
	CCallback & cb;
	PlayerColor player;
	const Foes & foes;
	VcmiGame & game;
	const std::vector<const CGHeroInstance *> & heroes;

	sim::PlaceSpec place(const CGObjectInstance & object, bool seen) const
	{
		sim::PlaceSpec out = fresh(object, seen);
		const auto * rewardable = dynamic_cast<const CRewardableObject *>(&object);
		if(!rewardable)
			return out;
		if(object.ID != Obj::WITCH_HUT)
			out.spent = rewardable->wasVisited(player);
		if(out.spent)
			return out;
		for(const CGHeroInstance * hero : heroes)
			if(rewardable->wasVisited(hero) || (object.ID == Obj::LIBRARY_OF_ENLIGHTENMENT && hero->level < 10 - 2 * hero->getSecSkillLevel(SecondarySkill::DIPLOMACY)))
				out.usedBy.push_back(hero->id.getNum());
		return out;
	}

	sim::PlaceSpec fresh(const CGObjectInstance & object, bool seen) const
	{
		sim::PlaceSpec out;
		out.id = object.id.getNum();
		out.tile = tileOf(object.visitablePos());
		out.seen = seen;
		out.kind = "other";

		const PlayerColor owner = object.getOwner();
		if(owner == player)
			out.owner = vanguard::Owner::Us;
		else if(owner.isValidPlayer())
		{
			out.owner = vanguard::Owner::Other;
			out.player = owner.getNum();
		}

		if(object.ID == Obj::MONSTER)
		{
			const auto & monster = dynamic_cast<const CGCreature &>(object);
			out.kind = "monster";
			out.zone = true;
			out.guard = foes.strength(monster);
			out.guardExperience = experienceOf(monster);
			return out;
		}

		if(object.ID == Obj::GARRISON || object.ID == Obj::GARRISON2)
		{
			if(owner != player)
			{
				if(const auto * armed = dynamic_cast<const CArmedInstance *>(&object); armed && armed->getArmyStrength() > 0)
				{
					out.kind = "monster";
					out.zone = true;
					out.guard = static_cast<int64_t>(armed->getArmyStrength());
					out.guardExperience = experienceOf(*armed);
					return out;
				}
			}
			out.kind.clear();
			return out;
		}

		if(object.ID == Obj::HERO)
		{
			const auto & rival = dynamic_cast<const CGHeroInstance &>(object);
			out.kind = "rival";
			out.guard = foes.force(rival);
			out.guardExperience = experienceOf(rival);
			out.gift.might = std::max(1.0, mightPerArmy(rival));
			out.reach = rival.movementPointsLimit(true);
			return out;
		}

		if(object.ID == Obj::MAGIC_WELL || object.ID == Obj::MAGIC_SPRING)
		{
			out.kind = "well";
			out.renewal = sim::Renewal::Never;
			return out;
		}

		if(object.ID == Obj::WITCH_HUT)
		{
			const auto * rewardable = dynamic_cast<const CRewardableObject *>(&object);
			bool revealed = rewardable && (rewardable->wasScouted(player) || rewardable->wasVisited(player));
			if(rewardable && !revealed)
				for(const CGHeroInstance * hero : heroes)
					revealed = revealed || rewardable->wasVisited(hero);
			if(!revealed)
			{
				out.kind = "witch";
				out.renewal = sim::Renewal::PerHero;
				return out;
			}
			bool good = false;
			if(rewardable)
				for(const auto & info : rewardable->configuration.info)
					for(const auto & [skill, level] : info.reward.secondary)
						if(goodGeneralSkill(skill))
							good = true;
			if(good)
			{
				out.kind = "boost";
				out.renewal = sim::Renewal::PerHero;
				out.gift = boostGift(object, heroes.empty() ? nullptr : heroes.front());
				for(const CGHeroInstance * hero : heroes)
				{
					const int heroId = hero->id.getNum();
					if(!hero->canLearnSkill() && std::find(out.usedBy.begin(), out.usedBy.end(), heroId) == out.usedBy.end())
						out.usedBy.push_back(heroId);
				}
			}
			return out;
		}

		if(object.ID == Obj::BLACK_MARKET)
			if(const auto * market = dynamic_cast<const IMarket *>(&object))
			{
				out.kind = "merchant";
				for(const auto & item : market->availableItemsIds(EMarketMode::RESOURCE_ARTIFACT))
				{
					if(!item.hasValue())
						continue;
					const CArtifact * art = ArtifactID(item.getNum()).toArtifact();
					int gold = 0;
					int got = 0;
					if(art && market->getOffer(GameResID(EGameResID::GOLD), item.getNum(), gold, got, EMarketMode::RESOURCE_ARTIFACT))
						out.offers.push_back(sim::Offer{art->getJsonKey(), gold, artifactMight(*art)});
				}
				return out;
			}

		if(object.ID != Obj::TOWN)
		{
			if(const auto dwelling = game.dwellingOf(&object))
			{
				const auto & source = dynamic_cast<const CGDwelling &>(object);
				const bool flags = object.ID != Obj::WAR_MACHINE_FACTORY && object.ID != Obj::REFUGEE_CAMP;
				out.kind = flags ? "dwelling" : "seller";
				out.owner = dwelling->owner;
				out.renewal = sim::Renewal::Weekly;
				out.guard = dwelling->ownGuard;
				for(const vanguard::RecruitOption & option : dwelling->recruits)
				{
					sim::Units units;
					units.available = option.available;
					units.unitStrength = option.unitStrength;
					units.unitCost = option.unitCost;
					const CCreature * creature = source.creatures[option.level].second.back().toCreature();
					units.growth = creature ? creature->getGrowth() : 0;
					units.kind = creature ? creature->getId().getNum() : sim::NoKind;
					out.gift.units.push_back(units);
				}
				return out;
			}
		}

		if(const auto prize = game.prizeOf(&object))
		{
			out.owner = prize->owner;
			out.guard = prize->ownGuard;
			const auto * guarded = dynamic_cast<const CArmedInstance *>(&object);
			if(guarded && out.guard > 0)
				out.guardExperience = experienceOf(*guarded);

			switch(prize->kind)
			{
			case vanguard::PrizeKind::Pile:
				out.kind = "pile";
				out.gift.once = prize->once;
				break;
			case vanguard::PrizeKind::Mine:
				out.kind = "mine";
				out.renewal = sim::Renewal::Owned;
				out.gift.daily = prize->daily;
				break;
			case vanguard::PrizeKind::Artifact:
				out.kind = "artifact";
				if(const auto * item = dynamic_cast<const CGArtifact *>(&object); item && item->getArtifactType().hasValue())
					out.gift.might = artifactMight(*item->getArtifactType().toArtifact());
				break;
			case vanguard::PrizeKind::Boost:
			{
				out.kind = "boost";
				out.renewal = sim::Renewal::PerHero;
				const CGHeroInstance * sample = heroes.empty() ? nullptr : heroes.front();
				if(object.ID == Obj::LIBRARY_OF_ENLIGHTENMENT)
					for(const CGHeroInstance * hero : heroes)
						if(!sample || hero->level > sample->level)
							sample = hero;
				out.gift = boostGift(object, sample);
				break;
			}
			case vanguard::PrizeKind::Town:
				out.kind = "town";
				out.renewal = sim::Renewal::Owned;
				out.gift.daily = resourcesOf(dynamic_cast<const CGTownInstance &>(object).dailyIncome());
				break;
			case vanguard::PrizeKind::Hero:
				break;
			case vanguard::PrizeKind::Treasure:
				out.kind = "chest";
				out.gift.once = prize->once;
				if(object.ID == Obj::TREASURE_CHEST)
				{
					out.gift.either = true;
					if(const auto * chest = dynamic_cast<const CRewardableObject *>(&object))
						readChest(*chest, out.gift);
					else
					{
						out.gift.once[vanguard::Res::Gold] = ChestGold;
						out.gift.experience = ChestExperience;
					}
				}
				else if(object.ID != Obj::CAMPFIRE)
					out.renewal = sim::Renewal::Weekly;
				break;
			}
			return out;
		}

		if(const auto * bank = dynamic_cast<const CRewardableObject *>(&object))
		{
			if(!bank->Slots().empty())
			{
				out.kind = "bank";
				out.guard = foes.strength(*bank);
				out.guardExperience = experienceOf(*bank);
				readBank(*bank, out.gift);
			}
		}
		return out;
	}
};

}

sim::Start survey(CCallback & cb, PlayerColor player, const Foes & foes, bool pastFog, const std::vector<WorldViewPing> & worldViewPings)
{
	Busy busy;
	Handover handover;
	VcmiGame game(cb, player, busy, foes, handover, [](ObjectInstanceID)
	{
		return false;
	});

	const IGameInfoCallback & info = cb;
	const CMap & map = info.gameState().getMap();
	const int3 size = cb.getMapSize();

	sim::Start start;
	start.day = cb.getDate(Date::DAY);
	start.seat = player.getNum();
	start.purse = resourcesOf(cb.getResourceAmount());

	const std::vector<const CGHeroInstance *> heroes = cb.getHeroesInfo();
	const std::vector<const CGTownInstance *> towns = cb.getTownsInfo();

	start.rules.sight = heroes.empty() ? 5 : heroes.front()->getSightRadius();
	for(int level = 1; level <= LevelCount; ++level)
		start.rules.levels.push_back(static_cast<int64_t>(LIBRARY->heroh->reqExp(level)));
	start.rules.hireCost[vanguard::Res::Gold] = GameConstants::HERO_GOLD_COST;
	start.rules.heroCap = cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP);
	start.rules.guardGrowth = static_cast<int>(cb.getSettings().getInteger(EGameSettings::CREATURES_WEEKLY_GROWTH_PERCENT));
	int aliveRivals = 0;
	for(int p = 0; p < PlayerColor::PLAYER_LIMIT_I; ++p)
	{
		const PlayerColor other(p);
		if(other != player && cb.getPlayerStatus(other, false) == EPlayerStatus::INGAME && !game.allied(other))
			++aliveRivals;
	}
	start.rules.aliveRivals = std::max(1, aliveRivals);
	start.rules.sale = game.salePrices();
	start.rules.price = game.buyPrices();
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature)
			continue;
		const size_t kind = static_cast<size_t>(creature->getId().getNum());
		start.rules.heads.resize(std::max(start.rules.heads.size(), kind + 1), 0);
		start.rules.heads[kind] = creature->getAIValue();
		start.rules.speeds.resize(start.rules.heads.size(), 0);
		start.rules.speeds[kind] = creature->getBaseSpeed();
		start.rules.alignments.resize(start.rules.heads.size(), 0);
		const int factionCode = std::max(-1, creature->getFactionID().getNum());
		const int undeadBit = creature->hasBonusOfType(BonusType::UNDEAD) ? 1 : 0;
		start.rules.alignments[kind] = static_cast<int64_t>((factionCode + 2) * 2 + undeadBit);
	}
	if(!towns.empty())
	{
		for(const CGHeroInstance * hire : cb.getAvailableHeroes(towns.front()))
		{
			const int64_t army = static_cast<int64_t>(hire->getArmyStrength());
			start.rules.tavern.push_back(armyOf(*hire));
			if(army <= start.rules.hireArmy)
				continue;
			start.rules.hireArmy = army;
			if(!hire->Slots().empty())
				start.rules.hireToken = hire->Slots().begin()->second->getType()->getAIValue();
			start.rules.hireMight = mightPerArmy(*hire);
			start.rules.hireGain = levelGainOf(*hire);
			start.rules.hireDaily = hire->movementPointsLimit(true);
			start.rules.hireStrides = stridesOf(*hire);
		}
	}

	auto shut = [player](const CGObjectInstance & object)
	{
		return (object.ID == Obj::BORDER_GATE || object.ID == Obj::BORDERGUARD || object.ID == Obj::QUEST_GUARD) && !object.passableFor(player);
	};
	auto closed = [&cb, &shut](const TerrainTile & tile)
	{
		for(const ObjectInstanceID id : tile.visitableObjects)
		{
			const CGObjectInstance * object = cb.getObjInstance(id);
			if(object && shut(*object))
				return true;
		}
		return false;
	};

	sim::Ground & ground = start.ground;
	ground.size = tileOf(size);
	const size_t tiles = static_cast<size_t>(size.x) * size.y * size.z;
	ground.step.assign(tiles, 0);
	ground.road.assign(tiles, 0);
	ground.seen.assign(tiles, 0);
	ground.sides.assign(tiles, sim::EverySide);
	for(int z = 0; z < size.z; ++z)
	{
		for(int y = 0; y < size.y; ++y)
		{
			for(int x = 0; x < size.x; ++x)
			{
				const int3 pos(x, y, z);
				const size_t index = ground.index(tileOf(pos));
				const bool seen = cb.isVisibleFor(pos, player);
				ground.seen[index] = seen ? 1 : 0;
				if(!seen && !pastFog)
					continue;

				const TerrainTile & tile = map.getTile(pos);
				const TerrainType * terrain = tile.getTerrain();
				if(!terrain->isPassable() || (tile.blocked() && !tile.visitable()) || closed(tile))
					continue;
				if(terrain->isWater())
				{
					if(ground.water.empty())
						ground.water.assign(tiles, 0);
					ground.water[index] = 1;
				}
				ground.step[index] = static_cast<uint16_t>(terrain->moveCost);
				if(tile.hasRoad())
					ground.road[index] = tile.getRoad()->movementCost;
				if(!tile.visitable())
					continue;
				uint8_t sides = 0;
				for(int dy = -1; dy <= 1; ++dy)
					for(int dx = -1; dx <= 1; ++dx)
						if((dx != 0 || dy != 0) && map.checkForVisitableDir(pos + int3(dx, dy, 0), &tile, pos))
							sides |= sim::sideBit(dx, dy);
				ground.sides[index] = sides;
			}
		}
	}

	for(const auto & instance : map.objects)
		if(instance && instance->ID == Obj::BOAT && instance->getOwner() == player)
			++start.rules.boats;

	const Reader reader{cb, player, foes, game, heroes};
	std::vector<sim::PlaceSpec> rivals;
	std::vector<sim::TownSpec> outposts;
	for(const auto & instance : map.objects)
	{
		const CGObjectInstance * object = instance.get();
		if(!object || !object->isVisitable() || shut(*object))
			continue;
		if(object->getOwner() == player && (object->ID == Obj::TOWN || object->ID == Obj::HERO))
			continue;
		if(game.allied(object->getOwner()))
			continue;

		const int3 at = object->visitablePos();
		if(!map.isInTheMap(at))
			continue;
		const bool seen = ground.seen[ground.index(tileOf(at))] != 0;
		if(object->ID == Obj::SUBTERRANEAN_GATE || object->ID == Obj::MONOLITH_TWO_WAY
			|| object->ID == Obj::MONOLITH_ONE_WAY_ENTRANCE || object->ID == Obj::MONOLITH_ONE_WAY_EXIT)
		{
			if(!seen && !pastFog)
				continue;
			const auto * tp = dynamic_cast<const CGTeleport *>(object);
			if(!tp || object->ID == Obj::MONOLITH_ONE_WAY_EXIT)
				continue;
			const bool twoWay = object->ID != Obj::MONOLITH_ONE_WAY_ENTRANCE
				&& cb.isTeleportChannelBidirectional(tp->channel, player);
			int linkedExits = 0;
			int unseenExits = 0;
			for(const ObjectInstanceID exitId : cb.getTeleportChannelExits(tp->channel, player))
			{
				if(exitId == object->id)
					continue;
				const CGObjectInstance * exitObj = cb.getObjInstance(exitId);
				if(!exitObj)
				{
					++unseenExits;
					continue;
				}
				const int3 exitAt = exitObj->visitablePos();
				if(!map.isInTheMap(exitAt))
					continue;
				if(!pastFog && ground.seen[ground.index(tileOf(exitAt))] == 0)
				{
					++unseenExits;
					continue;
				}
				++linkedExits;
				ground.portals.push_back(sim::PortalLink{tileOf(at), tileOf(exitAt), !twoWay, 100});
			}
			if((unseenExits > 0 || linkedExits == 0) && seen && cb.isTeleportEntrancePassable(tp, player))
			{
				sim::PlaceSpec spec;
				spec.id = object->id.getNum();
				spec.tile = tileOf(at);
				spec.kind = object->ID == Obj::MONOLITH_ONE_WAY_ENTRANCE ? "oneway" : "portal";
				spec.renewal = sim::Renewal::PerHero;
				start.places.push_back(std::move(spec));
			}
			continue;
		}
		if(object->ID == Obj::HERO)
		{
			const auto & hero = dynamic_cast<const CGHeroInstance &>(*object);
			if(seen && roams(hero))
				rivals.push_back(reader.place(*object, true));
			else if(seen && !hero.inBoat() && (hero.getVisitedTown() || hero.isGarrisoned()))
			{
				sim::PlaceSpec inside = reader.place(*object, true);
				inside.inside = true;
				rivals.push_back(std::move(inside));
			}
			continue;
		}
		if(!seen && !pastFog)
			continue;
		sim::PlaceSpec place = reader.place(*object, seen);
		if(!place.kind.empty())
			start.places.push_back(std::move(place));
		if(seen && object->ID == Obj::TOWN)
			outposts.push_back(townSpecOf(cb, dynamic_cast<const CGTownInstance &>(*object), false));
	}
	start.places.insert(start.places.end(), rivals.begin(), rivals.end());

	for(const CGHeroInstance * hero : heroes)
		start.heroes.push_back(heroSpecOf(*hero));
	for(const CGTownInstance * town : towns)
		start.towns.push_back(townSpecOf(cb, *town, true));
	start.towns.insert(start.towns.end(), outposts.begin(), outposts.end());

	for(const WorldViewPing & ping : worldViewPings)
	{
		if(!map.isInTheMap(ping.pos))
			continue;
		const vanguard::Tile tile = tileOf(ping.pos);
		if(ground.seen[ground.index(tile)] != 0)
			continue;
		if(ping.owner == player || (ping.owner.isValidPlayer() && game.allied(ping.owner)))
			continue;
		const int age = std::max(0, start.day - ping.day);
		if(age > 7)
			continue;
		std::string kind;
		if(ping.id == Obj::TOWN && ping.owner.isValidPlayer())
			kind = "town";
		else if(ping.id == Obj::HERO && ping.owner.isValidPlayer())
			kind = "rival";
		else if(ping.id == Obj::MINE || ping.id == Obj::ABANDONED_MINE)
			kind = "mine";
		if(kind.empty())
			continue;
		start.fogPins.push_back(sim::FogPin{tile, std::move(kind), age});
	}
	return start;
}
