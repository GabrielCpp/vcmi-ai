#pragma once

#include "args.h"

#include "vanguard/bred/breeder.h"
#include "vanguard/bred/campaigner.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/land.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"
#include "vanguard/sim/worth.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;

double millis(Clock::time_point from, Clock::time_point to);

struct Setup
{
	vanguard::sim::Start start;
	int lastDay;
	uint64_t seed;

	explicit Setup(const Args & args)
		: start(load(args.words.at(0), args))
		, lastDay(start.day + static_cast<int>(args.number("days", 28)) - 1)
		, seed(static_cast<uint64_t>(args.number("seed", 1)))
	{
	}
};

void table(const std::vector<vanguard::sim::DayRow> & log);
std::vector<uint64_t> seedsFrom(uint64_t from, int count);
void gains(const vanguard::sim::Atlas & atlas, const vanguard::sim::Position & from, const vanguard::sim::Position & end);
void show(const vanguard::sim::Atlas & atlas, const vanguard::sim::Plan & plan);
std::unique_ptr<vanguard::sim::Breeder> breederNamed(const std::string & name);
std::unique_ptr<vanguard::sim::Reckoning> reckoningNamed(const std::string & name);
std::unique_ptr<vanguard::sim::Worth> worthNamed(const std::string & name, int days = vanguard::sim::Drill{}.ahead, int alone = vanguard::sim::Drill{}.ahead, double stretch = 5.0, double home = 1.0, bool fetching = false);
std::unique_ptr<vanguard::sim::Worth> priced(std::unique_ptr<vanguard::sim::Worth> inner, double price);
std::vector<std::unique_ptr<vanguard::sim::Land>> landsOf(const Args & args, const vanguard::sim::Atlas & atlas, const vanguard::sim::Meeting & meeting);
vanguard::sim::Start joined(const vanguard::sim::Start & seen, const vanguard::sim::Start & whole, bool fogged = true);
void spot(const vanguard::sim::Atlas & atlas, vanguard::sim::Node node);
vanguard::sim::Bred breedMorning(const vanguard::sim::Breeder & breeder, vanguard::sim::Season & season, const vanguard::sim::Plan & before, int months, uint64_t day, bool strongest);
