#pragma once

#include "vanguard/game.h"

#include <map>
#include <string>
#include <vector>

namespace vanguard
{

struct ScriptedOptions
{
	int64_t heroStrength = 1000;
	int tilesPerDay = 8;
	int sight = 3;
	Resources purse;
	int64_t garrison = 0;
	std::vector<BuildOption> builds;
	std::vector<RecruitOption> recruits;
	bool canHire = false;
	Resources hireCost;
	int64_t hiredStrength = 200;
	std::vector<RecruitOption> dwellingRecruits;
	int64_t dwellingGuard = 0;
	Resources salePrices;
	Resources buyPrices;
	Resources stillToBuild;
};

struct Command
{
	enum class Kind
	{
		Move,
		Build,
		Recruit,
		Upgrade,
		Garrison,
		Hire,
		Sell,
		Buy,
		Leave,
		Study,
		Forge,
		Shop,
		Cast
	};

	Kind kind = Kind::Move;
	ObjectId subject = NoObject;
	Tile tile;
	int a = 0;
	int b = 0;
};

class ScriptedGame : public Game
{
public:
	ScriptedGame(const std::vector<std::string> & rows, const ScriptedOptions & options);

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
	bool buySpellbook(ObjectId hero) override;
	bool buyWarMachine(ObjectId hero, const std::string & machine) override;
	bool buyArtifact(ObjectId hero, ObjectId market, const std::string & artifact) override;
	bool cast(ObjectId hero, const std::string & spell, Tile target) override;
	bool sell(Res resource, int64_t amount) override;
	bool buy(Res resource, int64_t amount) override;
	bool takeGarrison(ObjectId hero, ObjectId town) override;
	bool leaveGarrison(ObjectId hero, ObjectId town) override;
	bool setGarrisoned(ObjectId hero, ObjectId town, bool inside) override;
	bool fitExpedition(ObjectId hero, ObjectId town, int minSpeed, int primaryFaction, bool fullMobilize) override;
	MoveResult carry(ObjectId hero, ObjectId to) override;

	void endDay();
	void refill(ObjectId dwelling, int level, int available);
	void offerUpgrade(ObjectId town, const UpgradeOption & option);

	ObjectId idAt(Tile at) const;
	int seenCount() const;
	const std::vector<Command> & commands() const;
	bool guardAlive(ObjectId guard) const;
	int64_t strengthOf(ObjectId hero) const;
	int64_t garrisonOf(ObjectId town) const;
	bool heroAlive(ObjectId hero) const;

private:
	struct Route
	{
		std::vector<Tile> path;
		int steps = 0;
	};

	bool canHireAt(const Town & town) const;
	bool blocked(Tile at) const;
	bool inside(Tile at) const;
	bool seenAt(Tile at) const;
	ObjectId guardWatching(Tile at) const;
	void reveal(Tile center);
	std::optional<Route> route(const Hero & hero, Tile to) const;
	void visit(Tile at);
	bool enter(Hero & hero);

	std::vector<std::string> terrain;
	ScriptedOptions options;
	std::vector<bool> seen;
	std::vector<Hero> heroList;
	std::vector<Town> townList;
	std::vector<Prize> prizeList;
	std::vector<Guard> guardList;
	std::vector<Dwelling> dwellingList;
	std::vector<Command> commandLog;
	std::map<Tile, ObjectId> placed;
	Resources purseNow;
	Resources income;
	ObjectId nextId = 0;
	int today = 0;
};

}
