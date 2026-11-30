#pragma once

#include "vanguard/sim/rulebook.h"

#include <vector>

namespace vanguard::sim
{

struct Target
{
	Node node = NoNode;
	bool learn = false;
};

struct Habits
{
	double caution = 0.9;
	double explore = 15.0;
	double armyGold = 0.7;
	double experienceGold = 1.0;
	int64_t reserve = 0;
	int heroes = 2;
	bool learn = false;
};

struct Plan
{
	std::vector<std::vector<int>> builds;
	std::vector<std::vector<Target>> targets;
	Habits habits;
};

struct DayRow
{
	int day = 0;
	int64_t army = 0;
	int64_t income = 0;
	int64_t gold = 0;
	int level = 0;
	int heroes = 0;
	int taken = 0;
	int known = 0;
	int won = 0;
	int lost = 0;
	Tally tally;
};

DayRow dayRow(const Position & position);

Position play(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, std::vector<DayRow> * log = nullptr);

}
