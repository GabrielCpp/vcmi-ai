#include "vanguard/bridge/stage.h"

#include "vanguard/regroup.h"
#include "vanguard/sim/morning.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace vanguard::sim
{

Stage::Stage(const Rulebook & rulebook, Position & position)
	: rulebook(rulebook)
	, atlas(rulebook.atlas())
	, position(position)
{
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		const auto found = nodes.find(info.tile);
		if(found == nodes.end() || atlas.node(found->second).kind == NodeKind::Lookout)
			nodes[info.tile] = node;
	}
}

Tile Stage::mapSize() const
{
	return {};
}

TileView Stage::tile(Tile) const
{
	return {};
}

int Stage::day() const
{
	return position.day;
}

Resources Stage::purse() const
{
	return position.purse;
}

Resources Stage::salePrices() const
{
	return atlas.start().rules.sale;
}

std::vector<Hero> Stage::heroes() const
{
	const std::vector<int> ids = heroIds(atlas.start(), position);
	std::vector<Hero> band;
	for(size_t i = 0; i < position.captains.size(); ++i)
	{
		const Captain & captain = position.captains[i];
		if(!captain.alive || captain.at == NoNode)
			continue;
		Hero hero;
		hero.id = ids[i];
		hero.tile = atlas.node(captain.at).tile;
		hero.strength = std::llround(captain.force());
		hero.movePoints = captain.points;
		band.push_back(hero);
	}
	return band;
}

std::vector<Town> Stage::towns() const
{
	std::vector<Town> estates;
	const Start & start = atlas.start();
	for(size_t seat = 0; seat < start.towns.size() && seat < position.seats.size(); ++seat)
	{
		if(!rulebook.holds(position, static_cast<int>(seat)))
			continue;
		Town town;
		town.id = start.towns[seat].id;
		town.tile = atlas.node(atlas.seatNode(static_cast<int>(seat))).tile;
		if(!refitted.contains(static_cast<int>(seat)))
		{
			Position trial = position;
			for(int kind : rulebook.refit(trial, static_cast<int>(seat), 0))
				town.upgrades.push_back(UpgradeOption{NoObject, kind, 1, {}, 0, kind});
		}
		estates.push_back(std::move(town));
	}
	return estates;
}

std::vector<Prize> Stage::prizes() const
{
	return {};
}

std::vector<Guard> Stage::guards() const
{
	std::vector<Guard> standing;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const PlaceSpec * place = atlas.place(node);
		if(!place || place->guard <= 0 || !place->zone || place->reach > 0)
			continue;
		if(!(position.marks[node] & Known) || (position.marks[node] & Fallen))
			continue;
		standing.push_back(Guard{place->id, place->tile, rulebook.guardAt(position, node)});
	}
	return standing;
}

std::vector<Dwelling> Stage::dwellings() const
{
	return {};
}

std::optional<double> Stage::daysTo(ObjectId hero, Tile to) const
{
	const int captain = captainOf(hero);
	const Node node = nodeFor(to);
	if(captain < 0 || node == NoNode)
		return std::nullopt;
	const int cost = pathCost(captain, node);
	if(cost < 0)
		return std::nullopt;
	const Captain & walker = position.captains[captain];
	if(cost <= walker.points)
		return 0.0;
	return 1.0 + static_cast<double>(cost - walker.points) / std::max(1, walker.daily);
}

std::optional<Tile> Stage::turnEndTile(ObjectId hero, Tile to) const
{
	const int captain = captainOf(hero);
	const Node node = nodeFor(to);
	if(captain < 0 || node == NoNode)
		return std::nullopt;
	const Captain & walker = position.captains[captain];
	Node at = walker.at;
	int left = walker.points;
	for(int hops = 0; at != node && hops < atlas.size(); ++hops)
	{
		const Node hop = atlas.next(at, node);
		const Way * way = hop == NoNode ? nullptr : atlas.way(at, hop);
		if(!way)
			return std::nullopt;
		const int price = rulebook.cost(walker, *way);
		const int need = (at == walker.at && walker.to == hop) ? std::max(0, price - walker.gone) : price;
		if(left < need)
			return atlas.node(at).tile;
		left -= need;
		at = hop;
	}
	return at == node ? std::optional<Tile>(atlas.node(at).tile) : std::nullopt;
}

MoveResult Stage::moveToward(ObjectId hero, Tile to)
{
	const int captain = captainOf(hero);
	const Node node = nodeFor(to);
	if(captain < 0)
		return MoveResult::HeroLost;
	if(node == NoNode)
		return MoveResult::Stuck;
	return walk(captain, node);
}

bool Stage::build(ObjectId town, int building)
{
	const int seat = seatOf(town);
	const int index = seat < 0 ? -1 : atlas.buildingIndex(seat, building);
	return index >= 0 && rulebook.build(position, seat, index);
}

int Stage::recruit(ObjectId town, int level, int count)
{
	const int seat = seatOf(town);
	return seat < 0 ? 0 : static_cast<int>(rulebook.enlist(position, seat, level, count));
}

int Stage::upgrade(ObjectId town, ObjectId, int)
{
	const int seat = seatOf(town);
	if(seat < 0 || !refitted.insert(seat).second)
		return 0;
	return rulebook.refit(position, seat, 0).empty() ? 0 : 1;
}

bool Stage::hire(ObjectId town)
{
	const int seat = seatOf(town);
	return seat >= 0 && rulebook.hire(position, seat);
}

bool Stage::sell(Res resource, int64_t amount)
{
	const int index = static_cast<int>(resource);
	const int64_t price = atlas.start().rules.sale.amount[index];
	if(resource == Res::Gold || amount <= 0 || price <= 0 || position.purse.amount[index] < amount)
		return false;
	position.purse.amount[index] -= amount;
	position.purse.amount[static_cast<int>(Res::Gold)] += amount * price;
	position.tally.soldGold += amount * price;
	return true;
}

bool Stage::buy(Res resource, int64_t amount)
{
	return rulebook.buy(position, resource, amount);
}

bool Stage::takeGarrison(ObjectId hero, ObjectId town)
{
	const int captain = captainOf(hero);
	const int seat = seatOf(town);
	return captain >= 0 && seat >= 0 && rulebook.seatUnder(position, captain) == seat && rulebook.muster(position, captain);
}

bool Stage::leaveGarrison(ObjectId hero, ObjectId town)
{
	const int captain = captainOf(hero);
	const int seat = seatOf(town);
	return captain >= 0 && seat >= 0 && rulebook.seatUnder(position, captain) == seat && rulebook.leave(position, captain);
}

bool Stage::setGarrisoned(ObjectId hero, ObjectId town, bool inside)
{
	const int captain = captainOf(hero);
	const int seat = seatOf(town);
	if(captain < 0 || seat < 0 || rulebook.seatUnder(position, captain) != seat)
		return false;
	if(inside)
	{
		for(size_t i = 0; i < position.captains.size(); ++i)
			if(static_cast<int>(i) != captain && position.captains[i].alive && position.captains[i].garrisoned && rulebook.seatUnder(position, static_cast<int>(i)) == seat)
			{
				position.captains[i].garrisoned = false;
				position.captains[captain].garrisoned = true;
				return true;
			}
		rulebook.muster(position, captain);
		position.captains[captain].garrisoned = true;
		return true;
	}
	position.captains[captain].garrisoned = false;
	return true;
}

bool Stage::fitExpedition(ObjectId hero, ObjectId town, int minSpeed, int primaryFaction, bool fullMobilize)
{
	const int captain = captainOf(hero);
	const int seat = seatOf(town);
	if(captain < 0 || seat < 0 || rulebook.seatUnder(position, captain) != seat)
		return false;
	position.captains[captain].garrisoned = false;
	int vaultCap = -1;
	for(size_t i = 0; i < position.captains.size(); ++i)
		if(static_cast<int>(i) != captain && position.captains[i].alive && position.captains[i].garrisoned && rulebook.seatUnder(position, static_cast<int>(i)) == seat)
		{
			vaultCap = static_cast<int>(i);
			break;
		}

	const Rules & rules = atlas.start().rules;
	const auto headOf = [&](int kind) -> int64_t
	{
		if(kind >= 0 && static_cast<size_t>(kind) < rules.heads.size() && rules.heads[kind] > 0)
			return rules.heads[kind];
		return 100;
	};
	const auto toStacks = [&](const Army & army)
	{
		std::vector<Stack> out;
		for(size_t s = 0; s < army.troops.size(); ++s)
			if(army.troops[s].strength > 0)
			{
				const int64_t head = headOf(army.troops[s].kind);
				out.push_back(Stack{static_cast<int>(s), army.troops[s].kind, std::max<int64_t>(1, army.troops[s].strength / head), head});
			}
		return out;
	};

	Army & heroArmy = position.captains[captain].army;
	Army & upperArmy = vaultCap >= 0 ? position.captains[vaultCap].army : position.seats[seat].garrison;

	if(vaultCap < 0)
		rulebook.muster(position, captain);
	else
	{
		int keepSlot = NoSlot;
		int64_t weakest = std::numeric_limits<int64_t>::max();
		for(size_t s = 0; s < upperArmy.troops.size(); ++s)
			if(upperArmy.troops[s].strength > 0 && upperArmy.troops[s].strength < weakest)
			{
				weakest = upperArmy.troops[s].strength;
				keepSlot = static_cast<int>(s);
			}
		const std::vector<Shift> pull = vanguard::regroup(toStacks(upperArmy), toStacks(heroArmy), static_cast<int>(ArmySlots), keepSlot);
		for(const Shift & shift : pull)
		{
			const int64_t head = headOf(upperArmy.troops[shift.from].kind);
			const int64_t moved = std::min(upperArmy.troops[shift.from].strength, shift.count * head);
			if(shift.swap)
			{
				std::swap(upperArmy.troops[shift.from], heroArmy.troops[shift.to]);
			}
			else
			{
				heroArmy.troops[shift.to].kind = upperArmy.troops[shift.from].kind;
				heroArmy.troops[shift.to].strength += moved;
				upperArmy.troops[shift.from].strength -= moved;
				if(upperArmy.troops[shift.from].strength <= 0)
					upperArmy.troops[shift.from] = Troop{};
			}
		}
	}

	if(fullMobilize)
		return true;

	const auto toKit = [&](const Army & army)
	{
		std::vector<KitStack> out;
		for(size_t s = 0; s < army.troops.size(); ++s)
		{
			const Troop & t = army.troops[s];
			if(t.strength <= 0)
				continue;
			const int64_t head = headOf(t.kind);
			const int speed = (t.kind >= 0 && static_cast<size_t>(t.kind) < rules.speeds.size()) ? static_cast<int>(rules.speeds[t.kind]) : 0;
			const int64_t align = (t.kind >= 0 && static_cast<size_t>(t.kind) < rules.alignments.size()) ? rules.alignments[t.kind] : 0;
			const int faction = align > 0 ? static_cast<int>(align / 2) - 2 : -1;
			const bool undead = align > 0 && ((align & 1) != 0);
			out.push_back(KitStack{static_cast<int>(s), t.kind, std::max<int64_t>(1, t.strength / head), head, speed, faction, undead});
		}
		return out;
	};

	const std::vector<Shift> peel = expeditionPeel(toKit(heroArmy), toKit(upperArmy), static_cast<int>(ArmySlots), minSpeed, primaryFaction);
	for(const Shift & shift : peel)
	{
		const Troop moved = heroArmy.troops[shift.from];
		if(moved.strength <= 0)
			continue;
		upperArmy.troops[shift.to].kind = moved.kind;
		upperArmy.troops[shift.to].strength += moved.strength;
		heroArmy.troops[shift.from] = Troop{};
	}

	const auto compact = [](Army & army)
	{
		Army clean;
		size_t out = 0;
		for(const Troop & t : army.troops)
			if(t.strength > 0 && out < clean.troops.size())
				clean.troops[out++] = t;
		army = clean;
	};
	compact(heroArmy);
	compact(upperArmy);
	return true;
}

MoveResult Stage::carry(ObjectId hero, ObjectId to)
{
	const int captain = captainOf(hero);
	const int chief = captainOf(to);
	if(captain < 0)
		return MoveResult::HeroLost;
	if(chief < 0 || chief == captain)
		return MoveResult::Stuck;
	position.captains[captain].with = chief;
	if(rulebook.deliver(position, captain))
		return MoveResult::Arrived;
	if(!rulebook.carry(position, captain, chief))
		return MoveResult::Stuck;
	while(rulebook.march(position, captain))
		if(!position.captains[captain].alive || position.captains[captain].to == NoNode)
			break;
	const Captain & walker = position.captains[captain];
	if(!walker.alive)
		return MoveResult::HeroLost;
	if(walker.at == position.captains[chief].at && rulebook.deliver(position, captain))
		return MoveResult::Arrived;
	return walker.points <= 0 ? MoveResult::OnTheWay : MoveResult::Stuck;
}

bool Stage::buySpellbook(ObjectId hero)
{
	const int captain = captainOf(hero);
	return captain >= 0 && rulebook.bindBook(position, captain);
}

bool Stage::buyWarMachine(ObjectId hero, const std::string & machine)
{
	const int captain = captainOf(hero);
	const int seat = captain < 0 ? -1 : rulebook.seatUnder(position, captain);
	if(seat < 0)
		return false;
	const std::vector<Machine> & machines = atlas.start().towns[seat].machines;
	const auto found = std::find_if(machines.begin(), machines.end(), [&](const Machine & each) { return each.key == machine; });
	return found != machines.end() && rulebook.forge(position, captain, seat, static_cast<int>(found - machines.begin()));
}

bool Stage::buyArtifact(ObjectId hero, ObjectId market, const std::string & artifact)
{
	const int captain = captainOf(hero);
	const std::vector<PlaceSpec> & places = atlas.start().places;
	const auto place = std::find_if(places.begin(), places.end(), [&](const PlaceSpec & each) { return each.id == market; });
	if(captain < 0 || place == places.end())
		return false;
	const auto offer = std::find_if(place->offers.begin(), place->offers.end(), [&](const Offer & each) { return each.key == artifact; });
	return offer != place->offers.end() && rulebook.shop(position, captain, static_cast<int>(place - places.begin()), static_cast<int>(offer - place->offers.begin()));
}

bool Stage::cast(ObjectId hero, const std::string & spell, Tile target)
{
	const int captain = captainOf(hero);
	if(captain < 0)
		return false;
	if(spell == "viewAir" || spell == "viewEarth" || spell == "visions")
		return rulebook.scoutSpell(position, captain, spell);
	if(spell == "townPortal")
	{
		const Start & start = atlas.start();
		for(size_t seat = 0; seat < start.towns.size(); ++seat)
			if(atlas.node(atlas.seatNode(static_cast<int>(seat))).tile == target)
				return rulebook.portal(position, captain, static_cast<int>(seat));
		return false;
	}
	if(spell == "dimensionDoor")
	{
		const auto found = nodes.find(target);
		return found != nodes.end() && rulebook.door(position, captain, found->second);
	}
	if(spell == "fly")
		return rulebook.fly(position, captain);
	if(spell == "waterWalk")
		return rulebook.waterWalk(position, captain);
	if(spell == "summonBoat")
		return rulebook.boat(position, captain);
	return false;
}

int Stage::unseenFights() const
{
	return unseen;
}

void Stage::endDay()
{
	refitted.clear();
}

int Stage::captainOf(ObjectId hero) const
{
	const std::vector<int> ids = heroIds(atlas.start(), position);
	for(size_t i = 0; i < ids.size(); ++i)
		if(ids[i] == hero && position.captains[i].alive && position.captains[i].at != NoNode)
			return static_cast<int>(i);
	return -1;
}

int Stage::seatOf(ObjectId town) const
{
	const Start & start = atlas.start();
	for(size_t seat = 0; seat < start.towns.size(); ++seat)
		if(start.towns[seat].id == town)
			return static_cast<int>(seat);
	return -1;
}

Node Stage::nodeFor(Tile at) const
{
	const auto open = [&](Node node)
	{
		const NodeInfo & info = atlas.node(node);
		return info.kind != NodeKind::Camp && ((position.marks[node] & Known) || info.kind == NodeKind::Lookout);
	};
	if(const auto found = nodes.find(at); found != nodes.end() && open(found->second))
		return found->second;
	Node best = NoNode;
	int bestDistance = std::numeric_limits<int>::max();
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const Tile & tile = atlas.node(node).tile;
		if(tile.z != at.z || !open(node))
			continue;
		const int distance = std::max(std::abs(tile.x - at.x), std::abs(tile.y - at.y));
		if(distance < bestDistance)
		{
			bestDistance = distance;
			best = node;
		}
	}
	return best;
}

int Stage::pathCost(int captain, Node to) const
{
	const Captain & walker = position.captains[captain];
	Node at = walker.at;
	int cost = 0;
	for(int hops = 0; at != to && hops < atlas.size(); ++hops)
	{
		const Node hop = atlas.next(at, to);
		const Way * way = hop == NoNode ? nullptr : atlas.way(at, hop);
		if(!way)
			return -1;
		cost += rulebook.cost(walker, *way);
		at = hop;
	}
	return at == to ? cost : -1;
}

MoveResult Stage::walk(int captain, Node to)
{
	Captain & walker = position.captains[captain];
	if(walker.at == to && walker.to == NoNode)
		return MoveResult::Arrived;
	walker.garrisoned = false;
	if(walker.aim != to || walker.to == NoNode)
	{
		walker.to = NoNode;
		walker.aim = NoNode;
		walker.gone = 0;
		if(!rulebook.go(position, captain, to, false))
			return MoveResult::Stuck;
	}
	const std::vector<uint8_t> before = position.marks;
	while(rulebook.march(position, captain))
		if(!position.captains[captain].alive || position.captains[captain].to == NoNode)
			break;
	for(size_t node = 0; node < before.size(); ++node)
		if((position.marks[node] & Fallen) && !(before[node] & Fallen) && !(before[node] & Known))
			++unseen;
	const Captain & after = position.captains[captain];
	if(!after.alive)
		return MoveResult::HeroLost;
	if(after.at == to && after.to == NoNode)
		return MoveResult::Arrived;
	return after.points <= 0 ? MoveResult::OnTheWay : MoveResult::Stuck;
}

}
