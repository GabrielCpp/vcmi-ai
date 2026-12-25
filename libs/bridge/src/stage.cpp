#include "vanguard/bridge/stage.h"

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
	const Node node = captain < 0 ? NoNode : nodeFor(captain, to);
	if(node == NoNode)
		return std::nullopt;
	const int cost = pathCost(captain, node);
	if(cost < 0)
		return std::nullopt;
	const Captain & walker = position.captains[captain];
	if(cost <= walker.points)
		return 0.0;
	return 1.0 + static_cast<double>(cost - walker.points) / std::max(1, walker.daily);
}

MoveResult Stage::moveToward(ObjectId hero, Tile to)
{
	const int captain = captainOf(hero);
	if(captain < 0)
		return MoveResult::HeroLost;
	const Node node = nodeFor(captain, to);
	if(node == NoNode)
		return MoveResult::Stuck;
	const MoveResult moved = walk(captain, node);
	return moved == MoveResult::Arrived && atlas.node(node).tile != to ? look(captain, to) : moved;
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
	if(march(captain, NoNode))
		return MoveResult::Halted;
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

Node Stage::nodeFor(int captain, Tile at) const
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
		if(distance < bestDistance && peaceful(captain, node))
		{
			bestDistance = distance;
			best = node;
		}
	}
	return best;
}

bool Stage::march(int captain, Node named)
{
	do
		if(halts(captain, named))
			return true;
	while(rulebook.march(position, captain) && position.captains[captain].alive && position.captains[captain].to != NoNode);
	return false;
}

bool Stage::halts(int captain, Node named)
{
	Captain & walker = position.captains[captain];
	const Way * way = walker.to == NoNode ? nullptr : atlas.way(walker.at, walker.to);
	if(!way)
		return false;
	for(const Stop & stop : atlas.stops(*way))
	{
		if(stop.guard == named || stop.at <= walker.gone || stop.at > walker.gone + walker.points || (position.marks[stop.guard] & Fallen))
			continue;
		position.marks[stop.guard] |= Known;
		walker.points -= stop.at - walker.gone;
		walker.to = NoNode;
		walker.aim = NoNode;
		walker.gone = 0;
		walker.carries = false;
		return true;
	}
	return false;
}

MoveResult Stage::look(int captain, Tile from)
{
	const auto squared = [](Tile a, Tile b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); };
	Captain & walker = position.captains[captain];
	const int walk = static_cast<int>(std::lround(std::sqrt(squared(atlas.node(walker.at).tile, from)) * FlightStep));
	if(walk > walker.points)
	{
		walker.points = 0;
		return MoveResult::OnTheWay;
	}
	walker.points -= walk;
	const int sight = atlas.start().rules.sight;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		if(info.tile.z == from.z && squared(info.tile, from) <= sight * sight)
			position.marks[node] |= info.kind == NodeKind::Lookout ? Known | Taken : Known;
	}
	return MoveResult::Arrived;
}

bool Stage::peaceful(int captain, Node to) const
{
	const auto barred = [&](Node node)
	{
		const PlaceSpec * place = atlas.place(node);
		return place && place->guard > 0 && (position.marks[node] & Known) && !(position.marks[node] & Fallen);
	};
	Node at = position.captains[captain].at;
	for(int hops = 0; at != to && hops < atlas.size(); ++hops)
	{
		const Node hop = atlas.next(at, to);
		const Way * way = hop == NoNode ? nullptr : atlas.way(at, hop);
		if(!way || barred(hop))
			return false;
		for(const Stop & stop : atlas.stops(*way))
			if(barred(stop.guard))
				return false;
		at = hop;
	}
	return at == to;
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
	if(walker.aim != to || walker.to == NoNode)
	{
		walker.to = NoNode;
		walker.aim = NoNode;
		walker.gone = 0;
		if(!rulebook.go(position, captain, to, false))
			return MoveResult::Stuck;
	}
	const std::vector<uint8_t> before = position.marks;
	const bool halted = march(captain, to);
	for(size_t node = 0; node < before.size(); ++node)
		if((position.marks[node] & Fallen) && !(before[node] & Fallen) && !(before[node] & Known))
			++unseen;
	const Captain & after = position.captains[captain];
	if(!after.alive)
		return MoveResult::HeroLost;
	if(halted)
		return MoveResult::Halted;
	if(after.at == to && after.to == NoNode)
		return MoveResult::Arrived;
	return after.points <= 0 ? MoveResult::OnTheWay : MoveResult::Stuck;
}

}
