#include "vanguard/sim/loan.h"

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/rulebook.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <istream>
#include <limits>
#include <sstream>

namespace vanguard::sim
{

namespace
{

constexpr double TownWeight = 1000000.0;
constexpr double HoldingWeight = 250000.0;
constexpr int ActiveSeenCap = 8;
constexpr int ActiveFogCap = 3;
constexpr int SeedCap = 4;
constexpr int SeedRouteCap = 6;
constexpr int ActiveLookahead = 21;

int tileDistance(Tile a, Tile b)
{
	if(a.z != b.z)
		return 200;
	return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}

Node matchNode(const Atlas & atlas, const Milestone & milestone)
{
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		if(info.tile != milestone.tile)
			continue;
		if(info.kind == NodeKind::Seat && milestone.kind == "town")
			return node;
		if(info.kind == NodeKind::Place)
		{
			const PlaceSpec * place = atlas.place(node);
			if(place && place->kind == milestone.kind)
				return node;
		}
	}
	return NoNode;
}

bool ownsNode(const Rulebook & rulebook, const Position & position, Node node)
{
	const int seat = rulebook.atlas().seatAt(node);
	if(seat >= 0)
		return rulebook.holds(position, seat);
	return (position.marks[node] & Ours) != 0;
}

bool hasTarget(const std::vector<Target> & route, Node node)
{
	return std::any_of(route.begin(), route.end(), [&](const Target & target) { return target.node == node; });
}

bool hasTargetAny(const Plan & plan, Node node)
{
	return std::any_of(plan.targets.begin(), plan.targets.end(), [&](const std::vector<Target> & route) { return hasTarget(route, node); });
}

void prependTarget(Plan & plan, int captain, Node node)
{
	if(captain < 0 || node == NoNode)
		return;
	if(static_cast<int>(plan.targets.size()) <= captain)
		plan.targets.resize(static_cast<size_t>(captain + 1));
	std::vector<Target> & route = plan.targets[static_cast<size_t>(captain)];
	if(hasTarget(route, node))
		return;
	route.insert(route.begin(), Target{node, false});
	if(static_cast<int>(route.size()) > SeedRouteCap)
		route.resize(static_cast<size_t>(SeedRouteCap));
}

int pickCaptain(const Atlas & atlas, const Position & position, Node goal, bool heavy)
{
	int best = -1;
	if(heavy)
	{
		const int chief = general(position);
		if(chief >= 0 && chief < static_cast<int>(position.captains.size()) && position.captains[chief].alive)
			return chief;
		double strongest = -1.0;
		for(int c = 0; c < static_cast<int>(position.captains.size()); ++c)
			if(position.captains[c].alive && position.captains[c].force() > strongest)
			{
				strongest = position.captains[c].force();
				best = c;
			}
		return best;
	}
	int bestDist = std::numeric_limits<int>::max();
	const Tile targetTile = atlas.node(goal).tile;
	for(int c = 0; c < static_cast<int>(position.captains.size()); ++c)
	{
		const Captain & hero = position.captains[c];
		if(!hero.alive)
			continue;
		const int far = atlas.far(hero.at, goal);
		const int cost = far >= 0 ? far : 100000 + tileDistance(atlas.node(hero.at).tile, targetTile) * 100;
		if(cost < bestDist)
		{
			bestDist = cost;
			best = c;
		}
	}
	return best;
}

Node frontierToward(const Atlas & atlas, const Position & position, Tile goal)
{
	Node best = NoNode;
	int bestDist = std::numeric_limits<int>::max();
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		if(info.kind != NodeKind::Lookout)
			continue;
		if(info.tile.z != goal.z || (position.marks[node] & Taken))
			continue;
		if(!(position.marks[node] & Known) && !info.frontier)
			continue;
		const int dist = tileDistance(info.tile, goal);
		if(dist < bestDist)
		{
			bestDist = dist;
			best = node;
		}
	}
	return best;
}

}

Loan readLoan(std::istream & in)
{
	Loan loan;
	for(std::string line; std::getline(in, line);)
	{
		const size_t hash = line.find('#');
		if(hash != std::string::npos)
			line.erase(hash);
		std::istringstream parts(line);
		Milestone m;
		if(parts >> m.day >> m.kind >> m.tile.x >> m.tile.y >> m.tile.z)
			loan.milestones.push_back(std::move(m));
	}
	std::stable_sort(loan.milestones.begin(), loan.milestones.end(), [](const Milestone & a, const Milestone & b) {
		return a.day < b.day;
	});
	return loan;
}

void seedLoan(Plan & plan, const Rulebook & rulebook, const Position & position, const Loan & loan, int lookahead)
{
	if(loan.empty())
		return;
	const Atlas & atlas = rulebook.atlas();
	int seeded = 0;
	int considered = 0;
	for(const Milestone & m : loan.milestones)
	{
		if(seeded >= SeedCap)
			break;
		const Node node = matchNode(atlas, m);
		if(node != NoNode)
		{
			if(ownsNode(rulebook, position, node))
				continue;
			if(considered >= ActiveSeenCap && m.day > position.day + lookahead)
				continue;
			++considered;
			if(hasTargetAny(plan, node))
				continue;
			const PlaceSpec * place = atlas.place(node);
			const bool guarded = place && place->guard > 0 && !(position.marks[node] & Fallen);
			const int captain = pickCaptain(atlas, position, node, m.kind == "town" || guarded);
			if(captain >= 0)
			{
				prependTarget(plan, captain, node);
				++seeded;
			}
		}
		else
		{
			if(considered >= ActiveFogCap && m.day > position.day + lookahead)
				continue;
			++considered;
			const Node lookout = frontierToward(atlas, position, m.tile);
			if(lookout == NoNode || hasTargetAny(plan, lookout))
				continue;
			const int captain = pickCaptain(atlas, position, lookout, false);
			if(captain >= 0)
			{
				prependTarget(plan, captain, lookout);
				++seeded;
			}
		}
	}
}

LoanWorth::LoanWorth(std::shared_ptr<const Worth> inner, Loan loan)
	: inner(std::move(inner))
	, loan(std::move(loan))
{
}

const std::vector<Node> & LoanWorth::resolve(const Atlas & atlas) const
{
	const Key key{&atlas, atlas.size(), atlas.start().day};
	for(const auto & [saved, nodes] : cache)
		if(saved == key)
			return nodes;
	std::vector<Node> nodes;
	nodes.reserve(loan.milestones.size());
	for(const Milestone & m : loan.milestones)
		nodes.push_back(matchNode(atlas, m));
	if(cache.size() >= 8)
		cache.erase(cache.begin());
	cache.emplace_back(key, std::move(nodes));
	return cache.back().second;
}

double LoanWorth::of(const Rulebook & rulebook, const Position & position) const
{
	double total = inner->of(rulebook, position);
	if(loan.empty())
		return total;
	const Atlas & atlas = rulebook.atlas();
	const std::vector<Node> & nodes = resolve(atlas);
	int activeSeen = 0;
	int activeFog = 0;
	for(size_t i = 0; i < loan.milestones.size(); ++i)
	{
		const Milestone & m = loan.milestones[i];
		const Node node = nodes[i];
		const double urgency = 1.0 / (1.0 + static_cast<double>(std::max(0, m.day - position.day)) / 7.0);
		const double prize = (m.kind == "town" ? TownWeight : HoldingWeight) * urgency;
		if(node != NoNode)
		{
			if(ownsNode(rulebook, position, node))
			{
				total += prize;
				continue;
			}
			if(activeSeen >= ActiveSeenCap && m.day > position.day + ActiveLookahead)
				continue;
			++activeSeen;
			if(position.marks[node] & Fallen)
				total += 0.25 * prize;
			double bestDays = std::numeric_limits<double>::max();
			for(const Captain & hero : position.captains)
			{
				if(!hero.alive)
					continue;
				const int far = atlas.far(hero.at, node);
				const double days = far >= 0
					? static_cast<double>(far) / std::max(1.0, static_cast<double>(hero.daily))
					: static_cast<double>(tileDistance(atlas.node(hero.at).tile, m.tile)) / 12.0 + 3.0;
				bestDays = std::min(bestDays, days);
			}
			if(bestDays < std::numeric_limits<double>::max())
				total += 0.12 * prize / (1.0 + bestDays);
		}
		else
		{
			if(activeFog >= ActiveFogCap)
				continue;
			++activeFog;
			int bestDist = std::numeric_limits<int>::max();
			for(const Captain & hero : position.captains)
			{
				if(!hero.alive)
					continue;
				bestDist = std::min(bestDist, tileDistance(atlas.node(hero.at).tile, m.tile));
			}
			if(bestDist < std::numeric_limits<int>::max())
				total += 0.08 * prize / (1.0 + static_cast<double>(bestDist) / 8.0);
		}
	}
	return total;
}

}
