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

double millis(Clock::time_point from, Clock::time_point to)
{
	return std::chrono::duration<double, std::milli>(to - from).count();
}

void table(const std::vector<DayRow> & log)
{
	std::printf("day   army income   gold lvl heroes taken known won lost  troops  builds   found    sold  fallen    host    lead\n");
	for(const DayRow & row : log)
		std::printf("%3d %7lld %6lld %6lld %3d %6d %5d %5d %3d %4d %7lld %7lld %7lld %7lld %7lld %7lld %7lld\n", row.day, static_cast<long long>(row.army), static_cast<long long>(row.income), static_cast<long long>(row.gold), row.level, row.heroes, row.taken, row.known, row.won, row.lost, static_cast<long long>(row.tally.troopGold), static_cast<long long>(row.tally.buildGold), static_cast<long long>(row.tally.foundGold), static_cast<long long>(row.tally.soldGold), static_cast<long long>(row.tally.fallen), static_cast<long long>(row.host), static_cast<long long>(row.lead));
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

std::unique_ptr<Worth> worthNamed(const std::string & name, int days, int alone, double stretch, double home, bool fetching)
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
	if(name == "war")
		return std::make_unique<WarWorth>(alone, WarWeeks, home < 1.0 ? home : WarHome, true);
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

Start joined(const Start & seen, const Start & whole, bool fogged)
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

Bred breedMorning(const Breeder & breeder, Season & season, const Plan & before, int months, uint64_t day, bool strongest)
{
	if(strongest)
		season.lead = leader(season.first, before.lead, LeaderKeep);
	Bred bred = breeder.breed(season, before, months, day);
	if(season.lead >= 0)
		bred.plan.lead = season.lead;
	return bred;
}
