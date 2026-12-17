#pragma once

#include "planner.h"

#include <optional>
#include <vector>

namespace vanguard::books
{

int recruit(Town & town, int level, int count, Resources & purse);
std::optional<UpgradeOption> upgrade(Town & town, ObjectId holder, int slot, Resources & purse);
Enlistment enlistOffers(ObjectId place, const std::vector<RecruitOption> & recruits, Resources & purse);
int64_t enlist(Dwelling & dwelling, Resources & purse);
bool sell(Resources & purse, const Resources & prices, Res resource, int64_t amount);
bool buy(Resources & purse, const Resources & prices, Res resource, int64_t amount);
bool standsOn(const std::vector<Guard> & guards, ObjectId guard, Tile tile);

}
