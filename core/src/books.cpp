#include "vanguard/books.h"

#include "vanguard/intent.h"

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

int64_t enlist(Dwelling & dwelling, Resources & purse)
{
	Purse wallet{purse, {}};
	const Enlistment bought = Outlay::enlist(dwelling.id, dwelling.recruits, wallet);
	for(const Recruit & recruit : bought.recruits)
		for(RecruitOption & option : dwelling.recruits)
			if(option.level == recruit.level)
				option.available -= recruit.count;
	purse = wallet.free;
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

bool standsOn(const std::vector<Guard> & guards, ObjectId guard, Tile tile)
{
	return std::any_of(guards.begin(), guards.end(), [&](const Guard & g) {
		return g.id == guard && g.tile == tile;
	});
}

}
