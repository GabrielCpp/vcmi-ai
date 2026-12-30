#include "vanguard/sim/position.h"

#include <algorithm>

namespace vanguard::sim
{

namespace
{

constexpr uint8_t EveryCaptain = 0xFF;

bool replaced(const TownSpec & town, int id)
{
	return std::any_of(town.buildings.begin(), town.buildings.end(), [id](const BuildingSpec & other) { return other.built && other.replaces == id; });
}

}

Position first(const Atlas & atlas, uint64_t seed)
{
	const Start & start = atlas.start();
	Position position;
	position.day = start.day;
	position.began = start.began > 0 ? start.began : start.day;
	position.hired = start.hired;
	position.purse = start.purse;
	position.random = seed;
	position.tavern = start.rules.tavern;
	position.marks.assign(atlas.size(), 0);
	position.visitedBy.assign(atlas.size(), 0);
	position.stock.assign(atlas.unitsTotal(), 0);

	for(Node n = 0; n < atlas.size(); ++n)
	{
		const NodeInfo & info = atlas.node(n);
		switch(info.kind)
		{
		case NodeKind::Place:
		{
			const PlaceSpec & place = start.places[info.spec];
			if(place.seen)
				position.marks[n] |= Known;
			if(place.owner == Owner::Us)
			{
				position.marks[n] |= Ours;
				position.income += place.gift.daily;
			}
			for(size_t i = 0; i < place.gift.units.size(); ++i)
				position.stock[atlas.unitsBase(n) + i] = place.gift.units[i].available;
			for(size_t i = 0; i < place.offers.size(); ++i)
				position.stock[atlas.unitsBase(n) + place.gift.units.size() + i] = 1;
			if(place.spent && place.renewal == Renewal::PerHero)
				position.visitedBy[n] = EveryCaptain;
			else if(place.spent)
				position.marks[n] |= Taken;
			for(size_t i = 0; i < start.heroes.size(); ++i)
				if(std::find(place.usedBy.begin(), place.usedBy.end(), start.heroes[i].id) != place.usedBy.end())
					position.visitedBy[n] |= static_cast<uint8_t>(1u << (i % 8));
			break;
		}
		case NodeKind::Seat:
		case NodeKind::Camp:
			position.marks[n] |= Known;
			break;
		case NodeKind::Lookout:
			if(start.ground.seen[start.ground.index(info.tile)] != 0)
				position.marks[n] |= Known;
			break;
		}
	}

	for(const TownSpec & town : start.towns)
	{
		Seat seat;
		if(town.held)
			seat.garrison = town.garrison;
		seat.builtToday = town.held && town.builtToday;
		seat.waiting = town.waiting;
		for(const BuildingSpec & building : town.buildings)
		{
			seat.built.push_back(building.built ? 1 : 0);
			if(town.held && building.built && !replaced(town, building.id))
				position.income += building.daily;
		}
		position.seats.push_back(std::move(seat));
	}

	for(size_t i = 0; i < start.heroes.size(); ++i)
	{
		const HeroSpec & hero = start.heroes[i];
		Captain captain;
		captain.at = atlas.campNode(static_cast<int>(i));
		captain.points = hero.points;
		captain.daily = hero.daily;
		captain.army = hero.army;
		captain.might = hero.might;
		captain.born = hero.might;
		captain.gain = hero.gain;
		captain.level = hero.level;
		captain.experience = hero.experience;
		captain.mana = hero.mana;
		captain.manaCap = hero.manaCap;
		captain.manaDaily = hero.manaDaily;
		captain.book = hero.book;
		captain.guildCap = hero.guildCap;
		captain.spells = hero.spells;
		captain.castMight = hero.castMight;
		captain.casts = hero.casts;
		captain.spellTier = std::max(hero.spellTier, hero.casts ? 1 : 0);
		captain.artifacts = hero.artifacts;
		captain.faction = hero.faction;
		captain.garrisoned = hero.garrisoned;
		captain.machines = hero.machines;
		for(const std::string & key : hero.machines)
			for(const TownSpec & town : start.towns)
				for(const Machine & machine : town.machines)
					if(machine.key == key)
						captain.extra += machine.strength;
		position.captains.push_back(captain);
	}
	return position;
}

int general(const Position & position)
{
	if(position.lead < 0 || position.lead >= static_cast<int>(position.captains.size()) || !position.captains[position.lead].alive)
		return -1;
	return position.lead;
}

int courierOf(const Position & position, int lead)
{
	int best = -1;
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		const Captain & hero = position.captains[captain];
		if(!hero.alive || captain == lead)
			continue;
		if(best < 0 || hero.army.total() > position.captains[best].army.total())
			best = captain;
	}
	return best;
}

int leader(const Position & position, int carried, double keep)
{
	const int count = static_cast<int>(position.captains.size());
	int strongest = -1;
	for(int i = 0; i < count; ++i)
		if(position.captains[i].alive && (strongest < 0 || position.captains[i].force() > position.captains[strongest].force()))
			strongest = i;
	if(strongest < 0)
		return -1;
	if(carried >= 0 && carried < count && position.captains[carried].alive && position.captains[carried].force() >= keep * position.captains[strongest].force())
		return carried;
	return strongest;
}

}
