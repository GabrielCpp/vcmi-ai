#pragma once

#include "vanguard/sim/position.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace vanguard::sim
{

struct Hazard
{
	double bias = 0;
	double distance = 0;
	double odds = 0;
	double age = 0;
	double alone = 0;

	bool operator==(const Hazard &) const = default;
};

struct Exposure
{
	bool alone = true;
	Node rival = NoNode;
	int distance = 0;
	int64_t strength = 0;
	int age = 0;
	int64_t garrison = 0;
	int64_t guard = 0;
};

Hazard parseHazard(std::string_view text);
std::string hazardText(const Hazard & hazard);
Exposure exposure(const Atlas & atlas, const Position & position, Tile at, int64_t garrison);
double lossChance(const Hazard & hazard, const Exposure & exposure);

}
