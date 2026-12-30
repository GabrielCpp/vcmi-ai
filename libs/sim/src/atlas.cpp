#include "vanguard/sim/atlas.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <queue>

namespace vanguard::sim
{

namespace
{

constexpr int DiagonalNumerator = 141421356;
constexpr int DiagonalDenominator = 100000000;

bool endpoint(NodeKind kind)
{
	return kind == NodeKind::Place || kind == NodeKind::Seat;
}

}

struct Atlas::Scratch
{
	int width = 0;
	int height = 0;
	int levels = 0;
	int tiles = 0;
	std::vector<Node> nodeAt;
	std::unordered_map<int, std::vector<Node>> extraAt;
	std::unordered_map<int, std::vector<std::pair<int, int>>> portalOut;
	std::vector<int> zoneStart;
	std::vector<Node> zoneGuards;
	std::vector<int> key;
	std::vector<int> real;
	std::vector<int> parent;
	std::vector<int> touched;
	int cell = 1;
	int cellsX = 0;
	int cellsY = 0;
	std::vector<std::vector<Node>> grid;
	std::vector<int> stamp;
	int stampNow = 0;

	int x(int index) const { return index % width; }
	int y(int index) const { return (index / width) % height; }
	int z(int index) const { return index / (width * height); }

	std::span<const Node> zonesAt(int index) const
	{
		return {zoneGuards.data() + zoneStart[index], zoneGuards.data() + zoneStart[index + 1]};
	}

	void collect(const std::vector<NodeInfo> & nodes, int sight, Tile at, std::vector<Node> & out)
	{
		int x0 = std::max(0, (at.x - sight) / cell);
		int x1 = std::min(cellsX - 1, (at.x + sight) / cell);
		int y0 = std::max(0, (at.y - sight) / cell);
		int y1 = std::min(cellsY - 1, (at.y + sight) / cell);
		for(int cy = y0; cy <= y1; ++cy)
			for(int cx = x0; cx <= x1; ++cx)
				for(Node n : grid[(static_cast<size_t>(at.z) * cellsY + cy) * cellsX + cx])
				{
					const Tile & tile = nodes[n].tile;
					int dx = tile.x - at.x;
					int dy = tile.y - at.y;
					if(dx * dx + dy * dy <= sight * sight && stamp[n] != stampNow)
					{
						stamp[n] = stampNow;
						out.push_back(n);
					}
				}
	}
};

Atlas::Atlas(Start start, AtlasOptions options)
	: start_(std::move(start))
	, options_(options)
{
	if(!start_.rules.rivalry.inside)
		std::erase_if(start_.places, [](const PlaceSpec & place) { return place.inside; });
	Scratch scratch;
	const Ground & ground = start_.ground;
	scratch.width = ground.size.x;
	scratch.height = ground.size.y;
	scratch.levels = ground.size.z;
	scratch.tiles = scratch.width * scratch.height * scratch.levels;
	scratch.nodeAt.assign(scratch.tiles, NoNode);
	auto addPortalEdge = [&](int fromIdx, int toIdx, int cost)
	{
		if(fromIdx == toIdx || ground.step[fromIdx] == 0 || ground.step[toIdx] == 0)
			return;
		auto & edges = scratch.portalOut[fromIdx];
		for(auto & [dst, existing] : edges)
		{
			if(dst == toIdx)
			{
				existing = std::min(existing, cost);
				return;
			}
		}
		edges.emplace_back(toIdx, std::max(1, cost));
	};
	for(const PortalLink & link : ground.portals)
	{
		if(!ground.holds(link.from) || !ground.holds(link.to))
			continue;
		const int fromIdx = static_cast<int>(ground.index(link.from));
		const int toIdx = static_cast<int>(ground.index(link.to));
		addPortalEdge(fromIdx, toIdx, link.cost);
		if(!link.oneWay)
			addPortalEdge(toIdx, fromIdx, link.cost);
	}

	for(const TownSpec & town : start_.towns)
	{
		int top = -1;
		for(const BuildingSpec & building : town.buildings)
			top = std::max(top, building.id);
		std::vector<int> lookup(top + 1, -1);
		for(size_t i = 0; i < town.buildings.size(); ++i)
			if(town.buildings[i].id >= 0)
				lookup[town.buildings[i].id] = static_cast<int>(i);
		buildingIndex_.push_back(std::move(lookup));
	}

	makeNodes(scratch);
	makeLookouts(scratch);
	colocatedStart_.assign(nodes_.size() + 1, 0);
	colocated_.clear();
	for(Node n = 0; n < static_cast<Node>(nodes_.size()); ++n)
	{
		colocatedStart_[n] = static_cast<int>(colocated_.size());
		const int index = static_cast<int>(ground.index(nodes_[n].tile));
		auto extra = scratch.extraAt.find(index);
		if(extra == scratch.extraAt.end())
			continue;
		const Node primary = scratch.nodeAt[index];
		if(primary != NoNode && primary != n)
			colocated_.push_back(primary);
		for(Node other : extra->second)
			if(other != n)
				colocated_.push_back(other);
	}
	colocatedStart_[nodes_.size()] = static_cast<int>(colocated_.size());
	makeSight(scratch);

	scratch.key.assign(scratch.tiles, INT_MAX);
	scratch.real.assign(scratch.tiles, 0);
	scratch.parent.assign(scratch.tiles, -1);
	wayStart_.assign(nodes_.size() + 1, 0);
	for(Node from = 0; from < size(); ++from)
	{
		wayStart_[from] = static_cast<int>(ways_.size());
		search(from, scratch, false);
		if(!start_.ground.water.empty())
			search(from, scratch, true);
		std::sort(ways_.begin() + wayStart_[from], ways_.end(), [](const Way & a, const Way & b)
		{
			return a.cost != b.cost ? a.cost < b.cost : a.to < b.to;
		});
	}
	wayStart_[size()] = static_cast<int>(ways_.size());

	byToStart_ = wayStart_;
	byTo_.resize(ways_.size());
	for(Node from = 0; from < size(); ++from)
	{
		int first = wayStart_[from];
		int last = wayStart_[from + 1];
		for(int i = first; i < last; ++i)
			byTo_[i] = i;
		std::sort(byTo_.begin() + first, byTo_.begin() + last, [this](int a, int b)
		{
			return ways_[a].to < ways_[b].to;
		});
	}

	rivalRow_.assign(nodes_.size(), -1);
	using Entry = std::pair<int, Node>;
	for(Node rival : rivals_)
	{
		rivalRow_[rival] = static_cast<int>(stalks_.size());
		std::vector<int> walk(nodes_.size(), -1);
		std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> heap;
		walk[rival] = 0;
		for(Node other : colocated(rival))
			walk[other] = 0;
		heap.push({0, rival});
		while(!heap.empty())
		{
			auto [cost, here] = heap.top();
			heap.pop();
			if(cost != walk[here])
				continue;
			const PlaceSpec * standing = place(here);
			if(here != rival && standing && standing->zone && standing->guard > 0)
				continue;
			for(const Way & way : ways(here))
			{
				if(way.stopCount > 0 || way.wet)
					continue;
				const int total = cost + way.cost;
				if(walk[way.to] < 0 || total < walk[way.to])
				{
					walk[way.to] = total;
					heap.push({total, way.to});
				}
			}
		}
		stalks_.push_back(std::move(walk));
	}
}

const Start & Atlas::start() const
{
	return start_;
}

const AtlasOptions & Atlas::options() const
{
	return options_;
}

int Atlas::size() const
{
	return static_cast<int>(nodes_.size());
}

const NodeInfo & Atlas::node(Node node) const
{
	return nodes_[node];
}

const PlaceSpec * Atlas::place(Node node) const
{
	if(node < 0 || node >= size() || nodes_[node].kind != NodeKind::Place)
		return nullptr;
	return &start_.places[nodes_[node].spec];
}

Node Atlas::placeNode(int index) const
{
	return index;
}

Node Atlas::seatNode(int town) const
{
	return seatNodes_[town];
}

int Atlas::seatAt(Node node) const
{
	return node >= 0 && node < static_cast<Node>(seatAt_.size()) ? seatAt_[node] : -1;
}

Node Atlas::campNode(int hero) const
{
	return camps_[hero];
}

std::span<const Node> Atlas::rivals() const
{
	return rivals_;
}

std::span<const Node> Atlas::colocated(Node node) const
{
	if(node < 0 || node + 1 >= static_cast<Node>(colocatedStart_.size()))
		return {};
	return {colocated_.data() + colocatedStart_[node], colocated_.data() + colocatedStart_[node + 1]};
}

std::span<const int> Atlas::merchants() const
{
	return merchants_;
}

std::span<const Way> Atlas::ways(Node from) const
{
	return {ways_.data() + wayStart_[from], ways_.data() + wayStart_[from + 1]};
}

std::vector<Node> Atlas::within(Node node, int rangeX, int rangeY) const
{
	std::vector<Node> found;
	if(node < 0 || node >= size())
		return found;
	const Tile at = nodes_[node].tile;
	for(Node other = 0; other < size(); ++other)
	{
		const NodeInfo & info = nodes_[other];
		if(other != node && info.kind != NodeKind::Camp && info.tile.z == at.z && std::abs(info.tile.x - at.x) <= rangeX && std::abs(info.tile.y - at.y) <= rangeY)
			found.push_back(other);
	}
	return found;
}

bool Atlas::shore(Node node) const
{
	if(node < 0 || node >= size())
		return false;
	const Ground & ground = start_.ground;
	const Tile at = nodes_[node].tile;
	for(int dy = -1; dy <= 1; ++dy)
		for(int dx = -1; dx <= 1; ++dx)
		{
			const Tile near{at.x + dx, at.y + dy, at.z};
			if(ground.holds(near) && ground.wet(ground.index(near)))
				return true;
		}
	return false;
}

const Way * Atlas::way(Node from, Node to) const
{
	if(from < 0 || from >= size())
		return nullptr;
	auto first = byTo_.begin() + byToStart_[from];
	auto last = byTo_.begin() + byToStart_[from + 1];
	auto found = std::lower_bound(first, last, to, [this](int index, Node target)
	{
		return ways_[index].to < target;
	});
	if(found == last || ways_[*found].to != to)
		return nullptr;
	return &ways_[*found];
}

std::span<const Stop> Atlas::stops(const Way & way) const
{
	return {stops_.data() + way.firstStop, static_cast<size_t>(way.stopCount)};
}

std::span<const Node> Atlas::sighted(const Way & way) const
{
	return {sights_.data() + way.firstSight, static_cast<size_t>(way.sightCount)};
}

std::optional<Tile> Atlas::edge(const Way & way) const
{
	if(way.edge < 0)
		return std::nullopt;
	const Tile & size = start_.ground.size;
	return Tile{way.edge % size.x, (way.edge / size.x) % size.y, way.edge / (size.x * size.y)};
}

std::span<const Node> Atlas::around(Node at) const
{
	return {around_.data() + aroundStart_[at], around_.data() + aroundStart_[at + 1]};
}

int Atlas::unitsBase(Node node) const
{
	return unitsBase_[node];
}

int Atlas::unitsTotal() const
{
	return unitsTotal_;
}

int Atlas::buildingIndex(int town, int id) const
{
	const std::vector<int> & lookup = buildingIndex_[town];
	if(id < 0 || id >= static_cast<int>(lookup.size()))
		return -1;
	return lookup[id];
}

namespace
{

template<typename Visit>
void aroundZone(const Ground & ground, Tile centre, Visit visit)
{
	for(int dy = -1; dy <= 1; ++dy)
		for(int dx = -1; dx <= 1; ++dx)
		{
			Tile at{centre.x + dx, centre.y + dy, centre.z};
			if(ground.holds(at))
				visit(static_cast<size_t>(ground.index(at)));
		}
}

}

void Atlas::makeNodes(Scratch & scratch)
{
	const Ground & ground = start_.ground;
	auto add = [&](NodeKind kind, Tile tile, int spec)
	{
		NodeInfo info;
		info.kind = kind;
		info.tile = tile;
		info.spec = spec;
		nodes_.push_back(info);
		int index = static_cast<int>(ground.index(tile));
		const Node added = static_cast<Node>(nodes_.size()) - 1;
		if(scratch.nodeAt[index] == NoNode)
			scratch.nodeAt[index] = added;
		else
			scratch.extraAt[index].push_back(added);
		return added;
	};

	unitsBase_.clear();
	unitsTotal_ = 0;
	for(size_t i = 0; i < start_.places.size(); ++i)
	{
		Node node = add(NodeKind::Place, start_.places[i].tile, static_cast<int>(i));
		if(start_.places[i].reach > 0 && start_.places[i].guard > 0)
			rivals_.push_back(node);
		if(!start_.places[i].offers.empty())
			merchants_.push_back(static_cast<int>(i));
		unitsBase_.push_back(unitsTotal_);
		unitsTotal_ += static_cast<int>(start_.places[i].gift.units.size() + start_.places[i].offers.size());
	}
	for(size_t i = 0; i < start_.towns.size(); ++i)
	{
		const TownSpec & town = start_.towns[i];
		if(town.held)
		{
			seatNodes_.push_back(add(NodeKind::Seat, town.tile, static_cast<int>(i)));
			continue;
		}
		const auto place = std::find_if(start_.places.begin(), start_.places.end(), [&](const PlaceSpec & spec)
		{
			return spec.id == town.id;
		});
		if(place == start_.places.end())
			throw BadStart("town " + std::to_string(town.id) + " is not held and has no place");
		seatNodes_.push_back(static_cast<Node>(place - start_.places.begin()));
	}
	for(size_t i = 0; i < start_.heroes.size(); ++i)
	{
		Tile tile = start_.heroes[i].tile;
		Node there = scratch.nodeAt[ground.index(tile)];
		if(there == NoNode)
			there = add(NodeKind::Camp, tile, static_cast<int>(i));
		camps_.push_back(there);
	}
	seatAt_.assign(nodes_.size(), -1);
	for(size_t i = 0; i < seatNodes_.size(); ++i)
		seatAt_[seatNodes_[i]] = static_cast<int>(i);

	scratch.zoneStart.assign(scratch.tiles + 1, 0);
	for(const PlaceSpec & place : start_.places)
	{
		if(!place.zone)
			continue;
		aroundZone(ground, place.tile, [&](size_t at) { ++scratch.zoneStart[at + 1]; });
	}
	for(int i = 0; i < scratch.tiles; ++i)
		scratch.zoneStart[i + 1] += scratch.zoneStart[i];
	scratch.zoneGuards.assign(scratch.zoneStart[scratch.tiles], NoNode);
	std::vector<int> filled(scratch.zoneStart.begin(), scratch.zoneStart.end() - 1);
	for(size_t i = 0; i < start_.places.size(); ++i)
	{
		const PlaceSpec & place = start_.places[i];
		if(!place.zone)
			continue;
		aroundZone(ground, place.tile, [&](size_t at) { scratch.zoneGuards[filled[at]++] = static_cast<Node>(i); });
	}
}

void Atlas::makeLookouts(Scratch & scratch)
{
	const Ground & ground = start_.ground;
	int gap = std::max(1, options_.lookoutGap);
	int cellsX = (scratch.width + gap - 1) / gap;
	int cellsY = (scratch.height + gap - 1) / gap;
	std::vector<int> best(static_cast<size_t>(cellsX) * cellsY * scratch.levels, -1);
	std::vector<int> fogBest(best.size(), -1);
	auto scan = [&](std::vector<int> & chosen, auto wanted)
	{
		std::vector<int> bestDistance(chosen.size(), INT_MAX);
		for(int index = 0; index < scratch.tiles; ++index)
		{
			if(scratch.nodeAt[index] != NoNode || scratch.zoneStart[index + 1] != scratch.zoneStart[index] || !wanted(index))
				continue;
			int x = scratch.x(index);
			int y = scratch.y(index);
			int z = scratch.z(index);
			int cx = x / gap;
			int cy = y / gap;
			int dx = x - (cx * gap + gap / 2);
			int dy = y - (cy * gap + gap / 2);
			int distance = dx * dx + dy * dy;
			size_t cell = (static_cast<size_t>(z) * cellsY + cy) * cellsX + cx;
			if(distance < bestDistance[cell])
			{
				bestDistance[cell] = distance;
				chosen[cell] = index;
			}
		}
	};
	scan(best, [&](int index) { return ground.step[index] != 0; });
	scan(fogBest, [&](int index)
	{
		if(ground.seen[index] != 0)
			return false;
		int cx = scratch.x(index) / gap;
		int cy = scratch.y(index) / gap;
		return best[(static_cast<size_t>(scratch.z(index)) * cellsY + cy) * cellsX + cx] < 0;
	});
	int sight = start_.rules.sight;
	for(int index : best)
	{
		if(index < 0)
			continue;
		NodeInfo info;
		info.kind = NodeKind::Lookout;
		info.tile = {scratch.x(index), scratch.y(index), scratch.z(index)};
		info.unseen = ground.unseenWithin(info.tile, sight);
		info.fog = ground.seen[index] == 0;
		nodes_.push_back(info);
		scratch.nodeAt[index] = static_cast<Node>(nodes_.size()) - 1;
	}
	for(int cell = 0; cell < static_cast<int>(fogBest.size()); ++cell)
	{
		int index = fogBest[cell];
		if(index < 0)
			continue;
		const int cx = cell % cellsX;
		const int cy = (cell / cellsX) % cellsY;
		const int cz = cell / (cellsX * cellsY);
		bool frontier = false;
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				int nx = cx + dx;
				int ny = cy + dy;
				if(nx < 0 || ny < 0 || nx >= cellsX || ny >= cellsY)
					continue;
				frontier = frontier || best[(static_cast<size_t>(cz) * cellsY + ny) * cellsX + nx] >= 0;
			}
		NodeInfo info;
		info.kind = NodeKind::Lookout;
		info.tile = {scratch.x(index), scratch.y(index), scratch.z(index)};
		info.unseen = ground.unseenWithin(info.tile, sight);
		info.fog = true;
		info.frontier = frontier;
		nodes_.push_back(info);
		scratch.nodeAt[index] = static_cast<Node>(nodes_.size()) - 1;
	}
	unitsBase_.resize(nodes_.size(), unitsTotal_);
}

void Atlas::makeSight(Scratch & scratch)
{
	int sight = start_.rules.sight;
	scratch.cell = std::max(1, sight);
	scratch.cellsX = (scratch.width + scratch.cell - 1) / scratch.cell;
	scratch.cellsY = (scratch.height + scratch.cell - 1) / scratch.cell;
	scratch.grid.assign(static_cast<size_t>(scratch.cellsX) * scratch.cellsY * scratch.levels, {});
	for(Node n = 0; n < size(); ++n)
	{
		const Tile & tile = nodes_[n].tile;
		size_t cell = (static_cast<size_t>(tile.z) * scratch.cellsY + tile.y / scratch.cell) * scratch.cellsX + tile.x / scratch.cell;
		scratch.grid[cell].push_back(n);
	}
	scratch.stamp.assign(nodes_.size(), 0);

	aroundStart_.assign(nodes_.size() + 1, 0);
	for(Node n = 0; n < size(); ++n)
	{
		aroundStart_[n] = static_cast<int>(around_.size());
		++scratch.stampNow;
		scratch.stamp[n] = scratch.stampNow;
		scratch.collect(nodes_, sight, nodes_[n].tile, around_);
	}
	aroundStart_[size()] = static_cast<int>(around_.size());
}

void Atlas::search(Node from, Scratch & scratch, bool wet)
{
	const Ground & ground = start_.ground;
	const int source = static_cast<int>(ground.index(nodes_[from].tile));
	if(ground.step[source] == 0 || (!wet && ground.wet(static_cast<size_t>(source))))
		return;
	std::vector<char> dry;
	if(wet)
	{
		dry.assign(nodes_.size(), 0);
		for(size_t i = static_cast<size_t>(wayStart_[from]); i < ways_.size(); ++i)
			dry[ways_[i].to] = 1;
	}
	const int sight = start_.rules.sight;
	using Entry = std::pair<int, int>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> heap;

	auto zoned = [&](int index, Node guard)
	{
		const Tile & at = start_.places[guard].tile;
		return std::abs(scratch.x(index) - at.x) <= 1 && std::abs(scratch.y(index) - at.y) <= 1 && scratch.z(index) == at.z;
	};

	scratch.touched.clear();
	scratch.key[source] = 0;
	scratch.real[source] = 0;
	scratch.parent[source] = -1;
	scratch.touched.push_back(source);
	heap.push({0, source});
	while(!heap.empty())
	{
		auto [key, here] = heap.top();
		heap.pop();
		if(key != scratch.key[here])
			continue;
		if(here != source)
		{
			Node there = scratch.nodeAt[here];
			if(there != NoNode && endpoint(nodes_[there].kind))
				continue;
		}
		const int x = scratch.x(here);
		const int y = scratch.y(here);
		const int z = scratch.z(here);
		auto relax = [&](int next, int cost)
		{
			int real = scratch.real[here] + cost;
			if(real > options_.reach)
				return;
			int entered = 0;
			for(Node guard : scratch.zonesAt(next))
				if(!zoned(here, guard))
					++entered;
			int candidate = key + cost + entered * options_.zonePenalty;
			if(candidate < scratch.key[next])
			{
				if(scratch.key[next] == INT_MAX)
					scratch.touched.push_back(next);
				scratch.key[next] = candidate;
				scratch.real[next] = real;
				scratch.parent[next] = here;
				heap.push({candidate, next});
			}
		};
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				if(dx == 0 && dy == 0)
					continue;
				int nx = x + dx;
				int ny = y + dy;
				if(nx < 0 || ny < 0 || nx >= scratch.width || ny >= scratch.height)
					continue;
				int next = (z * scratch.height + ny) * scratch.width + nx;
				if(ground.step[next] == 0 || (!wet && ground.wet(static_cast<size_t>(next))) || !ground.joins(static_cast<size_t>(here), static_cast<size_t>(next), dx, dy))
					continue;
				int cost = ground.road[here] > 0 && ground.road[next] > 0 ? ground.road[here] : ground.step[here];
				if(dx != 0 && dy != 0)
					cost = static_cast<int>(static_cast<int64_t>(cost) * DiagonalNumerator / DiagonalDenominator);
				relax(next, cost);
			}
		if(auto pIt = scratch.portalOut.find(here); pIt != scratch.portalOut.end())
		{
			for(const auto & [next, cost] : pIt->second)
			{
				if(ground.step[next] == 0 || (!wet && ground.wet(static_cast<size_t>(next))))
					continue;
				relax(next, cost);
			}
		}
	}

	std::vector<int> path;
	std::vector<Node> targets;
	for(int index : scratch.touched)
	{
		Node primary = scratch.nodeAt[index];
		if(index == source || primary == NoNode)
			continue;
		targets.clear();
		if(primary != from && (!wet || !dry[primary]))
			targets.push_back(primary);
		if(auto extra = scratch.extraAt.find(index); extra != scratch.extraAt.end())
			for(Node other : extra->second)
				if(other != from && (!wet || !dry[other]))
					targets.push_back(other);
		if(targets.empty())
			continue;
		path.clear();
		for(int at = index; at != -1; at = scratch.parent[at])
			path.push_back(at);
		std::reverse(path.begin(), path.end());

		const int firstSight = static_cast<int>(sights_.size());
		++scratch.stampNow;
		for(size_t i = 0; i < path.size(); i += 3)
			scratch.collect(nodes_, sight, {scratch.x(path[i]), scratch.y(path[i]), scratch.z(path[i])}, sights_);
		if((path.size() - 1) % 3 != 0)
		{
			int last = path.back();
			scratch.collect(nodes_, sight, {scratch.x(last), scratch.y(last), scratch.z(last)}, sights_);
		}
		const int sightCount = static_cast<int>(sights_.size()) - firstSight;

		int edge = -1;
		int edgeAt = 0;
		size_t lit = 0;
		while(lit < path.size() && ground.seen[path[lit]] != 0)
			++lit;
		if(lit < path.size())
		{
			edge = path[lit == 0 ? 0 : lit - 1];
			edgeAt = scratch.real[edge];
		}

		for(Node to : targets)
		{
			Way way;
			way.to = to;
			way.cost = scratch.real[index];
			way.wet = wet;
			const Tile here = nodes_[from].tile;
			const Tile there = nodes_[to].tile;
			way.flight = here.z == there.z ? std::min(way.cost, std::max(std::abs(here.x - there.x), std::abs(here.y - there.y)) * FlightStep) : way.cost;
			way.firstStop = static_cast<int>(stops_.size());
			for(size_t i = 1; i < path.size(); ++i)
				for(Node guard : scratch.zonesAt(path[i]))
				{
					if(guard == to || zoned(path[i - 1], guard))
						continue;
					bool listed = false;
					for(int s = way.firstStop; s < static_cast<int>(stops_.size()); ++s)
						listed = listed || stops_[s].guard == guard;
					if(!listed)
						stops_.push_back({guard, scratch.real[path[i]]});
				}
			way.stopCount = static_cast<int>(stops_.size()) - way.firstStop;
			way.firstSight = firstSight;
			way.sightCount = sightCount;
			way.edge = edge;
			way.edgeAt = edgeAt;
			ways_.push_back(way);
		}
	}

	for(int index : scratch.touched)
	{
		scratch.key[index] = INT_MAX;
		scratch.parent[index] = -1;
	}
}

Node Atlas::chain(Node from, Node goal, const std::function<bool(Node)> * wanted, Node & first, int * walk) const
{
	using Entry = std::pair<int, Node>;
	std::vector<int> best(nodes_.size(), INT_MAX);
	std::vector<Node> origin(nodes_.size(), NoNode);
	std::vector<int> walked(nodes_.size(), 0);
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> heap;
	best[from] = 0;
	heap.push({0, from});
	while(!heap.empty())
	{
		auto [cost, here] = heap.top();
		heap.pop();
		if(cost != best[here])
			continue;
		if(here != from && (here == goal || (wanted && (*wanted)(here))))
		{
			first = origin[here];
			if(walk)
				*walk = walked[here];
			return here;
		}
		const PlaceSpec * passed = here != from ? place(here) : nullptr;
		int toll = passed && passed->guard > 0 ? options_.zonePenalty : 0;
		for(const Way & way : ways(here))
		{
			int total = cost + toll + way.cost + way.stopCount * options_.zonePenalty;
			if(total < best[way.to])
			{
				best[way.to] = total;
				origin[way.to] = here == from ? way.to : origin[here];
				walked[way.to] = walked[here] + way.cost;
				heap.push({total, way.to});
			}
		}
	}
	first = NoNode;
	return NoNode;
}

Node Atlas::next(Node from, Node to) const
{
	if(from < 0 || to < 0 || from == to)
		return NoNode;
	const Way * direct = way(from, to);
	if(direct && direct->stopCount == 0)
		return to;
	const uint64_t key = (static_cast<uint64_t>(from) << 32) | static_cast<uint32_t>(to);
	if(auto found = hops_.find(key); found != hops_.end())
		return found->second;
	Node first = NoNode;
	chain(from, to, nullptr, first);
	hops_.emplace(key, first);
	return first;
}

int Atlas::far(Node from, Node to) const
{
	if(from < 0 || to < 0 || from >= size() || to >= size())
		return -1;
	if(from == to)
		return 0;
	const uint64_t key = (static_cast<uint64_t>(from) << 32) | static_cast<uint32_t>(to);
	if(auto found = spans_.find(key); found != spans_.end())
		return found->second;
	Node first = NoNode;
	int walk = 0;
	const int span = chain(from, to, nullptr, first, &walk) == NoNode ? -1 : walk;
	spans_.emplace(key, span);
	return span;
}

int Atlas::stalk(Node rival, Node to) const
{
	if(rival < 0 || rival >= static_cast<Node>(rivalRow_.size()) || rivalRow_[rival] < 0 || to < 0 || to >= size())
		return -1;
	return stalks_[rivalRow_[rival]][to];
}

Node Atlas::nearest(Node from, const std::function<bool(Node)> & wanted) const
{
	Node first = NoNode;
	return chain(from, NoNode, &wanted, first);
}

}
