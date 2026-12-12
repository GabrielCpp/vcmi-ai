#include "vanguard/sim/chooser.h"

#include "vanguard/judgement.h"
#include "vanguard/sim/hazard.h"

#include <algorithm>
#include <cmath>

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
		for(Node rival : atlas.rivals())
		{
			if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
				continue;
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
			if(!(marks & Known))
				continue;
			const PlaceSpec * place = atlas.place(node);
			const int seat = info.kind == NodeKind::Seat ? info.spec : atlas.seatAt(node);
			double worth = 0.0;
			if(seat >= 0)
			{
				if(rulebook.holds(position, seat))
					continue;
				worth = static_cast<double>(rulebook.sells(position, seat, bearing.claimAhead / 7)) * plan.habits.armyGold;
			}
			if(place && place->renewal == Renewal::Owned && !(marks & Ours))
				worth += static_cast<double>(goldValue(place->gift.daily)) * bearing.claimAhead;
			else if(place && place->kind == "dwelling" && !(marks & (Ours | Taken)))
				worth += flagWorth(*place, plan.habits.armyGold, bearing);
			else if(seat < 0)
				continue;
			if(bearing.hazard)
				worth *= std::pow(1.0 - lossChance(*bearing.hazard, exposure(atlas, position, info.tile, 0)), bearing.claimAhead / 7.0);
			if(place && place->guard > 0 && !(marks & Fallen) && meeting.chance(force, rulebook.guardAt(position, node)) < caution)
				continue;
			if(worth / days > best)
			{
				pick = node;
				best = worth / days;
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

Plan choose(const Rulebook & rulebook, const Position & position, int carriedLead, const Bearing & bearing)
{
	const Atlas & atlas = rulebook.atlas();
	Plan plan;
	plan.lead = leader(position, carriedLead, LeaderKeep);
	plan.habits.caution = bearing.caution;
	plan.habits.troopsFirst = true;
	plan.habits.experienceGold = bearing.experienceGold;
	int held = 0;
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		held += rulebook.holds(position, seat) ? 1 : 0;
	plan.habits.heroes = std::min(bearing.heroCap, bearing.heroes + bearing.perTown * std::max(0, held - 1));
	plan.builds.resize(position.seats.size());
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		if(rulebook.holds(position, seat))
			plan.builds[seat] = hallChain(atlas, position, seat, bearing);
	plan.targets.resize(position.captains.size());
	defend(rulebook, position, bearing, plan);
	study(rulebook, position, plan);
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
