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

constexpr int Lateness = 7;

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

size_t seatOf(const Start & start, int town)
{
	for(size_t i = 0; i < start.towns.size(); ++i)
		if(start.towns[i].id == town)
			return i;
	return 0;
}

int buildingAt(const Start & start, size_t seat, int id)
{
	if(seat >= start.towns.size())
		return -1;
	const std::vector<BuildingSpec> & buildings = start.towns[seat].buildings;
	for(size_t i = 0; i < buildings.size(); ++i)
		if(buildings[i].id == id)
			return static_cast<int>(i);
	return -1;
}

}

Legs routed(const Atlas & atlas, std::istream & text)
{
	const Start & start = atlas.start();
	Legs legs;
	Plan plan;
	plan.builds.resize(start.towns.size());
	std::vector<int> hired;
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
		if(head == "meet")
		{
			Meet meeting;
			int giver = 0;
			int taker = 0;
			words >> meeting.day >> giver >> taker;
			meeting.giver = captainFor(start, hired, giver);
			meeting.taker = captainFor(start, hired, taker);
			plan.meets.push_back(meeting);
			continue;
		}
		if(head == "build")
		{
			int day = 0;
			int id = -1;
			int town = -1;
			words >> day >> id >> town;
			const size_t seat = seatOf(start, town);
			const int index = buildingAt(start, seat, id);
			if(index < 0)
				legs.unmatched.push_back("build:" + std::to_string(id));
			else
				plan.builds[seat].push_back(index);
			continue;
		}
		if(head == "hold")
		{
			words >> plan.hold;
			continue;
		}
		if(head == "share")
		{
			int id = 0;
			int weight = 0;
			words >> id >> weight;
			const size_t captain = static_cast<size_t>(captainFor(start, hired, id));
			if(plan.shares.size() <= captain)
				plan.shares.resize(captain + 1);
			plan.shares[captain] = weight;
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
		{
			legs.places.resize(captain + 1);
			legs.days.resize(captain + 1);
		}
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
			const size_t mark = stop.rfind(':');
			const size_t kind = stop.find(':');
			const int day = mark != kind && mark != std::string::npos ? std::atoi(stop.c_str() + mark + 1) : 0;
			plan.targets[captain].push_back(Target{atlas.placeNode(place), false, day > 0 ? day + Lateness : 0});
			legs.places[captain].push_back(place);
			legs.days[captain].push_back(day);
		}
	}
	plan.habits.heroes = static_cast<int>(start.heroes.size());
	plan.lead = 0;
	legs.plan = std::move(plan);
	return legs;
}

}
