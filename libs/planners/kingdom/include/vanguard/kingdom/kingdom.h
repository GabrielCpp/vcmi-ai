#pragma once

#include "intent.h"
#include "vanguard/planner.h"

#include <memory>
#include <vector>

namespace vanguard
{

class Kingdom : public Planner
{
public:
	static constexpr int MaxRounds = 40;
	static constexpr int MaxPasses = 3;

	Kingdom(std::unique_ptr<Forecast> forecast, Yield yield, std::vector<std::unique_ptr<AimSource>> sources);

	TurnReport takeTurn(Game & game) override;

private:
	void march(Game & game, TurnReport & report) const;
	void trade(Game & game, TurnReport & report) const;

	std::unique_ptr<Forecast> forecast;
	Yield yield;
	std::vector<std::unique_ptr<AimSource>> sources;
};

Kingdom makeKingdom();

}
