#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/position.h"
#include "vanguard/sim/rulebook.h"

namespace vanguard::sim::fixture
{

inline AtlasOptions quiet()
{
	AtlasOptions options;
	options.lookoutGap = 1000;
	return options;
}

inline Start grass(int width, int height, int levels = 1)
{
	Start start;
	start.ground.size = {width, height, levels};
	size_t count = static_cast<size_t>(width) * height * levels;
	start.ground.step.assign(count, 100);
	start.ground.road.assign(count, 0);
	start.ground.seen.assign(count, 1);
	start.ground.sides.assign(count, EverySide);
	start.rules.sight = 5;
	start.rules.levels = {0, 1000, 2000, 3200};
	start.rules.hireDaily = 1500;
	start.rules.heroCap = 4;
	return start;
}

inline void fogFrom(Start & start, int x, int step = 0)
{
	const Tile & size = start.ground.size;
	for(int z = 0; z < size.z; ++z)
		for(int y = 0; y < size.y; ++y)
			for(int i = x; i < size.x; ++i)
			{
				size_t at = start.ground.index({i, y, z});
				start.ground.seen[at] = 0;
				start.ground.step[at] = step;
			}
}

inline Node lookoutAt(const Atlas & atlas, Tile tile)
{
	for(Node node = 0; node < atlas.size(); ++node)
		if(atlas.node(node).kind == NodeKind::Lookout && atlas.node(node).tile == tile)
			return node;
	return NoNode;
}

inline AtlasOptions gapped(int gap)
{
	AtlasOptions options;
	options.lookoutGap = gap;
	return options;
}

inline Node fogLookout(const Atlas & atlas)
{
	Node fog = NoNode;
	for(Node node = 0; node < atlas.size(); ++node)
		if(atlas.node(node).kind == NodeKind::Lookout && atlas.node(node).fog)
			fog = node;
	return fog;
}

inline void closeAbove(Start & start, int x, int y)
{
	uint8_t & sides = start.ground.sides[start.ground.index({x, y, 0})];
	for(int dx = -1; dx <= 1; ++dx)
		sides &= static_cast<uint8_t>(~sideBit(dx, -1));
}

inline int addPlace(Start & start, int x, int y, int z = 0)
{
	PlaceSpec place;
	place.id = static_cast<int>(start.places.size());
	place.tile = {x, y, z};
	place.kind = "place";
	place.seen = true;
	start.places.push_back(place);
	return static_cast<int>(start.places.size()) - 1;
}

inline int addRival(Start & start, int x, int y, int64_t strength, int reach, int age = 0)
{
	const int rival = addPlace(start, x, y);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = strength;
	start.places[rival].reach = reach;
	start.places[rival].age = age;
	return rival;
}

inline int addHero(Start & start, int x, int y, int z = 0)
{
	HeroSpec hero;
	hero.id = static_cast<int>(start.heroes.size());
	hero.tile = {x, y, z};
	hero.army = Army(1000);
	hero.points = 1500;
	hero.daily = 1500;
	start.heroes.push_back(hero);
	return static_cast<int>(start.heroes.size()) - 1;
}

inline void bless(Start & start, int hero, int mana, std::vector<KnownSpell> spells)
{
	start.heroes[hero].book = true;
	start.heroes[hero].mana = mana;
	start.heroes[hero].manaCap = mana;
	start.heroes[hero].spells = std::move(spells);
}

inline Start strait()
{
	Start start = grass(14, 3);
	start.ground.water.assign(42, 0);
	for(int y = 0; y < 3; ++y)
		start.ground.water[start.ground.index({5, y, 0})] = 1;
	return start;
}

inline Start corridor()
{
	Start start = grass(11, 2);
	for(int x = 0; x < 11; ++x)
		start.ground.step[start.ground.index({x, 0, 0})] = 0;
	start.ground.step[start.ground.index({5, 0, 0})] = 100;
	addHero(start, 0, 1);
	return start;
}

inline int addTown(Start & start, int x, int y)
{
	TownSpec town;
	town.id = static_cast<int>(start.towns.size());
	town.tile = {x, y, 0};
	start.towns.push_back(town);
	return static_cast<int>(start.towns.size()) - 1;
}

inline Start townStart()
{
	Start start = grass(12, 12);
	start.purse[Res::Gold] = 5000;
	start.rules.hireCost[Res::Gold] = 2500;
	start.rules.hireArmy = 300;
	start.rules.tavern = {Army(300), Army(300)};
	addTown(start, 6, 6);
	addHero(start, 0, 0);
	return start;
}

inline Start meetingStart()
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	start.towns[0].garrison = Army(3000);
	start.rules.hireToken = 40;
	addHero(start, 0, 11);
	start.heroes[1].army = Army(5000);
	start.heroes[1].points = 0;
	start.heroes[1].daily = 0;
	addHero(start, 10, 6);
	start.heroes[2].army = Army(100);
	int guard = addPlace(start, 11, 6);
	start.places[guard].guard = 1500;
	return start;
}

inline BuildingSpec building(int id, int64_t gold)
{
	BuildingSpec spec;
	spec.id = id;
	spec.name = "b" + std::to_string(id);
	spec.cost[Res::Gold] = gold;
	return spec;
}

inline Start choice()
{
	Start start = grass(10, 10);
	start.purse[Res::Gold] = 1000;
	start.rules.hireCost[Res::Gold] = 2500;
	TownSpec town;
	town.id = 7;
	town.tile = {5, 5, 0};
	BuildingSpec hall = building(1, 1000);
	hall.daily[Res::Gold] = 100;
	BuildingSpec lair = building(2, 400);
	lair.level = 0;
	lair.growth = 10;
	lair.unitStrength = 50;
	lair.unitCost[Res::Gold] = 60;
	town.buildings = {hall, lair};
	town.waiting = {0};
	start.towns.push_back(town);
	addHero(start, 0, 0);
	return start;
}

struct World
{
	Atlas atlas;
	FixedOdds odds;
	Rulebook rules;
	Position position;

	explicit World(Start start, AtlasOptions options = quiet(), uint64_t seed = 1)
		: atlas(std::move(start), options)
		, odds(1.0)
		, rules(atlas, odds)
		, position(first(atlas, seed))
	{
	}

	Node place(int index) const { return atlas.placeNode(index); }

	void travel(int captain, Node to)
	{
		ASSERT_TRUE(rules.go(position, captain, to, position.captains[captain].learn));
		for(int i = 0; i < 40 && position.captains[captain].to != NoNode && position.captains[captain].alive; ++i)
		{
			if(!rules.march(position, captain))
				rules.dawn(position);
		}
	}
};

}
