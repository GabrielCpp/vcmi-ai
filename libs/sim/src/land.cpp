#include "vanguard/sim/land.h"

#include <algorithm>
#include <map>

namespace vanguard::sim
{

std::vector<Node> namesIn(const Atlas & from, const Atlas & to)
{
	const int gap = std::max(1, to.options().lookoutGap);
	const int towns = static_cast<int>(to.start().towns.size());
	const int heroes = static_cast<int>(to.start().heroes.size());
	std::map<int, Node> places;
	std::map<Cell, Node> lookouts;
	for(Node node = 0; node < to.size(); ++node)
	{
		const NodeInfo & info = to.node(node);
		if(info.kind == NodeKind::Place)
			places[to.place(node)->id] = node;
		else if(info.kind == NodeKind::Lookout)
			lookouts[cellOf(info.tile, gap)] = node;
	}

	std::vector<Node> names(from.size(), NoNode);
	for(Node node = 0; node < from.size(); ++node)
	{
		const NodeInfo & info = from.node(node);
		switch(info.kind)
		{
		case NodeKind::Place:
			names[node] = found(places, from.place(node)->id);
			break;
		case NodeKind::Seat:
			names[node] = info.spec < towns ? to.seatNode(info.spec) : NoNode;
			break;
		case NodeKind::Camp:
			names[node] = info.spec < heroes ? to.campNode(info.spec) : NoNode;
			break;
		case NodeKind::Lookout:
			names[node] = found(lookouts, cellOf(info.tile, gap));
			break;
		}
	}
	return names;
}

Land::Land(Start start, const Atlas & seen, const Meeting & meeting, double boldness)
	: atlas(std::move(start), seen.options())
	, rulebook(atlas, meeting, boldness)
	, first(sim::first(atlas, 0))
	, names(namesIn(seen, atlas))
{
}

Plan Land::named(const Plan & plan) const
{
	Plan there = plan;
	for(std::vector<Target> & targets : there.targets)
	{
		for(Target & target : targets)
			target.node = target.node >= 0 && target.node < static_cast<Node>(names.size()) ? names[target.node] : NoNode;
		std::erase_if(targets, [](const Target & target) { return target.node == NoNode; });
	}
	const Node quest = there.quest.node;
	there.quest.node = quest >= 0 && quest < static_cast<Node>(names.size()) ? names[quest] : NoNode;
	return there;
}

std::vector<uint8_t> Land::marks(const Position & end, const Position & seenFirst) const
{
	std::vector<uint8_t> marks = seenFirst.marks;
	for(size_t node = 0; node < marks.size() && node < names.size(); ++node)
		if(names[node] != NoNode)
			marks[node] = end.marks[names[node]];
	return marks;
}

}
