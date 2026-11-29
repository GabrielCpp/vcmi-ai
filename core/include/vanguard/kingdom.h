#pragma once

#include "intent.h"

#include <memory>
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

using Event = std::variant<Spent, Step>;

struct TurnReport
{
	std::vector<Event> events;
	int rounds = 0;

	friend bool operator==(const TurnReport &, const TurnReport &) = default;
};

class Kingdom
{
public:
	static constexpr int MaxRounds = 40;

	Kingdom(std::unique_ptr<Forecast> forecast, Yield yield, std::vector<std::unique_ptr<AimSource>> sources);

	TurnReport takeTurn(Game & game);

private:
	std::unique_ptr<Forecast> forecast;
	Yield yield;
	std::vector<std::unique_ptr<AimSource>> sources;
};

Kingdom makeKingdom();

}
