#pragma once

#include "scripted_game.h"
#include "vanguard/kingdom.h"

#include <vector>

namespace vanguard
{

inline std::vector<TurnReport> play(Kingdom & kingdom, ScriptedGame & game, int days)
{
	std::vector<TurnReport> reports;
	for(int d = 0; d < days; ++d)
	{
		reports.push_back(kingdom.takeTurn(game));
		game.endDay();
	}
	return reports;
}

inline std::vector<Step> stepsOf(const std::vector<TurnReport> & reports)
{
	std::vector<Step> steps;
	for(const TurnReport & r : reports)
		for(const Event & e : r.events)
			if(const Step * s = std::get_if<Step>(&e))
				steps.push_back(*s);
	return steps;
}

}
