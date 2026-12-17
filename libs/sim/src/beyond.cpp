#include "vanguard/sim/beyond.h"

#include "vanguard/sim/odds.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <optional>
#include <utility>

namespace vanguard::sim
{

namespace
{

constexpr int Edge = 2;
constexpr uint16_t PlainStep = 100;
constexpr uint64_t DoorSalt = 0x9E3779B97F4A7C15ULL;
constexpr int Ring[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};

struct Sample
{
	PlaceSpec prize;
	std::optional<PlaceSpec> guard;
};

struct Fog
{
	std::vector<int> far;
	std::vector<int> side;
	std::vector<bool> wall;

	bool open(int index) const
	{
		return side[index] >= 0 && !wall[index];
	}
};

struct Gap
{
	int passage;
	std::vector<int> posts;
};

using Gaps = std::map<std::pair<int, int>, std::vector<Gap>>;

bool drawable(const PlaceSpec & place)
{
	return place.seen && place.owner != Owner::Other && place.kind != "town" && place.kind != "other";
}

bool guards(const PlaceSpec & guard, const PlaceSpec & place)
{
	return guard.zone && guard.seen && guard.tile.z == place.tile.z && std::abs(guard.tile.x - place.tile.x) <= 1 && std::abs(guard.tile.y - place.tile.y) <= 1;
}

std::vector<Sample> samplesOf(const Start & seen)
{
	std::vector<Sample> samples;
	std::vector<bool> posted(seen.places.size(), false);
	for(const PlaceSpec & place : seen.places)
	{
		if(place.zone || !drawable(place))
			continue;
		Sample sample{place, std::nullopt};
		for(size_t i = 0; i < seen.places.size() && !sample.guard; ++i)
			if(guards(seen.places[i], place))
			{
				sample.guard = seen.places[i];
				posted[i] = true;
			}
		samples.push_back(std::move(sample));
	}
	for(size_t i = 0; i < seen.places.size(); ++i)
		if(seen.places[i].zone && drawable(seen.places[i]) && !posted[i])
			samples.push_back(Sample{seen.places[i], std::nullopt});
	return samples;
}

std::vector<PlaceSpec> keepersOf(const std::vector<Sample> & samples)
{
	std::vector<PlaceSpec> keepers;
	for(const Sample & sample : samples)
		if(sample.prize.zone)
			keepers.push_back(sample.prize);
	if(!keepers.empty())
		return keepers;
	for(const Sample & sample : samples)
		if(sample.guard)
			keepers.push_back(*sample.guard);
	return keepers;
}

Tile tileAt(const Ground & ground, int index)
{
	return {index % ground.size.x, (index / ground.size.x) % ground.size.y, index / (ground.size.x * ground.size.y)};
}

template<typename Visit>
void around(const Ground & ground, int index, Visit visit)
{
	const Tile at = tileAt(ground, index);
	for(const auto & turn : Ring)
	{
		const Tile next{at.x + turn[0], at.y + turn[1], at.z};
		if(ground.holds(next))
			visit(static_cast<int>(ground.index(next)), turn[0], turn[1]);
	}
}

template<typename Enter>
void spread(const Ground & ground, std::vector<int> & queue, size_t head, Enter enter)
{
	for(; head < queue.size(); ++head)
	{
		const int from = queue[head];
		around(ground, from, [&](int to, int dx, int dy) {
			if(enter(from, to, dx, dy))
				queue.push_back(to);
		});
	}
}

std::vector<int> farFromSeen(const Ground & ground, int reach)
{
	std::vector<int> far(ground.seen.size(), -1);
	std::vector<int> queue;
	for(size_t i = 0; i < ground.seen.size(); ++i)
		if(ground.seen[i] != 0)
		{
			far[i] = 0;
			queue.push_back(static_cast<int>(i));
		}
	spread(ground, queue, 0, [&](int from, int to, int, int) {
		if(far[from] >= reach || far[to] >= 0)
			return false;
		far[to] = far[from] + 1;
		return true;
	});
	return far;
}

std::vector<int> sidesOf(const Ground & ground, const std::vector<int> & far)
{
	std::vector<int> side(far.size(), -1);
	std::vector<int> queue;
	auto walked = [&](int index) { return ground.seen[index] != 0 && ground.step[index] > 0; };
	int count = 0;
	for(int first = 0; first < static_cast<int>(far.size()); ++first)
	{
		if(side[first] >= 0 || !walked(first))
			continue;
		const size_t head = queue.size();
		side[first] = count;
		queue.push_back(first);
		spread(ground, queue, head, [&](int from, int to, int dx, int dy) {
			if(side[to] >= 0 || !walked(to) || !ground.joins(from, to, dx, dy))
				return false;
			side[to] = count;
			return true;
		});
		++count;
	}
	auto claim = [&](int from, int to) {
		if(far[to] <= 0 || side[to] >= 0)
			return false;
		side[to] = side[from];
		return true;
	};
	spread(ground, queue, 0, [&](int from, int to, int dx, int dy) { return (dx == 0 || dy == 0) && claim(from, to); });
	spread(ground, queue, 0, [&](int from, int to, int, int) { return claim(from, to); });
	return side;
}

std::vector<bool> wallsOf(const Ground & ground, const std::vector<int> & far, const std::vector<int> & side)
{
	std::vector<bool> wall(far.size(), false);
	for(int index = 0; index < static_cast<int>(far.size()); ++index)
	{
		if(far[index] <= 0 || side[index] < 0)
			continue;
		around(ground, index, [&](int to, int, int) {
			if(side[to] >= 0 && side[to] != side[index] && (far[to] == 0 || side[to] > side[index]))
				wall[index] = true;
		});
	}
	return wall;
}

Gaps gapsOf(const Ground & ground, const Fog & fog)
{
	Gaps gaps;
	for(int index = 0; index < static_cast<int>(fog.far.size()); ++index)
	{
		if(!fog.wall[index])
			continue;
		std::vector<int> open;
		around(ground, index, [&](int to, int, int) {
			if(fog.open(to))
				open.push_back(to);
		});
		if(open.empty())
			continue;
		auto [low, high] = std::minmax_element(open.begin(), open.end(), [&](int a, int b) { return fog.side[a] < fog.side[b]; });
		const std::pair<int, int> sides{fog.side[*low], fog.side[*high]};
		auto shared = [&](int to) { return std::count_if(open.begin(), open.end(), [&](int other) { return fog.side[other] == fog.side[to]; }); };
		if(sides.first == sides.second || shared(*low) + shared(*high) != static_cast<long>(open.size()))
			continue;
		Gap gap{index, {}};
		for(int to : open)
			if(fog.far[to] > 0 && shared(to) >= 2)
				gap.posts.push_back(to);
		if(!gap.posts.empty())
			gaps[sides].push_back(std::move(gap));
	}
	return gaps;
}

uint16_t usualStep(const Ground & ground)
{
	std::vector<uint16_t> steps;
	for(size_t i = 0; i < ground.step.size(); ++i)
		if(ground.seen[i] != 0 && ground.step[i] > 0)
			steps.push_back(ground.step[i]);
	if(steps.empty())
		return PlainStep;
	std::nth_element(steps.begin(), steps.begin() + steps.size() / 2, steps.end());
	return steps[steps.size() / 2];
}

PlaceSpec imagined(const PlaceSpec & from, Tile at, int id)
{
	PlaceSpec place = from;
	place.tile = at;
	place.id = id;
	place.seen = false;
	place.owner = Owner::None;
	return place;
}

void openDoors(Start & start, const Gaps & gaps, const std::vector<PlaceSpec> & keepers, std::vector<bool> & taken, uint16_t step, int land)
{
	Ground & ground = start.ground;
	const int tiles = static_cast<int>(taken.size());
	for(const auto & [sides, found] : gaps)
	{
		uint64_t state = (static_cast<uint64_t>(land) << 32) ^ (static_cast<uint64_t>(sides.first) << 16) ^ static_cast<uint64_t>(sides.second) ^ DoorSalt;
		const Gap & gap = found[splitmix(state) % found.size()];
		ground.step[gap.passage] = step;
		taken[gap.passage] = true;
		around(ground, gap.passage, [&](int to, int, int) { taken[to] = true; });
		if(keepers.empty())
			continue;
		const int post = gap.posts[splitmix(state) % gap.posts.size()];
		const PlaceSpec & keeper = keepers[splitmix(state) % keepers.size()];
		start.places.push_back(imagined(keeper, tileAt(ground, post), -(2 * tiles + post + 1)));
	}
}

Start drawn(const Start & seen, const std::vector<Sample> & samples, const Fog & fog, const Gaps & gaps, uint16_t step, double chance, int land)
{
	Start start = seen;
	Ground & ground = start.ground;
	const std::vector<int> & far = fog.far;
	const int tiles = static_cast<int>(far.size());
	for(int index = 0; index < tiles; ++index)
		if(far[index] > 0)
		{
			ground.step[index] = fog.wall[index] ? 0 : step;
			ground.road[index] = 0;
		}

	std::vector<bool> taken = fog.wall;
	openDoors(start, gaps, keepersOf(samples), taken, step, land);
	auto open = [&](int index) { return far[index] >= Edge && !taken[index]; };
	for(int index = 0; index < tiles; ++index)
	{
		if(!open(index))
			continue;
		uint64_t state = (static_cast<uint64_t>(land) << 32) ^ static_cast<uint64_t>(index);
		if(unit(splitmix(state)) >= chance)
			continue;
		const Sample & sample = samples[splitmix(state) % samples.size()];
		const Tile at = tileAt(ground, index);
		start.places.push_back(imagined(sample.prize, at, -(2 * index + 1)));
		taken[index] = true;
		if(!sample.guard)
			continue;
		const int turn = static_cast<int>(splitmix(state) % 8);
		for(int i = 0; i < 8; ++i)
		{
			const auto & side = Ring[(turn + i) % 8];
			Tile beside{at.x + side[0], at.y + side[1], at.z};
			if(!ground.holds(beside) || !open(static_cast<int>(ground.index(beside))))
				continue;
			start.places.push_back(imagined(*sample.guard, beside, -(2 * index + 2)));
			taken[ground.index(beside)] = true;
			break;
		}
	}
	return start;
}

}

std::vector<Start> Bare::lands(const Start &, int) const
{
	return {};
}

Likeness::Likeness(int reach, double winding)
	: reach(reach)
	, winding(winding)
{
}

std::vector<Start> Likeness::lands(const Start & seen, int count) const
{
	const std::vector<Sample> samples = samplesOf(seen);
	const std::vector<int> far = farFromSeen(seen.ground, reach);
	const auto seenTiles = std::count(far.begin(), far.end(), 0);
	const bool past = std::any_of(far.begin(), far.end(), [](int each) { return each > 0; });
	std::vector<Start> lands;
	if(samples.empty() || seenTiles == 0 || !past)
		return lands;
	const double chance = static_cast<double>(samples.size()) / static_cast<double>(seenTiles);
	const double wound = std::round(static_cast<double>(usualStep(seen.ground)) * std::max(winding, 0.0));
	const auto step = static_cast<uint16_t>(std::clamp(wound, 1.0, static_cast<double>(std::numeric_limits<uint16_t>::max())));
	Fog fog{far, sidesOf(seen.ground, far), {}};
	fog.wall = wallsOf(seen.ground, fog.far, fog.side);
	const Gaps gaps = gapsOf(seen.ground, fog);
	for(int land = 0; land < count; ++land)
		lands.push_back(drawn(seen, samples, fog, gaps, step, chance, land));
	return lands;
}

}
