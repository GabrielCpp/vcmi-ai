#include "vanguard/kingdom/sight.h"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace vanguard
{

namespace
{

bool scanBefore(const Tile & a, const Tile & b)
{
	return std::tie(a.z, a.y, a.x) < std::tie(b.z, b.y, b.x);
}

struct Grid
{
	Tile size;
	std::vector<TileView> views;

	bool inside(int x, int y, int z) const
	{
		return x >= 0 && y >= 0 && z >= 0 && x < size.x && y < size.y && z < size.z;
	}

	int at(Tile t) const
	{
		return (t.z * size.y + t.y) * size.x + t.x;
	}

	const TileView & view(Tile t) const
	{
		return views[at(t)];
	}

	template<typename Visit>
	void around(Tile t, Visit visit) const
	{
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				if(dx == 0 && dy == 0)
					continue;
				if(inside(t.x + dx, t.y + dy, t.z))
					visit(Tile{t.x + dx, t.y + dy, t.z});
			}
	}

	bool touchesUnseen(Tile t) const
	{
		bool touches = false;
		around(t, [&](Tile n) {
			if(view(n).ground == Ground::Unseen)
				touches = true;
		});
		return touches;
	}
};

}

int Land::territoryAt(Tile at) const
{
	if(at.x < 0 || at.y < 0 || at.z < 0 || at.x >= size.x || at.y >= size.y || at.z >= size.z)
		return -1;
	return index[(at.z * size.y + at.y) * size.x + at.x];
}

const Territory & Land::territory(int id) const
{
	return territories[id];
}

const Gate * Land::gate(ObjectId guard) const
{
	auto found = std::lower_bound(gates.begin(), gates.end(), guard, [](const Gate & g, ObjectId id) {
		return g.guard < id;
	});
	if(found == gates.end() || found->guard != guard)
		return nullptr;
	return &*found;
}

bool Land::holds(ObjectId prize) const
{
	return std::binary_search(placed.begin(), placed.end(), prize);
}

Land survey(const View & view)
{
	Land land;
	Grid grid;
	grid.size = view.mapSize();
	land.size = grid.size;
	const int total = grid.size.x * grid.size.y * grid.size.z;
	grid.views.resize(total);
	land.index.assign(total, -1);

	std::map<ObjectId, std::vector<Tile>> watched;
	for(int z = 0; z < grid.size.z; ++z)
		for(int y = 0; y < grid.size.y; ++y)
			for(int x = 0; x < grid.size.x; ++x)
			{
				const Tile t{x, y, z};
				const TileView v = view.tile(t);
				grid.views[grid.at(t)] = v;
				if(v.ground == Ground::Open)
				{
					++land.openTiles;
					if(v.guard != NoObject)
						watched[v.guard].push_back(t);
				}
			}

	auto free = [&](Tile t) {
		const TileView & v = grid.view(t);
		return v.ground == Ground::Open && v.guard == NoObject;
	};

	for(int z = 0; z < grid.size.z; ++z)
		for(int y = 0; y < grid.size.y; ++y)
			for(int x = 0; x < grid.size.x; ++x)
			{
				const Tile start{x, y, z};
				if(!free(start) || land.index[grid.at(start)] >= 0)
					continue;
				Territory territory;
				territory.id = static_cast<int>(land.territories.size());
				territory.level = z;
				std::vector<Tile> pending{start};
				land.index[grid.at(start)] = territory.id;
				while(!pending.empty())
				{
					const Tile current = pending.back();
					pending.pop_back();
					territory.tiles.push_back(current);
					grid.around(current, [&](Tile n) {
						if(free(n) && land.index[grid.at(n)] < 0)
						{
							land.index[grid.at(n)] = territory.id;
							pending.push_back(n);
						}
					});
				}
				std::sort(territory.tiles.begin(), territory.tiles.end(), scanBefore);
				for(const Tile & t : territory.tiles)
					if(grid.touchesUnseen(t))
						++territory.frontier;
				land.territories.push_back(std::move(territory));
			}

	std::vector<Guard> guards = view.guards();
	std::sort(guards.begin(), guards.end(), [](const Guard & a, const Guard & b) {
		return a.id < b.id;
	});
	for(const Guard & guard : guards)
	{
		Gate gate;
		gate.guard = guard.id;
		gate.tile = guard.tile;
		gate.strength = guard.strength;
		std::set<Tile> tiles(watched[guard.id].begin(), watched[guard.id].end());
		tiles.insert(guard.tile);
		std::set<int> touching;
		for(const Tile & t : tiles)
		{
			if(grid.touchesUnseen(t))
				++gate.frontier;
			grid.around(t, [&](Tile n) {
				const int id = land.index[grid.at(n)];
				if(id >= 0)
					touching.insert(id);
			});
		}
		gate.territories.assign(touching.begin(), touching.end());
		for(int id : gate.territories)
			land.territories[id].gates.push_back(gate.guard);
		land.gates.push_back(std::move(gate));
	}

	std::vector<Prize> prizes = view.prizes();
	std::sort(prizes.begin(), prizes.end(), [](const Prize & a, const Prize & b) {
		return a.id < b.id;
	});
	for(const Prize & prize : prizes)
	{
		if(!grid.inside(prize.tile.x, prize.tile.y, prize.tile.z))
			continue;
		const ObjectId watcher = grid.view(prize.tile).guard;
		if(watcher != NoObject)
		{
			auto gate = std::lower_bound(land.gates.begin(), land.gates.end(), watcher, [](const Gate & g, ObjectId id) {
				return g.guard < id;
			});
			if(gate != land.gates.end() && gate->guard == watcher)
			{
				gate->loot.push_back(prize.id);
				land.placed.push_back(prize.id);
			}
			continue;
		}
		std::set<int> touching;
		if(land.territoryAt(prize.tile) >= 0)
			touching.insert(land.territoryAt(prize.tile));
		grid.around(prize.tile, [&](Tile n) {
			const int id = land.index[grid.at(n)];
			if(id >= 0)
				touching.insert(id);
		});
		for(int id : touching)
			land.territories[id].prizes.push_back(prize.id);
		if(!touching.empty())
			land.placed.push_back(prize.id);
	}
	std::sort(land.placed.begin(), land.placed.end());
	land.placed.erase(std::unique(land.placed.begin(), land.placed.end()), land.placed.end());
	return land;
}

}
