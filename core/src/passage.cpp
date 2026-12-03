#include "vanguard/passage.h"

#include <algorithm>
#include <array>
#include <compare>
#include <deque>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace vanguard
{

namespace
{

constexpr int NoCell = -1;
constexpr std::array<std::pair<int, int>, 8> Around{{{0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};

struct Reach
{
	int friends = std::numeric_limits<int>::max();
	int steps = std::numeric_limits<int>::max();

	friend auto operator<=>(const Reach &, const Reach &) = default;
};

struct Crowd
{
	const Floor & floor;
	int level;
	std::vector<ObjectId> standing;

	Crowd(const Floor & floor, int level, const std::vector<Bystander> & friends)
		: floor(floor)
		, level(level)
		, standing(static_cast<size_t>(floor.width) * floor.height, NoObject)
	{
		for(const Bystander & bystander : friends)
			if(bystander.tile.z == level && floor.holds(bystander.tile))
				standing[floor.index(bystander.tile)] = bystander.hero;
	}

	Tile tile(int cell) const
	{
		return Tile{cell % floor.width, cell / floor.width, level};
	}

	std::vector<int> around(int cell) const
	{
		std::vector<int> cells;
		const Tile at = tile(cell);
		for(const auto & [dx, dy] : Around)
		{
			const Tile next{at.x + dx, at.y + dy, level};
			if(floor.holds(next))
				cells.push_back(floor.index(next));
		}
		return cells;
	}

	std::vector<int> route(int start, int goal, const std::vector<bool> & door) const
	{
		using Entry = std::pair<Reach, int>;
		std::vector<Reach> best(standing.size());
		std::vector<int> before(standing.size(), NoCell);
		std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
		best[start] = Reach{0, 0};
		open.push({best[start], start});
		while(!open.empty())
		{
			const auto [reach, cell] = open.top();
			open.pop();
			if(reach > best[cell] || cell == goal)
				continue;
			for(int next : around(cell))
			{
				const bool held = standing[next] != NoObject;
				if(next == goal ? !door[cell] : (!held && !floor.open[next]))
					continue;
				const Reach reached{reach.friends + (held ? 1 : 0), reach.steps + 1};
				if(reached >= best[next])
					continue;
				best[next] = reached;
				before[next] = cell;
				open.push({reached, next});
			}
		}

		std::vector<int> cells;
		if(before[goal] == NoCell)
			return cells;
		for(int cell = goal; cell != NoCell; cell = before[cell])
			cells.push_back(cell);
		std::reverse(cells.begin(), cells.end());
		return cells;
	}

	std::vector<Tile> refuges(int from, const std::vector<bool> & barred, const std::vector<bool> & onRoute, int choices) const
	{
		std::vector<Tile> found;
		std::vector<bool> seen(standing.size(), false);
		std::deque<int> open{from};
		seen[from] = true;
		while(!open.empty() && static_cast<int>(found.size()) < choices)
		{
			const int cell = open.front();
			open.pop_front();
			for(int next : around(cell))
			{
				if(seen[next] || barred[next] || !floor.open[next] || standing[next] != NoObject)
					continue;
				seen[next] = true;
				open.push_back(next);
				if(!onRoute[next] && static_cast<int>(found.size()) < choices)
					found.push_back(tile(next));
			}
		}
		return found;
	}
};

bool crosses(const Floor & floor, const Crossing & crossing)
{
	const Tile from = crossing.from;
	const Tile to = crossing.to;
	return floor.holds(from) && floor.holds(to) && from != to && from.z == to.z;
}

std::vector<int> routeOf(const Crowd & crowd, const Crossing & crossing)
{
	const Floor & floor = crowd.floor;
	std::vector<bool> door(crowd.standing.size(), false);
	for(const Tile & tile : crossing.doors)
		if(tile.z == crowd.level && floor.holds(tile))
			door[floor.index(tile)] = true;
	return crowd.route(floor.index(crossing.from), floor.index(crossing.to), door);
}

}

bool Floor::holds(Tile at) const
{
	return at.x >= 0 && at.y >= 0 && at.x < width && at.y < height;
}

int Floor::index(Tile at) const
{
	return at.y * width + at.x;
}

std::vector<Sidestep> makeWay(const Floor & floor, const Crossing & crossing, const std::vector<Bystander> & friends, int choices)
{
	if(!crosses(floor, crossing))
		return {};

	const Crowd crowd(floor, crossing.from.z, friends);
	const std::vector<int> route = routeOf(crowd, crossing);
	std::vector<bool> onRoute(crowd.standing.size(), false);
	for(int cell : route)
		onRoute[cell] = true;

	std::vector<Sidestep> sidesteps;
	std::vector<bool> barred(crowd.standing.size(), false);
	barred[floor.index(crossing.from)] = true;
	for(int cell : route)
	{
		if(crowd.standing[cell] == NoObject)
			continue;
		Sidestep sidestep{crowd.standing[cell], crowd.refuges(cell, barred, onRoute, choices)};
		if(!sidestep.refuges.empty())
			barred[floor.index(sidestep.refuges.front())] = true;
		sidesteps.push_back(std::move(sidestep));
	}
	return sidesteps;
}

Tile waitBehind(const Floor & floor, const Crossing & crossing, const std::vector<Bystander> & friends, ObjectId hero)
{
	if(!crosses(floor, crossing))
		return crossing.from;

	const Crowd crowd(floor, crossing.from.z, friends);
	const std::vector<int> route = routeOf(crowd, crossing);
	for(size_t i = 1; i < route.size(); ++i)
		if(crowd.standing[route[i]] == hero)
			return crowd.tile(route[i - 1]);
	return crossing.from;
}

bool wakes(const std::optional<Tile> & watcher, Tile target)
{
	return watcher && !(*watcher == target);
}

}
