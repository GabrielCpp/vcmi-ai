#pragma once

#include "vanguard/sim/campaign.h"
#include "vanguard/sim/land.h"
#include "vanguard/sim/worth.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

namespace vanguard::sim
{

struct Month
{
	Position end;
	double worth = 0.0;
};

struct Season
{
	const Rulebook & rulebook;
	const Worth & worth;
	const Reckoning & reckoning;
	Position first;
	int lastDay = 28;
	std::vector<uint64_t> seeds;
	std::vector<const Land *> lands;
	int lead = -1;

	const Land * landOf(uint64_t seed) const;
	Month played(const Plan & plan, uint64_t seed) const;
	Position end(const Plan & plan, uint64_t seed) const;
	std::vector<uint8_t> marks(const Position & end, uint64_t seed) const;
	double month(const Plan & plan, uint64_t seed) const;
	double score(const Plan & plan) const;
};

struct Pool
{
	std::vector<Node> known;
	std::vector<Node> left;
	std::vector<Node> fog;
};

Pool poolFrom(const Atlas & atlas, const std::vector<uint8_t> & marks);

struct Rank
{
	Plan plan;
	double worth = 0.0;
};

struct Bred
{
	Plan plan;
	double worth = 0.0;
	int months = 0;
	int kept = 0;
	int kinds = 1;
	std::vector<Rank> ranked;
	std::vector<Rank> asked;
};

struct Budget
{
	using Clock = std::chrono::steady_clock;

	int months = 0;
	std::optional<Clock::time_point> until;

	Budget(int months)
		: months(months)
	{
	}

	Budget(int months, std::chrono::milliseconds time)
		: months(months)
		, until(Clock::now() + time)
	{
	}

	bool covers(int played) const
	{
		return played <= months && (!until || Clock::now() < *until);
	}
};

class Breeder
{
public:
	virtual ~Breeder() = default;
	virtual Bred breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const = 0;
};

class Evolution : public Breeder
{
public:
	Bred breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const override;
};

class Niches : public Breeder
{
public:
	Bred breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const override;
};

struct Opening
{
	int captain = -1;
	Node goal = NoNode;
	int seat = -1;
};

class Neighbourhood : public Breeder
{
public:
	explicit Neighbourhood(int ranks = 10, std::vector<Opening> asked = {}, bool flow = false, bool sweep = false);
	Bred breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const override;

private:
	int ranks;
	std::vector<Opening> asked;
	bool flow;
	bool sweep;
};

}
