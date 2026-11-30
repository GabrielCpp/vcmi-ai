#include "vanguard/sim/beyond.h"

#include "vanguard/sim/odds.h"

#include <algorithm>
#include <cstdlib>
#include <optional>

namespace vanguard::sim
{

namespace
{

constexpr int Edge = 2;
constexpr uint16_t PlainStep = 100;
constexpr int Ring[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};

struct Sample
{
	PlaceSpec prize;
	std::optional<PlaceSpec> guard;
};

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

Tile tileAt(const Ground & ground, int index)
{
	return {index % ground.size.x, (index / ground.size.x) % ground.size.y, index / (ground.size.x * ground.size.y)};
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
	for(size_t head = 0; head < queue.size(); ++head)
	{
		const int index = queue[head];
		if(far[index] >= reach)
			continue;
		const Tile at = tileAt(ground, index);
		for(const auto & turn : Ring)
		{
			Tile next{at.x + turn[0], at.y + turn[1], at.z};
			if(!ground.holds(next) || far[ground.index(next)] >= 0)
				continue;
			far[ground.index(next)] = far[index] + 1;
			queue.push_back(static_cast<int>(ground.index(next)));
		}
	}
	return far;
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

Start drawn(const Start & seen, const std::vector<Sample> & samples, const std::vector<int> & far, uint16_t step, double chance, int land)
{
	Start start = seen;
	Ground & ground = start.ground;
	const int tiles = static_cast<int>(far.size());
	for(int index = 0; index < tiles; ++index)
		if(far[index] > 0)
		{
			ground.step[index] = step;
			ground.road[index] = 0;
		}

	std::vector<bool> taken(far.size(), false);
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

Likeness::Likeness(int reach)
	: reach(reach)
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
	const uint16_t step = usualStep(seen.ground);
	for(int land = 0; land < count; ++land)
		lands.push_back(drawn(seen, samples, far, step, chance, land));
	return lands;
}

}
