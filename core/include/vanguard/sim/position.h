#pragma once

#include "vanguard/sim/atlas.h"

#include <cstdint>
#include <vector>

namespace vanguard::sim
{

enum Mark : uint8_t
{
	Known = 1,
	Taken = 2,
	Fallen = 4,
	Ours = 8
};

struct Captain
{
	Node at = NoNode;
	Node to = NoNode;
	Node aim = NoNode;
	int gone = 0;
	int points = 0;
	int daily = 0;
	int64_t army = 0;
	double might = 1.0;
	double gain = 0.0;
	int level = 1;
	int64_t experience = 0;
	bool learn = false;
	bool alive = true;

	friend bool operator==(const Captain &, const Captain &) = default;
};

struct Seat
{
	std::vector<uint8_t> built;
	std::vector<int> waiting;
	int64_t garrison = 0;
	bool builtToday = false;

	friend bool operator==(const Seat &, const Seat &) = default;
};

struct Position
{
	int day = 1;
	Resources purse;
	Resources income;
	uint64_t random = 0;
	int won = 0;
	int lost = 0;
	std::vector<uint8_t> marks;
	std::vector<uint8_t> visitedBy;
	std::vector<int> stock;
	std::vector<Captain> captains;
	std::vector<Seat> seats;

	friend bool operator==(const Position &, const Position &) = default;
};

Position first(const Atlas & atlas, uint64_t seed);

}
