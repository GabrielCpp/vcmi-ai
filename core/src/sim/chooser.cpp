#include "vanguard/sim/chooser.h"

#include "vanguard/judgement.h"
#include "vanguard/sim/hazard.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace vanguard::sim
{

namespace
{

bool replaced(const TownSpec & town, const Seat & state, int id)
{
	for(size_t j = 0; j < town.buildings.size(); ++j)
		if(state.built[j] && town.buildings[j].replaces == id)
			return true;
	return false;
}

std::vector<int> heldSeats(const Rulebook & rulebook, const Position & position)
{
	std::vector<int> seats;
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		if(rulebook.holds(position, seat))
			seats.push_back(seat);
	return seats;
}

std::vector<Node> standingRivals(const Rulebook & rulebook, const Position & position)
{
	std::vector<Node> rivals;
	for(Node rival : rulebook.atlas().rivals())
		if((position.marks[rival] & Known) && !(position.marks[rival] & Fallen))
			rivals.push_back(rival);
	return rivals;
}

int pickDefender(const Rulebook & rulebook, const Position & position, const Bearing & bearing, const std::vector<uint8_t> & sent, Node home, int arrives, int64_t theirs, int64_t garrison)
{
	const Atlas & atlas = rulebook.atlas();
	int defender = -1;
	double best = 0.0;
	int nearest = 0;
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		const Captain & hero = position.captains[captain];
		const int walk = atlas.far(hero.at, home);
		const int days = (walk + std::max(1, hero.daily) - 1) / std::max(1, hero.daily);
		if(!hero.alive || walk < 0 || days > arrives || sent[captain])
			continue;
		const double odds = rulebook.meeting().chance(static_cast<int64_t>(hero.force()) + garrison, theirs);
		if(odds < bearing.caution)
			continue;
		const bool better = bearing.hazard ? (odds > best || (odds == best && walk < nearest)) : walk < nearest;
		if(defender < 0 || better)
		{
			defender = captain;
			best = odds;
			nearest = walk;
		}
	}
	return defender;
}

bool send(const Rulebook & rulebook, const Position & position, Plan & plan, std::vector<uint8_t> & sent, int defender, int seat)
{
	if(defender < 0 || rulebook.seatUnder(position, defender) == seat)
		return false;
	plan.targets[defender].insert(plan.targets[defender].begin(), Target{rulebook.atlas().seatNode(seat)});
	sent[defender] = 1;
	return true;
}

void defendNearest(const Rulebook & rulebook, const Position & position, const Bearing & bearing, Plan & plan)
{
	const Atlas & atlas = rulebook.atlas();
	std::vector<uint8_t> sent(position.captains.size(), 0);
	for(const int seat : heldSeats(rulebook, position))
	{
		const Node home = atlas.seatNode(seat);
		const int64_t garrison = position.seats[seat].garrison.total();
		for(Node rival : standingRivals(rulebook, position))
		{
			const int arrives = rulebook.threat(position, rival, home);
			const int64_t theirs = rulebook.guardAt(position, rival);
			if(arrives < 0 || rulebook.meeting().chance(theirs, garrison) < 0.5)
				continue;
			const int defender = pickDefender(rulebook, position, bearing, sent, home, arrives, theirs, garrison);
			if(send(rulebook, position, plan, sent, defender, seat))
				break;
		}
	}
}

int64_t townIncome(const TownSpec & town, const Seat & state)
{
	int64_t gold = 0;
	for(size_t i = 0; i < town.buildings.size(); ++i)
		if(state.built[i] && !replaced(town, state, town.buildings[i].id))
			gold += town.buildings[i].daily[Res::Gold];
	return gold;
}

void defendAtRisk(const Rulebook & rulebook, const Position & position, const Bearing & bearing, Plan & plan)
{
	const Atlas & atlas = rulebook.atlas();
	struct Threatened
	{
		int seat;
		Exposure exposed;
		int arrives;
		double score;
	};
	std::vector<Threatened> threatened;
	for(const int seat : heldSeats(rulebook, position))
	{
		const Node home = atlas.seatNode(seat);
		const int64_t garrison = position.seats[seat].garrison.total();
		const Exposure exposed = exposure(atlas, position, atlas.node(home).tile, garrison);
		if(exposed.alone)
			continue;
		const int arrives = rulebook.threat(position, exposed.rival, home);
		if(arrives < 0 || rulebook.meeting().chance(rulebook.guardAt(position, exposed.rival), garrison) < 0.5)
			continue;
		const double income = static_cast<double>(townIncome(atlas.start().towns[seat], position.seats[seat]));
		threatened.push_back({seat, exposed, arrives, income * lossChance(*bearing.hazard, exposed)});
	}
	std::stable_sort(threatened.begin(), threatened.end(), [](const Threatened & one, const Threatened & other) { return one.score > other.score; });
	std::vector<uint8_t> sent(position.captains.size(), 0);
	for(const Threatened & town : threatened)
	{
		const int defender = pickDefender(rulebook, position, bearing, sent, atlas.seatNode(town.seat), town.arrives, rulebook.guardAt(position, town.exposed.rival), town.exposed.garrison);
		send(rulebook, position, plan, sent, defender, town.seat);
	}
}

void defend(const Rulebook & rulebook, const Position & position, const Bearing & bearing, Plan & plan)
{
	if(bearing.hazard)
		defendAtRisk(rulebook, position, bearing, plan);
	else
		defendNearest(rulebook, position, bearing, plan);
}

void study(const Rulebook & rulebook, const Position & position, Plan & plan)
{
	const Atlas & atlas = rulebook.atlas();
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		const Captain & hero = position.captains[captain];
		if(!hero.alive || !hero.book || hero.casts || !plan.targets[captain].empty())
			continue;
		const double worth = (hero.castMight - 1.0) * hero.force() * plan.habits.armyGold;
		const double pace = bestPace(rulebook, position, captain, plan);
		int pick = -1;
		double quickest = 0.0;
		for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		{
			const int walk = atlas.far(hero.at, atlas.seatNode(seat));
			if(!rulebook.holds(position, seat) || walk < 0 || !rulebook.teachesAt(position, captain, seat))
				continue;
			const double days = std::max(1.0, static_cast<double>(walk)) / std::max(1, hero.daily);
			if(worth / days > pace && (pick < 0 || days < quickest))
			{
				pick = seat;
				quickest = days;
			}
		}
		if(pick >= 0)
			plan.targets[captain].push_back(Target{atlas.seatNode(pick)});
	}
}
bool aimed(const Plan & plan, Node node)
{
	for(const std::vector<Target> & targets : plan.targets)
		for(const Target & target : targets)
			if(target.node == node)
				return true;
	return false;
}

bool clear(const Rulebook & rulebook, const Position & position, const Captain & hero, Node target, double caution)
{
	const Atlas & atlas = rulebook.atlas();
	const Meeting & meeting = rulebook.meeting();
	double remaining = 1.0;
	auto faces = [&](Node guard)
	{
		if(position.marks[guard] & Fallen)
			return true;
		const int64_t theirs = rulebook.guardAt(position, guard);
		const int64_t ours = static_cast<int64_t>(hero.force() * std::max(0.0, remaining));
		if(meeting.chance(ours, theirs) < caution)
			return false;
		remaining -= meeting.loss(ours, theirs);
		return true;
	};
	Node at = hero.at;
	for(int hops = 0; at != target && hops < atlas.size(); ++hops)
	{
		const Node hop = atlas.next(at, target);
		if(hop == NoNode)
			return false;
		if(const Way * way = atlas.way(at, hop))
			for(const Stop & stop : atlas.stops(*way))
				if(!faces(stop.guard))
					return false;
		if(hop != target)
			if(const PlaceSpec * place = atlas.place(hop); place && place->guard > 0 && !faces(hop))
				return false;
		at = hop;
	}
	return true;
}

double flagWorth(const PlaceSpec & place, double armyGold, const Bearing & bearing)
{
	double weekly = 0.0;
	for(const Units & units : place.gift.units)
		weekly += static_cast<double>(units.growth) * static_cast<double>(units.unitStrength);
	return std::max(bearing.flagFloor, weekly * bearing.claimAhead / 7.0 * armyGold);
}

std::optional<double> claimWorth(const Rulebook & rulebook, const Position & position, const Plan & plan, const Bearing & bearing, Node node)
{
	const Atlas & atlas = rulebook.atlas();
	const NodeInfo & info = atlas.node(node);
	const uint8_t marks = position.marks[node];
	if(!(marks & Known))
		return std::nullopt;
	const PlaceSpec * place = atlas.place(node);
	const int seat = info.kind == NodeKind::Seat ? info.spec : atlas.seatAt(node);
	double worth = 0.0;
	if(seat >= 0)
	{
		if(rulebook.holds(position, seat))
			return std::nullopt;
		worth = static_cast<double>(rulebook.sells(position, seat, bearing.claimAhead / 7)) * plan.habits.armyGold;
	}
	if(place && place->renewal == Renewal::Owned && !(marks & Ours))
		worth += static_cast<double>(goldValue(place->gift.daily)) * bearing.claimAhead;
	else if(place && place->kind == "dwelling" && !(marks & (Ours | Taken)))
		worth += flagWorth(*place, plan.habits.armyGold, bearing);
	else if(seat < 0)
		return std::nullopt;
	if(bearing.hazard)
		worth *= std::pow(1.0 - lossChance(*bearing.hazard, exposure(atlas, position, info.tile, 0)), bearing.claimAhead / 7.0);
	return worth;
}

enum class Kind
{
	Mine,
	Dwelling,
	NeutralTown,
	EnemyTown,
	Rival,
	Guard,
	Home,
	Prize,
	Lookout
};

struct Candidate
{
	Node node = NoNode;
	Kind kind = Kind::Mine;
	double worth = 0.0;
	bool guarded = false;
	int64_t strength = 0;
	double hazard = 0.0;
	double experience = 0.0;
	double threat = 0.0;
};

std::vector<Candidate> candidates(const Rulebook & rulebook, const Position & position, const Plan & plan, const Bearing & bearing)
{
	const Atlas & atlas = rulebook.atlas();
	std::set<Tile> enemy;
	for(const PlaceSpec & place : atlas.start().places)
		if(place.kind == "town" && place.owner == Owner::Other)
			enemy.insert(place.tile);
	const auto hazardAt = [&](Tile tile)
	{
		return bearing.hazard ? lossChance(*bearing.hazard, exposure(atlas, position, tile, 0)) : 0.0;
	};
	const auto experienceOf = [&](const PlaceSpec & place, int64_t strength)
	{
		return static_cast<double>(place.guardExperience * strength / std::max<int64_t>(1, place.guard)) * plan.habits.experienceGold;
	};
	const bool prizes = bearing.scorer->weighs(Feature::Prize);
	const double leadArmy = plan.lead >= 0 ? static_cast<double>(position.captains[plan.lead].army.total()) : 0.0;
	const auto prizeWorth = [&](const PlaceSpec * place, uint8_t marks)
	{
		const bool kind = place && (place->kind == "pile" || place->kind == "chest" || place->kind == "artifact" || place->kind == "boost");
		return prizes && kind && (marks & Known) && !(marks & Taken) ? giftGold(place->gift, plan.habits, leadArmy) : 0.0;
	};
	const auto stockWorth = [&](Node node)
	{
		const PlaceSpec * place = atlas.place(node);
		if(!place || place->kind != "dwelling" || !(position.marks[node] & Ours) || place->guard > 0)
			return 0.0;
		double worth = 0.0;
		for(size_t i = 0; i < place->gift.units.size(); ++i)
		{
			const Units & units = place->gift.units[i];
			const int64_t waiting = position.stock[atlas.unitsBase(node) + static_cast<int>(i)];
			worth += static_cast<double>(std::min<int64_t>(waiting, affordable(position.purse, 0, units.unitCost)) * units.unitStrength) * plan.habits.armyGold;
		}
		return worth;
	};
	const bool exploring = bearing.scorer->weighs(Feature::Explore);
	std::vector<Candidate> found;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		const PlaceSpec * place = atlas.place(node);
		const uint8_t marks = position.marks[node];
		Candidate candidate;
		candidate.node = node;
		candidate.hazard = hazardAt(info.tile);
		if(info.kind == NodeKind::Lookout)
		{
			if(exploring && !(marks & Taken) && info.unseen > 0)
			{
				candidate.kind = Kind::Lookout;
				candidate.worth = static_cast<double>(info.unseen);
				found.push_back(candidate);
			}
			continue;
		}
		if(const std::optional<double> worth = claimWorth(rulebook, position, plan, bearing, node))
		{
			const int seat = info.kind == NodeKind::Seat ? info.spec : atlas.seatAt(node);
			if(seat >= 0)
				candidate.kind = enemy.count(info.tile) ? Kind::EnemyTown : Kind::NeutralTown;
			else
				candidate.kind = place->kind == "dwelling" ? Kind::Dwelling : Kind::Mine;
			candidate.worth = *worth;
		}
		else if(const double waiting = stockWorth(node); waiting > 0.0)
		{
			candidate.kind = Kind::Dwelling;
			candidate.worth = waiting;
		}
		else if(const double gift = prizeWorth(place, marks); gift > 0.0)
		{
			candidate.kind = Kind::Prize;
			candidate.worth = gift;
		}
		else if(place && place->kind != "rival" && place->kind != "dwelling" && place->renewal != Renewal::Owned && place->guard > 0 && (marks & Known) && !(marks & Fallen))
		{
			candidate.kind = Kind::Guard;
			candidate.worth = static_cast<double>(goldValue(place->gift.once)) + static_cast<double>(place->gift.army.total()) * plan.habits.armyGold;
		}
		else
			continue;
		if(place && place->guard > 0 && !(marks & Fallen))
		{
			candidate.guarded = true;
			candidate.strength = rulebook.guardAt(position, node);
			candidate.experience = experienceOf(*place, candidate.strength);
		}
		found.push_back(candidate);
	}
	for(Node rival : standingRivals(rulebook, position))
	{
		const PlaceSpec * place = atlas.place(rival);
		Candidate candidate;
		candidate.node = rival;
		candidate.kind = Kind::Rival;
		candidate.guarded = true;
		candidate.strength = rulebook.guardAt(position, rival);
		candidate.hazard = hazardAt(atlas.node(rival).tile);
		candidate.experience = experienceOf(*place, candidate.strength);
		found.push_back(candidate);
	}
	return found;
}

std::optional<Candidate> homeOf(const Rulebook & rulebook, const Position & position, const Bearing & bearing, const Captain & hero)
{
	const Atlas & atlas = rulebook.atlas();
	std::optional<Candidate> home;
	int nearest = 0;
	for(const int seat : heldSeats(rulebook, position))
	{
		const Node node = atlas.seatNode(seat);
		const int walk = atlas.far(hero.at, node);
		if(walk >= 0 && (!home || walk < nearest))
		{
			Candidate candidate;
			candidate.node = node;
			candidate.kind = Kind::Home;
			candidate.strength = position.seats[seat].garrison.total();
			candidate.guarded = candidate.strength > 0;
			if(bearing.hazard)
				candidate.hazard = lossChance(*bearing.hazard, exposure(atlas, position, atlas.node(node).tile, candidate.strength));
			home = candidate;
			nearest = walk;
		}
	}
	if(home)
	{
		int soonest = 14;
		for(Node rival : standingRivals(rulebook, position))
		{
			const int arrives = rulebook.threat(position, rival, home->node);
			if(arrives >= 0)
				soonest = std::min(soonest, arrives);
		}
		home->threat = static_cast<double>(std::clamp(14 - soonest, 0, 14));
	}
	return home;
}

}

Role roleOf(int captain, double force, int lead, double leadForce, double collectorShare)
{
	if(captain == lead)
		return Role::General;
	return force >= collectorShare * leadForce ? Role::Collector : Role::Scout;
}

namespace
{

void assign(const Rulebook & rulebook, const Position & position, Plan & plan, const Bearing & bearing)
{
	const Atlas & atlas = rulebook.atlas();
	const Meeting & meeting = rulebook.meeting();
	const std::vector<Candidate> places = candidates(rulebook, position, plan, bearing);
	std::vector<int> order;
	double total = 0.0;
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		const Captain & hero = position.captains[captain];
		if(!hero.alive)
			continue;
		total += hero.force();
		if(plan.targets[captain].empty())
			order.push_back(captain);
	}
	std::stable_sort(order.begin(), order.end(), [&](int one, int other) { return position.captains[one].force() > position.captains[other].force(); });
	const double leadForce = plan.lead >= 0 ? position.captains[plan.lead].force() : 0.0;
	for(const int captain : order)
	{
		const Captain & hero = position.captains[captain];
		const int64_t force = static_cast<int64_t>(hero.force());
		const Role role = roleOf(captain, hero.force(), plan.lead, leadForce, bearing.collectorShare);
		std::vector<Candidate> options = places;
		if(const std::optional<Candidate> home = homeOf(rulebook, position, bearing, hero))
			options.push_back(*home);
		Node pick = NoNode;
		double best = 0.0;
		for(const Candidate & candidate : options)
		{
			const int walk = atlas.far(hero.at, candidate.node);
			if(walk < 0 || aimed(plan, candidate.node))
				continue;
			if(candidate.kind == Kind::Prize && atlas.place(candidate.node)->renewal == Renewal::PerHero && (position.visitedBy[candidate.node] & (1u << (captain % 8))))
				continue;
			Features features{};
			const auto set = [&](Feature feature, double value) { features[static_cast<size_t>(feature)] = value; };
			const double win = candidate.guarded ? meeting.chance(force, candidate.strength) : 1.0;
			set(Feature::Worth, std::log1p(candidate.worth));
			set(Feature::Days, std::log(std::max(bearing.dayFloor, static_cast<double>(walk) / std::max(1, hero.daily))));
			set(Feature::Odds, candidate.guarded ? std::log(static_cast<double>(force + 1) / static_cast<double>(candidate.strength + 1)) : 0.0);
			set(Feature::Win, win);
			set(Feature::Risky, win < bearing.caution ? 1.0 : 0.0);
			set(static_cast<Feature>(static_cast<int>(Feature::Mine) + static_cast<int>(candidate.kind)), 1.0);
			set(Feature::Lead, captain == plan.lead ? 1.0 : 0.0);
			set(Feature::Share, total > 0.0 ? hero.force() / total : 0.0);
			set(Feature::Hazard, candidate.hazard);
			set(Feature::Threat, candidate.threat);
			set(Feature::Experience, std::log1p(candidate.guarded ? candidate.experience : 0.0));
			set(Feature::Bias, 1.0);
			const double rated = score(*bearing.scorer, role, features);
			if(rated > best && clear(rulebook, position, hero, candidate.node, bearing.caution))
			{
				pick = candidate.node;
				best = rated;
			}
		}
		if(pick != NoNode)
			plan.targets[captain].push_back(Target{pick});
	}
}

void claim(const Rulebook & rulebook, const Position & position, Plan & plan, const Bearing & bearing)
{
	const double caution = bearing.caution;
	const Atlas & atlas = rulebook.atlas();
	const Meeting & meeting = rulebook.meeting();
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		const Captain & hero = position.captains[captain];
		if(!hero.alive || captain == plan.lead || !plan.targets[captain].empty())
			continue;
		const int64_t force = static_cast<int64_t>(hero.force());
		Node pick = NoNode;
		double best = 0.0;
		Node scout = NoNode;
		double widest = 0.0;
		for(Node node = 0; node < atlas.size(); ++node)
		{
			const NodeInfo & info = atlas.node(node);
			const uint8_t marks = position.marks[node];
			const int walk = atlas.far(hero.at, node);
			if(walk < 0 || aimed(plan, node) || !clear(rulebook, position, hero, node, caution))
				continue;
			const double days = std::max(1.0, static_cast<double>(walk)) / std::max(1, hero.daily);
			if(info.kind == NodeKind::Lookout)
			{
				const double seen = info.unseen / days;
				if(!(marks & Taken) && info.unseen > 0 && seen > widest)
				{
					scout = node;
					widest = seen;
				}
				continue;
			}
			const std::optional<double> worth = claimWorth(rulebook, position, plan, bearing, node);
			if(!worth)
				continue;
			const PlaceSpec * place = atlas.place(node);
			if(place && place->guard > 0 && !(marks & Fallen) && meeting.chance(force, rulebook.guardAt(position, node)) < caution)
				continue;
			if(*worth / days > best)
			{
				pick = node;
				best = *worth / days;
			}
		}
		if(pick == NoNode)
			pick = scout;
		if(pick != NoNode)
			plan.targets[captain].push_back(Target{pick});
	}
}
}

std::vector<int> hallChain(const Atlas & atlas, const Position & position, int seat, const Bearing & bearing)
{
	const TownSpec & town = atlas.start().towns[seat];
	const Seat & state = position.seats[seat];
	std::vector<int> income;
	std::vector<int> low;
	std::vector<int> high;
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
	{
		const BuildingSpec & spec = town.buildings[i];
		if(state.built[i] || replaced(town, state, spec.id))
			continue;
		if(spec.daily[Res::Gold] > 0)
			income.push_back(i);
		else if(spec.level >= 0)
			(spec.level < bearing.lowDwellings ? low : high).push_back(i);
	}
	std::stable_sort(income.begin(), income.end(), [&](int one, int other) { return town.buildings[one].daily[Res::Gold] < town.buildings[other].daily[Res::Gold]; });
	const auto dwellingOrder = [&](int one, int other)
	{
		const BuildingSpec & a = town.buildings[one];
		const BuildingSpec & b = town.buildings[other];
		if(a.level != b.level)
			return a.level < b.level;
		if((a.replaces >= 0) != (b.replaces >= 0))
			return a.replaces < 0;
		return goldValue(a.cost) < goldValue(b.cost);
	};
	std::stable_sort(low.begin(), low.end(), dwellingOrder);
	std::stable_sort(high.begin(), high.end(), dwellingOrder);
	std::vector<int> chain;
	const auto base = [&](int level)
	{
		const auto found = std::find_if(low.begin(), low.end(), [&](int i) { return town.buildings[i].level == level && town.buildings[i].replaces < 0; });
		if(found == low.end())
			return;
		chain.push_back(*found);
		low.erase(found);
	};
	const auto hall = [&](size_t rank)
	{
		if(rank < income.size())
			chain.push_back(income[rank]);
	};
	base(0);
	base(1);
	hall(0);
	base(2);
	hall(1);
	base(3);
	for(size_t rank = 2; rank < income.size(); ++rank)
		hall(rank);
	chain.insert(chain.end(), low.begin(), low.end());
	chain.insert(chain.end(), high.begin(), high.end());
	return chain;
}

namespace
{

struct Lot
{
	int seat = 0;
	int level = 0;
	int64_t units = 0;
	int64_t strength = 0;
	int64_t price = 1;
};

struct Charge
{
	bool met = true;
	int64_t gold = 0;
	int steps = 0;
};

double armyOver(std::vector<Lot> lots, int64_t gold)
{
	std::stable_sort(lots.begin(), lots.end(), [](const Lot & a, const Lot & b)
	{
		return static_cast<double>(a.strength) / static_cast<double>(a.price) > static_cast<double>(b.strength) / static_cast<double>(b.price);
	});
	double bought = 0.0;
	for(const Lot & lot : lots)
	{
		const int64_t count = std::min(lot.units, std::max<int64_t>(0, gold) / lot.price);
		bought += static_cast<double>(count * lot.strength);
		gold -= count * lot.price;
	}
	return bought;
}

int weekStarts(int from, int to)
{
	int weeks = 0;
	for(int day = from + 1; day <= to; ++day)
		weeks += (day - 1) % 7 == 0 ? 1 : 0;
	return weeks;
}

int64_t priceOf(const Resources & cost)
{
	return std::max<int64_t>(1, goldValue(cost));
}

std::vector<Lot> supplyOf(const Rulebook & rulebook, const Position & position, int horizon)
{
	const Start & start = rulebook.atlas().start();
	const int weeks = weekStarts(position.day, position.day + horizon);
	std::vector<Lot> lots;
	for(const int seat : heldSeats(rulebook, position))
	{
		const std::vector<int> & waiting = position.seats[seat].waiting;
		for(int level = 0; level < static_cast<int>(waiting.size()); ++level)
		{
			const int dwelling = rulebook.dwellingOf(position, seat, level);
			if(dwelling < 0)
				continue;
			const BuildingSpec & spec = start.towns[seat].buildings[dwelling];
			lots.push_back({seat, level, waiting[level] + static_cast<int64_t>(rulebook.grows(position, seat, level)) * weeks, spec.unitStrength, priceOf(spec.unitCost)});
		}
	}
	return lots;
}

Charge chargeOf(const Atlas & atlas, const Position & position, int seat, int goal)
{
	const TownSpec & town = atlas.start().towns[seat];
	Charge charge;
	charge.gold = goldValue(town.buildings[goal].cost);
	std::set<int> seen{goal};
	const auto walk = [&](const auto & self, int index) -> void
	{
		for(const int need : town.buildings[index].needs)
		{
			const int found = atlas.buildingIndex(seat, need);
			if(found < 0)
			{
				charge.met = false;
				continue;
			}
			if(position.seats[seat].built[found] || !seen.insert(found).second)
				continue;
			charge.gold += goldValue(town.buildings[found].cost);
			++charge.steps;
			self(self, found);
		}
	};
	walk(walk, goal);
	return charge;
}

int marketIndex(const Rulebook & rulebook, const Position & position, int seat)
{
	const TownSpec & town = rulebook.atlas().start().towns[seat];
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
		if(town.buildings[i].market && !position.seats[seat].built[i] && !replaced(town, position.seats[seat], town.buildings[i].id))
			return i;
	return -1;
}

bool marketHeld(const Rulebook & rulebook, const Position & position)
{
	for(const int seat : heldSeats(rulebook, position))
	{
		const TownSpec & town = rulebook.atlas().start().towns[seat];
		for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
			if(town.buildings[i].market && position.seats[seat].built[i])
				return true;
	}
	return false;
}

}

std::vector<Margin> margins(const Rulebook & rulebook, const Position & position, int seat, const std::vector<int> & candidates, int horizon)
{
	const Atlas & atlas = rulebook.atlas();
	const TownSpec & town = atlas.start().towns[seat];
	const Seat & state = position.seats[seat];
	const std::vector<Lot> supply = supplyOf(rulebook, position, horizon);
	const int64_t gold = position.purse[Res::Gold] + position.income[Res::Gold] * horizon;
	const double base = armyOver(supply, gold);
	std::optional<Resources> held;
	std::vector<Margin> found;
	for(const int index : candidates)
	{
		Margin margin;
		margin.building = index;
		margin.army = -std::numeric_limits<double>::infinity();
		const bool valid = rulebook.holds(position, seat) && index >= 0 && index < static_cast<int>(town.buildings.size()) && !state.built[index] && !replaced(town, state, town.buildings[index].id) && !rulebook.heldElsewhere(position, seat, index);
		const Charge charge = valid ? chargeOf(atlas, position, seat, index) : Charge{false, 0, 0};
		if(!valid || !charge.met)
		{
			found.push_back(margin);
			continue;
		}
		const BuildingSpec & spec = town.buildings[index];
		int64_t daily = spec.daily[Res::Gold];
		if(const int below = atlas.buildingIndex(seat, spec.replaces); below >= 0 && state.built[below])
			daily -= town.buildings[below].daily[Res::Gold];
		int64_t after = gold - charge.gold + daily * std::max(0, horizon - charge.steps);
		if(spec.market)
		{
			if(!held)
				held = rulebook.kept(position, {}, horizon);
			for(int i = 0; i < ResCount; ++i)
				if(i != static_cast<int>(Res::Gold))
					after += std::max<int64_t>(0, position.purse.amount[i] - held->amount[i]) * atlas.start().rules.sale.amount[i];
		}
		std::vector<Lot> lots = supply;
		if(spec.level >= 0)
		{
			const auto same = std::find_if(lots.begin(), lots.end(), [&](const Lot & lot) { return lot.seat == seat && lot.level == spec.level; });
			if(same != lots.end())
			{
				same->strength = spec.unitStrength;
				same->price = priceOf(spec.unitCost);
			}
			else
				lots.push_back({seat, spec.level, static_cast<int64_t>(spec.growth) * (1 + weekStarts(position.day + charge.steps, position.day + horizon)), spec.unitStrength, priceOf(spec.unitCost)});
		}
		margin.army = armyOver(lots, after) - base;
		margin.gold = charge.gold;
		found.push_back(margin);
	}
	return found;
}

namespace
{

void byMargin(const Rulebook & rulebook, const Position & position, Plan & plan, const Bearing & bearing)
{
	const bool market = marketHeld(rulebook, position);
	double best = 0.0;
	for(const int seat : heldSeats(rulebook, position))
	{
		std::vector<int> options = plan.builds[seat];
		if(const int index = market ? -1 : marketIndex(rulebook, position, seat); index >= 0)
			options.push_back(index);
		const std::vector<Margin> worth = margins(rulebook, position, seat, options, bearing.horizon);
		std::vector<Margin> paying;
		std::vector<int> rest;
		for(size_t i = 0; i < options.size(); ++i)
		{
			if(worth[i].army > 0.0)
				paying.push_back(worth[i]);
			else if(i < plan.builds[seat].size())
				rest.push_back(options[i]);
		}
		std::stable_sort(paying.begin(), paying.end(), [](const Margin & a, const Margin & b)
		{
			return a.army / static_cast<double>(std::max<int64_t>(1, a.gold)) > b.army / static_cast<double>(std::max<int64_t>(1, b.gold));
		});
		std::vector<int> order;
		for(const Margin & margin : paying)
		{
			order.push_back(margin.building);
			best = std::max(best, margin.army);
		}
		order.insert(order.end(), rest.begin(), rest.end());
		plan.builds[seat] = std::move(order);
	}
	plan.habits.troopsFirst = !(best > 0.0);
}

void frontMarket(const Rulebook & rulebook, const Position & position, Plan & plan, int horizon)
{
	if(horizon <= 0)
		return;
	const Start & start = rulebook.atlas().start();
	const int seats = static_cast<int>(position.seats.size());
	int target = -1;
	int market = -1;
	for(int seat = 0; seat < seats; ++seat)
	{
		if(!rulebook.holds(position, seat))
			continue;
		const TownSpec & town = start.towns[seat];
		for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
		{
			if(!town.buildings[i].market)
				continue;
			if(position.seats[seat].built[i])
				return;
			if(target < 0)
			{
				target = seat;
				market = i;
			}
		}
	}
	if(target < 0)
		return;
	const Resources held = rulebook.kept(position, plan.builds, horizon);
	bool spare = false;
	for(int i = 0; i < ResCount; ++i)
		spare = spare || (i != static_cast<int>(Res::Gold) && position.purse.amount[i] > held.amount[i]);
	if(!spare)
		return;
	std::vector<int> & order = plan.builds[target];
	order.erase(std::remove(order.begin(), order.end(), market), order.end());
	order.insert(order.begin(), market);
}

}

Plan choose(const Rulebook & rulebook, const Position & position, int carriedLead, const Bearing & bearing)
{
	const Atlas & atlas = rulebook.atlas();
	Plan plan;
	plan.lead = leader(position, carriedLead, LeaderKeep);
	plan.habits.caution = bearing.caution;
	plan.habits.troopsFirst = true;
	plan.habits.experienceGold = bearing.experienceGold;
	plan.habits.horizon = bearing.horizon;
	plan.habits.courierShare = bearing.courierShare;
	plan.habits.couriers = bearing.couriers;
	int held = 0;
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		held += rulebook.holds(position, seat) ? 1 : 0;
	plan.habits.heroes = std::min(bearing.heroCap, bearing.heroes + bearing.perTown * std::max(0, held - 1));
	plan.builds.resize(position.seats.size());
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		if(rulebook.holds(position, seat))
			plan.builds[seat] = hallChain(atlas, position, seat, bearing);
	if(bearing.margin && bearing.horizon > 0)
		byMargin(rulebook, position, plan, bearing);
	frontMarket(rulebook, position, plan, bearing.horizon);
	plan.targets.resize(position.captains.size());
	defend(rulebook, position, bearing, plan);
	study(rulebook, position, plan);
	if(bearing.scorer)
		assign(rulebook, position, plan, bearing);
	claim(rulebook, position, plan, bearing);
	return plan;
}

Chooser::Chooser(Campaigner::Scout scout, std::shared_ptr<const Meeting> meeting, Bearing bearing)
	: scout(std::move(scout))
	, meeting(std::move(meeting))
	, bearing(bearing)
{
}

TurnReport Chooser::takeTurn(Game & game)
{
	TurnReport report;
	const auto began = std::chrono::steady_clock::now();
	const int rounds = std::max(1, bearing.rounds);
	for(int round = 0; round < rounds; ++round)
	{
		if(!playRound(game, round, report))
			break;
		if(bearing.time && std::chrono::steady_clock::now() - began >= *bearing.time)
			break;
	}
	return report;
}

bool Chooser::playRound(Game & game, int round, TurnReport & report)
{
	Atlas atlas(scout());
	Rulebook rulebook(atlas, *meeting);
	const Start & start = atlas.start();
	const int day = start.day;
	Position position = first(atlas, 0);
	position.random = static_cast<uint64_t>(day) * 1000;
	int carried = -1;
	for(size_t captain = 0; captain < start.heroes.size(); ++captain)
		if(lead != NoObject && start.heroes[captain].id == lead)
			carried = static_cast<int>(captain);
	last = choose(rulebook, position, carried, bearing);
	lead = last.lead >= 0 && last.lead < static_cast<int>(start.heroes.size()) ? start.heroes[last.lead].id : NoObject;
	Herald herald(atlas, game, *meeting, last.habits.caution, bearing.strikeBar, last.lead, round + 1 < std::max(1, bearing.rounds));
	TurnReport done = herald.carryOut(today(rulebook, position, last, day + bearing.ahead));
	report.events.insert(report.events.end(), done.events.begin(), done.events.end());
	report.rounds += done.rounds;
	return herald.sawMore();
}

const Plan & Chooser::lastPlan() const
{
	return last;
}

}
