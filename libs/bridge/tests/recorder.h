#pragma once

#include "vanguard/game.h"
#include "vanguard/sim/start.h"

#include <map>
#include <string>
#include <vector>

namespace vanguard::sim::fixture
{

class Recorder : public Game
{
public:
	std::vector<std::string> said;
	std::vector<Hero> band;
	std::vector<Town> estates;
	std::vector<Guard> standing;
	std::map<Tile, double> distance;
	MoveResult moves = MoveResult::Arrived;
	ObjectId nextHire = 42;
	bool occupied = false;
	int today = 1;

	explicit Recorder(const Start & start)
	{
		for(const HeroSpec & spec : start.heroes)
			enrol(spec.id);
	}

	void endDay() { ++today; }

	Tile mapSize() const override { return {}; }
	TileView tile(Tile) const override { return {}; }
	int day() const override { return today; }
	Resources purse() const override { return {}; }
	Resources salePrices() const override { return {}; }
	std::vector<Hero> heroes() const override { return band; }
	std::vector<Town> towns() const override { return estates; }
	std::vector<Prize> prizes() const override { return {}; }
	std::vector<Guard> guards() const override { return standing; }
	std::vector<Dwelling> dwellings() const override { return {}; }
	std::optional<double> daysTo(ObjectId, Tile to) const override
	{
		const auto found = distance.find(to);
		return found == distance.end() ? std::nullopt : std::optional<double>(found->second);
	}

	MoveResult moveToward(ObjectId hero, Tile to) override
	{
		say("move", {hero, to.x, to.y});
		occupied = false;
		return moves;
	}

	bool build(ObjectId town, int building) override
	{
		say("build", {town, building});
		return true;
	}

	int recruit(ObjectId town, int level, int count) override
	{
		say("recruit", {town, level, count});
		return count;
	}

	int upgrade(ObjectId town, ObjectId holder, int slot) override
	{
		say("upgrade", {town, holder, slot});
		return 4;
	}

	bool hire(ObjectId town) override
	{
		say("hire", {town});
		if(occupied)
			return false;
		enrol(nextHire++);
		return true;
	}

	bool sell(Res resource, int64_t amount) override
	{
		say("sell", {static_cast<int>(resource), static_cast<int>(amount)});
		return true;
	}

	bool buy(Res resource, int64_t amount) override
	{
		say("buy", {static_cast<int>(resource), static_cast<int>(amount)});
		return true;
	}

	bool buySpellbook(ObjectId hero) override
	{
		say("book", {hero});
		return true;
	}

	bool buyWarMachine(ObjectId hero, const std::string & machine) override
	{
		say("machine " + machine, {hero});
		return true;
	}

	bool buyArtifact(ObjectId hero, ObjectId market, const std::string & artifact) override
	{
		say("artifact " + artifact, {hero, market});
		return true;
	}

	bool cast(ObjectId hero, const std::string & spell, Tile target) override
	{
		say("cast " + spell, {hero, target.x, target.y});
		return true;
	}

	bool takeGarrison(ObjectId hero, ObjectId town) override
	{
		say("garrison", {hero, town});
		return true;
	}

	bool leaveGarrison(ObjectId hero, ObjectId town) override
	{
		say("leave", {hero, town});
		return true;
	}

	bool setGarrisoned(ObjectId hero, ObjectId town, bool inside) override
	{
		say("station", {hero, town, inside ? 1 : 0});
		return true;
	}

	bool fitExpedition(ObjectId hero, ObjectId town, int minSpeed, int primaryFaction, bool fullMobilize) override
	{
		say("kit", {hero, town, minSpeed, primaryFaction, fullMobilize ? 1 : 0});
		return true;
	}

	MoveResult carry(ObjectId hero, ObjectId to) override
	{
		say("carry", {hero, to});
		return moves;
	}

private:
	void enrol(ObjectId id)
	{
		Hero hero;
		hero.id = id;
		band.push_back(hero);
	}

	void say(std::string line, std::initializer_list<int> numbers)
	{
		for(int number : numbers)
			line += " " + std::to_string(number);
		said.push_back(std::move(line));
	}
};

}
