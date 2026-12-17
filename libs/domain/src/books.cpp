#include "vanguard/books.h"

#include <algorithm>

namespace vanguard::books
{

int recruit(Town & town, int level, int count, Resources & purse)
{
	for(RecruitOption & option : town.recruits)
	{
		if(option.level != level || count <= 0 || count > option.available)
			continue;
		Resources cost;
		for(int i = 0; i < ResCount; ++i)
			cost.amount[i] = option.unitCost.amount[i] * count;
		if(!purse.covers(cost))
			return 0;
		purse -= cost;
		option.available -= count;
		town.garrisonStrength += count * option.unitStrength;
		return count;
	}
	return 0;
}

std::optional<UpgradeOption> upgrade(Town & town, ObjectId holder, int slot, Resources & purse)
{
	const auto option = std::find_if(town.upgrades.begin(), town.upgrades.end(), [&](const UpgradeOption & o) {
		return o.holder == holder && o.slot == slot;
	});
	if(option == town.upgrades.end() || !purse.covers(option->cost))
		return std::nullopt;
	const UpgradeOption taken = *option;
	purse -= taken.cost;
	town.upgrades.erase(option);
	if(holder == NoObject)
		town.garrisonStrength += taken.gain;
	return taken;
}

Enlistment enlistOffers(ObjectId place, const std::vector<RecruitOption> & recruits, Resources & purse)
{
	std::vector<const RecruitOption *> levels;
	for(const RecruitOption & r : recruits)
		levels.push_back(&r);
	std::sort(levels.begin(), levels.end(), [](const RecruitOption * a, const RecruitOption * b) {
		return a->level > b->level;
	});

	Enlistment enlistment;
	for(const RecruitOption * option : levels)
	{
		int count = option->available;
		for(int i = 0; i < ResCount; ++i)
			if(option->unitCost.amount[i] > 0)
				count = std::min(count, static_cast<int>(purse.amount[i] / option->unitCost.amount[i]));
		if(count <= 0)
			continue;
		Resources cost;
		for(int i = 0; i < ResCount; ++i)
			cost.amount[i] = option->unitCost.amount[i] * count;
		if(!purse.covers(cost))
			continue;
		purse -= cost;
		enlistment.recruits.push_back(Recruit{place, option->level, count});
		enlistment.strength += count * option->unitStrength;
	}
	return enlistment;
}

int64_t enlist(Dwelling & dwelling, Resources & purse)
{
	const Enlistment bought = enlistOffers(dwelling.id, dwelling.recruits, purse);
	for(const Recruit & recruit : bought.recruits)
		for(RecruitOption & option : dwelling.recruits)
			if(option.level == recruit.level)
				option.available -= recruit.count;
	return bought.strength;
}

bool sell(Resources & purse, const Resources & prices, Res resource, int64_t amount)
{
	const int64_t price = prices[resource];
	if(resource == Res::Gold || price <= 0 || amount <= 0 || amount > purse[resource])
		return false;
	purse[resource] -= amount;
	purse[Res::Gold] += amount * price;
	return true;
}

bool buy(Resources & purse, const Resources & prices, Res resource, int64_t amount)
{
	const int64_t price = prices[resource];
	if(resource == Res::Gold || price <= 0 || amount <= 0 || amount * price > purse[Res::Gold])
		return false;
	purse[Res::Gold] -= amount * price;
	purse[resource] += amount;
	return true;
}

bool standsOn(const std::vector<Guard> & guards, ObjectId guard, Tile tile)
{
	return std::any_of(guards.begin(), guards.end(), [&](const Guard & g) {
		return g.id == guard && g.tile == tile;
	});
}

}
