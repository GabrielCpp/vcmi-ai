#include "vanguard/sim/rulebook.h"

#include "vanguard/judgement.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace vanguard::sim
{

namespace
{

constexpr int LevelCap = 200;

int64_t experienceFor(const std::vector<int64_t> & levels, int level)
{
	int known = static_cast<int>(levels.size());
	if(level < known)
		return levels[level];
	if(known < 2)
		return std::numeric_limits<int64_t>::max();
	double total = static_cast<double>(levels[known - 1]);
	double step = static_cast<double>(levels[known - 1] - levels[known - 2]);
	for(int i = known; i <= level; ++i)
	{
		step *= 1.2;
		total += step;
	}
	return static_cast<int64_t>(std::llround(total));
}

int64_t affordable(const Resources & purse, int64_t keep, const Resources & cost)
{
	int64_t most = std::numeric_limits<int64_t>::max();
	for(int i = 0; i < ResCount; ++i)
	{
		if(cost.amount[i] <= 0)
			continue;
		int64_t have = purse.amount[i];
		if(i == static_cast<int>(Res::Gold))
			have -= keep;
		most = std::min(most, std::max<int64_t>(0, have) / cost.amount[i]);
	}
	return most;
}

Resources scaled(const Resources & cost, int64_t count)
{
	Resources total;
	for(int i = 0; i < ResCount; ++i)
		total.amount[i] = cost.amount[i] * count;
	return total;
}

double perGold(int64_t strength, const Resources & cost)
{
	int64_t gold = std::max<int64_t>(1, goldValue(cost));
	return static_cast<double>(strength) / static_cast<double>(gold);
}

struct Offer
{
	int slot = 0;
	int64_t available = 0;
	int64_t strength = 0;
	Resources cost;
	double ratio = 0.0;
};

void rank(std::vector<Offer> & offers)
{
	std::stable_sort(offers.begin(), offers.end(), [](const Offer & a, const Offer & b)
	{
		return a.ratio > b.ratio;
	});
}

}

Rulebook::Rulebook(const Atlas & atlas, const Meeting & meeting)
	: atlas_(atlas)
	, meeting_(meeting)
{
}

const Atlas & Rulebook::atlas() const
{
	return atlas_;
}

const Meeting & Rulebook::meeting() const
{
	return meeting_;
}

bool Rulebook::go(Position & position, int captain, Node to, bool learn) const
{
	if(captain < 0 || captain >= static_cast<int>(position.captains.size()))
		return false;
	Captain & hero = position.captains[captain];
	if(!hero.alive || hero.to != NoNode || to < 0 || to >= atlas_.size() || to == hero.at)
		return false;
	if(!(position.marks[to] & Known))
		return false;
	Node hop = atlas_.next(hero.at, to);
	if(hop == NoNode)
		return false;
	hero.aim = to;
	hero.to = hop;
	hero.gone = 0;
	hero.learn = learn;
	return true;
}

bool Rulebook::fight(Position & position, int captain, Node guard) const
{
	Captain & hero = position.captains[captain];
	const PlaceSpec & place = *atlas_.place(guard);
	int64_t ours = static_cast<int64_t>(static_cast<double>(hero.army) * hero.might);
	uint64_t draw = splitmix(position.random);
	Result result = meeting_.meet(ours, place.guard, draw);
	if(!result.win)
	{
		hero.alive = false;
		hero.army = 0;
		hero.to = NoNode;
		hero.aim = NoNode;
		++position.lost;
		return false;
	}
	int64_t lost = static_cast<int64_t>(std::llround(static_cast<double>(hero.army) * result.lossShare));
	hero.army = std::max<int64_t>(0, hero.army - lost);
	position.marks[guard] |= Fallen;
	++position.won;
	earn(position, captain, place.guardExperience);
	return true;
}

void Rulebook::earn(Position & position, int captain, int64_t experience) const
{
	Captain & hero = position.captains[captain];
	hero.experience += experience;
	const std::vector<int64_t> & levels = atlas_.start().rules.levels;
	while(hero.level < LevelCap && hero.experience >= experienceFor(levels, hero.level))
	{
		++hero.level;
		hero.might *= 1.0 + hero.gain;
	}
}

void Rulebook::give(Position & position, int captain, Node node) const
{
	Captain & hero = position.captains[captain];
	const PlaceSpec & place = *atlas_.place(node);
	const Gift & gift = place.gift;
	if(gift.either)
	{
		if(hero.learn)
			earn(position, captain, gift.experience);
		else
			position.purse += gift.once;
	}
	else
	{
		position.purse += gift.once;
		earn(position, captain, gift.experience);
	}
	hero.army += gift.army;
	hero.might *= gift.might;

	std::vector<Offer> offers;
	for(size_t i = 0; i < gift.units.size(); ++i)
	{
		const Units & units = gift.units[i];
		Offer offer;
		offer.slot = atlas_.unitsBase(node) + static_cast<int>(i);
		offer.available = position.stock[offer.slot];
		offer.strength = units.unitStrength;
		offer.cost = units.unitCost;
		offer.ratio = perGold(units.unitStrength, units.unitCost);
		offers.push_back(offer);
	}
	rank(offers);
	for(const Offer & offer : offers)
	{
		int64_t count = std::min(offer.available, affordable(position.purse, 0, offer.cost));
		if(count <= 0)
			continue;
		position.purse -= scaled(offer.cost, count);
		position.stock[offer.slot] -= static_cast<int>(count);
		hero.army += count * offer.strength;
	}
}

bool Rulebook::visit(Position & position, int captain) const
{
	Captain & hero = position.captains[captain];
	Node node = hero.at;
	const NodeInfo & info = atlas_.node(node);
	switch(info.kind)
	{
	case NodeKind::Lookout:
		position.marks[node] |= Taken;
		return true;
	case NodeKind::Camp:
		return true;
	case NodeKind::Seat:
		hero.army += position.seats[info.spec].garrison;
		position.seats[info.spec].garrison = 0;
		return true;
	case NodeKind::Place:
		break;
	}

	const PlaceSpec & place = *atlas_.place(node);
	if(place.guard > 0 && !(position.marks[node] & Fallen))
	{
		if(!fight(position, captain, node))
			return false;
	}
	switch(place.renewal)
	{
	case Renewal::Never:
	case Renewal::Weekly:
		if(!(position.marks[node] & Taken))
		{
			position.marks[node] |= Taken;
			give(position, captain, node);
		}
		break;
	case Renewal::PerHero:
	{
		uint8_t bit = static_cast<uint8_t>(1u << (captain % 8));
		if(!(position.visitedBy[node] & bit))
		{
			position.visitedBy[node] |= bit;
			give(position, captain, node);
		}
		break;
	}
	case Renewal::Owned:
		if(!(position.marks[node] & Ours))
		{
			position.marks[node] |= Ours;
			position.income += place.gift.daily;
			give(position, captain, node);
		}
		break;
	}
	if(place.zone)
		position.marks[node] |= Taken;
	return true;
}

bool Rulebook::march(Position & position, int index) const
{
	Captain & hero = position.captains[index];
	if(!hero.alive || hero.to == NoNode || hero.points <= 0)
		return false;
	const Way * way = atlas_.way(hero.at, hero.to);
	if(!way)
	{
		hero.to = NoNode;
		hero.aim = NoNode;
		return false;
	}
	int spend = std::max(0, std::min(hero.points, way->cost - hero.gone));
	for(const Stop & stop : atlas_.stops(*way))
	{
		if(stop.at <= hero.gone || stop.at > hero.gone + spend)
			continue;
		if(position.marks[stop.guard] & Fallen)
			continue;
		if(!fight(position, index, stop.guard))
			return true;
		position.marks[stop.guard] |= Taken;
	}
	hero.gone += spend;
	hero.points -= spend;
	if(hero.gone < way->cost)
		return true;

	Node reached = hero.to;
	hero.at = reached;
	hero.gone = 0;
	position.marks[reached] |= Known;
	for(Node seen : atlas_.sighted(*way))
	{
		position.marks[seen] |= Known;
		if(atlas_.node(seen).kind == NodeKind::Lookout)
			position.marks[seen] |= Taken;
	}
	if(!visit(position, index))
		return true;
	if(reached != hero.aim)
	{
		hero.to = atlas_.next(reached, hero.aim);
		if(hero.to == NoNode)
			hero.aim = NoNode;
	}
	else
	{
		hero.to = NoNode;
		hero.aim = NoNode;
	}
	return true;
}

bool Rulebook::needsMet(const Position & position, int seat, int building) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	if(building < 0 || building >= static_cast<int>(town.buildings.size()))
		return false;
	for(int need : town.buildings[building].needs)
	{
		int index = atlas_.buildingIndex(seat, need);
		if(index < 0 || !position.seats[seat].built[index])
			return false;
	}
	return true;
}

bool Rulebook::canBuild(const Position & position, int seat, int building) const
{
	if(!needsMet(position, seat, building))
		return false;
	const Seat & state = position.seats[seat];
	if(state.built[building] || state.builtToday)
		return false;
	return position.purse.covers(atlas_.start().towns[seat].buildings[building].cost);
}

bool Rulebook::build(Position & position, int seat, int building) const
{
	if(!canBuild(position, seat, building))
		return false;
	const TownSpec & town = atlas_.start().towns[seat];
	const BuildingSpec & spec = town.buildings[building];
	Seat & state = position.seats[seat];
	position.purse -= spec.cost;
	state.built[building] = 1;
	state.builtToday = true;
	position.income += spec.daily;
	int replaced = atlas_.buildingIndex(seat, spec.replaces);
	if(replaced >= 0 && state.built[replaced])
		position.income -= town.buildings[replaced].daily;
	if(spec.level >= 0)
	{
		if(static_cast<int>(state.waiting.size()) <= spec.level)
			state.waiting.resize(spec.level + 1, 0);
		state.waiting[spec.level] += spec.growth;
	}
	return true;
}

int Rulebook::dwellingOf(const Position & position, int seat, int level) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	const Seat & state = position.seats[seat];
	int chosen = -1;
	for(size_t i = 0; i < town.buildings.size(); ++i)
	{
		const BuildingSpec & spec = town.buildings[i];
		if(!state.built[i] || spec.level != level)
			continue;
		bool replaced = false;
		for(size_t j = 0; j < town.buildings.size(); ++j)
			replaced = replaced || (state.built[j] && town.buildings[j].replaces == spec.id && j != i);
		if(!replaced)
			chosen = static_cast<int>(i);
	}
	return chosen;
}

int64_t Rulebook::recruit(Position & position, int seat, int64_t keep) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	Seat & state = position.seats[seat];
	std::vector<Offer> offers;
	std::vector<int> dwellings;
	for(size_t level = 0; level < state.waiting.size(); ++level)
	{
		int dwelling = dwellingOf(position, seat, static_cast<int>(level));
		if(dwelling < 0 || state.waiting[level] <= 0)
			continue;
		const BuildingSpec & spec = town.buildings[dwelling];
		Offer offer;
		offer.slot = static_cast<int>(level);
		offer.available = state.waiting[level];
		offer.strength = spec.unitStrength;
		offer.cost = spec.unitCost;
		offer.ratio = perGold(spec.unitStrength, spec.unitCost);
		offers.push_back(offer);
	}
	rank(offers);
	int64_t bought = 0;
	for(const Offer & offer : offers)
	{
		int64_t count = std::min(offer.available, affordable(position.purse, keep, offer.cost));
		if(count <= 0)
			continue;
		position.purse -= scaled(offer.cost, count);
		state.waiting[offer.slot] -= static_cast<int>(count);
		bought += count * offer.strength;
	}
	if(bought == 0)
		return 0;
	Node here = atlas_.seatNode(seat);
	for(Captain & hero : position.captains)
		if(hero.alive && hero.at == here && hero.to == NoNode)
		{
			hero.army += bought;
			return bought;
		}
	state.garrison += bought;
	return bought;
}

bool Rulebook::hire(Position & position, int seat) const
{
	const Rules & rules = atlas_.start().rules;
	int living = 0;
	for(const Captain & hero : position.captains)
		living += hero.alive ? 1 : 0;
	if(living >= rules.heroCap || position.captains.size() >= 8 || !position.purse.covers(rules.hireCost))
		return false;
	position.purse -= rules.hireCost;
	Captain hero;
	hero.at = atlas_.seatNode(seat);
	hero.points = rules.hireDaily;
	hero.daily = rules.hireDaily;
	hero.army = rules.hireArmy;
	hero.might = rules.hireMight;
	hero.gain = rules.hireGain;
	hero.level = 1;
	position.captains.push_back(hero);
	return true;
}

void Rulebook::dawn(Position & position) const
{
	const Start & start = atlas_.start();
	++position.day;
	position.purse += position.income;
	for(Captain & hero : position.captains)
		if(hero.alive)
			hero.points = hero.daily;
	for(Seat & seat : position.seats)
		seat.builtToday = false;
	if((position.day - 1) % 7 != 0)
		return;

	for(size_t s = 0; s < position.seats.size(); ++s)
	{
		const TownSpec & town = start.towns[s];
		Seat & seat = position.seats[s];
		int fort = 0;
		for(size_t i = 0; i < town.buildings.size(); ++i)
			if(seat.built[i])
				fort = std::max(fort, town.buildings[i].fort);
		for(size_t level = 0; level < seat.waiting.size(); ++level)
		{
			int growth = -1;
			int horde = 0;
			for(size_t i = 0; i < town.buildings.size(); ++i)
			{
				if(!seat.built[i])
					continue;
				const BuildingSpec & spec = town.buildings[i];
				if(spec.level == static_cast<int>(level))
					growth = std::max(growth, spec.growth);
				if(spec.hordeLevel == static_cast<int>(level))
					horde += spec.hordeGrowth;
			}
			if(growth >= 0)
				seat.waiting[level] += growth * (100 + fort) / 100 + horde;
		}
	}
	for(Node n = 0; n < static_cast<Node>(start.places.size()); ++n)
	{
		const PlaceSpec & place = start.places[n];
		if(place.renewal != Renewal::Weekly)
			continue;
		position.marks[n] &= static_cast<uint8_t>(~Taken);
		for(size_t i = 0; i < place.gift.units.size(); ++i)
			position.stock[atlas_.unitsBase(n) + i] += place.gift.units[i].growth;
	}
}

}
