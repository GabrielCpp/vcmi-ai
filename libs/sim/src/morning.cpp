#include "vanguard/sim/morning.h"

#include <algorithm>
#include <set>

namespace vanguard::sim
{

namespace
{

constexpr uint8_t EveryCaptain = 0xFF;

int freshId(const Start & start)
{
	int top = 0;
	for(const HeroSpec & hero : start.heroes)
		top = std::max(top, hero.id);
	for(const PlaceSpec & place : start.places)
		top = std::max(top, place.id);
	for(const TownSpec & town : start.towns)
		top = std::max(top, town.id);
	return top + 1;
}

void reveal(Ground & ground, const Atlas & atlas, const Position & position)
{
	if(ground.seen.empty())
		return;
	const int gap = std::max(1, atlas.options().lookoutGap);
	std::set<Cell> cells;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		if(info.kind == NodeKind::Lookout && (position.marks[node] & Known))
			cells.insert(cellOf(info.tile, gap));
		else if(info.kind == NodeKind::Place && (position.marks[node] & Known))
			ground.seen[ground.index(info.tile)] = 1;
	}
	if(cells.empty())
		return;
	for(int z = 0; z < ground.size.z; ++z)
		for(int y = 0; y < ground.size.y; ++y)
			for(int x = 0; x < ground.size.x; ++x)
			{
				const Tile tile{x, y, z};
				if(cells.contains(cellOf(tile, gap)))
					ground.seen[ground.index(tile)] = 1;
			}
}

}

std::vector<int> heroIds(const Start & start, const Position & position)
{
	std::vector<int> ids;
	int next = freshId(start);
	for(size_t i = 0; i < position.captains.size(); ++i)
		ids.push_back(i < start.heroes.size() ? start.heroes[i].id : next++);
	return ids;
}

Start morning(const Rulebook & rulebook, const Position & position, bool fogged)
{
	const Atlas & atlas = rulebook.atlas();
	const Start & was = atlas.start();
	Start start = was;
	start.day = position.day;
	start.began = position.began;
	start.hired = position.hired;
	start.purse = position.purse;
	start.rules.tavern = position.tavern;
	reveal(start.ground, atlas, position);

	const std::vector<int> ids = heroIds(was, position);
	start.heroes.clear();
	for(size_t i = 0; i < position.captains.size(); ++i)
	{
		const int id = ids[i];
		const Captain & captain = position.captains[i];
		if(!captain.alive || captain.at == NoNode)
			continue;
		HeroSpec hero = i < was.heroes.size() ? was.heroes[i] : HeroSpec{};
		if(i >= was.heroes.size())
			hero.strides = was.rules.hireStrides;
		hero.id = id;
		hero.tile = atlas.node(captain.at).tile;
		hero.army = captain.army;
		hero.might = captain.might;
		hero.gain = captain.gain;
		hero.level = captain.level;
		hero.experience = captain.experience;
		hero.points = captain.points;
		hero.daily = captain.daily;
		hero.mana = captain.mana;
		hero.manaCap = captain.manaCap;
		hero.manaDaily = captain.manaDaily;
		hero.book = captain.book;
		hero.guildCap = captain.guildCap;
		hero.spells = captain.spells;
		hero.machines = captain.machines;
		hero.castMight = captain.castMight;
		hero.casts = captain.casts;
		hero.faction = captain.faction;
		hero.garrisoned = captain.garrisoned;
		start.heroes.push_back(std::move(hero));
	}

	for(size_t seat = 0; seat < start.towns.size() && seat < position.seats.size(); ++seat)
	{
		TownSpec & town = start.towns[seat];
		const Seat & state = position.seats[seat];
		town.held = rulebook.holds(position, static_cast<int>(seat));
		town.garrison = state.garrison;
		town.builtToday = state.builtToday;
		town.waiting = state.waiting;
		for(size_t b = 0; b < town.buildings.size() && b < state.built.size(); ++b)
			town.buildings[b].built = state.built[b] != 0;
	}

	start.places.clear();
	for(size_t index = 0; index < was.places.size(); ++index)
	{
		const Node node = atlas.placeNode(static_cast<int>(index));
		const uint8_t marks = position.marks[node];
		PlaceSpec place = was.places[index];
		if(fogged && !place.seen && !(marks & (Known | Ours)))
			continue;
		if(place.reach > 0 && (marks & Fallen))
			continue;
		place.seen = place.seen || (marks & Known);
		if(marks & Ours)
			place.owner = Owner::Us;
		else if(place.owner == Owner::Us)
			place.owner = Owner::None;
		if(place.reach > 0)
			place.age += position.day - was.day;
		else if(place.guard > 0)
			place.guard = (marks & Fallen) ? 0 : rulebook.guardAt(position, node);
		place.spent = (marks & Taken) != 0 || (place.renewal == Renewal::PerHero && position.visitedBy[node] == EveryCaptain);
		place.usedBy.clear();
		if(!place.spent)
			for(size_t i = 0; i < ids.size(); ++i)
				if(position.visitedBy[node] & static_cast<uint8_t>(1u << (i % 8)))
					place.usedBy.push_back(ids[i]);
		const int base = atlas.unitsBase(node);
		for(size_t u = 0; u < place.gift.units.size(); ++u)
			place.gift.units[u].available = position.stock[base + u];
		std::vector<Offer> offers;
		for(size_t o = 0; o < place.offers.size(); ++o)
			if(position.stock[base + place.gift.units.size() + o] != 0)
				offers.push_back(place.offers[o]);
		place.offers = std::move(offers);
		start.places.push_back(std::move(place));
	}
	return start;
}

}
