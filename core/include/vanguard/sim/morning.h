#pragma once

#include "vanguard/sim/rulebook.h"

#include <vector>

namespace vanguard::sim
{

std::vector<int> heroIds(const Start & start, const Position & position);
Start morning(const Rulebook & rulebook, const Position & position, bool fogged);

}
