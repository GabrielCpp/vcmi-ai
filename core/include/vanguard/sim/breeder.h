#pragma once

#include "vanguard/sim/campaign.h"
#include "vanguard/sim/worth.h"

#include <cstdint>
#include <vector>

namespace vanguard::sim
{

struct Season
{
	const Rulebook & rulebook;
	const Worth & worth;
	Position first;
	int lastDay = 28;
	std::vector<uint64_t> seeds;

	Position end(const Plan & plan, uint64_t seed) const;
	double month(const Plan & plan, uint64_t seed) const;
	double score(const Plan & plan) const;
};

struct Bred
{
	Plan plan;
	double worth = 0.0;
	int months = 0;
	int kept = 0;
	int kinds = 1;
};

class Breeder
{
public:
	virtual ~Breeder() = default;
	virtual Bred breed(const Season & season, Plan from, int months, uint64_t seed) const = 0;
};

class Evolution : public Breeder
{
public:
	Bred breed(const Season & season, Plan from, int months, uint64_t seed) const override;
};

class Niches : public Breeder
{
public:
	Bred breed(const Season & season, Plan from, int months, uint64_t seed) const override;
};

}
