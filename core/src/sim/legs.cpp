#include "vanguard/sim/legs.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace vanguard::sim
{

namespace
{

int nearest(const Start & start, Tile tile)
{
	int best = -1;
	int closest = 2;
	for(size_t i = 0; i < start.places.size(); ++i)
	{
		const Tile & at = start.places[i].tile;
		if(at.z != tile.z)
			continue;
		const int apart = std::max(std::abs(at.x - tile.x), std::abs(at.y - tile.y));
		if(apart < closest)
		{
			closest = apart;
			best = static_cast<int>(i);
		}
	}
	return best;
}

int captainFor(const Start & start, std::vector<int> & hired, int id)
{
	for(size_t i = 0; i < start.heroes.size(); ++i)
		if(start.heroes[i].id == id)
			return static_cast<int>(i);
	auto known = std::find(hired.begin(), hired.end(), id);
	if(known == hired.end())
		known = hired.insert(hired.end(), id);
	return static_cast<int>(start.heroes.size()) + static_cast<int>(known - hired.begin());
}

}

Legs routed(const Atlas & atlas, Plan plan, std::istream & text)
{
	const Start & start = atlas.start();
	Legs legs;
	std::vector<int> hired;
	std::vector<bool> named;
	for(std::string line; std::getline(text, line);)
	{
		std::istringstream words(line);
		std::string head;
		words >> head;
		if(head == "hire")
		{
			Hiring hire;
			words >> hire.day >> hire.seat;
			plan.hires.push_back(hire);
			continue;
		}
		if(head != "hero")
			continue;
		int id = 0;
		words >> id;
		const size_t captain = static_cast<size_t>(captainFor(start, hired, id));
		if(plan.targets.size() <= captain)
			plan.targets.resize(captain + 1);
		if(legs.places.size() <= captain)
			legs.places.resize(captain + 1);
		if(named.size() <= captain)
			named.resize(captain + 1, false);
		if(!named[captain])
			plan.targets[captain].clear();
		named[captain] = true;
		for(std::string stop; words >> stop;)
		{
			Tile tile;
			if(std::sscanf(stop.c_str(), "%d,%d,%d", &tile.x, &tile.y, &tile.z) != 3)
				continue;
			const int place = nearest(start, tile);
			if(place < 0)
			{
				legs.unmatched.push_back(stop);
				continue;
			}
			plan.targets[captain].push_back(Target{atlas.placeNode(place), false});
			legs.places[captain].push_back(place);
		}
	}
	plan.habits.heroes = static_cast<int>(start.heroes.size());
	plan.lead = 0;
	legs.plan = std::move(plan);
	return legs;
}

}
