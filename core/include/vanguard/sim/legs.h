#pragma once

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"

#include <istream>
#include <string>
#include <vector>

namespace vanguard::sim
{

struct Legs
{
	Plan plan;
	std::vector<std::string> unmatched;
	std::vector<std::vector<int>> places;
	std::vector<std::vector<int>> days;
};

Legs routed(const Atlas & atlas, std::istream & text);

}
