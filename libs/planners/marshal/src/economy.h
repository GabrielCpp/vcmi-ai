#pragma once

#include "vanguard/sim/campaign.h"
#include "vanguard/sim/rulebook.h"

#include <vector>

namespace vanguard::sim::marshal
{

bool townThreatened(const Rulebook & rulebook, const Position & position, int seat, int withinDays);
void runEconomy(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int general);

}
