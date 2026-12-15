#pragma once

#include "intent.h"

#include <variant>
#include <vector>

namespace vanguard
{

struct Spent
{
	Purchase purchase;
	int done = 0;

	friend bool operator==(const Spent &, const Spent &) = default;
};

struct Step
{
	Aim aim;
	MoveResult result = MoveResult::Stuck;
	bool garrisonTaken = false;

	friend bool operator==(const Step &, const Step &) = default;
};

struct Sold
{
	Sale sale;
	bool done = false;

	friend bool operator==(const Sold &, const Sold &) = default;
};

struct Bought
{
	Sale sale;
	bool done = false;

	friend bool operator==(const Bought &, const Bought &) = default;
};

using Event = std::variant<Spent, Step, Sold, Bought>;

struct TurnReport
{
	std::vector<Event> events;
	int rounds = 0;
	std::vector<size_t> roundEnds;

	friend bool operator==(const TurnReport &, const TurnReport &) = default;
};

class Planner
{
public:
	virtual ~Planner() = default;
	virtual TurnReport takeTurn(Game & game) = 0;
};

}
