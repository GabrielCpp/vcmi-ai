#include "setup.h"

#include "vanguard/bred/breeder.h"
#include "vanguard/bred/campaigner.h"
#include "vanguard/bridge/stage.h"
#include "vanguard/chooser/chooser.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/beyond.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/land.h"
#include "vanguard/sim/legs.h"
#include "vanguard/sim/morning.h"
#include "vanguard/sim/sightings.h"
#include "vanguard/sim/start.h"
#include "vanguard/sim/worth.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

using vanguard::Owner;
using vanguard::Res;
using vanguard::Tile;
using namespace vanguard::sim;
#include "inspect.h"

namespace
{

class Sampler
{
public:
	Sampler(int size, int levels, int places, uint64_t seed)
		: size(size)
		, levels(levels)
		, places(places)
		, random(seed)
	{
	}

	Start make()
	{
		Start start;
		start.day = 1;
		start.purse[Res::Gold] = 10000;
		start.purse[Res::Wood] = 20;
		start.purse[Res::Ore] = 20;
		start.rules.sight = 5;
		start.rules.levels = {0, 1000, 2000, 3200, 4700, 6400, 8300, 10400, 12600, 15000, 17500, 20200};
		start.rules.hireCost[Res::Gold] = 2500;
		start.rules.hireArmy = 600;
		start.rules.hireMight = 1.0;
		start.rules.hireGain = 0.025;
		start.rules.hireDaily = 1500;
		start.rules.heroCap = 8;

		Ground & ground = start.ground;
		ground.size = {size, size, levels};
		size_t count = static_cast<size_t>(size) * size * levels;
		ground.step.assign(count, 100);
		ground.road.assign(count, 0);
		ground.seen.assign(count, 0);
		ground.sides.assign(count, EverySide);
		for(int z = 0; z < levels; ++z)
		{
			blobs(ground, z);
			roads(ground, z);
		}

		Tile home{size / 2, size / 2, 0};
		clear(ground, home, 3);
		occupied.insert(key(home));

		for(int z = 0; z < levels; ++z)
			for(int y = 0; y < size; ++y)
				for(int x = 0; x < size; ++x)
				{
					int dx = x - home.x;
					int dy = y - home.y;
					if(z == 0 && dx * dx + dy * dy <= 14 * 14)
						ground.seen[ground.index({x, y, z})] = 1;
				}

		start.towns.push_back(town(home));
		HeroSpec hero;
		hero.id = 1;
		hero.tile = home;
		hero.army = Army(640);
		hero.might = 1.0;
		hero.gain = 0.025;
		hero.level = 1;
		hero.points = 1500;
		hero.daily = 1500;
		start.heroes.push_back(hero);

		for(int i = 0; i < places; ++i)
		{
			Tile tile = free(ground);
			if(tile.x < 0)
				break;
			occupied.insert(key(tile));
			start.places.push_back(spot(start, i + 1, tile, home));
		}
		return start;
	}

private:
	int size;
	int levels;
	int places;
	std::mt19937_64 random;
	std::set<int64_t> occupied;

	int pick(int low, int high)
	{
		return static_cast<int>(random() % static_cast<uint64_t>(high - low + 1)) + low;
	}

	int64_t key(Tile tile) const
	{
		return (static_cast<int64_t>(tile.z) * size + tile.y) * size + tile.x;
	}

	void blobs(Ground & ground, int z)
	{
		int count = std::max(2, size / 6);
		for(int i = 0; i < count; ++i)
		{
			int cx = pick(0, size - 1);
			int cy = pick(0, size - 1);
			int radius = pick(1, 4);
			bool rough = pick(0, 2) == 0;
			for(int y = cy - radius; y <= cy + radius; ++y)
				for(int x = cx - radius; x <= cx + radius; ++x)
				{
					Tile at{x, y, z};
					if(!ground.holds(at) || (x - cx) * (x - cx) + (y - cy) * (y - cy) > radius * radius)
						continue;
					ground.step[ground.index(at)] = rough ? 150 : 0;
				}
		}
	}

	void roads(Ground & ground, int z)
	{
		int count = std::max(1, size / 24);
		for(int i = 0; i < count; ++i)
		{
			bool across = pick(0, 1) == 0;
			int line = pick(2, size - 3);
			for(int at = 0; at < size; ++at)
			{
				Tile tile = across ? Tile{at, line, z} : Tile{line, at, z};
				if(ground.step[ground.index(tile)] > 0)
					ground.road[ground.index(tile)] = 75;
			}
		}
	}

	void clear(Ground & ground, Tile at, int radius)
	{
		for(int y = at.y - radius; y <= at.y + radius; ++y)
			for(int x = at.x - radius; x <= at.x + radius; ++x)
			{
				Tile tile{x, y, at.z};
				if(ground.holds(tile))
					ground.step[ground.index(tile)] = 100;
			}
	}

	Tile free(const Ground & ground)
	{
		for(int attempt = 0; attempt < 200; ++attempt)
		{
			Tile tile{pick(0, size - 1), pick(0, size - 1), pick(0, levels - 1)};
			if(ground.step[ground.index(tile)] > 0 && !occupied.count(key(tile)))
				return tile;
		}
		return {-1, -1, -1};
	}

	TownSpec town(Tile tile)
	{
		TownSpec town;
		town.id = 1;
		town.tile = tile;
		auto add = [&](int id, const char * name, int64_t gold, int64_t wood, int64_t ore)
		{
			BuildingSpec spec;
			spec.id = id;
			spec.name = name;
			spec.cost[Res::Gold] = gold;
			spec.cost[Res::Wood] = wood;
			spec.cost[Res::Ore] = ore;
			town.buildings.push_back(spec);
			return static_cast<int>(town.buildings.size()) - 1;
		};
		auto dwell = [&](int index, int level, int growth, int64_t strength, int64_t gold)
		{
			BuildingSpec & spec = town.buildings[index];
			spec.level = level;
			spec.growth = growth;
			spec.unitStrength = strength;
			spec.unitCost[Res::Gold] = gold;
		};
		int hall = add(1, "town_hall", 2500, 0, 0);
		town.buildings[hall].daily[Res::Gold] = 500;
		town.buildings[hall].built = true;
		int fort = add(2, "fort", 5000, 20, 20);
		town.buildings[fort].fort = 50;
		int citadel = add(3, "citadel", 2500, 5, 5);
		town.buildings[citadel].needs = {2};
		town.buildings[citadel].fort = 100;
		int city = add(4, "city_hall", 5000, 0, 0);
		town.buildings[city].daily[Res::Gold] = 1000;
		town.buildings[city].replaces = 1;
		town.buildings[city].needs = {1, 2};
		int capitol = add(5, "capitol", 10000, 0, 0);
		town.buildings[capitol].daily[Res::Gold] = 2000;
		town.buildings[capitol].replaces = 4;
		town.buildings[capitol].needs = {4, 3};
		int d0 = add(10, "guardhouse", 500, 0, 0);
		dwell(d0, 0, 14, 60, 60);
		town.buildings[d0].built = true;
		int d0u = add(11, "guardhouse_up", 1000, 0, 0);
		dwell(d0u, 0, 14, 90, 80);
		town.buildings[d0u].replaces = 10;
		town.buildings[d0u].needs = {10};
		int d1 = add(12, "archers", 1000, 5, 0);
		dwell(d1, 1, 9, 130, 130);
		town.buildings[d1].needs = {10};
		int d1u = add(13, "archers_up", 1500, 0, 5);
		dwell(d1u, 1, 9, 190, 170);
		town.buildings[d1u].replaces = 12;
		town.buildings[d1u].needs = {12};
		int d2 = add(14, "griffins", 1000, 0, 5);
		dwell(d2, 2, 7, 260, 220);
		town.buildings[d2].needs = {12};
		int d3 = add(15, "barracks", 2000, 0, 10);
		dwell(d3, 3, 4, 560, 420);
		town.buildings[d3].needs = {14, 2};
		town.buildings[d3].hordeLevel = 3;
		town.buildings[d3].hordeGrowth = 0;
		int horde = add(16, "horde", 3000, 0, 0);
		town.buildings[horde].hordeLevel = 0;
		town.buildings[horde].hordeGrowth = 4;
		town.buildings[horde].needs = {11};
		add(17, "market", 500, 5, 0);
		town.waiting = {14, 0, 0, 0};
		return town;
	}

	PlaceSpec spot(const Start & start, int id, Tile tile, Tile home)
	{
		PlaceSpec place;
		place.id = id;
		place.tile = tile;
		place.seen = start.ground.seen[start.ground.index(tile)] != 0;
		int dx = tile.x - home.x;
		int dy = tile.y - home.y;
		double far = std::sqrt(static_cast<double>(dx * dx + dy * dy)) / size + (tile.z > 0 ? 0.5 : 0.0);
		auto guard = [&](double scale)
		{
			return static_cast<int64_t>((200 + pick(0, 600)) * (1.0 + far * 8.0) * scale);
		};
		int roll = pick(0, 99);
		if(roll < 28)
		{
			place.kind = "pile";
			if(pick(0, 1))
				place.gift.once[Res::Gold] = pick(1, 5) * 100;
			else
				place.gift.once[static_cast<Res>(pick(0, 5))] = pick(3, 8);
		}
		else if(roll < 40)
		{
			place.kind = "chest";
			place.gift.either = true;
			place.gift.once[Res::Gold] = 1500;
			place.gift.experience = 1000;
		}
		else if(roll < 52)
		{
			place.kind = "mine";
			place.renewal = Renewal::Owned;
			place.guard = guard(1.0);
			place.guardExperience = place.guard / 4;
			if(pick(0, 2) == 0)
				place.gift.daily[Res::Gold] = 1000;
			else
				place.gift.daily[static_cast<Res>(pick(0, 5))] = pick(1, 2);
			if(pick(0, 3) == 0)
				place.owner = Owner::Other;
		}
		else if(roll < 68)
		{
			place.kind = "monster";
			place.zone = true;
			place.guard = guard(1.5);
			place.guardExperience = place.guard / 3;
		}
		else if(roll < 78)
		{
			place.kind = "bank";
			place.guard = guard(2.0);
			place.guardExperience = place.guard / 4;
			place.gift.once[Res::Gold] = pick(10, 40) * 100;
			if(pick(0, 1))
				place.gift.army = Army(pick(1, 6) * 100);
		}
		else if(roll < 88)
		{
			place.kind = "dwelling";
			place.renewal = Renewal::Weekly;
			place.guard = pick(0, 1) ? guard(0.5) : 0;
			Units units;
			units.available = pick(2, 10);
			units.growth = pick(2, 8);
			units.unitStrength = pick(60, 400);
			units.unitCost[Res::Gold] = static_cast<int64_t>(units.unitStrength * 0.9);
			place.gift.units = {units};
		}
		else if(roll < 94)
		{
			place.kind = "hut";
			place.renewal = Renewal::PerHero;
			place.gift.experience = pick(2, 6) * 100;
		}
		else
		{
			place.kind = "windmill";
			place.renewal = Renewal::Weekly;
			place.gift.once[static_cast<Res>(pick(0, 5))] = pick(2, 6);
		}
		return place;
	}
};

}

int sampleCommand(const Args & args)
{
	int size = static_cast<int>(args.number("size", 72));
	int levels = static_cast<int>(args.number("levels", 1));
	int places = static_cast<int>(args.number("places", size * size / 8));
	uint64_t seed = static_cast<uint64_t>(args.number("seed", 1));
	Start start = Sampler(size, levels, places, seed).make();
	write(start, std::cout);
	return 0;
}

int describeCommand(const Args & args)
{
	if(args.words.empty())
		return 2;
	Start start = load(args.words[0]);
	const Ground & ground = start.ground;
	size_t seen = 0;
	for(uint8_t mark : ground.seen)
		seen += mark != 0 ? 1 : 0;
	std::printf("size %d x %d x %d, seen %.1f%%\n", ground.size.x, ground.size.y, ground.size.z, 100.0 * static_cast<double>(seen) / static_cast<double>(std::max<size_t>(1, ground.seen.size())));
	std::map<std::string, int> kinds;
	for(const PlaceSpec & place : start.places)
		++kinds[place.kind];
	std::printf("places %zu:", start.places.size());
	for(const auto & [kind, count] : kinds)
		std::printf(" %s %d", kind.c_str(), count);
	std::printf("\nheroes %zu\n", start.heroes.size());
	for(const TownSpec & town : start.towns)
	{
		int built = 0;
		for(const BuildingSpec & building : town.buildings)
			built += building.built ? 1 : 0;
		std::printf("town %d: %zu buildings, %d built\n", town.id, town.buildings.size(), built);
	}
	auto from = Clock::now();
	Atlas atlas(start);
	auto to = Clock::now();
	size_t ways = 0;
	for(Node n = 0; n < atlas.size(); ++n)
		ways += atlas.ways(n).size();
	std::printf("nodes %d, ways %zu, atlas %.1f ms\n", atlas.size(), ways, millis(from, to));
	return 0;
}

int playCommand(const Args & args)
{
	Setup setup(args);
	const Start & start = setup.start;
	uint64_t seed = setup.seed;
	int lastDay = setup.lastDay;
	int seeds = static_cast<int>(args.number("seeds", 1));
	auto atlasFrom = Clock::now();
	Atlas atlas(start);
	auto atlasTo = Clock::now();
	RatioOdds odds;
	Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
	ArmyWorth worth;
	Plan plan;

	std::printf("atlas %.1f ms, %d nodes\n", millis(atlasFrom, atlasTo), atlas.size());
	double total = 0.0;
	double elapsed = 0.0;
	for(int i = 0; i < seeds; ++i)
	{
		std::vector<DayRow> log;
		bool daily = args.has("daily") && i == 0;
		auto from = Clock::now();
		Position end = vanguard::sim::play(rules, first(atlas, seed + i), plan, lastDay, daily ? &log : nullptr);
		auto to = Clock::now();
		elapsed += millis(from, to);
		double value = worth.of(end);
		total += value;
		if(daily)
			table(log);
		std::printf("seed %llu worth %.0f\n", static_cast<unsigned long long>(seed + i), value);
	}
	std::printf("mean worth %.1f\n", total / seeds);
	std::printf("%.3f ms per month\n", elapsed / seeds);
	return 0;
}

int wayCommand(const Args & args)
{
	if(args.words.empty())
		return 2;
	Start start = load(args.words[0]);
	const int heroId = static_cast<int>(args.number("hero", 0));
	const int placeId = static_cast<int>(args.number("to", 0));
	Atlas atlas(start);
	Node at = NoNode;
	int daily = 0;
	for(size_t i = 0; i < start.heroes.size(); ++i)
		if(start.heroes[i].id == heroId)
		{
			at = atlas.campNode(static_cast<int>(i));
			daily = start.heroes[i].daily;
		}
	Node goal = NoNode;
	for(size_t i = 0; i < start.places.size(); ++i)
		if(start.places[i].id == placeId)
			goal = atlas.placeNode(static_cast<int>(i));
	if(at == NoNode || goal == NoNode)
	{
		std::printf("hero or place not found\n");
		return 1;
	}
	std::printf("hero %d walks %d a day\n", heroId, daily);
	int total = 0;
	while(at != goal)
	{
		const Node hop = atlas.next(at, goal);
		const Way * way = hop == NoNode ? nullptr : atlas.way(at, hop);
		if(!way)
		{
			std::printf("no way on\n");
			return 1;
		}
		const NodeInfo & info = atlas.node(hop);
		const PlaceSpec * place = atlas.place(hop);
		total += way->cost;
		std::printf("to %s %d at %d,%d,%d cost %d stops %d total %d\n", place ? place->kind.c_str() : "node", place ? place->id : hop, info.tile.x, info.tile.y, info.tile.z, way->cost, way->stopCount, total);
		at = hop;
	}
	return 0;
}

int strikesCommand(const Args & args)
{
	RatioOdds odds(args.real("sharpness", MeasuredSharpness), args.real("toll", MeasuredToll));
	for(const std::string & file : args.words)
	{
		Atlas atlas(load(file, args));
		Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
		const Position morning = first(atlas, 0);
		for(Node rival : atlas.rivals())
		{
			Position after = morning;
			for(Node other : atlas.rivals())
				if(other != rival)
					after.marks[other] |= Fallen;
			rules.dawn(after);
			if(after.clash.at != rival)
				continue;
			std::printf("day %d strike", atlas.start().day);
			spot(atlas, rival);
			std::printf(" ours %lld theirs %lld won %d", static_cast<long long>(after.clash.ours), static_cast<long long>(after.clash.theirs), after.clash.won ? 1 : 0);
			for(size_t c = 0; c < atlas.start().heroes.size() && c < after.captains.size(); ++c)
				if(morning.captains[c].alive && !after.captains[c].alive)
					std::printf(" hero %d", atlas.start().heroes[c].id);
			for(size_t s = 0; s < atlas.start().towns.size(); ++s)
				if(rules.holds(morning, static_cast<int>(s)) && !rules.holds(after, static_cast<int>(s)))
					std::printf(" town %d", atlas.start().towns[s].id);
			std::printf("\n");
		}
	}
	return 0;
}
