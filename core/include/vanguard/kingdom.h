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

struct Sold
{
	Sale sale;
	bool done = false;

	friend bool operator==(const Sold &, const Sold &) = default;
};

using Event = std::variant<Spent, Step, Sold>;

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
	static constexpr int MaxPasses = 3;

	Kingdom(std::unique_ptr<Forecast> forecast, Yield yield, std::vector<std::unique_ptr<AimSource>> sources);

	TurnReport takeTurn(Game & game);

private:
	void march(Game & game, TurnReport & report) const;
	void trade(Game & game, TurnReport & report) const;

	std::unique_ptr<Forecast> forecast;
	Yield yield;
	std::vector<std::unique_ptr<AimSource>> sources;
};

Kingdom makeKingdom();

}
