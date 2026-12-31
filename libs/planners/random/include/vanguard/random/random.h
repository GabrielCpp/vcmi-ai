#pragma once

#include "vanguard/planner.h"

#include <cstdint>
#include <random>

namespace vanguard
{

struct RandomOptions
{
	uint64_t seed = 0x5EED1234ULL;
	int maxEconomyActions = 8;
	int maxMoveAttemptsPerHero = 4;
};

class RandomPlanner final : public Planner
{
public:
	explicit RandomPlanner(RandomOptions options = {});

	TurnReport takeTurn(Game & game) override;

	uint64_t seed() const { return options_.seed; }

private:
	RandomOptions options_;
	std::mt19937_64 rng_;
};

}
