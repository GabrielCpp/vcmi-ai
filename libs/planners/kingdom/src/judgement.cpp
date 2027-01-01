#include "vanguard/kingdom/judgement.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace vanguard
{

StrengthForecast::StrengthForecast(double margin)
	: margin(margin)
{
}

Outcome StrengthForecast::meet(int64_t ours, int64_t theirs) const
{
	if(theirs <= 0)
		return {true, 0.0};
	if(ours <= 0)
		return {false, 1.0};
	const double ratio = static_cast<double>(theirs) / static_cast<double>(ours);
	const bool win = static_cast<double>(ours) >= margin * static_cast<double>(theirs);
	if(ratio >= 1.0)
		return {win, 1.0};
	return {win, 1.0 - std::sqrt(1.0 - ratio * ratio)};
}

int64_t siegeStrength(const Hero & hero, int fortLevel)
{
	if(fortLevel <= 0 || hero.stacks.empty() || hero.strength <= 0)
		return hero.strength;
	double total = 0.0;
	double effective = 0.0;
	for(const Stack & stack : hero.stacks)
	{
		if(stack.count <= 0 || stack.worth <= 0)
			continue;
		const double power = static_cast<double>(stack.count) * static_cast<double>(stack.worth);
		total += power;
		double adj = power;
		if(!stack.flying)
		{
			adj /= static_cast<double>(fortLevel);
			if(!stack.shooter)
				adj /= static_cast<double>(fortLevel);
		}
		effective += adj;
	}
	if(total <= 0.0)
		return hero.strength;
	return static_cast<int64_t>(static_cast<double>(hero.strength) * (effective / total));
}

double Yield::prize(const Prize & prize, double daysAway) const
{
	if(prize.owner == Owner::Us)
		return 0.0;
	if(prize.kind == PrizeKind::Boost && prize.once == Resources{} && prize.daily == Resources{} && prize.primaryPoints == 0 && prize.experience == 0)
		return 500.0;
	const double daysPaying = std::max(0.0, static_cast<double>(horizonDays) - daysAway);
	const double denial = (prize.kind == PrizeKind::Town && prize.owner == Owner::Other) ? 2.0 : 1.0;
	const double xpValue = static_cast<double>(prize.experience) * 1.5;
	return static_cast<double>(goldValue(prize.once)) + static_cast<double>(goldValue(prize.daily)) * daysPaying * denial + xpValue;
}

double Yield::density(const Land & land, const std::vector<Prize> & prizes) const
{
	double total = 0.0;
	for(const Prize & p : prizes)
		if(land.holds(p.id))
			total += prize(p, 0);
	return std::max(unseenPerTile, total / std::max(1, land.openTiles));
}

double Yield::behind(const Gate & gate, int fromTerritory, const Land & land, const std::vector<Prize> & prizes, double daysAway, const std::set<int> & reachable) const
{
	std::map<ObjectId, const Prize *> byId;
	for(const Prize & p : prizes)
		byId[p.id] = &p;
	const double perTile = density(land, prizes);
	const double meanTiles = static_cast<double>(land.openTiles) / std::max<size_t>(1, land.territories.size());

	double worth = 0.0;
	for(ObjectId prizeId : gate.loot)
	{
		auto found = byId.find(prizeId);
		if(found != byId.end())
			worth += prize(*found->second, daysAway);
	}
	bool otherSide = false;
	for(int id : gate.territories)
	{
		if(id == fromTerritory)
			continue;
		otherSide = true;
		if(reachable.count(id))
			continue;
		const Territory & far = land.territory(id);
		for(ObjectId prizeId : far.prizes)
		{
			auto found = byId.find(prizeId);
			if(found != byId.end())
				worth += prize(*found->second, daysAway);
		}
		if(far.frontier > 0)
			worth += perTile * std::max(0.0, meanTiles - static_cast<double>(far.tiles.size()));
	}
	if(!otherSide && gate.frontier > 0)
		worth += perTile * meanTiles;
	return worth;
}

bool Purse::pay(const Resources & cost)
{
	if(!free.covers(cost))
		return false;
	free -= cost;
	return true;
}

void Purse::hold(const Resources & cost)
{
	for(int i = 0; i < ResCount; ++i)
	{
		const int64_t moved = std::max<int64_t>(0, std::min(free.amount[i], cost.amount[i]));
		free.amount[i] -= moved;
		held.amount[i] += moved;
	}
}

}
