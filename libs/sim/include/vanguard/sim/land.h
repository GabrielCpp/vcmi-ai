#pragma once

#include "vanguard/sim/campaign.h"

#include <cstdint>
#include <vector>

namespace vanguard::sim
{

std::vector<Node> namesIn(const Atlas & from, const Atlas & to);

struct Land
{
	Atlas atlas;
	Rulebook rulebook;
	Position first;
	std::vector<Node> names;

	Land(Start start, const Atlas & seen, const Meeting & meeting, double boldness = 1.0);
	Land(const Land &) = delete;
	Land & operator=(const Land &) = delete;

	Plan named(const Plan & plan) const;
	std::vector<uint8_t> marks(const Position & end, const Position & seenFirst) const;
};

}
