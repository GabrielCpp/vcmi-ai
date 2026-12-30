#pragma once

#include "vanguard/sim/start.h"

#include <functional>
#include <map>
#include <optional>
#include <span>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace vanguard::sim
{

inline constexpr int FlightStep = 100;

using Node = int;
inline constexpr Node NoNode = -1;

template<typename Key>
Node found(const std::map<Key, Node> & nodes, const Key & key)
{
	auto at = nodes.find(key);
	return at == nodes.end() ? NoNode : at->second;
}

using Cell = std::tuple<int, int, int>;

inline Cell cellOf(Tile tile, int gap)
{
	return {tile.x / gap, tile.y / gap, tile.z};
}

enum class NodeKind
{
	Place,
	Seat,
	Camp,
	Lookout
};

struct NodeInfo
{
	NodeKind kind = NodeKind::Place;
	Tile tile;
	int spec = -1;
	int unseen = 0;
	bool fog = false;
	bool frontier = false;
};

struct Stop
{
	Node guard = NoNode;
	int at = 0;
};

struct Way
{
	Node to = NoNode;
	int cost = 0;
	int flight = 0;
	bool wet = false;
	int firstStop = 0;
	int stopCount = 0;
	int firstSight = 0;
	int sightCount = 0;
	int edge = -1;
	int edgeAt = 0;
};

struct AtlasOptions
{
	int reach = 3000;
	int lookoutGap = 7;
	int zonePenalty = 1000;
};

class Atlas
{
public:
	explicit Atlas(Start start, AtlasOptions options = {});

	const Start & start() const;
	const AtlasOptions & options() const;
	int size() const;
	const NodeInfo & node(Node node) const;
	const PlaceSpec * place(Node node) const;
	Node placeNode(int index) const;
	Node seatNode(int town) const;
	int seatAt(Node node) const;
	Node campNode(int hero) const;
	std::span<const Node> rivals() const;
	std::span<const Node> colocated(Node node) const;
	std::span<const int> merchants() const;
	std::vector<Node> within(Node node, int rangeX, int rangeY) const;
	bool shore(Node node) const;
	std::span<const Way> ways(Node from) const;
	const Way * way(Node from, Node to) const;
	std::span<const Stop> stops(const Way & way) const;
	std::span<const Node> sighted(const Way & way) const;
	std::optional<Tile> edge(const Way & way) const;
	std::span<const Node> around(Node at) const;
	Node next(Node from, Node to) const;
	int far(Node from, Node to) const;
	int stalk(Node rival, Node to) const;
	Node nearest(Node from, const std::function<bool(Node)> & wanted) const;
	int unitsBase(Node node) const;
	int unitsTotal() const;
	int buildingIndex(int town, int id) const;

private:
	struct Scratch;

	Start start_;
	AtlasOptions options_;
	std::vector<NodeInfo> nodes_;
	std::vector<Node> seatNodes_;
	std::vector<int> seatAt_;
	std::vector<Node> camps_;
	std::vector<Node> rivals_;
	std::vector<int> colocatedStart_;
	std::vector<Node> colocated_;
	std::vector<int> merchants_;
	std::vector<int> rivalRow_;
	std::vector<std::vector<int>> stalks_;
	std::vector<int> wayStart_;
	std::vector<Way> ways_;
	std::vector<int> byToStart_;
	std::vector<int> byTo_;
	std::vector<Stop> stops_;
	std::vector<Node> sights_;
	std::vector<int> aroundStart_;
	std::vector<Node> around_;
	std::vector<int> unitsBase_;
	int unitsTotal_ = 0;
	std::vector<std::vector<int>> buildingIndex_;
	mutable std::unordered_map<uint64_t, Node> hops_;
	mutable std::unordered_map<uint64_t, int> spans_;

	void makeNodes(Scratch & scratch);
	void makeLookouts(Scratch & scratch);
	void makeSight(Scratch & scratch);
	void search(Node from, Scratch & scratch, bool wet);
	Node chain(Node from, Node goal, const std::function<bool(Node)> * wanted, Node & first, int * walk = nullptr) const;
};

}
