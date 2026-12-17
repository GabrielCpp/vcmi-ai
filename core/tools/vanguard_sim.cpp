#include "vanguard/sim/atlas.h"
#include "vanguard/sim/beyond.h"
#include "vanguard/sim/breeder.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/campaigner.h"
#include "vanguard/judgement.h"
#include "vanguard/sim/chooser.h"
#include "vanguard/sim/sightings.h"
#include "vanguard/sim/stage.h"
#include "vanguard/sim/legs.h"
#include "vanguard/sim/land.h"
#include "vanguard/sim/morning.h"
#include "vanguard/sim/start.h"
#include "vanguard/sim/worth.h"

#include "args.h"
#include "guards.h"
#include "replay.h"

#include <algorithm>
#include <functional>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <limits>
#include <cmath>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <sstream>
#include <string>

using vanguard::Owner;
using vanguard::Res;
using vanguard::Tile;
using namespace vanguard::sim;

namespace
{

using Clock = std::chrono::steady_clock;

double millis(Clock::time_point from, Clock::time_point to)
{
	return std::chrono::duration<double, std::milli>(to - from).count();
}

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

int sample(const Args & args)
{
	int size = static_cast<int>(args.number("size", 72));
	int levels = static_cast<int>(args.number("levels", 1));
	int places = static_cast<int>(args.number("places", size * size / 8));
	uint64_t seed = static_cast<uint64_t>(args.number("seed", 1));
	Start start = Sampler(size, levels, places, seed).make();
	write(start, std::cout);
	return 0;
}

int describe(const Args & args)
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

void table(const std::vector<DayRow> & log)
{
	std::printf("day   army income   gold lvl heroes taken known won lost  troops  builds   found    sold  fallen    host    lead\n");
	for(const DayRow & row : log)
		std::printf("%3d %7lld %6lld %6lld %3d %6d %5d %5d %3d %4d %7lld %7lld %7lld %7lld %7lld %7lld %7lld\n", row.day, static_cast<long long>(row.army), static_cast<long long>(row.income), static_cast<long long>(row.gold), row.level, row.heroes, row.taken, row.known, row.won, row.lost, static_cast<long long>(row.tally.troopGold), static_cast<long long>(row.tally.buildGold), static_cast<long long>(row.tally.foundGold), static_cast<long long>(row.tally.soldGold), static_cast<long long>(row.tally.fallen), static_cast<long long>(row.host), static_cast<long long>(row.lead));
}

struct Setup
{
	Start start;
	int lastDay;
	uint64_t seed;

	explicit Setup(const Args & args)
		: start(load(args.words.at(0), args))
		, lastDay(start.day + static_cast<int>(args.number("days", 28)) - 1)
		, seed(static_cast<uint64_t>(args.number("seed", 1)))
	{
	}
};

int play(const Args & args)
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

std::vector<uint64_t> seedsFrom(uint64_t from, int count)
{
	std::vector<uint64_t> seeds;
	for(int i = 0; i < count; ++i)
		seeds.push_back(from + static_cast<uint64_t>(i));
	return seeds;
}

void gains(const Atlas & atlas, const Position & from, const Position & end)
{
	std::map<std::string, std::array<int, 3>> byKind;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const PlaceSpec * place = atlas.place(node);
		if(!place)
			continue;
		const uint8_t gained = end.marks[node] & ~from.marks[node];
		std::array<int, 3> & counts = byKind[place->kind];
		counts[0] += gained & Taken ? 1 : 0;
		counts[1] += gained & Fallen ? 1 : 0;
		counts[2] += gained & Ours ? 1 : 0;
	}
	std::printf("gained by kind (taken, guard beaten, owned):");
	for(const auto & [kind, counts] : byKind)
		if(counts[0] + counts[1] + counts[2] > 0)
			std::printf(" %s %d/%d/%d", kind.c_str(), counts[0], counts[1], counts[2]);
	std::printf("\n");
}

void show(const Atlas & atlas, const Plan & plan)
{
	const Habits & habits = plan.habits;
	std::printf("habits: caution %.3f explore %.1f armyGold %.2f experienceGold %.2f reserve %lld heroes %d learn %d\n", habits.caution, habits.explore, habits.armyGold, habits.experienceGold, static_cast<long long>(habits.reserve), habits.heroes, habits.learn ? 1 : 0);
	std::printf("general: %d\n", plan.lead);
	for(size_t seat = 0; seat < plan.builds.size(); ++seat)
	{
		std::printf("seat %zu builds:", seat);
		for(int index : plan.builds[seat])
			std::printf(" %s", atlas.start().towns[seat].buildings[index].name.c_str());
		std::printf("\n");
	}
	for(size_t captain = 0; captain < plan.targets.size(); ++captain)
	{
		std::printf("captain %zu targets:", captain);
		for(const Target & target : plan.targets[captain])
		{
			const NodeInfo & info = atlas.node(target.node);
			const PlaceSpec * place = atlas.place(target.node);
			std::printf(" %s@%d,%d,%d%s", place ? place->kind.c_str() : info.kind == NodeKind::Seat ? "seat" : "lookout", info.tile.x, info.tile.y, info.tile.z, target.learn ? "+learn" : "");
		}
		std::printf("\n");
	}
}

std::unique_ptr<Breeder> breederNamed(const std::string & name)
{
	if(name == "evolution")
		return std::make_unique<Evolution>();
	if(name == "niches")
		return std::make_unique<Niches>();
	if(name == "neighbourhood")
		return std::make_unique<Neighbourhood>();
	if(name == "flow")
		return std::make_unique<Neighbourhood>(10, std::vector<Opening>{}, true);
	if(name == "sweep")
		return std::make_unique<Neighbourhood>(10, std::vector<Opening>{}, false, true);
	throw std::runtime_error("unknown breeder " + name);
}

std::unique_ptr<Reckoning> reckoningNamed(const std::string & name)
{
	if(name == "last")
		return std::make_unique<LastEvening>();
	if(name == "every")
		return std::make_unique<EveryEvening>();
	throw std::runtime_error("unknown reckoning " + name);
}

std::unique_ptr<Worth> worthNamed(const std::string & name, int days = Drill{}.ahead, int alone = Drill{}.ahead, double stretch = 5.0, double home = 1.0, bool fetching = false)
{
	if(name == "army")
		return std::make_unique<ArmyWorth>();
	if(name == "lead")
		return std::make_unique<LeadWorth>();
	if(name == "prospect")
		return std::make_unique<ProspectWorth>(days);
	if(name == "muster")
		return std::make_unique<MusterWorth>(days);
	if(name == "output")
		return std::make_unique<OutputWorth>(alone);
	if(name == "potential")
		return std::make_unique<PotentialWorth>(alone, PotentialWeeks, home, fetching);
	if(name == "tail")
		return std::make_unique<TailWorth>(std::make_shared<const OutputWorth>(alone), stretch, days);
	throw std::runtime_error("unknown worth " + name);
}

std::unique_ptr<Worth> priced(std::unique_ptr<Worth> inner, double price)
{
	if(price <= 0.0)
		return inner;
	return std::make_unique<RevealWorth>(std::shared_ptr<const Worth>(std::move(inner)), price);
}

std::vector<std::unique_ptr<Land>> landsOf(const Args & args, const Atlas & atlas, const Meeting & meeting)
{
	std::vector<std::unique_ptr<Land>> lands;
	const std::string beyond = args.text("beyond", "bare");
	if(beyond == "bare" || beyond == "truth")
		return lands;
	if(beyond != "likeness")
		throw std::runtime_error("unknown beyond " + beyond);
	const std::clock_t from = std::clock();
	Likeness likeness(static_cast<int>(args.number("reach", Likeness::WholeFog)), args.real("winding", 1.0));
	for(Start & land : likeness.lands(atlas.start(), static_cast<int>(args.number("lands", 3))))
	{
		if(args.has("save"))
		{
			std::ofstream out(args.text("save", "") + "-" + std::to_string(lands.size()) + ".txt");
			write(land, out);
		}
		lands.push_back(std::make_unique<Land>(std::move(land), atlas, meeting, args.real("boldness", MeasuredBoldness)));
	}
	const double spent = 1000.0 * static_cast<double>(std::clock() - from) / CLOCKS_PER_SEC;
	for(const std::unique_ptr<Land> & land : lands)
		std::printf("land: %zu places, %d nodes\n", land->atlas.start().places.size(), land->atlas.size());
	std::printf("%zu lands beyond %zu places and %d nodes in %.0f ms of processor time\n", lands.size(), atlas.start().places.size(), atlas.size(), spent);
	return lands;
}

Start joined(const Start & seen, const Start & whole, bool fogged = true)
{
	if(seen.ground.seen.size() != whole.ground.seen.size())
		throw std::runtime_error("the whole land has another size");
	Start start = seen;
	Ground & ground = start.ground;
	for(size_t i = 0; i < ground.seen.size(); ++i)
		if(ground.seen[i] == 0)
		{
			ground.step[i] = whole.ground.step[i];
			ground.road[i] = whole.ground.road[i];
		}
	std::set<int> held;
	for(const PlaceSpec & place : seen.places)
		held.insert(place.id);
	size_t added = 0;
	for(PlaceSpec place : whole.places)
	{
		if(held.count(place.id) > 0 || !ground.holds(place.tile) || ground.seen[ground.index(place.tile)] != 0)
			continue;
		place.seen = !fogged;
		start.places.push_back(std::move(place));
		++added;
	}
	std::printf("whole land: %zu places seen, %zu beyond of %zu\n", seen.places.size(), added, whole.places.size());
	return start;
}

void swaps(const Season & real, const Plan & bred)
{
	const Plan plain;
	auto swapped = [&](const char * part, const std::function<void(Plan &)> & change)
	{
		Plan plan = bred;
		change(plan);
		std::printf("  with the default %s: %.0f\n", part, real.score(plan));
	};
	swapped("caution", [&](Plan & plan) { plan.habits.caution = plain.habits.caution; });
	swapped("explore", [&](Plan & plan) { plan.habits.explore = plain.habits.explore; });
	swapped("armyGold", [&](Plan & plan) { plan.habits.armyGold = plain.habits.armyGold; });
	swapped("experienceGold", [&](Plan & plan) { plan.habits.experienceGold = plain.habits.experienceGold; });
	swapped("reserve", [&](Plan & plan) { plan.habits.reserve = plain.habits.reserve; });
	swapped("heroes", [&](Plan & plan) { plan.habits.heroes = plain.habits.heroes; });
	swapped("learn", [&](Plan & plan) { plan.habits.learn = plain.habits.learn; });
	swapped("habits", [&](Plan & plan) { plan.habits = plain.habits; });
	swapped("general", [&](Plan & plan) { plan.lead = plain.lead; });
	swapped("builds", [&](Plan & plan) { plan.builds = plain.builds; });
	swapped("targets", [&](Plan & plan) { plan.targets = plain.targets; });
}

int breed(const Args & args)
{
	Setup setup(args);
	uint64_t seed = setup.seed;
	int months = static_cast<int>(args.number("months", 4000));
	int seeds = static_cast<int>(args.number("seeds", 8));
	Atlas atlas(setup.start);
	RatioOdds odds;
	Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
	const std::unique_ptr<Worth> chosen = priced(worthNamed(args.text("worth", "army")), args.real("reveal", 0.0));
	const Worth & worth = *chosen;
	const std::unique_ptr<Reckoning> reckoning = reckoningNamed(args.text("reckon", "last"));
	Season season{rules, worth, *reckoning, first(atlas, seed), setup.lastDay, seedsFrom(seed, seeds), {}};
	Season fresh{rules, worth, *reckoning, season.first, season.lastDay, seedsFrom(seed + 1000, static_cast<int>(args.number("fresh", 16))), {}};
	std::vector<std::unique_ptr<Land>> lands = landsOf(args, atlas, odds);
	for(const std::unique_ptr<Land> & land : lands)
	{
		season.lands.push_back(land.get());
		fresh.lands.push_back(land.get());
	}
	std::unique_ptr<Land> whole;
	if(!args.text("whole", "").empty())
		whole = std::make_unique<Land>(joined(setup.start, load(args.text("whole", ""))), atlas, odds, args.real("boldness", MeasuredBoldness));
	if(args.text("beyond", "bare") == "truth")
	{
		if(!whole)
			throw std::runtime_error("--beyond truth needs --whole <start>");
		season.lands = {whole.get()};
		fresh.lands = {whole.get()};
	}

	auto from = Clock::now();
	Bred bred = breederNamed(args.text("breeder", "niches"))->breed(season, Plan{}, months, seed);
	auto to = Clock::now();
	double seconds = millis(from, to) / 1000.0;
	std::printf("bred on %d seeds: default %.0f, bred %.0f, %d changes kept, %d kinds\n", seeds, season.score(Plan{}), bred.worth, bred.kept, bred.kinds);
	std::printf("fresh %zu seeds: default %.0f, bred %.0f\n", fresh.seeds.size(), fresh.score(Plan{}), fresh.score(bred.plan));
	if(whole)
	{
		Season real{rules, worth, *reckoning, season.first, season.lastDay, fresh.seeds, {whole.get()}};
		std::printf("in the whole land on %zu seeds: default %.0f, bred %.0f\n", real.seeds.size(), real.score(Plan{}), real.score(bred.plan));
		if(args.has("swaps"))
			swaps(real, bred.plan);
	}
	std::printf("%d months in %.1f s, %.0f months per second\n", bred.months, seconds, bred.months / std::max(0.001, seconds));
	show(atlas, bred.plan);
	if(args.has("daily"))
	{
		std::vector<DayRow> log;
		season.seeds = {seed};
		season.end(bred.plan, seed);
		const Land * land = whole ? whole.get() : lands.empty() ? nullptr : lands[seed % lands.size()].get();
		Position position = land ? land->first : season.first;
		position.random = seed;
		const Position from = position;
		const Position end = vanguard::sim::play(land ? land->rulebook : rules, std::move(position), land ? land->named(bred.plan) : bred.plan, season.lastDay, &log);
		table(log);
		gains(land ? land->atlas : atlas, from, end);
	}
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

void spot(const Atlas & atlas, Node node);

int strikes(const Args & args)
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

Bred breedMorning(const Breeder & breeder, Season & season, const Plan & before, int months, uint64_t day, bool strongest);

std::string placeValue(const PlaceSpec & place)
{
	int64_t troops = place.gift.army.total();
	for(const Units & units : place.gift.units)
		troops += static_cast<int64_t>(units.available) * units.unitStrength;
	return place.kind + ":" + std::to_string(goldValue(place.gift.once)) + ":" + std::to_string(goldValue(place.gift.daily)) + ":" + std::to_string(troops) + ":" + std::to_string(place.guard);
}

void printPlans(const Outlook & outlook, const Start & start, const Atlas & atlas, const Position & position, const std::vector<uint8_t> & before, const std::vector<std::vector<bool>> & built, const std::vector<int> & firstKnown, int day)
{
	std::printf("Vanguard roll day %d: values holds %lld %lld\n", day, static_cast<long long>(outlook.morning.army), static_cast<long long>(outlook.morning.garrison));
	for(const DayRow & row : outlook.ahead)
		std::printf("Vanguard roll day %d: values ahead %d %lld %lld\n", day, row.day, static_cast<long long>(row.army), static_cast<long long>(row.garrison));
	for(size_t i = 0; i < outlook.promised.size() && i < outlook.promisedPlaces.size(); ++i)
		if(outlook.promised[i].kind != Pledge::Built && outlook.promised[i].kind != Pledge::Levy)
			std::printf("Vanguard roll day %d: values promise %d:%d:%s\n", day, outlook.promised[i].day, outlook.promised[i].id, placeValue(outlook.promisedPlaces[i]).c_str());
	for(const auto & [hero, ids] : outlook.legs)
	{
		std::printf("Vanguard roll day %d: plans legs %d:", day, hero);
		for(int id : ids)
			std::printf(" %d", id);
		std::printf("\n");
	}
	const std::pair<Pledge, const char *> pledges[] = {{Pledge::Fell, "fights"}, {Pledge::Owned, "owns"}, {Pledge::Taken, "takes"}, {Pledge::Built, "builds"}};
	for(const auto & [kind, word] : pledges)
	{
		std::printf("Vanguard roll day %d: plans %s", day, word);
		for(const Promise & promise : outlook.promised)
			if(promise.kind == kind)
				std::printf(" %d:%d:%d", promise.day, promise.id, promise.by);
		std::printf("\n");
	}
	for(size_t place = 0; place < start.places.size(); ++place)
	{
		const Node node = atlas.placeNode(static_cast<int>(place));
		const uint8_t fresh = position.marks[node] & ~before[node] & (Fallen | Ours | Taken);
		if(fresh)
		{
			std::printf("Vanguard roll day %d: hero -1 take %d at 0 arrived\n", day, start.places[place].id);
			std::printf("Vanguard roll day %d: values realised %d:%d:%d:%s\n", day, day, start.places[place].id, firstKnown[node], placeValue(start.places[place]).c_str());
		}
	}
	for(size_t seat = 0; seat < start.towns.size() && seat < position.seats.size() && seat < built.size(); ++seat)
		for(size_t b = 0; b < start.towns[seat].buildings.size() && b < position.seats[seat].built.size() && b < built[seat].size(); ++b)
			if(position.seats[seat].built[b] && !built[seat][b])
				std::printf("Vanguard roll day %d: town %d builds %d: 1\n", day, start.towns[seat].id, start.towns[seat].buildings[b].id);
}

int roll(const Args & args)
{
	Setup setup(args);
	uint64_t seed = setup.seed;
	int months = static_cast<int>(args.number("months", 3000));
	int seeds = static_cast<int>(args.number("seeds", 8));
	int every = std::max(1, static_cast<int>(args.number("every", 1)));
	int ahead = static_cast<int>(args.number("ahead", 0));
	if(!args.text("whole", "").empty())
		setup.start = joined(setup.start, load(args.text("whole", "")), !args.has("lifted"));
	Atlas atlas(setup.start);
	RatioOdds odds;
	Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
	const std::shared_ptr<const Worth> chosen = priced(worthNamed(args.text("worth", "army"), static_cast<int>(args.number("prospect", Drill{}.ahead)), Drill{}.ahead, 5.0, args.real("home", 1.0), args.has("alone-dwellings")), args.real("reveal", 0.0));
	const Worth & worth = *chosen;
	const std::shared_ptr<const Reckoning> reckoning = reckoningNamed(args.text("reckon", "last"));
	const std::shared_ptr<const Breeder> breeder = breederNamed(args.text("breeder", "niches"));
	Position position = first(atlas, seed);
	Stage stage(rules, position);
	Drill drill;
	drill.months = months;
	drill.seeds = seeds;
	drill.lands = static_cast<int>(args.number("lands", 3));
	drill.boldness = args.real("boldness", MeasuredBoldness);
	drill.strongestLeads = args.text("general", "strongest") == "strongest";
	drill.buyAll = args.has("buy-all");
	drill.itinerary = args.has("itinerary");
	drill.objective = args.has("objective");
	if(args.has("turn-ms"))
		drill.time = std::chrono::milliseconds(static_cast<int64_t>(args.number("turn-ms", 6000)));
	if(args.has("rolling"))
		drill.ahead = ahead > 0 ? ahead : drill.ahead;
	else
	{
		drill.ahead = ahead;
		drill.judged = setup.lastDay;
	}
	std::shared_ptr<const Beyond> beyond = std::make_shared<Bare>();
	if(args.text("beyond", "bare") == "likeness")
		beyond = std::make_shared<Likeness>(static_cast<int>(args.number("reach", Likeness::WholeFog)), args.real("winding", 1.0));
	Campaigner planner([&] { return morning(rules, position, true); }, breeder, std::make_shared<RatioOdds>(), drill, beyond, chosen, reckoning);
	if(args.text("beyond", "bare") == "truth")
		for(size_t place = 0; place < setup.start.places.size(); ++place)
			position.marks[atlas.placeNode(static_cast<int>(place))] |= Known;
	const bool fogged = args.text("beyond", "bare") != "truth";
	Plan plan;
	std::vector<DayRow> log;
	std::vector<double> forecasts;
	std::vector<int> towns;
	std::vector<int> firstKnown(static_cast<size_t>(atlas.size()), -1);
	while(true)
	{
		int day = position.day;
		const int horizon = ahead > 0 ? day + ahead : setup.lastDay;
		const std::vector<uint8_t> before = position.marks;
		std::vector<std::vector<bool>> built;
		for(const Seat & seat : position.seats)
			built.push_back(std::vector<bool>(seat.built.begin(), seat.built.end()));
		if(fogged)
		{
			const vanguard::TurnReport turn = planner.takeTurn(stage);
			stage.endDay();
			for(const Ruling & ruling : planner.outlook().rulings)
				std::printf("Vanguard roll day %d: objective %s %s %d at %d,%d,%d by hero %d opened day %d due day %d\n", day, name(ruling.verdict), name(ruling.objective.kind), ruling.objective.id, ruling.objective.tile.x, ruling.objective.tile.y, ruling.objective.tile.z, ruling.objective.hero, ruling.objective.opened, ruling.objective.due);
			forecasts.push_back(planner.bred().worth);
			if(args.has("plans"))
			{
				for(Node node = 0; node < atlas.size(); ++node)
					if(firstKnown[node] < 0 && (before[node] & Known))
					{
						firstKnown[node] = day;
						if(const PlaceSpec * place = atlas.place(node))
							std::printf("Vanguard roll day %d: values seen %d:%s\n", day, place->id, placeValue(*place).c_str());
					}
				printPlans(planner.outlook(), setup.start, atlas, position, before, built, firstKnown, day);
			}
			if(args.has("takes"))
			{
				int fell = 0;
				for(Node node = 0; node < atlas.size(); ++node)
					fell += (position.marks[node] & Fallen) && !(before[node] & Fallen) ? 1 : 0;
				int64_t waiting = 0;
				int64_t townIncome = 0;
				for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
				{
					if(!rules.holds(position, seat))
						continue;
					for(int count : position.seats[seat].waiting)
						waiting += count;
					for(size_t b = 0; b < setup.start.towns[seat].buildings.size(); ++b)
						if(position.seats[seat].built[b])
							townIncome += setup.start.towns[seat].buildings[b].daily[Res::Gold];
				}
				int mines = 0;
				for(size_t place = 0; place < setup.start.places.size(); ++place)
					mines += setup.start.places[place].kind == "mine" && (position.marks[atlas.placeNode(static_cast<int>(place))] & Ours) ? 1 : 0;
				std::printf("day %d rounds %zu fell %d unseen %d waiting %lld mines %d towninc %lld\n", day, turn.roundEnds.size(), fell, stage.unseenFights(), static_cast<long long>(waiting), mines, static_cast<long long>(townIncome));
			}
		}
		else if((day - setup.start.day) % every == 0)
		{
			Season season{rules, worth, *reckoning, position, horizon, seedsFrom(static_cast<uint64_t>(day) * 1000, seeds), {}};
			Bred bred = breeder->breed(season, plan, months, seed + static_cast<uint64_t>(day));
			plan = bred.plan;
			forecasts.push_back(bred.worth);
		}
		else
			forecasts.push_back(forecasts.back());
		if(!fogged)
			position = oneDay(rules, std::move(position), plan, horizon);
		log.push_back(dayRow(position));
		int held = 0;
		for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
			held += rules.holds(position, seat) ? 1 : 0;
		for(size_t place = 0; place < setup.start.places.size(); ++place)
			held += setup.start.places[place].kind == "town" && (position.marks[atlas.placeNode(static_cast<int>(place))] & Ours) ? 1 : 0;
		towns.push_back(held);
		std::printf("day %d built", position.day);
		for(size_t seat = 0; seat < setup.start.towns.size() && seat < position.seats.size(); ++seat)
			for(size_t b = 0; b < setup.start.towns[seat].buildings.size() && b < position.seats[seat].built.size(); ++b)
				if(position.seats[seat].built[b] && (seat >= built.size() || b >= built[seat].size() || !built[seat][b]))
					std::printf(" %d", setup.start.towns[seat].buildings[b].id);
		std::printf(" | purse");
		for(int64_t amount : position.purse.amount)
			std::printf(" %lld", static_cast<long long>(amount));
		std::printf("\n");
		if(args.has("takes"))
		{
			int lookouts = 0;
			std::printf("day %d takes", position.day);
			for(Node node = 0; node < atlas.size(); ++node)
			{
				if((position.marks[node] & Taken) == 0 || (before[node] & Taken) != 0)
					continue;
				if(!atlas.place(node))
				{
					++lookouts;
					continue;
				}
				spot(atlas, node);
				if((before[node] & Known) == 0)
					std::printf("*");
			}
			if(args.has("reveals"))
			{
				std::printf(" | reveals");
				for(Node node = 0; node < atlas.size(); ++node)
					if((position.marks[node] & Known) != 0 && (before[node] & Known) == 0)
						spot(atlas, node);
			}
			std::printf(" | fell");
			for(Node node = 0; node < atlas.size(); ++node)
				if((position.marks[node] & Fallen) && !(before[node] & Fallen))
				{
					spot(atlas, node);
					std::printf("=%lld", static_cast<long long>(rules.guardAt(position, node)));
				}
			std::printf(" | lookouts %d | heroes at", lookouts);
			for(const Captain & hero : position.captains)
				if(hero.alive)
					spot(atlas, hero.at);
			std::printf("\n");
		}
		if(position.day >= setup.lastDay)
			break;
		rules.dawn(position);
	}
	table(log);
	std::printf("forecast by day:");
	for(double forecast : forecasts)
		std::printf(" %.0f", forecast);
	std::printf("\ntowns by day:");
	for(int held : towns)
		std::printf(" %d", held);
	std::printf("\nrolled worth %.0f\n", worth.of(rules, position));
	return 0;
}

void tally(const Start & start, int general)
{
	for(const HeroSpec & hero : start.heroes)
		std::printf(" %s%d:%lld", hero.id == general ? "*" : "", hero.id, static_cast<long long>(hero.army.total()));
	for(const TownSpec & town : start.towns)
		std::printf(" town:%lld", static_cast<long long>(town.garrison.total()));
	std::printf("\n");
}

void leads(const Season & season, Plan plan, const Start & start)
{
	std::printf("  by general:");
	for(int lead = -1; lead < static_cast<int>(start.heroes.size()); ++lead)
	{
		plan.lead = lead;
		std::printf(" %d=%.0f", lead < 0 ? vanguard::NoObject : start.heroes[lead].id, season.score(plan));
	}
	std::printf("\n");
}

void spot(const Atlas & atlas, Node node)
{
	if(node == NoNode)
	{
		std::printf(" nowhere");
		return;
	}
	const NodeInfo & info = atlas.node(node);
	const PlaceSpec * place = atlas.place(node);
	const char * kind = place ? place->kind.c_str() : info.kind == NodeKind::Seat ? "seat" : info.kind == NodeKind::Lookout ? "lookout" : "camp";
	std::printf(" %s@%d,%d", kind, info.tile.x, info.tile.y);
}

std::vector<Opening> openingsAsked(const Atlas & atlas, const std::string & text)
{
	std::vector<Opening> asked;
	std::stringstream list(text);
	std::string item;
	while(std::getline(list, item, ';'))
	{
		int hero = 0;
		int x = 0;
		int y = 0;
		if(std::sscanf(item.c_str(), "%d:%d,%d", &hero, &x, &y) != 3)
			throw std::runtime_error("weigh wants hero:x,y, got " + item);
		const std::vector<HeroSpec> & heroes = atlas.start().heroes;
		const auto found = std::find_if(heroes.begin(), heroes.end(), [&](const HeroSpec & each) { return each.id == hero; });
		if(found == heroes.end())
			throw std::runtime_error("no hero " + std::to_string(hero));
		Node goal = NoNode;
		for(Node node = 0; node < atlas.size() && goal == NoNode; ++node)
			if(atlas.node(node).tile.x == x && atlas.node(node).tile.y == y)
				goal = node;
		if(goal == NoNode)
			throw std::runtime_error("no place at " + item);
		asked.push_back(Opening{static_cast<int>(found - heroes.begin()), goal});
	}
	return asked;
}

void heroLines(const char * label, const Atlas & atlas, const Plan & plan, const std::vector<Order> & given, const Position & evening)
{
	const Start & start = atlas.start();
	for(size_t i = 0; i < start.heroes.size(); ++i)
	{
		std::printf("  %shero %d at %d,%d targets %zu legs:", label, start.heroes[i].id, start.heroes[i].tile.x, start.heroes[i].tile.y, i < plan.targets.size() ? plan.targets[i].size() : size_t{0});
		for(const Order & order : given)
		{
			if(const Leg * leg = std::get_if<Leg>(&order); leg && leg->captain == static_cast<int>(i))
				spot(atlas, leg->to);
			if(const Venture * venture = std::get_if<Venture>(&order); venture && venture->captain == static_cast<int>(i))
				std::printf(" edge@%d,%d", venture->to.x, venture->to.y);
			if(const Carry * carry = std::get_if<Carry>(&order); carry && carry->captain == static_cast<int>(i))
				std::printf(" carry");
		}
		std::printf(" | evening at");
		spot(atlas, evening.captains[i].at);
		std::printf(" aim");
		spot(atlas, evening.captains[i].aim);
		std::printf(" host %lld\n", static_cast<long long>(evening.captains[i].army.total()));
	}
}

void aheadLine(const char * label, const Rulebook & rules, const Position & position, const Plan & plan, int lastDay, bool trace)
{
	const Start & start = rules.atlas().start();
	std::printf("  %sahead:", label);
	std::vector<uint8_t> marks = position.marks;
	std::vector<int64_t> learned;
	for(const Captain & hero : position.captains)
		learned.push_back(hero.experience);
	const Position end = vanguard::sim::play(rules, position, plan, lastDay, [&](const Position & at)
	{
		for(size_t i = 0; i < at.marks.size() && i < start.places.size(); ++i)
			if((at.marks[i] & Fallen) && !(marks[i] & Fallen))
			{
				std::string by;
				for(size_t c = 0; c < at.captains.size() && c < learned.size(); ++c)
					if(at.captains[c].experience > learned[c])
						by += (by.empty() ? "#" : "+") + std::to_string(c);
				std::printf(" d%d:%s@%d,%d%s", at.day, start.places[i].kind.c_str(), start.places[i].tile.x, start.places[i].tile.y, by.c_str());
			}
		for(size_t i = 0; i < at.marks.size() && i < start.places.size(); ++i)
			if((at.marks[i] & Ours) && !(marks[i] & Ours) && start.places[i].kind == "town")
				std::printf(" d%d:TOWN@%d,%d", at.day, start.places[i].tile.x, start.places[i].tile.y);
		for(size_t i = 0; i < at.marks.size() && i < start.places.size(); ++i)
		{
			const std::string & kind = start.places[i].kind;
			if(((at.marks[i] & Ours) && !(marks[i] & Ours)) || ((at.marks[i] & Taken) && !(marks[i] & Taken)))
				if(kind == "mine" || kind == "dwelling")
					std::printf(" d%d:%s@%d,%d", at.day, kind == "mine" ? "MINE" : "DWELLING", start.places[i].tile.x, start.places[i].tile.y);
		}
		marks = at.marks;
		learned.clear();
		for(const Captain & hero : at.captains)
			learned.push_back(hero.experience);
		if(!trace)
			return;
		std::printf("\n    d%d gold %lld income %lld lead %.0f hosts", at.day, static_cast<long long>(at.purse[Res::Gold]), static_cast<long long>(at.income[Res::Gold]), LeadWorth().of(at));
		for(const Captain & hero : at.captains)
			std::printf(" %lld*%.2f", static_cast<long long>(hero.alive ? hero.army.total() : -1), hero.might);
		std::printf(" towns");
		for(const Seat & seat : at.seats)
			std::printf(" %lld", static_cast<long long>(seat.garrison.total()));
		std::printf(" |");
	});
	std::printf(" | day %d won %d lost %d lead %.0f revealed %d\n", end.day, end.won, end.lost, LeadWorth().of(end), revealed(rules.atlas(), end));
}

void orders(const Rulebook & rules, const Season & season, const Plan & plan, bool trace)
{
	const Atlas & atlas = rules.atlas();
	const Start & start = atlas.start();
	Position position = season.first;
	position.random = season.seeds.front();
	const std::vector<Order> given = today(rules, position, plan, season.lastDay);
	const Position evening = oneDay(rules, position, plan, season.lastDay);
	const Habits & habits = plan.habits;
	std::printf("  habits caution %.2f explore %.1f army %.2f experience %.2f heroes %d learn %d dwell %d\n", habits.caution, habits.explore, habits.armyGold, habits.experienceGold, habits.heroes, habits.learn ? 1 : 0, habits.dwell ? 1 : 0);
	std::printf("  flow hold %d shares", plan.hold);
	for(int share : plan.shares)
		std::printf(" %d", share);
	std::printf(" meets");
	for(const Meet & meeting : plan.meets)
		std::printf(" d%d:%d>%d", meeting.day, meeting.giver, meeting.taker);
	std::printf("\n");
	heroLines("", atlas, plan, given, evening);
	std::printf("  evening revealed %d\n", revealed(atlas, evening));
	for(size_t i = 0; i < start.heroes.size() && i < evening.captains.size(); ++i)
		std::printf("  hero %d evening exposed %d\n", start.heroes[i].id, rules.exposed(evening, evening.captains[i]) ? 1 : 0);
	for(size_t seat = 0; seat < start.towns.size(); ++seat)
	{
		const TownSpec & town = start.towns[seat];
		std::printf("  town %d reserve %lld goals:", town.id, static_cast<long long>(plan.habits.reserve));
		for(size_t i = 0; seat < plan.builds.size() && i < plan.builds[seat].size(); ++i)
			if(const int goal = plan.builds[seat][i]; goal >= 0 && goal < static_cast<int>(town.buildings.size()) && !position.seats[seat].built[goal])
				std::printf(" %d", town.buildings[goal].id);
		std::printf(" | raises:");
		for(const Order & order : given)
			if(const Raise * raise = std::get_if<Raise>(&order); raise && raise->seat == static_cast<int>(seat))
				std::printf(" %d", town.buildings[raise->building].id);
		std::printf(" | levies:");
		for(const Order & order : given)
			if(const Levy * levy = std::get_if<Levy>(&order); levy && levy->seat == static_cast<int>(seat))
				std::printf(" %d*%d", levy->level, levy->count);
		std::printf(" | refits:");
		for(const Order & order : given)
			if(const Refit * refit = std::get_if<Refit>(&order); refit && refit->seat == static_cast<int>(seat))
				std::printf(" %d", refit->kind);
		std::printf(" | gold %lld to %lld | garrison %lld to %lld\n", static_cast<long long>(position.purse[Res::Gold]), static_cast<long long>(evening.purse[Res::Gold]), static_cast<long long>(position.seats[seat].garrison.total()), static_cast<long long>(evening.seats[seat].garrison.total()));
	}
	aheadLine("", rules, position, plan, season.lastDay, trace);
	if(season.lands.empty())
		return;
	const Land & land = *season.lands.front();
	Position there = land.first;
	there.random = season.seeds.front();
	const Plan named = land.named(plan);
	const Position landEvening = oneDay(land.rulebook, there, named, season.lastDay);
	heroLines("in the land ", land.atlas, named, today(land.rulebook, there, named, season.lastDay), landEvening);
	std::printf("  in the land evening revealed %d\n", revealed(land.atlas, landEvening));
	aheadLine("in the land ", land.rulebook, there, named, season.lastDay, trace);
}

std::vector<std::string> goalWords(const Atlas & atlas, const Plan & plan)
{
	const Start & start = atlas.start();
	std::vector<std::string> words;
	char text[96];
	for(size_t c = 0; c < plan.targets.size(); ++c)
		for(const Target & target : plan.targets[c])
		{
			const NodeInfo & info = atlas.node(target.node);
			const PlaceSpec * place = atlas.place(target.node);
			const char * kind = place ? place->kind.c_str() : info.kind == NodeKind::Seat ? "seat" : info.kind == NodeKind::Lookout ? "lookout" : "camp";
			std::snprintf(text, sizeof(text), "h%zu:%s@%d,%d", c, kind, info.tile.x, info.tile.y);
			words.emplace_back(text);
		}
	for(size_t seat = 0; seat < plan.builds.size() && seat < start.towns.size(); ++seat)
		for(int building : plan.builds[seat])
			if(building >= 0 && building < static_cast<int>(start.towns[seat].buildings.size()))
				words.push_back("t" + std::to_string(seat) + ":" + start.towns[seat].buildings[building].name);
	return words;
}

void ranks(const Season & season, const Bred & bred, size_t shown)
{
	const Atlas & atlas = season.rulebook.atlas();
	const Start & start = atlas.start();
	std::vector<std::string> above;
	for(size_t r = 0; r < bred.ranked.size() && r < shown; ++r)
	{
		const Rank & rank = bred.ranked[r];
		const Plan & plan = rank.plan;
		const Position end = season.end(plan, season.seeds.front());
		const DayRow row = dayRow(end);
		std::printf("rank %zu worth %.0f", r + 1, rank.worth);
		if(r > 0)
			std::printf(" (%.0f below #%zu)", bred.ranked[r - 1].worth - rank.worth, r);
		std::printf(" | heroes %d lead %d reserve %lld book %d forge %d dwell %d troopsFirst %d\n", plan.habits.heroes, plan.lead, static_cast<long long>(plan.habits.reserve), plan.habits.book ? 1 : 0, plan.habits.forge ? 1 : 0, plan.habits.dwell ? 1 : 0, plan.habits.troopsFirst ? 1 : 0);
		std::printf("  day %d army %lld garrison %lld income %lld gold %lld level %d heroes %d taken %d won %d lost %d troopGold %lld buildGold %lld hireGold %lld soldGold %lld\n", row.day, static_cast<long long>(row.army), static_cast<long long>(row.garrison), static_cast<long long>(row.income), static_cast<long long>(row.gold), row.level, row.heroes, row.taken, row.won, row.lost, static_cast<long long>(row.tally.troopGold), static_cast<long long>(row.tally.buildGold), static_cast<long long>(row.tally.hireGold), static_cast<long long>(row.tally.soldGold));
		for(size_t c = 0; c < plan.targets.size(); ++c)
		{
			if(plan.targets[c].empty())
				continue;
			if(c < start.heroes.size())
				std::printf("  hero %d:", start.heroes[c].id);
			else
				std::printf("  hired %zu:", c);
			for(const Target & target : plan.targets[c])
				spot(atlas, target.node);
			std::printf("\n");
		}
		for(size_t seat = 0; seat < plan.builds.size() && seat < start.towns.size(); ++seat)
		{
			if(plan.builds[seat].empty())
				continue;
			std::printf("  town %d builds:", start.towns[seat].id);
			for(int building : plan.builds[seat])
				if(building >= 0 && building < static_cast<int>(start.towns[seat].buildings.size()))
					std::printf(" %s", start.towns[seat].buildings[building].name.c_str());
			std::printf("\n");
		}
		Position morning = season.first;
		morning.random = season.seeds.front();
		std::printf("  today:");
		for(const Order & order : today(season.rulebook, morning, plan, season.lastDay))
		{
			if(const Leg * leg = std::get_if<Leg>(&order))
			{
				if(leg->captain < static_cast<int>(start.heroes.size()))
					std::printf(" %d->", start.heroes[leg->captain].id);
				else
					std::printf(" hired%d->", leg->captain);
				spot(atlas, leg->to);
			}
			else if(const Raise * raise = std::get_if<Raise>(&order))
				std::printf(" build:%s", start.towns[raise->seat].buildings[raise->building].name.c_str());
			else if(const Call * call = std::get_if<Call>(&order))
				std::printf(" hire@town%d", start.towns[call->seat].id);
			else if(const Levy * levy = std::get_if<Levy>(&order))
				std::printf(" recruit:L%d*%d", levy->level, levy->count);
			else if(const Sell * sell = std::get_if<Sell>(&order))
				std::printf(" sell:%d*%lld", static_cast<int>(sell->resource), static_cast<long long>(sell->amount));
			else if(const Buy * buy = std::get_if<Buy>(&order))
				std::printf(" buy:%d*%lld", static_cast<int>(buy->resource), static_cast<long long>(buy->amount));
			else if(std::holds_alternative<Study>(order))
				std::printf(" spellbook");
			else if(std::holds_alternative<Forge>(order))
				std::printf(" machine");
			else if(std::holds_alternative<Shop>(order))
				std::printf(" artifact");
			else if(std::holds_alternative<Carry>(order))
				std::printf(" carry");
			else if(const Refit * refit = std::get_if<Refit>(&order))
				std::printf(" upgrade@town%d", start.towns[refit->seat].id);
			else if(const Venture * venture = std::get_if<Venture>(&order))
				std::printf(" h%d->edge@%d,%d", venture->captain, venture->to.x, venture->to.y);
			else if(const Cast * cast = std::get_if<Cast>(&order))
				std::printf(" h%d:cast:%s", cast->captain, cast->spell.c_str());
		}
		std::printf("\n");
		const std::vector<std::string> words = goalWords(atlas, plan);
		if(r > 0)
		{
			std::printf("  against #%zu:", r);
			for(const std::string & word : words)
				if(std::find(above.begin(), above.end(), word) == above.end())
					std::printf(" +%s", word.c_str());
			for(const std::string & word : above)
				if(std::find(words.begin(), words.end(), word) == words.end())
					std::printf(" -%s", word.c_str());
			std::printf("\n");
		}
		above = words;
	}
}

Plan forced(const Args & args, const Atlas & atlas, Plan plan)
{
	const Start & start = atlas.start();
	std::vector<int> goals;
	std::istringstream raised(args.text("raise", ""));
	for(std::string word; std::getline(raised, word, ',');)
		for(size_t i = 0; !start.towns.empty() && i < start.towns.front().buildings.size(); ++i)
			if(start.towns.front().buildings[i].id == std::stoi(word))
				goals.push_back(static_cast<int>(i));
	if(!goals.empty())
	{
		if(plan.builds.empty())
			plan.builds.resize(1);
		plan.builds.front().insert(plan.builds.front().begin(), goals.begin(), goals.end());
	}
	if(!args.has("force"))
		return plan;
	int captain = plan.lead;
	for(size_t i = 0; captain < 0 && i < start.heroes.size(); ++i)
		if(start.heroes[i].id == args.number("hero", start.heroes.front().id))
			captain = static_cast<int>(i);
	if(captain < 0)
		return plan;
	if(static_cast<int>(plan.targets.size()) <= captain)
		plan.targets.resize(captain + 1);
	std::vector<Target> front;
	std::istringstream list(args.text("force", ""));
	for(std::string word; std::getline(list, word, ',');)
		for(size_t i = 0; i < start.places.size(); ++i)
			if(start.places[i].id == std::stoi(word))
				front.push_back(Target{atlas.placeNode(static_cast<int>(i)), false});
	plan.targets[captain].insert(plan.targets[captain].begin(), front.begin(), front.end());
	return plan;
}

const char * missedBecause(const Rulebook & rules, const Position & end, size_t captain, int place)
{
	if(captain >= end.captains.size())
		return "unhired";
	const Captain & hero = end.captains[captain];
	if(!hero.alive)
		return "dead";
	if(hero.army.total() <= 100)
		return "stripped";
	if(rules.atlas().far(hero.at, rules.atlas().placeNode(place)) < 0)
		return "nopath";
	return "refused";
}

void fidelityLine(const Rulebook & rules, const Season & season, const Plan & plan, int day)
{
	const Start & start = rules.atlas().start();
	Position position = season.first;
	position.random = season.seeds.front();
	const Position at = vanguard::sim::play(rules, position, plan, day, [](const Position &) {});
	const DayRow row = dayRow(at);
	int towns = 0;
	int dwellings = 0;
	for(int seat = 0; seat < static_cast<int>(start.towns.size()); ++seat)
		if(rules.holds(at, seat))
			++towns;
	for(size_t place = 0; place < start.places.size(); ++place)
		if(place < at.marks.size() && (at.marks[place] & Ours))
		{
			if(start.places[place].kind == "town")
				++towns;
			if(start.places[place].kind == "dwelling")
				++dwellings;
		}
	int level = 0;
	for(const Captain & hero : at.captains)
		level = std::max(level, hero.level);
	std::printf("  legs fidelity day %d income %lld towns %d dwellings %d won %d level %d heroes %lld garrison %lld gold %lld\n", row.day, static_cast<long long>(row.income), towns, dwellings, row.won, level, static_cast<long long>(row.host), static_cast<long long>(row.garrison), static_cast<long long>(row.gold));
}

void refusedLines(const Rulebook & rules, const Season & season, const Legs & legs, const Position & end)
{
	const Start & start = rules.atlas().start();
	std::vector<std::pair<size_t, size_t>> missed;
	for(size_t captain = 0; captain < legs.places.size(); ++captain)
		for(size_t i = 0; i < legs.places[captain].size(); ++i)
		{
			const int place = legs.places[captain][i];
			if(start.places[place].guard > 0 && !(static_cast<size_t>(place) < end.marks.size() && (end.marks[place] & (Taken | Fallen | Ours))))
				missed.emplace_back(captain, i);
		}
	Position position = season.first;
	position.random = season.seeds.front();
	vanguard::sim::play(rules, position, legs.plan, season.lastDay, [&](const Position & evening) {
		int64_t heroes = 0;
		for(const Captain & hero : evening.captains)
			if(hero.alive)
				heroes += hero.army.total();
		for(const auto & [captain, i] : missed)
		{
			if(legs.days[captain][i] != evening.day)
				continue;
			const int place = legs.places[captain][i];
			const Node node = rules.atlas().placeNode(place);
			const int64_t theirs = rules.guardAt(evening, node);
			const int64_t ours = captain < evening.captains.size() && evening.captains[captain].alive ? static_cast<int64_t>(evening.captains[captain].force()) : 0;
			std::printf("  legs refused day %d hero %zu %s@%d,%d ours %lld heroes %lld guard %lld chance %.2f loss %.2f\n", evening.day, captain, start.places[place].kind.c_str(), start.places[place].tile.x, start.places[place].tile.y, static_cast<long long>(ours), static_cast<long long>(heroes), static_cast<long long>(theirs), rules.meeting().chance(ours, theirs), rules.meeting().loss(ours, theirs));
		}
	});
}

void dayLines(const Rulebook & rules, const Season & season, const Plan & plan, int lastDay)
{
	const Start & start = rules.atlas().start();
	Position position = season.first;
	position.random = season.seeds.front();
	vanguard::sim::play(rules, position, plan, std::min(lastDay, season.lastDay), [&](const Position & evening) {
		int64_t experience = 0;
		std::string walked;
		for(const Captain & hero : evening.captains)
		{
			experience += hero.experience;
			const Tile & tile = rules.atlas().node(hero.at).tile;
			walked += " " + std::to_string(hero.alive ? hero.daily - hero.points : 0) + "@" + std::to_string(tile.x) + "," + std::to_string(tile.y) + "/" + std::to_string(hero.army.total());
		}
		int hall = 0;
		if(!start.towns.empty() && !evening.seats.empty())
			for(size_t i = 0; i < start.towns.front().buildings.size() && i < evening.seats.front().built.size(); ++i)
				if(evening.seats.front().built[i] && start.towns.front().buildings[i].id >= 10 && start.towns.front().buildings[i].id <= 13)
					hall = std::max(hall, start.towns.front().buildings[i].id - 9);
		if(!start.towns.empty() && !evening.seats.empty())
			for(size_t i = 0; i < start.towns.front().buildings.size() && i < evening.seats.front().built.size(); ++i)
				if(evening.seats.front().built[i])
					walked = " " + std::to_string(start.towns.front().buildings[i].id) + walked;
		int towns = 0;
		for(int seat = 0; seat < static_cast<int>(evening.seats.size()); ++seat)
			towns += rules.holds(evening, seat) ? 1 : 0;
		for(size_t place = 0; place < start.places.size() && place < evening.marks.size(); ++place)
			towns += start.places[place].kind == "town" && (evening.marks[place] & Ours) ? 1 : 0;
		std::printf("  legs day %d income %lld gold %lld found %lld sold %lld built %lld troops %lld hired %lld experience %lld hall %d towns %d walked%s\n", evening.day, static_cast<long long>(evening.income[Res::Gold]), static_cast<long long>(evening.purse[Res::Gold]), static_cast<long long>(evening.tally.foundGold), static_cast<long long>(evening.tally.soldGold), static_cast<long long>(evening.tally.buildGold), static_cast<long long>(evening.tally.troopGold), static_cast<long long>(evening.tally.hireGold), static_cast<long long>(experience), hall, towns, walked.c_str());
	});
}

void followed(const Args & args, const Rulebook & rules, const Season & season, const Plan & bred)
{
	const Atlas & atlas = rules.atlas();
	const Start & start = atlas.start();
	std::ifstream file(args.text("legs", ""));
	const Legs legs = routed(atlas, file);
	std::printf("  legs unmatched %zu:", legs.unmatched.size());
	for(const std::string & stop : legs.unmatched)
		std::printf(" %s", stop.c_str());
	std::printf("\n");
	Season sighted = season;
	for(const std::vector<int> & places : legs.places)
		for(int place : places)
			sighted.first.marks[atlas.placeNode(place)] |= Known;
	Position position = sighted.first;
	position.random = sighted.seeds.front();
	const Position end = vanguard::sim::play(rules, position, legs.plan, sighted.lastDay, [](const Position &) {});
	int listed = 0;
	int reached = 0;
	for(size_t captain = 0; captain < legs.places.size(); ++captain)
	{
		std::printf("  legs hero %zu missed:", captain);
		for(int place : legs.places[captain])
		{
			++listed;
			if(static_cast<size_t>(place) < end.marks.size() && (end.marks[place] & (Taken | Fallen | Ours)))
				++reached;
			else if(start.places[place].guard > 0)
				std::printf(" %s@%d,%d:%s", start.places[place].kind.c_str(), start.places[place].tile.x, start.places[place].tile.y, missedBecause(rules, end, captain, place));
			else
				std::printf(" %s@%d,%d", start.places[place].kind.c_str(), start.places[place].tile.x, start.places[place].tile.y);
		}
		std::printf("\n");
	}
	std::printf("  legs reached %d of %d listed, %zu unmatched\n", reached, listed, legs.unmatched.size());
	refusedLines(rules, sighted, legs, end);
	dayLines(rules, sighted, legs.plan, 28);
	std::printf("  legs %.0f against bred %.0f\n", sighted.score(legs.plan), season.score(bred));
	fidelityLine(rules, sighted, legs.plan, static_cast<int>(args.number("fidelity", 14)));
	fidelityLine(rules, season, bred, static_cast<int>(args.number("fidelity", 14)));
	orders(rules, sighted, legs.plan, args.has("trace"));
}

void landsLine(const Season & season, const Plan & plan)
{
	double won = 0.0;
	double lost = 0.0;
	double killed = 0.0;
	for(uint64_t seed : season.seeds)
	{
		const Land * land = season.landOf(seed);
		Position position = land ? land->first : season.first;
		position.random = seed;
		const Rulebook & rules = land ? land->rulebook : season.rulebook;
		const size_t places = rules.atlas().start().places.size();
		const int won0 = position.won;
		const int lost0 = position.lost;
		std::vector<uint8_t> marks = position.marks;
		double fell = 0.0;
		const Evening note = [&](const Position & evening)
		{
			for(size_t i = 0; i < places; ++i)
			{
				const Node node = rules.atlas().placeNode(static_cast<int>(i));
				const std::string & kind = rules.atlas().start().places[i].kind;
				if((evening.marks[node] & Fallen) && !(marks[node] & Fallen) && kind != "rival" && kind != "town")
					fell += static_cast<double>(rules.guardAt(evening, node));
			}
			marks = evening.marks;
		};
		const Position end = vanguard::sim::play(rules, std::move(position), land ? land->named(plan) : plan, season.lastDay, note);
		won += end.won - won0;
		lost += end.lost - lost0;
		killed += fell;
	}
	const double count = std::max<size_t>(1, season.seeds.size());
	std::printf("  lands won %.2f lost %.2f killed %.0f\n", won / count, lost / count, killed / count);
}

void chosen(const Args & args, const RatioOdds & odds)
{
	for(const std::string & file : args.words)
	{
		Atlas atlas(load(file, args));
		Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
		const Start & start = atlas.start();
		Position position = first(atlas, 0);
		position.random = static_cast<uint64_t>(start.day) * 1000;
		Bearing bearing;
		bearing.horizon = static_cast<int>(args.number("horizon", 0));
		bearing.dayFloor = args.real("dayFloor", bearing.dayFloor);
		bearing.couriers = args.has("couriers");
		bearing.collectorShare = args.real("collectorShare", bearing.collectorShare);
		if(args.has("scorer"))
		{
			std::ifstream in(args.text("scorer", ""));
			bearing.scorer = parseScorer(std::string(std::istreambuf_iterator<char>(in), {}));
		}
		const Plan plan = choose(rules, position, -1, bearing);
		const int lastDay = start.day + static_cast<int>(args.number("ahead", 14));
		const std::vector<Order> given = today(rules, position, plan, lastDay);
		const Position evening = oneDay(rules, position, plan, lastDay);
		std::printf("%s day %d\n", file.c_str(), start.day);
		heroLines("", atlas, plan, given, evening);
		std::printf("trade");
		for(const Order & order : given)
		{
			if(const Sell * sale = std::get_if<Sell>(&order))
				std::printf(" sell %d x%lld", static_cast<int>(sale->resource), static_cast<long long>(sale->amount));
			else if(const Raise * raise = std::get_if<Raise>(&order))
				std::printf(" raise %d:%s", raise->seat, atlas.start().towns[raise->seat].buildings[raise->building].name.c_str());
		}
		std::printf("\n");
		int roaming = 0;
		int couriers = 0;
		int lookouts = 0;
		int holdings = 0;
		for(size_t i = 0; i < position.captains.size(); ++i)
		{
			bool walks = false;
			bool carries = false;
			for(const Order & order : given)
			{
				if(const Carry * carry = std::get_if<Carry>(&order); carry && carry->captain == static_cast<int>(i))
				{
					++couriers;
					carries = true;
				}
				const Leg * leg = std::get_if<Leg>(&order);
				if(!leg || leg->captain != static_cast<int>(i))
					continue;
				walks = true;
				if(atlas.node(leg->to).kind == NodeKind::Lookout)
					++lookouts;
				const PlaceSpec * place = atlas.place(leg->to);
				const int seat = atlas.seatAt(leg->to);
				if((place && place->renewal == Renewal::Owned)
					|| (place && place->kind == "dwelling" && !(position.marks[leg->to] & Ours))
					|| (seat >= 0 && !rules.holds(position, seat)))
					++holdings;
			}
			roaming += walks && !carries ? 1 : 0;
		}
		std::printf("heroes %d couriers %d lookouts %d holdings %d\n", roaming, couriers, lookouts, holdings);
	}
}

Bred breedMorning(const Breeder & breeder, Season & season, const Plan & before, int months, uint64_t day, bool strongest)
{
	if(strongest)
		season.lead = leader(season.first, before.lead, LeaderKeep);
	Bred bred = breeder.breed(season, before, months, day);
	if(season.lead >= 0)
		bred.plan.lead = season.lead;
	return bred;
}

void rivalScores(const Season & season, const Plan & plan, int lastDay)
{
	Season far = season;
	far.lastDay = lastDay;
	std::printf(" | to %d", lastDay);
	for(uint64_t seed : far.seeds)
		std::printf(" %.0f", far.month(plan, seed));
}

void rivals(const Args & args, Season & season, const Breeder & breeder, const Plan & before, int months)
{
	const Start & start = season.rulebook.atlas().start();
	const int day = season.first.day;
	std::istringstream list(args.text("rivals", ""));
	for(std::string word; std::getline(list, word, ',');)
	{
		const Bred bred = breedMorning(breeder, season, before, months, std::stoull(word), args.text("general", "bred") == "strongest");
		Position position = season.first;
		position.random = season.seeds.front();
		std::vector<bool> had(position.seats.empty() ? 0 : position.seats.front().built.size());
		for(size_t b = 0; b < had.size(); ++b)
			had[b] = position.seats.front().built[b];
		std::vector<int> today;
		int capitol = 0;
		const Position end = vanguard::sim::play(season.rulebook, position, bred.plan, 28, [&](const Position & evening) {
			if(evening.seats.empty() || start.towns.empty())
				return;
			for(size_t b = 0; b < had.size() && b < evening.seats.front().built.size(); ++b)
				if(evening.seats.front().built[b] && !had[b])
				{
					had[b] = true;
					const int id = start.towns.front().buildings[b].id;
					if(evening.day == day)
						today.push_back(id);
					if(id == 13 && capitol == 0)
						capitol = evening.day;
				}
		});
		const DayRow row = dayRow(end);
		std::printf("rival %s day %d worth %.0f today", word.c_str(), day, bred.worth);
		for(int id : today)
			std::printf(" %d", id);
		std::printf(" capitol %d income28 %lld host28 %lld", capitol, static_cast<long long>(row.income), static_cast<long long>(row.host));
		for(int span : {0, 21, 28})
			rivalScores(season, bred.plan, span == 0 ? season.lastDay : day + span);
		std::printf("\n");
		if(capitol != 0 || !args.has("raise"))
			continue;
		const Plan raised = forced(args, season.rulebook.atlas(), bred.plan);
		const std::vector<std::pair<const char *, std::function<void(Habits &)>>> nudges = {
			{"none", [](Habits &) {}},
			{"armyGold0.5", [](Habits & h) { h.armyGold = 0.5; }},
			{"armyGold0.3", [](Habits & h) { h.armyGold = 0.3; }},
			{"armyGold0", [](Habits & h) { h.armyGold = 0.0; }},
			{"reserve0", [](Habits & h) { h.reserve = 0; }},
			{"nodwell", [](Habits & h) { h.dwell = false; }},
			{"troopsLast", [](Habits & h) { h.troopsFirst = false; }},
		};
		for(const auto & [name, nudge] : nudges)
		{
			Plan edited = raised;
			nudge(edited.habits);
			if(std::string(name) != "none" && edited.habits == raised.habits)
				continue;
			std::printf("raised %s nudge %s", word.c_str(), name);
			rivalScores(season, edited, season.lastDay);
			std::printf("\n");
		}
	}
}

void hireSplit(const Args & args, Season & season, const std::vector<std::unique_ptr<Land>> & lands, const Plan & before, const Bred & bred, int months)
{
	const int day = season.first.day;
	const auto heroesTonight = [&](const Plan & plan) { return ahead(season.rulebook, season.first, plan, day, {1}).front().heroes; };
	const int now = dayRow(season.first).heroes;
	const bool hires = heroesTonight(bred.plan) > now;
	Plan with = bred.plan;
	for(int s = 0; !hires && s < static_cast<int>(season.first.seats.size()); ++s)
		if(season.rulebook.holds(season.first, s))
		{
			with.hires.push_back(Hiring{day, s});
			break;
		}
	const double withWorth = season.score(with);
	season.first.hiredToday = true;
	for(const std::unique_ptr<Land> & land : lands)
		land->first.hiredToday = true;
	const Bred without = breedMorning(*breederNamed(args.text("breeder", "niches")), season, before, months, static_cast<uint64_t>(args.number("seed", day)), args.text("general", "bred") == "strongest");
	const double withoutWorth = season.score(without.plan);
	const int withoutHires = heroesTonight(without.plan) - now;
	season.first.hiredToday = false;
	for(const std::unique_ptr<Land> & land : lands)
		land->first.hiredToday = false;
	std::printf("hiresplit day %d bred %.0f bred-hires %d with-hires %d without-hires %d with %.0f without %.0f gap %.0f\n", day, bred.worth, hires ? 1 : 0, heroesTonight(with) - now, withoutHires, withWorth, withoutWorth, withWorth - withoutWorth);
}

struct Playout
{
	int64_t lead15 = 0;
	int64_t lead21 = 0;
	int capitol = 0;
	int won = 0;
	int64_t income = 0;
};

Playout playout(const Season & season, const Position & from, const Plan & plan)
{
	const Start & start = season.rulebook.atlas().start();
	Position position = from;
	position.random = season.seeds.front();
	Playout out;
	const Position end = vanguard::sim::play(season.rulebook, position, plan, 21, [&](const Position & evening) {
		const DayRow row = dayRow(evening);
		if(evening.day == 15)
			out.lead15 = row.lead;
		if(out.capitol == 0 && !start.towns.empty() && !evening.seats.empty())
			for(size_t b = 0; b < evening.seats.front().built.size(); ++b)
				if(evening.seats.front().built[b] && start.towns.front().buildings[b].id == 13)
					out.capitol = evening.day;
	});
	const DayRow row = dayRow(end);
	out.lead21 = row.lead;
	out.won = row.won;
	out.income = row.income;
	return out;
}

void buyAll(Season & season, const std::vector<std::unique_ptr<Land>> & lands, const Bred & bred)
{
	const auto bought = [&](Position & position, const Rulebook & rules) {
		int64_t spent = 0;
		for(int s = 0; s < static_cast<int>(position.seats.size()); ++s)
			spent += rules.recruit(position, s, 0);
		return spent;
	};
	const auto terms = [&](const Plan & plan) {
		double worth = 0, army = 0, income = 0, gold = 0, fallen = 0;
		for(uint64_t seed : season.seeds)
		{
			const Month month = season.played(plan, seed);
			const Land * land = season.landOf(seed);
			const DayRow row = dayRow(month.end);
			worth += month.worth;
			army += static_cast<double>(row.army + row.garrison);
			income += static_cast<double>(row.income);
			gold += static_cast<double>(row.gold);
			fallen += MusterWorth::fallen(land ? land->rulebook : season.rulebook, month.end);
		}
		const double n = static_cast<double>(std::max<size_t>(1, season.seeds.size()));
		std::printf(" worth %.0f army %.0f income %.0f gold %.0f fallen %.0f", worth / n, army / n, income / n, gold / n, fallen / n);
	};
	const Position kept = season.first;
	std::vector<Position> keptLands;
	for(const std::unique_ptr<Land> & land : lands)
		keptLands.push_back(land->first);
	const int64_t before = dayRow(season.first).gold;
	std::printf("buyall day %d bred", season.first.day);
	terms(bred.plan);
	const Playout a = playout(season, season.first, bred.plan);
	std::printf(" lead15 %lld lead21 %lld capitol %d won %d income21 %lld\n", static_cast<long long>(a.lead15), static_cast<long long>(a.lead21), a.capitol, a.won, static_cast<long long>(a.income));
	const DayRow pre = dayRow(season.first);
	bought(season.first, season.rulebook);
	for(const std::unique_ptr<Land> & land : lands)
		bought(land->first, land->rulebook);
	const DayRow post = dayRow(season.first);
	std::printf("buyall day %d forced spent %lld garrison +%lld", season.first.day, static_cast<long long>(before - post.gold), static_cast<long long>(post.garrison + post.army - pre.garrison - pre.army));
	terms(bred.plan);
	const Playout b = playout(season, season.first, bred.plan);
	std::printf(" lead15 %lld lead21 %lld capitol %d won %d income21 %lld\n", static_cast<long long>(b.lead15), static_cast<long long>(b.lead21), b.capitol, b.won, static_cast<long long>(b.income));
	season.first = kept;
	for(size_t i = 0; i < lands.size(); ++i)
		lands[i]->first = keptLands[i];
}

void carryScore(const Season & season, const Bred & bred, int span, bool carryTrace)
{
	const Atlas & atlas = season.rulebook.atlas();
	const Plan raw = itinerary(season.rulebook, season.first, bred.plan, season.lastDay, span);
	const Plan carried = settle(lift(raw, atlas), atlas);
	const Plan lifted = settle(lift(bred.plan, atlas), atlas);
	std::printf("carryscore morning %d", season.first.day);
	for(const Plan * plan : {&bred.plan, &carried, &lifted, &raw})
	{
		std::printf(plan == &bred.plan ? " winner" : (plan == &carried ? " itinerary" : (plan == &lifted ? " lifted" : " raw")));
		for(uint64_t seed : season.seeds)
			std::printf(" %.0f", season.month(*plan, seed));
		std::printf(" mean %.0f", season.score(*plan));
	}
	std::printf("\n");
	if(carryTrace)
		for(const Plan * plan : {&bred.plan, &raw})
		{
			Position position = season.first;
			position.random = season.seeds.front();
			const auto name = [&](Node node) { return node < 0 ? -1 : (atlas.node(node).kind == NodeKind::Place ? atlas.place(node)->id : -static_cast<int>(atlas.node(node).kind) - 1 - 10 * node); };
			while(position.day <= season.lastDay)
			{
				const std::vector<Order> given = today(season.rulebook, position, *plan, season.lastDay);
				const Position evening = oneDay(season.rulebook, position, *plan, season.lastDay);
				for(size_t c = 0; c < evening.captains.size(); ++c)
				{
					std::printf("carrytrace morning %d %s day %d captain %zu from %d to %d aim %d army %lld moves %d legs", season.first.day, plan == &bred.plan ? "winner" : "raw", position.day, c, name(position.captains[c].at), name(evening.captains[c].at), name(evening.captains[c].aim), static_cast<long long>(evening.captains[c].army.total()), evening.captains[c].points);
					for(const Order & order : given)
						if(const auto * leg = std::get_if<Leg>(&order); leg && leg->captain == static_cast<int>(c))
							std::printf(" %d", name(leg->to));
					std::printf("\n");
				}
				position = evening;
				if(position.day >= season.lastDay)
					break;
				season.rulebook.dawn(position);
			}
		}
	const char * words[] = {"fell", "ours", "taken", "build", "levy"};
	for(const Plan * plan : {&bred.plan, &raw})
	{
		const char * name = plan == &bred.plan ? "winner" : "raw";
		for(size_t c = 0; c < plan->targets.size(); ++c)
		{
			std::printf("carrylegs morning %d %s captain %zu", season.first.day, name, c);
			for(const Target & target : plan->targets[c])
				std::printf(" %d", atlas.node(target.node).kind == NodeKind::Place ? atlas.place(target.node)->id : -static_cast<int>(atlas.node(target.node).kind) - 1);
			std::printf("\n");
		}
		Position position = season.first;
		position.random = season.seeds.front();
		std::printf("carrypromises morning %d %s", season.first.day, name);
		for(const Promise & promise : promises(season.rulebook, position, *plan, season.lastDay, season.lastDay - season.first.day + 1))
			if(promise.kind != Pledge::Levy)
				std::printf(" d%d:%s:%d:%d", promise.day, words[static_cast<int>(promise.kind)], promise.id, promise.by);
		std::printf("\n");
	}
}

void promises(const Season & season, const Bred & bred, int span)
{
	const Start & start = season.rulebook.atlas().start();
	const int morning = season.first.day;
	Position position = season.first;
	position.random = season.seeds.front();
	const char * words[] = {"fell", "ours", "taken", "build", "levy"};
	for(const Promise & promise : vanguard::sim::promises(season.rulebook, position, bred.plan, morning + span - 1, span))
	{
		if(promise.kind == Pledge::Levy)
			std::printf("promise morning %d day %d levy %lld\n", morning, promise.day, static_cast<long long>(promise.gold));
		else if(promise.kind == Pledge::Built)
			std::printf("promise morning %d day %d build %d\n", morning, promise.day, promise.id);
		else
		{
			const auto place = std::find_if(start.places.begin(), start.places.end(), [&](const PlaceSpec & p) { return p.id == promise.id; });
			const Node node = static_cast<Node>(place - start.places.begin());
			bool named = false;
			for(const std::vector<Target> & targets : bred.plan.targets)
				for(const Target & target : targets)
					named = named || target.node == node;
			std::printf("promise morning %d day %d place %d %s %s hero %d %s\n", morning, promise.day, promise.id, place == start.places.end() ? "?" : place->kind.c_str(), words[static_cast<int>(promise.kind)], promise.by, named ? "named" : "filled");
		}
	}
}

void capture(Season & season, const Bred & bred, int reach)
{
	const Atlas & atlas = season.rulebook.atlas();
	const Start & start = atlas.start();
	const double n = static_cast<double>(std::max<size_t>(1, season.seeds.size()));
	const auto worthTo = [&](const Plan & plan, int lastDay) {
		Season far = season;
		far.lastDay = lastDay;
		double total = 0.0;
		for(uint64_t seed : far.seeds)
			total += far.month(plan, seed);
		return total / n;
	};
	const auto report = [&](const char * label, const Plan & plan, Node node) {
		Position position = season.first;
		position.random = season.seeds.front();
		int held = 0;
		const Position end = vanguard::sim::play(season.rulebook, position, plan, 21, [&](const Position & evening) {
			if(held == 0 && (evening.marks[node] & Ours))
				held = evening.day;
		});
		const DayRow row = dayRow(end);
		std::printf(" | %s worth %.0f w21 %.0f w28 %.0f army21 %lld lead21 %lld troops21 %lld income21 %lld won21 %d held %d", label, worthTo(plan, season.lastDay), worthTo(plan, season.first.day + 21), worthTo(plan, season.first.day + 28),
			static_cast<long long>(row.army + row.garrison), static_cast<long long>(row.lead), static_cast<long long>(row.tally.troopGold), static_cast<long long>(row.income), row.won, held);
	};
	for(size_t i = 0; i < start.places.size(); ++i)
	{
		const PlaceSpec & place = start.places[i];
		if((place.kind != "dwelling" && place.kind != "mine") || !place.seen || place.owner == Owner::Us)
			continue;
		const Node node = atlas.placeNode(static_cast<int>(i));
		int captain = -1;
		int best = 0;
		for(size_t c = 0; c < season.first.captains.size(); ++c)
		{
			const Captain & hero = season.first.captains[c];
			if(!hero.alive || hero.daily <= 0)
				continue;
			const int cost = atlas.far(hero.at, node);
			if(cost >= 0 && (captain < 0 || cost < best))
			{
				captain = static_cast<int>(c);
				best = cost;
			}
		}
		if(captain < 0)
			continue;
		const Captain & hero = season.first.captains[captain];
		const double days = static_cast<double>(best) / static_cast<double>(hero.daily);
		if(days > reach)
			continue;
		Plan forcedPlan = bred.plan;
		if(static_cast<int>(forcedPlan.targets.size()) <= captain)
			forcedPlan.targets.resize(captain + 1);
		forcedPlan.targets[captain].insert(forcedPlan.targets[captain].begin(), Target{node, false});
		std::printf("capture day %d place %d %s owner %d guard %lld hero %d lead %d days %.1f army %.0f", season.first.day, place.id, place.kind.c_str(), static_cast<int>(place.owner), static_cast<long long>(place.guard), captain, bred.plan.lead == captain ? 1 : 0, days, static_cast<double>(hero.army.total()));
		report("bred", bred.plan, node);
		report("forced", forcedPlan, node);
		std::printf("\n");
	}
}

struct Briefed
{
	Brief brief;
	int months = 0;
};

Briefed briefed(const std::string & belief)
{
	const size_t at = belief.rfind("belief-");
	if(at == std::string::npos)
		throw std::runtime_error("--briefed needs belief files, not " + belief);
	const std::string path = std::string(belief).replace(at, 6, "brief");
	std::ifstream in(path);
	if(!in)
		throw std::runtime_error("no brief at " + path);
	Briefed given;
	std::string key;
	in >> key >> given.months;
	if(key != "months" || given.months <= 0)
		throw std::runtime_error("no months in " + path);
	in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
	given.brief = readBrief(in);
	return given;
}

int mornings(const Args & args)
{
	int months = static_cast<int>(args.number("months", 12000));
	int seeds = static_cast<int>(args.number("seeds", 8));
	Drill drill;
	drill.ahead = static_cast<int>(args.number("ahead", drill.ahead));
	if(!args.has("rolling"))
		drill.judged = static_cast<int>(args.number("judged", 28));
	const std::unique_ptr<Worth> worth = priced(worthNamed(args.text("worth", "army"), static_cast<int>(args.number("prospect", drill.ahead)), static_cast<int>(args.number("alone", args.number("prospect", drill.ahead))), args.real("stretch", 5.0), args.real("home", 1.0), args.has("alone-dwellings")), args.real("reveal", 0.0));
	const std::unique_ptr<Reckoning> reckoning = reckoningNamed(args.text("reckon", "last"));
	const std::unique_ptr<Breeder> breeder = breederNamed(args.text("breeder", "niches"));
	RatioOdds odds(args.real("sharpness", MeasuredSharpness), args.real("toll", MeasuredToll));
	if(args.has("chooser"))
	{
		chosen(args, odds);
		return 0;
	}
	Brief carried;
	for(const std::string & file : args.words)
	{
		Atlas atlas(load(file, args));
		const Start & start = atlas.start();
		Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
		int day = start.day;
		Season season{rules, *worth, *reckoning, first(atlas, 0), horizon(drill, day), seedsFrom(static_cast<uint64_t>(day) * 1000, seeds), {}};
		if(args.has("dawn"))
			rules.dawn(season.first);
		const std::vector<std::unique_ptr<Land>> lands = landsOf(args, atlas, odds);
		for(const std::unique_ptr<Land> & land : lands)
			season.lands.push_back(land.get());
		std::unique_ptr<Land> whole;
		if(args.text("beyond", "bare") == "truth" && args.text("whole", "").empty())
			for(size_t place = 0; place < start.places.size(); ++place)
				season.first.marks[atlas.placeNode(static_cast<int>(place))] |= Known;
		else if(args.text("beyond", "bare") == "truth")
		{
			whole = std::make_unique<Land>(joined(start, load(args.text("whole", ""))), atlas, odds, args.real("boldness", MeasuredBoldness));
			season.lands = {whole.get()};
		}
		int budget = months;
		if(args.has("briefed"))
		{
			const Briefed given = briefed(file);
			carried = given.brief;
			if(!args.has("months"))
				budget = given.months;
		}
		Plan before = settle(args.has("fresh") ? Brief{} : carried, atlas);
		before.habits.buyAll = args.has("buy-all");
		const std::vector<Opening> asked = openingsAsked(atlas, args.text("weigh", ""));
		const std::unique_ptr<Breeder> weighing = asked.empty() ? nullptr : std::make_unique<Neighbourhood>(static_cast<int>(args.number("ranked", 10)), asked);
		Bred bred = breedMorning(weighing ? *weighing : *breeder, season, before, budget, static_cast<uint64_t>(args.number("seed", day)), args.text("general", "bred") == "strongest");
		int was = carried.lead;
		carried = lift(args.has("itinerary") ? itinerary(rules, season.first, bred.plan, season.lastDay, 5) : bred.plan, atlas);
		std::printf("day %d general %d was %d settled %d carried %.0f bred %.0f kept %d:", day, carried.lead, was, before.lead, season.score(before), bred.worth, bred.kept);
		tally(start, carried.lead);
		if(args.has("landfights"))
			landsLine(season, bred.plan);
		if(args.has("leads"))
			leads(season, bred.plan, start);
		if(args.has("orders"))
			orders(rules, season, bred.plan, args.has("trace"));
		if(args.has("ranked"))
			ranks(season, bred, static_cast<size_t>(args.number("ranked", 10)));
		for(size_t a = 0; a < bred.asked.size(); ++a)
		{
			std::printf("weighed %d->", start.heroes[asked[a].captain].id);
			spot(atlas, asked[a].goal);
			std::printf(" worth %.0f (%.0f below #1)\n", bred.asked[a].worth, bred.worth - bred.asked[a].worth);
		}
		if(args.has("hiresplit") && &file == &args.words.back())
			hireSplit(args, season, lands, before, bred, months);
		if(args.has("buyall") && &file == &args.words.back())
			buyAll(season, lands, bred);
		if(args.has("promises"))
			promises(season, bred, static_cast<int>(args.number("promises", 6)));
		if(args.has("carryscore"))
			carryScore(season, bred, static_cast<int>(args.number("carryscore", 5)), args.has("carrytrace"));
		if(args.has("capture") && &file == &args.words.back())
			capture(season, bred, static_cast<int>(args.number("capture", 3)));
		if(args.has("rivals") && &file == &args.words.back())
			rivals(args, season, weighing ? *weighing : *breeder, before, months);
		if(args.has("legs"))
			followed(args, rules, season, bred.plan);
		if(args.has("force") || args.has("raise"))
		{
			const Plan told = forced(args, atlas, bred.plan);
			std::printf("  forced %.0f against bred %.0f\n", season.score(told), season.score(bred.plan));
			orders(rules, season, told, args.has("trace"));
		}
	}
	return 0;
}

int misses(const Args & args)
{
	const int months = static_cast<int>(args.number("months", 12000));
	const int seeds = static_cast<int>(args.number("seeds", 8));
	const std::string colour = args.text("colour", "red");
	Drill drill;
	drill.ahead = static_cast<int>(args.number("ahead", drill.ahead));
	const std::unique_ptr<Worth> worth = priced(worthNamed(args.text("worth", "army"), static_cast<int>(args.number("prospect", drill.ahead)), static_cast<int>(args.number("alone", args.number("prospect", drill.ahead))), args.real("stretch", 5.0), args.real("home", 1.0), args.has("alone-dwellings")), args.real("reveal", 0.0));
	const std::unique_ptr<Reckoning> reckoning = reckoningNamed(args.text("reckon", "every"));
	const std::unique_ptr<Breeder> breeder = breederNamed(args.text("breeder", "niches"));
	RatioOdds odds(args.real("sharpness", MeasuredSharpness), args.real("toll", MeasuredToll));
	std::vector<Start> beliefs;
	for(const std::string & file : args.words)
		beliefs.push_back(load(file, args));
	std::stable_sort(beliefs.begin(), beliefs.end(), [](const Start & a, const Start & b) { return a.day < b.day; });
	Sightings sightings;
	Brief carried;
	for(Start & belief : beliefs)
	{
		std::erase_if(belief.places, [](const PlaceSpec & place) { return place.kind == "rival" && !place.seen; });
		sightings.recall(belief);
		Atlas atlas(std::move(belief));
		const Start & start = atlas.start();
		Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
		const int day = start.day;
		const int lastDay = horizon(drill, day);
		Season season{rules, *worth, *reckoning, first(atlas, 0), lastDay, seedsFrom(static_cast<uint64_t>(day) * 1000, seeds), {}};
		const std::vector<std::unique_ptr<Land>> lands = landsOf(args, atlas, odds);
		for(const std::unique_ptr<Land> & land : lands)
			season.lands.push_back(land.get());
		const Plan before = settle(carried, atlas);
		Bred bred = breedMorning(*breeder, season, before, months, static_cast<uint64_t>(day), args.text("general", "strongest") == "strongest");
		carried = lift(bred.plan, atlas);
		const Land * land = season.seeds.empty() ? nullptr : season.landOf(season.seeds.front());
		const Rulebook & played = land ? land->rulebook : rules;
		const Plan plan = land ? land->named(bred.plan) : bred.plan;
		Position position = land ? land->first : season.first;
		if(!season.seeds.empty())
			position.random = season.seeds.front();
		const DayRow holds = dayRow(position);
		std::printf("Vanguard %s day %d: holds army %d garrison %d gold %d heroes %d taken %d\n", colour.c_str(), day, static_cast<int>(holds.army), static_cast<int>(holds.garrison), static_cast<int>(holds.gold), holds.heroes, holds.taken);
		for(const DayRow & row : ahead(played, position, plan, lastDay, {1, 7, 14}))
			std::printf("Vanguard %s day %d: ahead %d day %d army %d garrison %d gold %d heroes %d taken %d won %d lost %d\n", colour.c_str(), day, row.day - day, row.day, static_cast<int>(row.army), static_cast<int>(row.garrison), static_cast<int>(row.gold), row.heroes, row.taken, row.won, row.lost);
	}
	return 0;
}

}

int main(int argc, char ** argv)
{
	if(argc < 2)
	{
		std::fprintf(stderr, "usage: vanguard_sim sample|describe|play|replay|breed|roll|mornings|misses|way ...\n");
		return 2;
	}
	std::string command = argv[1];
	Args args(argc, argv);
	try
	{
		if(command == "sample")
			return sample(args);
		if(command == "describe")
			return describe(args);
		if(command == "play")
			return play(args);
		if(command == "replay")
			return replayCommand(args);
		if(command == "breed")
			return breed(args);
		if(command == "way")
			return wayCommand(args);
		if(command == "roll")
			return roll(args);
		if(command == "strikes")
			return strikes(args);
		if(command == "mornings")
			return mornings(args);
		if(command == "misses")
			return misses(args);
		if(command == "guards")
			return guardsCommand(args);
		if(command == "reach")
			return reachCommand(args);
	}
	catch(const std::exception & error)
	{
		std::fprintf(stderr, "%s\n", error.what());
		return 1;
	}
	std::fprintf(stderr, "unknown command %s\n", command.c_str());
	return 2;
}
