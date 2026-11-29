#pragma once

#include "types.h"

#include <vector>

namespace vanguard::books
{

int recruit(Town & town, int level, int count, Resources & purse);
int64_t enlist(Dwelling & dwelling, Resources & purse);
bool sell(Resources & purse, const Resources & prices, Res resource, int64_t amount);
bool standsOn(const std::vector<Guard> & guards, ObjectId guard, Tile tile);

}
