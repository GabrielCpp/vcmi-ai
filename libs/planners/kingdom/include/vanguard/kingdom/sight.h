#pragma once

#include "vanguard/game.h"

#include <vector>

namespace vanguard
{

struct Territory
{
	int id = 0;
	int level = 0;
	std::vector<Tile> tiles;
	std::vector<ObjectId> prizes;
	std::vector<ObjectId> gates;
	int frontier = 0;
};

struct Gate
{
	ObjectId guard = NoObject;
	Tile tile;
	int64_t strength = 0;
	std::vector<int> territories;
	std::vector<ObjectId> loot;
	int frontier = 0;
};

struct Land
{
	std::vector<Territory> territories;
	std::vector<Gate> gates;
	int openTiles = 0;
	Tile size;
	std::vector<int> index;
	std::vector<ObjectId> placed;

	int territoryAt(Tile at) const;
	const Territory & territory(int id) const;
	const Gate * gate(ObjectId guard) const;
	bool holds(ObjectId prize) const;
};

Land survey(const View & view);

}
