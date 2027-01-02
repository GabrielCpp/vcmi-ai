#pragma once

#include "types.h"

#include <optional>
#include <string>
#include <vector>

namespace vanguard
{

class View
{
public:
	virtual ~View() = default;

	virtual Tile mapSize() const = 0;
	virtual TileView tile(Tile at) const = 0;
	virtual int day() const = 0;
	virtual Resources purse() const = 0;
	virtual Resources salePrices() const = 0;
	virtual std::vector<Hero> heroes() const = 0;
	virtual std::vector<Town> towns() const = 0;
	virtual std::vector<Prize> prizes() const = 0;
	virtual std::vector<Guard> guards() const = 0;
	virtual std::vector<Dwelling> dwellings() const = 0;
	virtual std::optional<double> daysTo(ObjectId hero, Tile to) const = 0;
	virtual std::optional<Tile> turnEndTile(ObjectId, Tile) const { return std::nullopt; }
};

class Commands
{
public:
	virtual ~Commands() = default;

	virtual MoveResult moveToward(ObjectId hero, Tile to) = 0;
	virtual bool build(ObjectId town, int building) = 0;
	virtual int recruit(ObjectId town, int level, int count) = 0;
	virtual int upgrade(ObjectId town, ObjectId holder, int slot) = 0;
	virtual bool hire(ObjectId town) = 0;
	virtual bool sell(Res resource, int64_t amount) = 0;
	virtual bool buy(Res resource, int64_t amount) = 0;
	virtual bool takeGarrison(ObjectId hero, ObjectId town) = 0;
	virtual bool leaveGarrison(ObjectId hero, ObjectId town) = 0;
	virtual bool setGarrisoned(ObjectId hero, ObjectId town, bool inside) = 0;
	virtual bool fitExpedition(ObjectId hero, ObjectId town, int minSpeed, int primaryFaction, bool fullMobilize) = 0;
	virtual MoveResult carry(ObjectId hero, ObjectId to) = 0;
	virtual bool buySpellbook(ObjectId hero) = 0;
	virtual bool buyWarMachine(ObjectId hero, const std::string & machine) = 0;
	virtual bool buyArtifact(ObjectId hero, ObjectId market, const std::string & artifact) = 0;
	virtual bool cast(ObjectId hero, const std::string & spell, Tile target) = 0;
};

class Game : public View, public Commands
{
};

}
