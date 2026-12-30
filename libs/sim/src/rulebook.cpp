#include "vanguard/sim/rulebook.h"

#include "vanguard/books.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace vanguard::sim
{

namespace
{

constexpr int LevelCap = 200;
constexpr int TavernSlots = 2;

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

struct Lot
{
	int slot = 0;
	int64_t available = 0;
	int64_t strength = 0;
	Resources cost;
	double ratio = 0.0;
	int kind = NoKind;
};

struct Promotion
{
	int kind = NoKind;
	int into = NoKind;
	int64_t from = 0;
	int64_t to = 0;
	Resources step;
	double ratio = 0.0;
};

void rank(std::vector<Lot> & offers)
{
	std::stable_sort(offers.begin(), offers.end(), [](const Lot & a, const Lot & b)
	{
		return a.ratio > b.ratio;
	});
}

}

Rulebook::Rulebook(const Atlas & atlas, const Meeting & meeting, double boldness)
	: atlas_(atlas)
	, meeting_(meeting)
	, boldness_(boldness)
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
	if(!(position.marks[to] & Known) && atlas_.node(to).kind != NodeKind::Lookout)
		return false;
	Node hop = atlas_.next(hero.at, to);
	if(hop == NoNode)
		return false;
	hero.aim = to;
	hero.to = hop;
	hero.gone = 0;
	hero.learn = learn;
	hero.carries = false;
	return true;
}

int64_t Rulebook::guardAt(const Position & position, Node node) const
{
	const PlaceSpec & place = *atlas_.place(node);
	const Start & start = atlas_.start();
	if(place.reach > 0)
		return rivalForce(place, start.rules.rivalry, position.day - start.day + place.age);
	int weeks = (position.day - 1) / 7 - (start.day - 1) / 7;
	if(!place.zone || weeks <= 0)
		return place.guard;
	double grown = std::pow(1.0 + start.rules.guardGrowth / 100.0, weeks);
	return std::llround(static_cast<double>(place.guard) * grown);
}

bool Rulebook::exposed(const Position & position, const Captain & hero) const
{
	if(!hero.alive || hero.at == NoNode)
		return false;
	if(hero.gone == 0 && atlas_.seatAt(hero.at) >= 0 && holds(position, atlas_.seatAt(hero.at)))
		return false;
	const int64_t force = static_cast<int64_t>(static_cast<double>(hero.army.total()) * hero.might);
	for(Node rival : atlas_.rivals())
		if(!(position.marks[rival] & Fallen) && nears(position, rival, hero) && meeting_.chance(force, guardAt(position, rival)) < 0.5)
			return true;
	return false;
}

bool Rulebook::fight(Position & position, int captain, Node guard) const
{
	Captain & hero = position.captains[captain];
	const PlaceSpec & place = *atlas_.place(guard);
	int64_t ours = static_cast<int64_t>(hero.battleForce());
	int64_t theirs = guardAt(position, guard);
	uint64_t draw = splitmix(position.random);
	Result result = meeting_.meet(ours, theirs, draw);
	position.clash = Clash{guard, ours, theirs, result.win};
	if(!result.win)
	{
		fall(position, captain);
		++position.lost;
		return false;
	}
	position.tally.fallen += hero.army.lose(result.lossShare);
	if(hero.casts && hero.mana > 0 && theirs > ours / 10)
		hero.mana = std::max(0, hero.mana - std::clamp(hero.manaCap / 5, 4, 16));
	if(place.kind == "rival")
		position.tally.rivalsSlain += theirs;
	position.marks[guard] |= Fallen;
	++position.won;
	earn(position, captain, place.guardExperience * theirs / std::max<int64_t>(1, place.guard));
	return true;
}

void Rulebook::fall(Position & position, int captain) const
{
	Captain & hero = position.captains[captain];
	position.tally.fallen += hero.army.total();
	hero.alive = false;
	hero.army = Army();
	hero.to = NoNode;
	hero.aim = NoNode;
	hero.carries = false;
}

bool Rulebook::reaches(const Position & position, Node from, Node to, int budget) const
{
	if(from == to)
		return budget >= 0;
	const Way * way = atlas_.way(from, to);
	if(way && way->cost <= budget)
	{
		bool open = true;
		for(const Stop & stop : atlas_.stops(*way))
			open = open && (position.marks[stop.guard] & Fallen);
		if(open)
			return true;
	}
	const int walk = atlas_.stalk(from, to);
	return walk >= 0 && walk <= budget;
}

int Rulebook::threat(const Position & position, Node rival, Node target) const
{
	if(!reaches(position, rival, target, reachOf(position, rival)))
		return -1;
	const int stalk = atlas_.stalk(rival, target);
	const Way * way = atlas_.way(rival, target);
	const int walk = stalk >= 0 ? stalk : (way ? way->cost : 0);
	const int pace = std::max(1, atlas_.place(rival)->reach);
	return std::max(1, (walk + pace - 1) / pace);
}

int Rulebook::reachOf(const Position & position, Node rival) const
{
	const PlaceSpec & place = *atlas_.place(rival);
	const int64_t days = std::max(1, position.day - atlas_.start().day + 1 + place.age);
	return static_cast<int>(std::min<int64_t>(int64_t{place.reach} * days, std::numeric_limits<int>::max() / 2));
}

bool Rulebook::nears(const Position & position, Node rival, int captain) const
{
	return nears(position, rival, position.captains[captain]);
}

bool Rulebook::nears(const Position & position, Node rival, const Captain & hero) const
{
	int reach = reachOf(position, rival);
	if(hero.to == NoNode || hero.gone <= 0)
		return reaches(position, rival, hero.at, reach);
	const Way * leg = atlas_.way(hero.at, hero.to);
	int left = leg ? std::max(0, cost(hero, *leg) - hero.gone) : 0;
	if(reaches(position, rival, hero.at, reach - hero.gone) || reaches(position, rival, hero.to, reach - left))
		return true;
	const int dAt = atlas_.stalk(rival, hero.at);
	const int dTo = atlas_.stalk(rival, hero.to);
	return dAt >= 0 && dTo >= 0 && std::max(dAt - hero.gone, dTo - left) <= reach;
}

void Rulebook::surrender(Position & position, int seat) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	Seat & state = position.seats[seat];
	const Node node = atlas_.seatNode(seat);
	if(const PlaceSpec * place = atlas_.place(node); place && (position.marks[node] & Ours))
		position.income -= place->gift.daily;
	for(size_t i = 0; i < town.buildings.size(); ++i)
	{
		const BuildingSpec & spec = town.buildings[i];
		if(!state.built[i] || (spec.built && !town.held))
			continue;
		bool replaced = false;
		for(size_t j = 0; j < town.buildings.size(); ++j)
			replaced = replaced || (state.built[j] && town.buildings[j].replaces == spec.id);
		if(!replaced)
			position.income -= spec.daily;
	}
	state.garrison = Army();
	std::fill(state.waiting.begin(), state.waiting.end(), 0);
	position.marks[node] = static_cast<uint8_t>((position.marks[node] & ~Ours) | Lost);
}

void Rulebook::raid(Position & position, Node rival) const
{
	const PlaceSpec & place = *atlas_.place(rival);
	int64_t theirs = guardAt(position, rival);
	int prey = -1;
	int held = -1;
	constexpr int64_t SeatFirst = std::numeric_limits<int64_t>::max() / 4;
	int64_t stake = -1;
	int64_t ours = 0;
	auto weigh = [&](int captain, int seat, int64_t army, double might)
	{
		int64_t force = static_cast<int64_t>(static_cast<double>(army) * might);
		int64_t rank = army + (seat >= 0 ? SeatFirst : 0);
		if(rank <= stake || (force > 0 && meeting_.chance(force, theirs) >= 0.5))
			return;
		prey = captain;
		held = seat;
		stake = rank;
		ours = force;
	};

	std::vector<uint8_t> manned(position.seats.size(), 0);
	for(size_t i = 0; i < position.captains.size(); ++i)
	{
		const Captain & hero = position.captains[i];
		if(!hero.alive)
			continue;
		int captain = static_cast<int>(i);
		int seat = seatUnder(position, captain);
		if(seat >= 0 && !holds(position, seat))
			seat = -1;
		if(seat >= 0)
			manned[seat] = 1;
		if(!nears(position, rival, captain))
			continue;
		weigh(captain, seat, hero.army.total() + (seat >= 0 ? position.seats[seat].garrison.total() : 0), hero.might);
	}
	for(size_t s = 0; s < position.seats.size(); ++s)
		if(!manned[s] && holds(position, static_cast<int>(s)) && reaches(position, rival, atlas_.seatNode(static_cast<int>(s)), reachOf(position, rival)))
			weigh(-1, static_cast<int>(s), position.seats[s].garrison.total(), 1.0);
	if(stake < 0)
		return;
	if(boldness_ < 1.0 && static_cast<double>(splitmix(position.random) >> 11) * 0x1.0p-53 >= boldness_)
		return;

	Result result = ours > 0 ? meeting_.meet(ours, theirs, splitmix(position.random)) : Result{};
	position.clash = Clash{rival, ours, theirs, result.win};
	if(!result.win)
	{
		if(prey >= 0)
			fall(position, prey);
		if(held >= 0)
		{
			position.tally.fallen += position.seats[held].garrison.total();
			surrender(position, held);
		}
		++position.lost;
		return;
	}
	if(prey >= 0)
		position.tally.fallen += position.captains[prey].army.lose(result.lossShare);
	if(held >= 0)
		position.tally.fallen += position.seats[held].garrison.lose(result.lossShare);
	position.tally.rivalsSlain += theirs;
	position.marks[rival] |= Fallen | Taken;
	++position.won;
	if(prey >= 0)
		earn(position, prey, place.guardExperience);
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
	bool coin = !gift.either || !hero.learn;
	bool lesson = !gift.either || hero.learn;
	if(coin)
	{
		position.purse += gift.once;
		position.tally.foundGold += gift.once[Res::Gold];
	}
	if(lesson)
		earn(position, captain, gift.experience);
	Army reward = gift.army;
	pass(reward, hero.army);
	hero.might *= gift.might;
	sellTo(position, node, hero.army);
}

int64_t Rulebook::sellTo(Position & position, Node node, Army & army) const
{
	const Gift & gift = atlas_.place(node)->gift;
	std::vector<Lot> offers;
	for(size_t i = 0; i < gift.units.size(); ++i)
	{
		const Units & units = gift.units[i];
		Lot offer;
		offer.slot = atlas_.unitsBase(node) + static_cast<int>(i);
		offer.available = position.stock[offer.slot];
		offer.strength = units.unitStrength;
		offer.cost = units.unitCost;
		offer.ratio = perGold(units.unitStrength, units.unitCost);
		offer.kind = units.kind;
		offers.push_back(offer);
	}
	rank(offers);
	int64_t bought = 0;
	for(const Lot & offer : offers)
	{
		int64_t count = std::min(offer.available, affordable(position.purse, 0, offer.cost));
		if(count <= 0 || !join(army, Troop{offer.kind, count * offer.strength}))
			continue;
		position.purse -= scaled(offer.cost, count);
		position.tally.troopGold += scaled(offer.cost, count)[Res::Gold];
		position.stock[offer.slot] -= static_cast<int>(count);
		bought += count;
	}
	return bought;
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
		handOver(position, captain);
		return true;
	case NodeKind::Place:
		break;
	}
	if(const int seat = atlas_.seatAt(node); seat >= 0 && holds(position, seat))
	{
		handOver(position, captain);
		return true;
	}

	const PlaceSpec & place = *atlas_.place(node);
	if(place.guard > 0 && !(position.marks[node] & Fallen))
	{
		if(!fight(position, captain, node))
			return false;
	}
	if(place.kind == "well")
	{
		hero.mana = std::max(hero.mana, hero.manaCap);
		return true;
	}
	if(!place.offers.empty())
		return true;
	switch(place.renewal)
	{
	case Renewal::Never:
	case Renewal::Weekly:
		if(!(position.marks[node] & Taken))
		{
			position.marks[node] |= Taken;
			give(position, captain, node);
		}
		if(place.renewal == Renewal::Weekly && place.kind == "dwelling")
			position.marks[node] |= Ours;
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
			if(atlas_.seatAt(node) >= 0 && place.owner == Owner::Other)
				++position.tally.enemyTownsTaken;
			give(position, captain, node);
		}
		break;
	}
	if(place.zone)
		position.marks[node] |= Taken;
	return true;
}

int Rulebook::seatUnder(const Position & position, int captain) const
{
	if(captain < 0 || captain >= static_cast<int>(position.captains.size()))
		return -1;
	const Captain & hero = position.captains[captain];
	const int seat = atlas_.seatAt(hero.at);
	if(!hero.alive || hero.gone > 0 || seat < 0 || !holds(position, seat))
		return -1;
	return seat;
}

bool Rulebook::holds(const Position & position, int seat) const
{
	const uint8_t marks = position.marks[atlas_.seatNode(seat)];
	return (atlas_.start().towns[seat].held && !(marks & Lost)) || (marks & Ours) != 0;
}

int Rulebook::guildOf(const Position & position, int seat) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	int level = town.guild;
	for(size_t i = 0; i < town.buildings.size(); ++i)
		if(position.seats[seat].built[i])
			level = std::max(level, town.buildings[i].guild);
	return level;
}

bool Rulebook::teaches(const Position & position, int captain) const
{
	return teachesAt(position, captain, seatUnder(position, captain));
}

bool Rulebook::teachesAt(const Position & position, int captain, int seat) const
{
	if(seat < 0)
		return false;
	const Captain & hero = position.captains[captain];
	const int reach = std::min(guildOf(position, seat), hero.guildCap);
	for(const GuildSpell & spell : atlas_.start().towns[seat].spells)
		if(spell.level <= reach && (spell.combat || (hero.spellTier >= 1 && spell.level > hero.spellTier)))
			return true;
	return false;
}

void Rulebook::study(Position & position, int captain) const
{
	Captain & hero = position.captains[captain];
	const int seat = seatUnder(position, captain);
	if(!hero.book || seat < 0)
		return;
	const int reach = std::min(guildOf(position, seat), hero.guildCap);
	int highest = 0;
	bool combat = false;
	for(const GuildSpell & spell : atlas_.start().towns[seat].spells)
	{
		if(spell.level <= reach)
		{
			highest = std::max(highest, spell.level);
			combat = combat || spell.combat;
		}
	}
	if(!hero.casts && combat)
	{
		hero.casts = true;
		hero.might *= hero.castMight;
		hero.spellTier = std::max(hero.spellTier, 1);
	}
	if(highest > hero.spellTier && highest >= 2)
	{
		const int base = std::max(1, hero.spellTier);
		hero.might *= std::pow(1.06, highest - base);
		hero.spellTier = highest;
		hero.casts = true;
	}
	for(const GuildSpell & spell : atlas_.start().towns[seat].spells)
	{
		if(!spell.adventure || spell.level > reach)
			continue;
		const size_t colon = spell.key.find(':');
		const std::string name = colon == std::string::npos ? spell.key : spell.key.substr(colon + 1);
		if(name != "townPortal" && name != "dimensionDoor" && name != "fly" && name != "waterWalk")
			continue;
		const bool already = std::any_of(hero.spells.begin(), hero.spells.end(), [&](const KnownSpell & k) { return k.key == name; });
		if(!already)
			hero.spells.push_back(KnownSpell{name, spell.level >= 5 ? 25 : (spell.level == 4 ? 16 : 12), 1});
	}
}

bool Rulebook::bindBook(Position & position, int captain) const
{
	const Captain & hero = position.captains[captain];
	const int seat = seatUnder(position, captain);
	Resources cost;
	cost[Res::Gold] = atlas_.start().rules.bookCost;
	if(seat < 0 || hero.book || guildOf(position, seat) <= 0 || !position.purse.covers(cost))
		return false;
	position.purse -= cost;
	position.captains[captain].book = true;
	study(position, captain);
	return true;
}

bool Rulebook::forge(Position & position, int captain, int seat, int machine) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	if(seatUnder(position, captain) != seat || machine < 0 || machine >= static_cast<int>(town.machines.size()))
		return false;
	Captain & hero = position.captains[captain];
	const Machine & wanted = town.machines[machine];
	if(std::find(hero.machines.begin(), hero.machines.end(), wanted.key) != hero.machines.end())
		return false;
	Resources cost;
	cost[Res::Gold] = wanted.cost;
	if(!position.purse.covers(cost))
		return false;
	position.purse -= cost;
	hero.machines.push_back(wanted.key);
	hero.extra += wanted.strength;
	return true;
}

bool Rulebook::shop(Position & position, int captain, int place, int offer) const
{
	if(captain < 0 || captain >= static_cast<int>(position.captains.size()) || place < 0 || place >= static_cast<int>(atlas_.start().places.size()))
		return false;
	Captain & hero = position.captains[captain];
	const PlaceSpec & spec = atlas_.start().places[place];
	if(!hero.alive || hero.gone > 0 || atlas_.node(hero.at).tile != spec.tile || offer < 0 || offer >= static_cast<int>(spec.offers.size()))
		return false;
	int & shelf = position.stock[atlas_.unitsBase(atlas_.placeNode(place)) + static_cast<int>(spec.gift.units.size()) + offer];
	const Offer & wanted = spec.offers[offer];
	Resources cost;
	cost[Res::Gold] = wanted.cost;
	if(shelf <= 0 || !position.purse.covers(cost))
		return false;
	position.purse -= cost;
	shelf = 0;
	hero.might *= wanted.might;
	return true;
}

namespace
{

constexpr int DoorRangeX = 9;
constexpr int DoorRangeY = 8;

}

bool Rulebook::portal(Position & position, int captain, int seat) const
{
	const Start & start = atlas_.start();
	if(captain < 0 || captain >= static_cast<int>(position.captains.size()) || seat < 0 || seat >= static_cast<int>(start.towns.size()))
		return false;
	Captain & hero = position.captains[captain];
	if(!hero.alive || !hero.book || hero.to != NoNode || hero.gone != 0 || !holds(position, seat))
		return false;
	const auto known = std::find_if(hero.spells.begin(), hero.spells.end(), [](const KnownSpell & spell) { return spell.key == "townPortal"; });
	if(known == hero.spells.end() || hero.mana < known->mana)
		return false;
	const SpellCost & cost = known->mastery >= 3 ? start.rules.portalExpert : start.rules.portal;
	if(hero.points < cost.needed)
		return false;
	const Node node = atlas_.seatNode(seat);
	if(node == hero.at)
		return false;
	for(const Captain & other : position.captains)
		if(&other != &hero && other.alive && other.at == node && other.gone == 0)
			return false;
	if(known->mastery < 2)
	{
		const Tile from = atlas_.node(hero.at).tile;
		auto apart = [&](int each)
		{
			const Tile at = start.towns[each].tile;
			return (at.x - from.x) * (at.x - from.x) + (at.y - from.y) * (at.y - from.y);
		};
		for(int other = 0; other < static_cast<int>(start.towns.size()); ++other)
			if(holds(position, other) && (apart(other) < apart(seat) || (apart(other) == apart(seat) && other < seat)))
				return false;
	}
	hero.mana -= known->mana;
	hero.points -= cost.taken;
	hero.at = node;
	hero.aim = NoNode;
	hero.carries = false;
	position.marks[node] |= Known;
	visit(position, captain);
	return true;
}

bool Rulebook::door(Position & position, int captain, Node to) const
{
	const Start & start = atlas_.start();
	if(captain < 0 || captain >= static_cast<int>(position.captains.size()) || to < 0 || to >= atlas_.size())
		return false;
	Captain & hero = position.captains[captain];
	if(!hero.alive || !hero.book || hero.to != NoNode || hero.gone != 0 || hero.points <= 0 || to == hero.at || !(position.marks[to] & Known))
		return false;
	const auto known = std::find_if(hero.spells.begin(), hero.spells.end(), [](const KnownSpell & spell) { return spell.key == "dimensionDoor"; });
	if(known == hero.spells.end() || hero.mana < known->mana || hero.doors > known->mastery)
		return false;
	const std::vector<Node> reachable = atlas_.within(hero.at, DoorRangeX, DoorRangeY);
	if(std::find(reachable.begin(), reachable.end(), to) == reachable.end())
		return false;
	for(const Captain & other : position.captains)
		if(&other != &hero && other.alive && other.at == to && other.gone == 0)
			return false;
	const SpellCost & cost = known->mastery >= 3 ? start.rules.doorExpert : start.rules.door;
	hero.mana -= known->mana;
	hero.points = std::max(0, hero.points - cost.taken);
	++hero.doors;
	hero.at = to;
	hero.aim = NoNode;
	hero.carries = false;
	position.marks[to] |= Known;
	visit(position, captain);
	return true;
}

namespace
{

const KnownSpell * spellOf(const Captain & hero, const char * key)
{
	const auto known = std::find_if(hero.spells.begin(), hero.spells.end(), [&](const KnownSpell & spell) { return spell.key == key; });
	return known == hero.spells.end() ? nullptr : &*known;
}

Captain * caster(Position & position, int captain, const char * key)
{
	if(captain < 0 || captain >= static_cast<int>(position.captains.size()))
		return nullptr;
	Captain & hero = position.captains[captain];
	const KnownSpell * known = spellOf(hero, key);
	if(!hero.alive || !hero.book || !known || hero.mana < known->mana)
		return nullptr;
	return &hero;
}

}

bool Rulebook::fly(Position & position, int captain) const
{
	Captain * hero = caster(position, captain, "fly");
	if(!hero || hero->flying || hero->points <= 0)
		return false;
	hero->mana -= spellOf(*hero, "fly")->mana;
	hero->flying = true;
	return true;
}

bool Rulebook::waterWalk(Position & position, int captain) const
{
	Captain * hero = caster(position, captain, "waterWalk");
	if(!hero || hero->afloat || hero->gone > 0)
		return false;
	hero->mana -= spellOf(*hero, "waterWalk")->mana;
	hero->afloat = true;
	return true;
}

bool Rulebook::boat(Position & position, int captain) const
{
	Captain * hero = caster(position, captain, "summonBoat");
	if(!hero || hero->afloat || hero->gone > 0 || atlas_.start().rules.boats <= 0 || !atlas_.shore(hero->at))
		return false;
	hero->mana -= spellOf(*hero, "summonBoat")->mana;
	hero->afloat = true;
	return true;
}

bool Rulebook::scoutSpell(Position & position, int captain, const std::string & spell) const
{
	Captain * hero = caster(position, captain, spell.c_str());
	if(!hero)
		return false;
	hero->mana -= spellOf(*hero, spell.c_str())->mana;
	return true;
}

int Rulebook::cost(const Captain & hero, const Way & way) const
{
	if(!hero.flying)
		return way.cost;
	const KnownSpell * known = spellOf(hero, "fly");
	const int mastery = known ? known->mastery : 1;
	const int penalty = mastery >= 3 ? 0 : mastery == 2 ? 20 : 40;
	return std::min(way.cost, way.flight * (100 + penalty) / 100);
}

int Rulebook::grows(const Position & position, int seat, int level) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	const Seat & state = position.seats[seat];
	int fort = 0;
	int growth = -1;
	int horde = 0;
	for(size_t i = 0; i < town.buildings.size(); ++i)
	{
		if(!state.built[i])
			continue;
		const BuildingSpec & spec = town.buildings[i];
		fort = std::max(fort, spec.fort);
		if(spec.level == level)
			growth = std::max(growth, spec.growth);
		if(spec.hordeLevel == level)
			horde += spec.hordeGrowth;
	}
	if(growth < 0)
		return 0;
	const int whole = growth * (100 + fort) / 100 + horde;
	return holds(position, seat) ? whole : whole / 2;
}

int64_t Rulebook::sells(const Position & position, int seat, int weeks) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	const Seat & state = position.seats[seat];
	int64_t strength = 0;
	for(size_t level = 0; level < state.waiting.size(); ++level)
	{
		const int dwelling = dwellingOf(position, seat, static_cast<int>(level));
		if(dwelling < 0)
			continue;
		const int64_t units = state.waiting[level] + static_cast<int64_t>(grows(position, seat, static_cast<int>(level))) * weeks;
		strength += units * town.buildings[dwelling].unitStrength;
	}
	return strength;
}

bool Rulebook::muster(Position & position, int captain) const
{
	int seat = seatUnder(position, captain);
	if(seat < 0)
		return false;
	pass(position.seats[seat].garrison, position.captains[captain].army);
	return true;
}

int64_t Rulebook::token() const
{
	return std::max<int64_t>(1, atlas_.start().rules.hireToken);
}

int64_t Rulebook::speedOf(const Troop & troop) const
{
	const std::vector<int64_t> & speeds = atlas_.start().rules.speeds;
	return troop.kind >= 0 && troop.kind < static_cast<int>(speeds.size()) ? speeds[troop.kind] : 0;
}

Troop Rulebook::keeps(const Army & army) const
{
	const std::vector<int64_t> & heads = atlas_.start().rules.heads;
	const auto head = [&](const Troop & troop)
	{
		const bool known = troop.kind >= 0 && troop.kind < static_cast<int>(heads.size()) && heads[troop.kind] > 0;
		return known ? heads[troop.kind] : token();
	};
	Troop stays = army.weakest();
	int64_t fastest = 0;
	for(const Troop & troop : army.troops)
	{
		if(troop.strength <= 0)
			continue;
		const int64_t speed = speedOf(troop);
		if(speed <= 0)
			return Troop{army.weakest().kind, std::min(army.weakest().strength, head(army.weakest()))};
		if(speed > fastest || (speed == fastest && head(troop) < head(stays)))
		{
			stays = troop;
			fastest = speed;
		}
	}
	stays.strength = std::min(stays.strength, head(stays));
	return stays;
}

int Rulebook::pace(const Position & position, int captain) const
{
	const Start & start = atlas_.start();
	const Captain & hero = position.captains[captain];
	const std::vector<int> & strides = captain < static_cast<int>(start.heroes.size()) ? start.heroes[captain].strides : start.rules.hireStrides;
	int64_t slowest = 0;
	for(const Troop & troop : hero.army.troops)
	{
		if(troop.strength <= 0)
			continue;
		const int64_t speed = speedOf(troop);
		if(speed <= 0)
			return hero.daily;
		slowest = slowest == 0 ? speed : std::min(slowest, speed);
	}
	if(strides.empty() || slowest == 0)
		return hero.daily;
	return strides[std::min<size_t>(slowest, strides.size() - 1)];
}

bool Rulebook::leave(Position & position, int captain) const
{
	int seat = seatUnder(position, captain);
	if(seat < 0)
		return false;
	Army & army = position.captains[captain].army;
	const Troop stays = keeps(army);
	if(army.total() <= stays.strength)
		return false;
	const Army before = army;
	Army & garrison = position.seats[seat].garrison;
	pass(army, garrison);
	if(army.empty())
		army.troops[0] = garrison.take(stays.kind, stays.strength);
	if(army == before)
		return false;
	collect(position, seat);
	return true;
}

void Rulebook::handOver(Position & position, int captain) const
{
	study(position, captain);
	if(!position.shares.empty())
	{
		share(position, seatUnder(position, captain));
		return;
	}
	int lead = general(position);
	if(lead >= 0 && captain != lead && !position.captains[captain].carries)
		leave(position, captain);
	else
		muster(position, captain);
}

void Rulebook::share(Position & position, int seat) const
{
	if(seat < 0)
		return;
	std::vector<int> present;
	std::vector<int> zero;
	int64_t weights = std::max(0, position.hold);
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		const Captain & hero = position.captains[captain];
		if(!hero.alive || hero.carries || seatUnder(position, captain) != seat)
			continue;
		const int weight = captain < static_cast<int>(position.shares.size()) ? std::max(0, position.shares[captain]) : 0;
		if(weight == 0)
			zero.push_back(captain);
		else
		{
			present.push_back(captain);
			weights += weight;
		}
	}
	Army & garrison = position.seats[seat].garrison;
	for(int captain : zero)
	{
		Army & army = position.captains[captain].army;
		const Troop stays = keeps(army);
		pass(army, garrison);
		if(army.empty())
			army.troops[0] = garrison.take(stays.kind, stays.strength);
	}
	for(int captain : present)
		pass(position.captains[captain].army, garrison);
	const Army pool = garrison;
	for(int captain : present)
	{
		const int weight = position.shares[captain];
		Army portion;
		for(const Troop & troop : pool.troops)
			if(troop.strength > 0)
				join(portion, garrison.take(troop.kind, troop.strength * weight / weights));
		pass(portion, position.captains[captain].army);
	}
}

void Rulebook::rally(Position & position) const
{
	if(!position.shares.empty())
	{
		for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
			share(position, seat);
		return;
	}
	int lead = general(position);
	if(lead < 0)
		return;
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
		if(captain != lead && !position.captains[captain].carries)
			leave(position, captain);
	muster(position, lead);
}

int Rulebook::taker(const Position & position, int captain) const
{
	const int with = position.captains[captain].with;
	if(with >= 0 && with < static_cast<int>(position.captains.size()) && with != captain && position.captains[with].alive)
		return with;
	return general(position);
}

int Rulebook::apart(const Position & position, int captain) const
{
	if(captain < 0 || captain >= static_cast<int>(position.captains.size()))
		return -1;
	int lead = taker(position, captain);
	if(lead < 0 || captain == lead || captain < 0 || captain >= static_cast<int>(position.captains.size()))
		return -1;
	const Captain & hero = position.captains[captain];
	const Captain & chief = position.captains[lead];
	if(!hero.alive || hero.to != NoNode)
		return -1;
	int span = atlas_.far(hero.at, chief.at);
	return span < 0 ? -1 : span + chief.gone;
}

Delivery Rulebook::delivery(const Position & position, int captain, int seat) const
{
	Delivery handed;
	int lead = taker(position, captain);
	if(lead < 0 || captain == lead)
		return handed;
	handed.giver = position.captains[captain].army;
	handed.taker = position.captains[lead].army;
	if(seat >= 0)
	{
		handed.garrison = position.seats[seat].garrison;
		pass(handed.garrison, handed.giver);
	}
	auto weight = [&](int each) { return each < static_cast<int>(position.shares.size()) ? std::max(0, position.shares[each]) : 0; };
	const int64_t given = weight(captain);
	const int64_t taken = weight(lead);
	auto hand = [&](Army & from, Army & to)
	{
		const Troop stays = keeps(from);
		pass(from, to);
		if(from.empty())
			from.troops[0] = to.take(stays.kind, stays.strength);
	};
	if(given > 0 && taken > 0)
	{
		pass(handed.giver, handed.taker);
		const Army pool = handed.taker;
		for(const Troop & troop : pool.troops)
			if(troop.strength > 0)
				join(handed.giver, handed.taker.take(troop.kind, troop.strength * given / (given + taken)));
	}
	else if(given > 0)
		hand(handed.taker, handed.giver);
	else
		hand(handed.giver, handed.taker);
	handed.moved = handed.taker.total() - position.captains[lead].army.total();
	return handed;
}

bool Rulebook::deliver(Position & position, int captain) const
{
	int distance = apart(position, captain);
	if(distance < 0)
		return false;
	Captain & hero = position.captains[captain];
	Captain & chief = position.captains[taker(position, captain)];
	if(distance > hero.points || !reaches(position, hero.at, chief.at, hero.points))
		return false;
	int seat = seatUnder(position, captain);
	Delivery handed = delivery(position, captain, seat);
	if(handed.moved == 0)
		return false;
	if(seat >= 0)
		position.seats[seat].garrison = handed.garrison;
	hero.army = handed.giver;
	chief.army = handed.taker;
	hero.points = std::max(0, hero.points - distance - chief.gone);
	hero.at = chief.at;
	hero.carries = false;
	hero.with = -1;
	return true;
}

bool Rulebook::carry(Position & position, int captain, int with) const
{
	position.captains[captain].with = with;
	int lead = taker(position, captain);
	if(lead < 0 || captain == lead)
	{
		position.captains[captain].with = -1;
		return false;
	}
	if(!go(position, captain, position.captains[lead].at, position.captains[captain].learn))
		return false;
	position.captains[captain].carries = true;
	muster(position, captain);
	return true;
}

bool Rulebook::march(Position & position, int index) const
{
	Captain & hero = position.captains[index];
	if(!hero.alive || hero.to == NoNode || hero.points <= 0)
		return false;
	const Way * way = atlas_.way(hero.at, hero.to);
	if(!way || (way->wet && !hero.afloat && !hero.flying))
	{
		hero.to = NoNode;
		hero.aim = NoNode;
		hero.carries = false;
		return false;
	}
	const int price = cost(hero, *way);
	int spend = std::max(0, std::min(hero.points, price - hero.gone));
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
	if(hero.gone < price)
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
		{
			hero.aim = NoNode;
			hero.carries = false;
		}
	}
	else
	{
		hero.to = NoNode;
		hero.aim = NoNode;
		hero.carries = false;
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

bool Rulebook::heldElsewhere(const Position & position, int seat, int building) const
{
	const BuildingSpec & spec = atlas_.start().towns[seat].buildings[building];
	if(!spec.lone)
		return false;
	for(int other = 0; other < static_cast<int>(position.seats.size()); ++other)
	{
		const int index = other == seat || !holds(position, other) ? -1 : atlas_.buildingIndex(other, spec.id);
		if(index >= 0 && position.seats[other].built[index])
			return true;
	}
	return false;
}

bool Rulebook::canBuild(const Position & position, int seat, int building) const
{
	if(!holds(position, seat) || !needsMet(position, seat, building) || heldElsewhere(position, seat, building))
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
	const bool firstOfLevel = spec.level >= 0 && dwellingOf(position, seat, spec.level) < 0;
	position.purse -= spec.cost;
	position.tally.buildGold += spec.cost[Res::Gold];
	state.built[building] = 1;
	state.builtToday = true;
	position.income += spec.daily;
	int replaced = atlas_.buildingIndex(seat, spec.replaces);
	if(replaced >= 0 && state.built[replaced])
		position.income -= town.buildings[replaced].daily;
	if(firstOfLevel)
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
			replaced = replaced || (state.built[j] && town.buildings[j].level == level && town.buildings[j].replaces == spec.id && j != i);
		if(!replaced)
			chosen = static_cast<int>(i);
	}
	return chosen;
}

int64_t Rulebook::buy(Position & position, int seat, int dwelling, int64_t count, int64_t keep) const
{
	const BuildingSpec & spec = atlas_.start().towns[seat].buildings[dwelling];
	Seat & state = position.seats[seat];
	int64_t units = std::min(count, affordable(position.purse, keep, spec.unitCost));
	if(units <= 0 || !join(state.garrison, Troop{spec.kind, units * spec.unitStrength}))
		return 0;
	Resources price = scaled(spec.unitCost, units);
	position.purse -= price;
	position.tally.troopGold += price[Res::Gold];
	state.waiting[spec.level] -= static_cast<int>(units);
	return units;
}

Resources Rulebook::waitingCost(const Position & position, int seat) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	const Seat & state = position.seats[seat];
	Resources cost;
	for(size_t level = 0; level < state.waiting.size(); ++level)
		if(int dwelling = dwellingOf(position, seat, static_cast<int>(level)); dwelling >= 0 && state.waiting[level] > 0)
			cost += scaled(town.buildings[dwelling].unitCost, state.waiting[level]);
	return cost;
}

Resources Rulebook::kept(const Position & position) const
{
	const Start & start = atlas_.start();
	Resources kept;
	for(size_t seat = 0; seat < position.seats.size(); ++seat)
	{
		const TownSpec & town = start.towns[seat];
		const Seat & state = position.seats[seat];
		if(!holds(position, static_cast<int>(seat)))
			continue;
		for(size_t i = 0; i < town.buildings.size(); ++i)
			if(!state.built[i])
				kept += town.buildings[i].cost;
		kept += waitingCost(position, static_cast<int>(seat));
	}
	return kept;
}

std::vector<int> Rulebook::due(const Position & position, int seat, const std::vector<int> & order, int horizon, int64_t budget) const
{
	const TownSpec & town = atlas_.start().towns[seat];
	const Seat & state = position.seats[seat];
	const int count = static_cast<int>(town.buildings.size());
	std::vector<int> chosen;
	std::vector<uint8_t> counted(count, 0);
	int64_t spent = 0;
	bool full = false;
	const auto take = [&](int index)
	{
		if(full || counted[index] || state.built[index])
			return;
		const int64_t price = town.buildings[index].cost[Res::Gold];
		if(static_cast<int>(chosen.size()) >= horizon || spent + price > budget)
		{
			full = true;
			return;
		}
		counted[index] = 1;
		spent += price;
		chosen.push_back(index);
	};
	const auto walk = [&](const auto & self, int index, std::vector<int> & path) -> void
	{
		if(std::find(path.begin(), path.end(), index) != path.end())
			return;
		path.push_back(index);
		for(int need : town.buildings[index].needs)
			if(const int found = atlas_.buildingIndex(seat, need); found >= 0 && !full)
				self(self, found, path);
		path.pop_back();
		take(index);
	};
	for(int goal : order)
	{
		if(full)
			break;
		if(goal < 0 || goal >= count || state.built[goal] || heldElsewhere(position, seat, goal))
			continue;
		std::vector<int> path;
		walk(walk, goal, path);
	}
	return chosen;
}

Resources Rulebook::kept(const Position & position, const std::vector<std::vector<int>> & builds, int horizon) const
{
	if(horizon <= 0 && builds.empty())
		return kept(position);
	const bool whole = horizon <= 0;
	const Start & start = atlas_.start();
	const int64_t budget = whole ? std::numeric_limits<int64_t>::max() : position.purse[Res::Gold] + position.income[Res::Gold] * horizon;
	static const std::vector<int> none;
	Resources kept;
	for(size_t seat = 0; seat < position.seats.size(); ++seat)
	{
		const TownSpec & town = start.towns[seat];
		if(!holds(position, static_cast<int>(seat)))
			continue;
		kept += waitingCost(position, static_cast<int>(seat));
		const std::vector<int> & order = seat < builds.size() ? builds[seat] : none;
		for(int index : due(position, static_cast<int>(seat), order, whole ? std::numeric_limits<int>::max() : horizon, budget))
			kept += town.buildings[index].cost;
	}
	return kept;
}

Resources Rulebook::sell(Position & position, const std::vector<std::vector<int>> & builds, int horizon) const
{
	const Resources & prices = atlas_.start().rules.sale;
	const int gold = static_cast<int>(Res::Gold);
	Resources sold;
	bool open = false;
	for(int i = 0; i < ResCount; ++i)
		open = open || (i != gold && prices.amount[i] > 0 && position.purse.amount[i] > 0);
	if(!open)
		return sold;
	const Resources held = kept(position, builds, horizon);
	for(int i = 0; i < ResCount; ++i)
	{
		const int64_t spare = position.purse.amount[i] - held.amount[i];
		if(i == gold || prices.amount[i] <= 0 || spare <= 0)
			continue;
		sold.amount[i] = spare;
		position.purse.amount[i] -= spare;
		position.purse.amount[gold] += spare * prices.amount[i];
		position.tally.soldGold += spare * prices.amount[i];
	}
	return sold;
}

bool Rulebook::buy(Position & position, Res resource, int64_t amount) const
{
	return books::buy(position.purse, atlas_.start().rules.price, resource, amount);
}

void Rulebook::collect(Position & position, int seat) const
{
	if(!position.shares.empty())
	{
		share(position, seat);
		return;
	}
	Node here = atlas_.seatNode(seat);
	int lead = general(position);
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		Captain & hero = position.captains[captain];
		if((lead < 0 || captain == lead) && hero.alive && hero.at == here && hero.to == NoNode)
		{
			pass(position.seats[seat].garrison, hero.army);
			return;
		}
	}
}

int64_t Rulebook::recruit(Position & position, int seat, int64_t keep) const
{
	if(!holds(position, seat))
		return 0;
	const TownSpec & town = atlas_.start().towns[seat];
	const Seat & state = position.seats[seat];
	std::vector<Lot> offers;
	for(size_t level = 0; level < state.waiting.size(); ++level)
	{
		int dwelling = dwellingOf(position, seat, static_cast<int>(level));
		if(dwelling < 0 || state.waiting[level] <= 0)
			continue;
		const BuildingSpec & spec = town.buildings[dwelling];
		Lot offer;
		offer.slot = dwelling;
		offer.available = state.waiting[level];
		offer.strength = spec.unitStrength;
		offer.cost = spec.unitCost;
		offer.ratio = perGold(spec.unitStrength, spec.unitCost);
		offers.push_back(offer);
	}
	rank(offers);
	int64_t bought = 0;
	for(const Lot & offer : offers)
		bought += buy(position, seat, offer.slot, offer.available, keep) * offer.strength;
	if(bought > 0)
		collect(position, seat);
	return bought;
}

int Rulebook::tierOf(int seat, int kind) const
{
	const std::vector<BuildingSpec> & buildings = atlas_.start().towns[seat].buildings;
	for(size_t i = 0; i < buildings.size(); ++i)
		if(buildings[i].kind == kind && buildings[i].level >= 0 && buildings[i].unitStrength > 0)
			return static_cast<int>(i);
	return -1;
}

int64_t Rulebook::promote(const Position & position, int seat, const std::vector<Army *> & armies, Resources & purse, int64_t keep, std::vector<int> * done) const
{
	const std::vector<BuildingSpec> & buildings = atlas_.start().towns[seat].buildings;
	std::vector<Promotion> promotions;
	for(const Army * army : armies)
		for(const Troop & troop : army->troops)
		{
			if(troop.kind == NoKind || troop.strength <= 0)
				continue;
			if(std::any_of(promotions.begin(), promotions.end(), [&](const Promotion & known) { return known.kind == troop.kind; }))
				continue;
			const int from = tierOf(seat, troop.kind);
			if(from < 0)
				continue;
			const int top = dwellingOf(position, seat, buildings[from].level);
			if(top < 0 || buildings[top].kind == troop.kind || buildings[top].unitStrength <= buildings[from].unitStrength)
				continue;
			Promotion promotion;
			promotion.kind = troop.kind;
			promotion.into = buildings[top].kind;
			promotion.from = buildings[from].unitStrength;
			promotion.to = buildings[top].unitStrength;
			for(int i = 0; i < ResCount; ++i)
				promotion.step.amount[i] = std::max<int64_t>(0, buildings[top].unitCost.amount[i] - buildings[from].unitCost.amount[i]);
			promotion.ratio = perGold(promotion.to - promotion.from, promotion.step);
			promotions.push_back(promotion);
		}
	std::stable_sort(promotions.begin(), promotions.end(), [](const Promotion & a, const Promotion & b) { return a.ratio > b.ratio; });
	int64_t paid = 0;
	for(const Promotion & promotion : promotions)
		for(Army * army : armies)
			for(int slot = 0; slot < ArmySlots; ++slot)
			{
				const Troop troop = army->troops[slot];
				if(troop.kind != promotion.kind || troop.strength <= 0)
					continue;
				const int64_t count = std::max<int64_t>(1, (troop.strength + promotion.from / 2) / promotion.from);
				const Resources price = scaled(promotion.step, count);
				if(affordable(purse, keep, price) < 1)
					continue;
				army->troops[slot] = Troop{};
				join(*army, Troop{promotion.into, troop.strength * promotion.to / promotion.from});
				purse -= price;
				paid += price[Res::Gold];
				if(done && (done->empty() || done->back() != promotion.kind))
					done->push_back(promotion.kind);
				slot = -1;
			}
	return paid;
}

std::vector<int> Rulebook::refit(Position & position, int seat, int64_t keep) const
{
	std::vector<int> done;
	if(!holds(position, seat))
		return done;
	std::vector<Army *> armies{&position.seats[seat].garrison};
	for(size_t c = 0; c < position.captains.size(); ++c)
		if(seatUnder(position, static_cast<int>(c)) == seat)
			armies.push_back(&position.captains[c].army);
	position.tally.troopGold += promote(position, seat, armies, position.purse, keep, &done);
	return done;
}

int64_t Rulebook::refits(const Position & position, int seat, const Army & army, int64_t keep) const
{
	if(!holds(position, seat))
		return 0;
	Army held = army;
	Resources purse = position.purse;
	promote(position, seat, {&held}, purse, keep, nullptr);
	return held.total() - army.total();
}

int64_t Rulebook::enlist(Position & position, int seat, int level, int64_t count, int64_t keep) const
{
	if(seat < 0 || seat >= static_cast<int>(position.seats.size()) || level < 0 || level >= static_cast<int>(position.seats[seat].waiting.size()) || count <= 0 || !holds(position, seat))
		return 0;
	int dwelling = dwellingOf(position, seat, level);
	if(dwelling < 0)
		return 0;
	int64_t units = buy(position, seat, dwelling, std::min<int64_t>(count, position.seats[seat].waiting[level]), keep);
	if(units > 0)
		collect(position, seat);
	return units;
}

bool Rulebook::hire(Position & position, int seat) const
{
	const Rules & rules = atlas_.start().rules;
	int wandering = 0;
	for(const Captain & hero : position.captains)
		wandering += (hero.alive && !hero.garrisoned) ? 1 : 0;
	if(position.hiredToday || wandering >= rules.heroCap || position.captains.size() >= 16 || !position.purse.covers(rules.hireCost) || !holds(position, seat))
		return false;
	position.purse -= rules.hireCost;
	position.tally.hireGold += rules.hireCost[Res::Gold];
	Captain hero;
	hero.at = atlas_.seatNode(seat);
	hero.points = rules.hireDaily;
	hero.daily = rules.hireDaily;
	hero.army = Army(rules.hireToken);
	auto offer = std::max_element(position.tavern.begin(), position.tavern.end(), [](const Army & one, const Army & other)
	{
		return one.total() < other.total();
	});
	if(offer != position.tavern.end())
	{
		hero.army = *offer;
		*offer = Army(rules.hireToken);
	}
	hero.might = rules.hireMight;
	hero.born = rules.hireMight;
	hero.gain = rules.hireGain;
	hero.level = 1;
	position.captains.push_back(hero);
	++position.hired;
	int hired = static_cast<int>(position.captains.size()) - 1;
	if(!position.shares.empty())
	{
		share(position, seat);
		return true;
	}
	int lead = general(position);
	if(lead >= 0 && lead != hired)
		leave(position, hired);
	return true;
}

void Rulebook::dawn(Position & position) const
{
	const Start & start = atlas_.start();
	for(Node rival : atlas_.rivals())
		if(!(position.marks[rival] & Fallen))
			raid(position, rival);
	++position.day;
	position.purse += position.income;
	for(size_t captain = 0; captain < position.captains.size(); ++captain)
	{
		Captain & hero = position.captains[captain];
		if(!hero.alive)
			continue;
		hero.daily = pace(position, static_cast<int>(captain));
		hero.points = hero.daily;
		hero.mana = std::min(hero.manaCap, hero.mana + hero.manaDaily);
		hero.doors = 0;
		hero.flying = false;
		hero.afloat = false;
		if(const int seat = seatUnder(position, static_cast<int>(captain)); seat >= 0 && guildOf(position, seat) > 0)
			hero.mana = hero.manaCap;
	}
	position.hiredToday = false;
	for(Seat & seat : position.seats)
		seat.builtToday = false;
	if((position.day - 1) % 7 != 0)
		return;
	position.tavern.assign(TavernSlots, Army(start.rules.hireArmy));

	for(size_t s = 0; s < position.seats.size(); ++s)
		for(size_t level = 0; level < position.seats[s].waiting.size(); ++level)
			position.seats[s].waiting[level] += grows(position, static_cast<int>(s), static_cast<int>(level));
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

void Rulebook::fetch(Position & position) const
{
	const std::vector<PlaceSpec> & places = atlas_.start().places;
	for(size_t i = 0; i < places.size(); ++i)
	{
		const Node node = atlas_.placeNode(static_cast<int>(i));
		const PlaceSpec & place = places[i];
		if(node == NoNode)
			continue;
		const uint8_t mark = position.marks[node];
		if(place.kind != "dwelling" || place.renewal != Renewal::Weekly || place.gift.units.empty() || !(mark & Ours) || (mark & Taken))
			continue;
		const Tile at = atlas_.node(node).tile;
		int nearest = -1;
		int64_t best = 0;
		for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		{
			if(!holds(position, seat))
				continue;
			const Tile town = atlas_.node(atlas_.seatNode(seat)).tile;
			const int64_t apart = std::max(std::abs(town.x - at.x), std::abs(town.y - at.y)) + (town.z == at.z ? 0 : 1000);
			if(nearest < 0 || apart < best)
			{
				nearest = seat;
				best = apart;
			}
		}
		if(nearest >= 0 && sellTo(position, node, position.seats[nearest].garrison) > 0)
			position.marks[node] |= Taken;
	}
}

}
