#pragma once

#include "types.h"

#include <optional>
#include <vector>

namespace vanguard
{

struct Floor
{
	int width = 0;
	int height = 0;
	std::vector<bool> open;

	bool holds(Tile at) const;
	int index(Tile at) const;
};

struct Bystander
{
	ObjectId hero = NoObject;
	Tile tile;
};

struct Crossing
{
	Tile from;
	Tile to;
	std::vector<Tile> doors;
};

struct Sidestep
{
	ObjectId hero = NoObject;
	std::vector<Tile> refuges;

	friend bool operator==(const Sidestep &, const Sidestep &) = default;
};

std::vector<Sidestep> makeWay(const Floor & floor, const Crossing & crossing, const std::vector<Bystander> & friends, int choices);
bool wakes(const std::optional<Tile> & watcher, Tile target);
Tile waitBehind(const Floor & floor, const Crossing & crossing, const std::vector<Bystander> & friends, ObjectId hero);

}
