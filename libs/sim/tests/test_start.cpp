#include "vanguard/sim/position.h"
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
	start.rules.heads = {0, 45, 0, 120};
	start.rules.speeds = {0, 5, 0, 7};
	start.rules.hireStrides = {1500, 1500, 1560};
	start.rules.tavern = {Army(640), Army(512)};
	start.rules.guardGrowth = 10;
	start.rules.sale[Res::Wood] = 25;
	start.rules.sale[Res::Gems] = 50;
	start.rules.price[Res::Ore] = 4;
	start.rules.price[Res::Mercury] = 9;
	start.rules.heroCap = 6;
	start.rules.bookCost = 700;
	start.rules.portal = SpellCost{300, 250};
	start.rules.portalExpert = SpellCost{150, 150};
	start.rules.door = SpellCost{10, 250};
	start.rules.doorExpert = SpellCost{5, 120};
	start.rules.boats = 2;

	start.ground.size = {4, 3, 2};
	start.ground.step.assign(24, 100);
	start.ground.road.assign(24, 0);
	start.ground.seen.assign(24, 0);
	start.ground.sides.assign(24, EverySide);
	start.ground.sides[start.ground.index({2, 1, 0})] = static_cast<uint8_t>(EverySide & ~sideBit(0, -1));
	start.ground.step[start.ground.index({1, 0, 0})] = 0;
	start.ground.step[start.ground.index({2, 1, 0})] = 175;
	start.ground.step[start.ground.index({3, 2, 1})] = 125;
	start.ground.road[start.ground.index({0, 0, 0})] = 75;
	start.ground.road[start.ground.index({0, 1, 0})] = 50;
	start.ground.water.assign(24, 0);
	start.ground.water[start.ground.index({2, 1, 0})] = 1;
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
	dwelling.gift.army = Army(300);
	start.places.push_back(dwelling);

	PlaceSpec mill;
	mill.id = 50;
	mill.tile = {2, 2, 0};
	mill.kind = "chest";
	mill.renewal = Renewal::Weekly;
	mill.gift.once[Res::Gold] = 750;
	mill.spent = true;
	mill.offers = {Offer{"sword", 1200, 1.0750000000000002}, Offer{"ring", 300, 1.025}};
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
	hero.army = Army(1800);
	hero.might = 1.2100000000000002;
	hero.gain = 0.03;
	hero.level = 2;
	hero.experience = 1100;
	hero.points = 900;
	hero.daily = 1630;
	hero.strides = {1500, 1560, 1630};
	hero.mana = 14;
	hero.manaCap = 50;
	hero.manaDaily = 3;
	hero.book = true;
	hero.guildCap = 3;
	hero.machines = {"ballista"};
	hero.spells = {KnownSpell{"townPortal", 16, 2}, KnownSpell{"fly", 20, 1}};
	hero.castMight = 1.0750000000000002;
	hero.casts = true;
	start.heroes.push_back(hero);

	TownSpec town;
	town.id = 5;
	town.tile = {0, 1, 0};
	town.garrison = Army(300);
	town.builtToday = true;
	town.guild = 2;
	town.machines = {Machine{"ballista", 2500, 1357.5}, Machine{"ammoCart", 1000, 80.0}};
	town.spells = {GuildSpell{"magicArrow", 1, true, false}, GuildSpell{"townPortal", 3, false, true}};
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
	BuildingSpec guild;
	guild.id = 11;
	guild.name = "mageGuild3";
	guild.guild = 3;
	town.buildings.push_back(guild);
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

TEST(Start, AMarketRoundTrips)
{
	Start start = sample();
	EXPECT_EQ(written(start).find(" market"), std::string::npos);
	start.towns[0].buildings[0].market = true;
	EXPECT_NE(written(start).find(" market 1"), std::string::npos);
	EXPECT_EQ(through(start), start);
}

TEST(Start, AHireCountRoundTripsAndAStartWithoutItWritesNone)
{
	Start start = sample();
	EXPECT_EQ(written(start).find("hired"), std::string::npos);
	start.began = 1;
	start.hired = 4;
	EXPECT_EQ(through(start), start);
}

TEST(Start, ARivalryOtherThanTheDefaultRoundTrips)
{
	Start start = sample();
	EXPECT_EQ(written(start).find("rivalry"), std::string::npos);
	start.rules.rivalry = Rivalry{14, true, 0.05, 3000, 1500};
	EXPECT_NE(written(start).find("rivalry"), std::string::npos);
	EXPECT_EQ(through(start), start);
	EXPECT_EQ(through(start).rules.rivalry, start.rules.rivalry);
}

TEST(Start, AlignmentsFactionsAndGarrisonedHeroesRoundTripWithoutBreakingDefaults)
{
	Start start = sample();
	EXPECT_EQ(written(start).find("alignments"), std::string::npos);
	start.rules.alignments = {0, 4, 13};
	start.heroes[0].faction = 2;
	start.heroes[0].garrisoned = true;
	start.towns[0].faction = 2;
	EXPECT_NE(written(start).find("alignments 1:4 2:13"), std::string::npos);
	EXPECT_NE(written(start).find(" garrisoned 1"), std::string::npos);
	EXPECT_EQ(through(start), start);
}

TEST(Start, AnOlderTextKnowsNoManaNoBookAndNoGuild)
{
	std::string text = written(sample());
	const size_t mana = text.find(" mana ");
	ASSERT_NE(mana, std::string::npos);
	text.erase(mana, text.find(" strides", mana) - mana);
	replace(text, " guild 2\n", "\n");
	replace(text, " guild 3 needs", " needs");
	const size_t guild = text.find("spells 5 ");
	ASSERT_NE(guild, std::string::npos);
	text.erase(guild, text.find('\n', guild) + 1 - guild);
	replace(text, "bookcost 700\n", "");
	replace(text, "portal 300 250\n", "");
	replace(text, "portalexpert 150 150\n", "");
	replace(text, "door 10 250\n", "");
	replace(text, "doorexpert 5 120\n", "");
	replace(text, "boats 2\n", "");
	replace(text, "water 2 1 0\n", "");
	const size_t machines = text.find("machines 5 ");
	ASSERT_NE(machines, std::string::npos);
	text.erase(machines, text.find('\n', machines) + 1 - machines);
	const size_t offers = text.find("offers 50 ");
	ASSERT_NE(offers, std::string::npos);
	text.erase(offers, text.find('\n', offers) + 1 - offers);
	std::istringstream in(text);
	const Start start = read(in);
	EXPECT_EQ(start.heroes[0].manaCap, 0);
	EXPECT_FALSE(start.heroes[0].book);
	EXPECT_EQ(start.heroes[0].guildCap, 2);
	EXPECT_TRUE(start.heroes[0].spells.empty());
	EXPECT_EQ(start.heroes[0].strides, (std::vector<int>{1500, 1560, 1630}));
	EXPECT_EQ(start.towns[0].guild, 0);
	EXPECT_TRUE(start.towns[0].spells.empty());
	EXPECT_TRUE(start.towns[0].machines.empty());
	EXPECT_TRUE(start.heroes[0].machines.empty());
	EXPECT_TRUE(start.places[0].offers.empty());
	EXPECT_EQ(start.rules.bookCost, 500);
	EXPECT_EQ(start.rules.portal, (SpellCost{300, 300}));
	EXPECT_EQ(start.rules.portalExpert, (SpellCost{200, 200}));
	EXPECT_EQ(start.rules.door, (SpellCost{0, 300}));
	EXPECT_EQ(start.rules.doorExpert, (SpellCost{0, 200}));
	EXPECT_EQ(start.rules.boats, 0);
	EXPECT_TRUE(start.ground.water.empty());
	EXPECT_EQ(start.towns[0].buildings[2].guild, 0);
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
	replace(text, "vanguard-start " + std::to_string(StartVersion), "vanguard-start " + std::to_string(StartVersion + 1));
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

TEST(Start, ATextWithNoSideLineLeavesEveryTileOpen)
{
	std::string text = written(sample());
	replace(text, "vanguard-start " + std::to_string(StartVersion), "vanguard-start 2");
	replace(text, "side 2 1 0 253\n", "");
	std::istringstream in(text);
	const Start start = read(in);
	EXPECT_EQ(start.ground.sides, std::vector<uint8_t>(24, EverySide));
}

TEST(Start, RefusesASideOffTheMap)
{
	std::string text = written(sample());
	replace(text, "side 2 1 0 253\n", "side 9 1 0 253\n");
	std::istringstream in(text);
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, ATextWithNoSaleLineSellsNothing)
{
	std::string text = written(sample());
	replace(text, "sale wood:25,gems:50\n", "");
	std::istringstream in(text);
	EXPECT_EQ(read(in).rules.sale, Resources{});
}

TEST(Start, ATextWithNoPriceLineBuysNothing)
{
	std::string text = written(sample());
	replace(text, "price mercury:9,ore:4\n", "");
	std::istringstream in(text);
	EXPECT_EQ(read(in).rules.price, Resources{});
}

TEST(Start, RefusesAGroundThatDoesNotMatchItsSize)
{
	Start start = sample();
	start.ground.seen.pop_back();
	std::ostringstream out;
	EXPECT_THROW(write(start, out), BadStart);
}

std::string without(std::string text, const char * key)
{
	const size_t line = text.find(key);
	EXPECT_NE(line, std::string::npos);
	if(line != std::string::npos)
		text.erase(line, text.find('\n', line) - line + 1);
	return text;
}

TEST(Start, ATextWithNoHeadsLineKnowsNoCreatureWorth)
{
	std::istringstream in(without(written(sample()), "heads"));
	EXPECT_TRUE(read(in).rules.heads.empty());
}

TEST(Start, AnOlderTextKnowsNoSpeedAndNoStride)
{
	std::string text = without(written(sample()), "speeds");
	for(size_t at = text.find(" strides"); at != std::string::npos; at = text.find(" strides"))
		text.erase(at, text.find('\n', at) - at);
	std::istringstream in(text);
	const Start start = read(in);
	EXPECT_TRUE(start.rules.speeds.empty());
	EXPECT_TRUE(start.rules.hireStrides.empty());
	EXPECT_TRUE(start.heroes[0].strides.empty());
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
	EXPECT_EQ(back.rules.tavern, (std::vector<Army>{Army(640), Army(640)}));
}

namespace
{

Start kinded()
{
	Start start = sample();
	start.rules.tavern[0].troops[0].kind = 3;
	start.rules.tavern[0].troops[1] = Troop{4, 90};
	start.places[3].gift.units[0].kind = 14;
	start.places[3].gift.army.troops[0].kind = 14;
	start.heroes[0].army.troops[0].kind = 0;
	start.heroes[0].army.troops[1] = Troop{2, 700};
	start.towns[0].garrison.troops[0].kind = 1;
	start.towns[0].buildings.back().kind = 1;
	start.towns[0].buildings.back().lone = true;
	return start;
}

void replaceAll(std::string & text, const std::string & from, const std::string & to)
{
	for(size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
		text.replace(at, from.size(), to);
}

std::string heroArmy(const std::string & army)
{
	std::string text = written(sample());
	replace(text, "army -1:1800", "army " + army);
	return text;
}

}

TEST(Start, KindsComeBackTheSameFromTheirText)
{
	const Start start = kinded();
	EXPECT_EQ(through(start), start);
	EXPECT_NE(written(start).find("army 0:1800,2:700"), std::string::npos);
}

TEST(Start, AStartOfVersionOneReadsEveryArmyAsOneKind)
{
	std::string text = written(sample());
	replace(text, "vanguard-start " + std::to_string(StartVersion), "vanguard-start 1");
	replaceAll(text, " kind -1", "");
	replaceAll(text, " lone 0", "");
	replaceAll(text, "-1:", "");
	ASSERT_EQ(text.find(" kind "), std::string::npos);
	std::istringstream in(text);
	EXPECT_EQ(read(in), sample());
}

TEST(Start, RefusesAnArmyOfEightKinds)
{
	std::istringstream in(heroArmy("1:1,2:1,3:1,4:1,5:1,6:1,7:1,8:1"));
	EXPECT_THROW(read(in), BadStart);
}

TEST(Start, RefusesAnArmyThatIsNoNumber)
{
	std::istringstream in(heroArmy("many"));
	EXPECT_THROW(read(in), BadStart);
}

namespace
{

Position forces(std::initializer_list<int> armies)
{
	Position position;
	for(int army : armies)
	{
		Captain captain;
		captain.army = Army(army);
		position.captains.push_back(captain);
	}
	return position;
}

}

TEST(Position, TheStrongestLivingCaptainLeads)
{
	EXPECT_EQ(leader(forces({900, 100}), -1, LeaderKeep), 0);
}

TEST(Position, AGeneralWithinTheKeepStaysGeneral)
{
	EXPECT_EQ(leader(forces({900, 800}), 1, LeaderKeep), 1);
	EXPECT_EQ(leader(forces({900, 600}), 1, LeaderKeep), 0);
}

TEST(Position, AFallenGeneralGivesWayToTheStrongest)
{
	Position position = forces({900, 800, 100});
	position.captains[1].alive = false;
	EXPECT_EQ(leader(position, 1, LeaderKeep), 0);
	position.captains[0].alive = false;
	EXPECT_EQ(leader(position, 1, LeaderKeep), 2);
	position.captains[2].alive = false;
	EXPECT_EQ(leader(position, 1, LeaderKeep), -1);
}

TEST(Start, APlaceKeepsItsPlayerAndInsideMark)
{
	Start start = sample();
	ASSERT_FALSE(start.places.empty());
	start.places[0].player = 3;
	start.places[0].inside = true;
	const Start back = through(start);
	EXPECT_EQ(back.places[0].player, 3);
	EXPECT_TRUE(back.places[0].inside);
	EXPECT_EQ(back, start);
	EXPECT_EQ(through(sample()).places[0].player, -1);
	EXPECT_FALSE(through(sample()).places[0].inside);
}

TEST(Start, RoundTripsPortalLinksAndFogPins)
{
	Start start = sample();
	start.ground.portals.push_back(PortalLink{Tile{0, 0, 0}, Tile{3, 1, 0}, true, 100});
	start.fogPins.push_back(FogPin{Tile{2, 2, 0}, "town", 1});
	const Start back = through(start);
	EXPECT_EQ(back.ground.portals, start.ground.portals);
	EXPECT_EQ(back.fogPins, start.fogPins);
}
