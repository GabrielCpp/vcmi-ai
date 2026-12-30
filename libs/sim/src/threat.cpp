#include "vanguard/sim/threat.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace vanguard::sim
{

namespace
{

constexpr int MaxHorizon = 3;
constexpr int MaxUnseenAge = 2;
constexpr int DefaultFogPace = 1700;
constexpr int MinTileStepMp = 75;
constexpr int64_t MinFogRivalForce = 25000;

int clampHorizon(int horizonDays)
{
	return std::clamp(horizonDays, 0, MaxHorizon);
}

void markThreat(NodeThreat & cell, int eta, int64_t force)
{
	if(force <= 0 || eta > MaxHorizon)
		return;
	const int clampedEta = std::max(0, eta);
	cell.minEta = std::min(cell.minEta, clampedEta);
	for(int h = clampedEta; h <= MaxHorizon; ++h)
		cell.maxForceAt[h] = std::max(cell.maxForceAt[h], force);
}

std::vector<int> computeShroudTileDistance(const Ground & ground)
{
	const int w = ground.size.x;
	const int h = ground.size.y;
	const int d = ground.size.z;
	if(w <= 0 || h <= 0 || d <= 0)
		return {};
	const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h) * static_cast<size_t>(d);
	if(ground.seen.size() < total)
		return {};

	bool hasSeen = false;
	bool hasUnseen = false;
	for(size_t i = 0; i < total; ++i)
	{
		if(ground.seen[i] != 0)
			hasSeen = true;
		else
			hasUnseen = true;
		if(hasSeen && hasUnseen)
			break;
	}
	if(!hasSeen || !hasUnseen)
		return {};

	constexpr int Inf = std::numeric_limits<int>::max() / 8;
	std::vector<int> dist(total, Inf);
	std::queue<Tile> q;
	for(int z = 0; z < d; ++z)
		for(int y = 0; y < h; ++y)
			for(int x = 0; x < w; ++x)
			{
				const Tile t{x, y, z};
				const size_t idx = ground.index(t);
				if(ground.seen[idx] == 0)
				{
					dist[idx] = 0;
					q.push(t);
				}
			}

	while(!q.empty())
	{
		const Tile cur = q.front();
		q.pop();
		const int base = dist[ground.index(cur)];
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				if(dx == 0 && dy == 0)
					continue;
				const int nx = cur.x + dx;
				const int ny = cur.y + dy;
				if(nx < 0 || ny < 0 || nx >= w || ny >= h)
					continue;
				const Tile nb{nx, ny, cur.z};
				const size_t nIdx = ground.index(nb);
				if(base + 1 < dist[nIdx])
				{
					dist[nIdx] = base + 1;
					q.push(nb);
				}
			}
	}
	return dist;
}

}

ThreatMap ThreatMap::build(const Rulebook & rulebook, const Position & position, Node ignoreRival)
{
	const Atlas & atlas = rulebook.atlas();
	const Start & start = atlas.start();
	ThreatMap map;
	map.nodes_.resize(static_cast<size_t>(atlas.size()));
	const std::vector<int> shroudDist = computeShroudTileDistance(start.ground);

	int64_t strongestRival = 0;
	for(Node rival : atlas.rivals())
	{
		if(rival == ignoreRival || (position.marks[rival] & Fallen))
			continue;
		const PlaceSpec & spec = *atlas.place(rival);
		if(!start.rules.rivalry.inside && spec.inside)
			continue;
		if(!spec.seen && spec.age > MaxUnseenAge)
			continue;
		const int64_t force = rulebook.guardAt(position, rival);
		if(force <= 0)
			continue;
		strongestRival = std::max(strongestRival, force);
		const int pace = std::max(1, spec.reach);
		const int age = std::min(std::max(0, spec.age), MaxUnseenAge);

		bool colocatedEnemyTown = spec.inside;
		for(Node other : atlas.colocated(rival))
		{
			const PlaceSpec * op = atlas.place(other);
			if((op && op->kind == "town" && op->owner == Owner::Other)
				|| (atlas.node(other).kind == NodeKind::Seat && !start.towns[atlas.node(other).spec].held))
			{
				colocatedEnemyTown = true;
			}
		}

		bool shroudReachable = true;
		if(!spec.seen && !shroudDist.empty())
		{
			const Tile rt = spec.tile;
			if(rt.x >= 0 && rt.y >= 0 && rt.z >= 0
				&& rt.x < start.ground.size.x && rt.y < start.ground.size.y && rt.z < start.ground.size.z)
			{
				const int tilesToShroud = shroudDist[start.ground.index(rt)];
				shroudReachable = (tilesToShroud <= (pace * std::max(1, age)) / MinTileStepMp + 1);
			}
		}

		markThreat(map.nodes_[rival], 0, force);
		for(Node other : atlas.colocated(rival))
			markThreat(map.nodes_[other], 0, force);

		for(Node n = 0; n < atlas.size(); ++n)
		{
			if(n == rival)
				continue;
			int walk = atlas.stalk(rival, n);
			if(walk < 0)
			{
				const Way * way = atlas.way(rival, n);
				if(!way || way->wet)
					continue;
				bool open = true;
				for(const Stop & stop : atlas.stops(*way))
					if(!(position.marks[stop.guard] & Fallen))
						open = false;
				if(!open)
					continue;
				walk = way->cost;
			}
			int effWalk = std::max(0, walk - pace * age);
			if(!spec.seen && age > 0 && !shroudDist.empty())
			{
				const Tile nt = atlas.node(n).tile;
				int shroudFloorMp = 0;
				if(nt.x >= 0 && nt.y >= 0 && nt.z >= 0
					&& nt.x < start.ground.size.x && nt.y < start.ground.size.y && nt.z < start.ground.size.z)
				{
					const int td = shroudDist[start.ground.index(nt)];
					shroudFloorMp = td > 10000 ? 1000000 : td * MinTileStepMp;
				}
				if(shroudReachable)
				{
					const int fromShroud = std::max(shroudFloorMp, effWalk);
					effWalk = colocatedEnemyTown ? std::min(walk, fromShroud) : fromShroud;
				}
				else if(colocatedEnemyTown)
				{
					effWalk = walk;
				}
				else
				{
					continue;
				}
			}
			const int arrival = effWalk == 0 ? 0 : (effWalk + pace - 1) / pace;
			if(arrival <= MaxHorizon)
				markThreat(map.nodes_[n], arrival, force);
		}
	}

	int64_t strongestHero = 0;
	for(const Captain & hero : position.captains)
		if(hero.alive)
			strongestHero = std::max(strongestHero, static_cast<int64_t>(hero.battleForce()));
	const int64_t fogForce = std::max({strongestRival, static_cast<int64_t>(static_cast<double>(strongestHero) * 0.70), MinFogRivalForce});

	for(const FogPin & pin : start.fogPins)
	{
		if(pin.kind != "rival" || pin.age > MaxUnseenAge)
			continue;
		const int age = std::max(0, pin.age);
		for(Node n = 0; n < atlas.size(); ++n)
		{
			const Tile tile = atlas.node(n).tile;
			if(tile.z != pin.tile.z)
				continue;
			const int d = std::max(std::abs(tile.x - pin.tile.x), std::abs(tile.y - pin.tile.y));
			if(d * 100 > DefaultFogPace * 2)
				continue;
			const int effDist = std::max(0, d * 100 - DefaultFogPace * age);
			const int arrival = std::clamp(effDist == 0 ? 1 : (effDist + DefaultFogPace - 1) / DefaultFogPace, 1, MaxHorizon);
			markThreat(map.nodes_[n], arrival, fogForce);
		}
	}

	return map;
}

int64_t ThreatMap::danger(Node node, int horizonDays) const
{
	if(node < 0 || node >= static_cast<Node>(nodes_.size()))
		return 0;
	return nodes_[node].maxForceAt[clampHorizon(horizonDays)];
}

int ThreatMap::eta(Node node) const
{
	if(node < 0 || node >= static_cast<Node>(nodes_.size()))
		return 999;
	return nodes_[node].minEta;
}

bool ThreatMap::safeNode(const Meeting & meeting, int64_t ourForce, Node node, int horizonDays, double minChance) const
{
	const int64_t foe = danger(node, horizonDays);
	if(foe <= 0)
		return true;
	return meeting.chance(std::max<int64_t>(0, ourForce), foe) >= minChance;
}

bool ThreatMap::safeStep(const Atlas & atlas, const Position & position, const Meeting & meeting, int64_t ourForce, Node from, Node to, int horizonDays, double minChance) const
{
	if(!safeNode(meeting, ourForce, to, horizonDays, minChance))
		return false;
	for(Node other : atlas.colocated(to))
		if(!safeNode(meeting, ourForce, other, horizonDays, minChance))
			return false;
	if(from != NoNode && from != to)
		if(const Way * way = atlas.way(from, to))
			for(const Stop & stop : atlas.stops(*way))
				if(!(position.marks[stop.guard] & Fallen) && !safeNode(meeting, ourForce, stop.guard, horizonDays, minChance))
					return false;
	return true;
}

}
