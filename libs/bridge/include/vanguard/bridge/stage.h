#pragma once

#include "vanguard/game.h"
#include "vanguard/sim/rulebook.h"

#include <map>
#include <set>

namespace vanguard::sim
{

class Stage : public Game
{
public:
	Stage(const Rulebook & rulebook, Position & position);

	Tile mapSize() const override;
	TileView tile(Tile at) const override;
	int day() const override;
	Resources purse() const override;
	Resources salePrices() const override;
	std::vector<Hero> heroes() const override;
	std::vector<Town> towns() const override;
	std::vector<Prize> prizes() const override;
	std::vector<Guard> guards() const override;
	std::vector<Dwelling> dwellings() const override;
	std::optional<double> daysTo(ObjectId hero, Tile to) const override;
	std::optional<Tile> turnEndTile(ObjectId hero, Tile to) const override;

	MoveResult moveToward(ObjectId hero, Tile to) override;
	bool build(ObjectId town, int building) override;
	int recruit(ObjectId town, int level, int count) override;
	int upgrade(ObjectId town, ObjectId holder, int slot) override;
	bool hire(ObjectId town) override;
	bool sell(Res resource, int64_t amount) override;
	bool buy(Res resource, int64_t amount) override;
	bool takeGarrison(ObjectId hero, ObjectId town) override;
	bool leaveGarrison(ObjectId hero, ObjectId town) override;
	bool setGarrisoned(ObjectId hero, ObjectId town, bool inside) override;
	bool fitExpedition(ObjectId hero, ObjectId town, int minSpeed, int primaryFaction, bool fullMobilize) override;
	MoveResult carry(ObjectId hero, ObjectId to) override;
	bool buySpellbook(ObjectId hero) override;
	bool buyWarMachine(ObjectId hero, const std::string & machine) override;
	bool buyArtifact(ObjectId hero, ObjectId market, const std::string & artifact) override;
	bool cast(ObjectId hero, const std::string & spell, Tile target) override;

	void endDay();
	int unseenFights() const;

private:
	const Rulebook & rulebook;
	const Atlas & atlas;
	Position & position;
	std::map<Tile, Node> nodes;
	std::set<int> refitted;
	int unseen = 0;

	int captainOf(ObjectId hero) const;
	int seatOf(ObjectId town) const;
	Node nodeFor(Tile at) const;
	int pathCost(int captain, Node to) const;
	MoveResult walk(int captain, Node to);
};

}
