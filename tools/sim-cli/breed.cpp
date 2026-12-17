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
#include "breed.h"

namespace
{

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

}

int breedCommand(const Args & args)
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
