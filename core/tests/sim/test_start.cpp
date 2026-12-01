#include "vanguard/sim/start.h"

#include <gtest/gtest.h>

#include <sstream>

using namespace vanguard;
using namespace vanguard::sim;

namespace
{

Start sample()
{
	Start start;
	start.day = 3;
	start.seat = 2;
	start.purse[Res::Gold] = 20000;
	start.purse[Res::Wood] = 20;
	start.rules.sight = 5;
	start.rules.levels = {0, 1000, 2000, 3200};
	start.rules.hireCost[Res::Gold] = 2500;
	start.rules.hireArmy = 640;
	start.rules.hireMight = 1.0500000000000003;
	start.rules.hireGain = 0.025;
	start.rules.hireDaily = 1560;
	start.rules.hireToken = 45;
	start.rules.tavern = {640, 512};
	start.rules.guardGrowth = 10;
	start.rules.heroCap = 6;

	start.ground.size = {4, 3, 2};
	start.ground.step.assign(24, 100);
	start.ground.road.assign(24, 0);
	start.ground.seen.assign(24, 0);
	start.ground.step[start.ground.index({1, 0, 0})] = 0;
	start.ground.step[start.ground.index({2, 1, 0})] = 175;
	start.ground.step[start.ground.index({3, 2, 1})] = 125;
	start.ground.road[start.ground.index({0, 0, 0})] = 75;
	start.ground.road[start.ground.index({0, 1, 0})] = 50;
	start.ground.seen[start.ground.index({0, 0, 0})] = 1;
	start.ground.seen[start.ground.index({3, 2, 1})] = 1;

	PlaceSpec mine;
	mine.id = 12;
	mine.tile = {2, 2, 0};
	mine.kind = "mine";
	mine.seen = true;
	mine.guard = 900;
	mine.guardExperience = 140;
	mine.renewal = Renewal::Owned;
	mine.gift.daily[Res::Gold] = 1000;
	start.places.push_back(mine);

	PlaceSpec monster;
	monster.id = 30;
	monster.tile = {3, 0, 0};
	monster.kind = "monster";
	monster.zone = true;
	monster.guard = 4200;
	monster.guardExperience = 600;
	start.places.push_back(monster);

	PlaceSpec chest;
	chest.id = 31;
	chest.tile = {3, 1, 0};
	chest.kind = "chest";
	chest.gift.either = true;
	chest.gift.once[Res::Gold] = 1500;
	chest.gift.experience = 1000;
	start.places.push_back(chest);

	PlaceSpec dwelling;
	dwelling.id = 40;
	dwelling.tile = {0, 2, 1};
	dwelling.kind = "dwelling";
	dwelling.owner = Owner::Other;
	dwelling.renewal = Renewal::Weekly;
	Units units;
	units.available = 8;
	units.growth = 8;
	units.unitStrength = 250;
	units.unitCost[Res::Gold] = 200;
	units.unitCost[Res::Gems] = 1;
	dwelling.gift.units.push_back(units);
	dwelling.gift.might = 1.025;
	dwelling.gift.army = 300;
	start.places.push_back(dwelling);

	PlaceSpec mill;
	mill.id = 50;
	mill.tile = {2, 2, 0};
	mill.kind = "chest";
	mill.renewal = Renewal::Weekly;
	mill.gift.once[Res::Gold] = 750;
	mill.spent = true;
	start.places.push_back(mill);

	PlaceSpec stone;
	stone.id = 51;
	stone.tile = {1, 2, 0};
	stone.kind = "boost";
	stone.renewal = Renewal::PerHero;
	stone.gift.experience = 1000;
	stone.usedBy = {7, 9};
	start.places.push_back(stone);

	HeroSpec hero;
	hero.id = 7;
	hero.tile = {0, 0, 0};
	hero.army = 1800;
	hero.might = 1.2100000000000002;
	hero.gain = 0.03;
	hero.level = 2;
	hero.experience = 1100;
	hero.points = 900;
	hero.daily = 1630;
	start.heroes.push_back(hero);

	TownSpec town;
	town.id = 5;
	town.tile = {0, 1, 0};
	town.garrison = 300;
	town.builtToday = true;
	BuildingSpec hall;
	hall.id = 10;
	hall.name = "villageHall";
	hall.built = true;
	hall.daily[Res::Gold] = 500;
	town.buildings.push_back(hall);
	BuildingSpec lair;
	lair.id = 31;
	lair.name = "dwellingUpLvl1";
	lair.cost[Res::Gold] = 1000;
	lair.cost[Res::Ore] = 5;
	lair.replaces = 30;
	lair.level = 0;
	lair.growth = 14;
	lair.unitStrength = 80;
	lair.unitCost[Res::Gold] = 75;
	lair.fort = 50;
	lair.hordeLevel = 0;
	lair.hordeGrowth = 4;
	lair.needs = {30, 10};
	town.buildings.push_back(lair);
	town.waiting = {14, 0, 3};
	start.towns.push_back(town);

	return start;
}

Start through(const Start & start)
{
	std::stringstream stream;
	write(start, stream);
	return read(stream);
}

std::string written(const Start & start)
{
	std::ostringstream out;
	write(start, out);
	return out.str();
}

void replace(std::string & text, const std::string & from, const std::string & to)
{
	const size_t at = text.find(from);
	ASSERT_NE(at, std::string::npos);
	text.replace(at, from.size(), to);
}

}

TEST(Start, ComesBackTheSameFromItsText)
{
	const Start start = sample();
	EXPECT_EQ(through(start), start);
}

TEST(Start, AnEmptyStartComesBackTheSame)
{
	EXPECT_EQ(through(Start{}), Start{});
}

TEST(Start, WritesTheSameTextTwice)
{
	const Start start = sample();
	EXPECT_EQ(written(through(start)), written(start));
}

TEST(Start, ANameWithASpaceIsWrittenAsOneWord)
{
	Start start = sample();
	start.towns[0].buildings[0].name = "village hall";
	EXPECT_EQ(through(start).towns[0].buildings[0].name, "village_hall");
}

TEST(Start, RefusesAnotherVersion)
{
	std::string text = written(sample());
	replace(text, "vanguard-start 1", "vanguard-start 2");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, RefusesARowOfTheWrongWidth)
{
	std::string text = written(sample());
	replace(text, "terrain\n", "terrain\naa\n");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, RefusesATextWithNoEnd)
{
	std::string text = written(sample());
	replace(text, "end\n", "");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, RefusesAnUnknownLine)
{
	std::string text = written(sample());
	replace(text, "day 3", "dai 3");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, RefusesUnitsForAPlaceItHasNotRead)
{
	std::string text = written(sample());
	replace(text, "units 40 ", "units 41 ");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, RefusesUsedForAPlaceItHasNotRead)
{
	std::string text = written(sample());
	replace(text, "used 50 ", "used 52 ");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, RefusesAUsedLineThatNamesNoHero)
{
	std::string text = written(sample());
	replace(text, "used 51 7 9", "used 51 7 nine");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, ATextWithNoUsedLineLeavesEveryPlaceFresh)
{
	std::string text = written(sample());
	replace(text, "used 50 all\n", "");
	replace(text, "used 51 7 9\n", "");
	std::istringstream in(text);
	const Start start = read(in);
	for(const PlaceSpec & place : start.places)
	{
		EXPECT_FALSE(place.spent);
		EXPECT_TRUE(place.usedBy.empty());
	}
}

TEST(Start, RefusesAGroundThatDoesNotMatchItsSize)
{
	Start start = sample();
	start.ground.seen.pop_back();
	std::ostringstream out;
	EXPECT_THROW(write(start, out), BadStart);
}

TEST(Start, ATextWithNoTavernLineOffersTwoFullHires)
{
	std::string text = written(sample());
	size_t line = text.find("tavern");
	ASSERT_NE(line, std::string::npos);
	text.erase(line, text.find('\n', line) - line + 1);
	size_t token = text.find(" token 45");
	ASSERT_NE(token, std::string::npos);
	text.erase(token, 9);
	std::istringstream in(text);
	Start back = read(in);
	EXPECT_EQ(back.rules.hireToken, 0);
	EXPECT_EQ(back.rules.tavern, (std::vector<int64_t>{640, 640}));
}
