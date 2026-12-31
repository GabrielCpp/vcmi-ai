#include "vanguard/flow/knapsack.h"

#include <algorithm>
#include <numeric>

namespace vanguard::sim
{
namespace
{

double effectiveCost(const Resources & r, double goldShadowPrice)
{
	const double base = static_cast<double>(goldValue(r));
	const double goldExtra = static_cast<double>(std::max<int64_t>(0, r[Res::Gold])) * std::max(0.0, goldShadowPrice);
	return std::max(1.0, base + goldExtra);
}

double adjustedValue(const KnapsackItem & item, double goldShadowPrice)
{
	return item.value - static_cast<double>(std::max<int64_t>(0, item.cost[Res::Gold])) * std::max(0.0, goldShadowPrice);
}

bool fitsBudget(const Resources & remaining, const Resources & cost)
{
	for(int r = 0; r < ResCount; ++r)
	{
		if(cost.amount[r] > remaining.amount[r])
			return false;
	}
	return true;
}

struct SearchState
{
	const std::vector<KnapsackItem> & items;
	const std::vector<int> & order;
	const std::vector<double> & adjVal;
	const std::vector<double> & suffixMax;
	int maxNodes = 50000;
	std::chrono::steady_clock::time_point deadline;
	int nodes = 0;
	bool deadlineHit = false;
	std::vector<uint8_t> chosen;
	std::vector<uint8_t> bestChosen;
	std::vector<int> groupUsed;
	double bestValue = 0.0;
	double bestArmy = 0.0;
	Resources bestSpent;

	bool prereqsMet(int itemIdx) const
	{
		for(int pre : items[static_cast<size_t>(itemIdx)].prerequisites)
		{
			if(pre >= 0 && pre < static_cast<int>(chosen.size()) && !chosen[static_cast<size_t>(pre)])
				return false;
		}
		return true;
	}

	void dfs(size_t pos, const Resources & remaining, const Resources & spent, double curVal, double curArmy)
	{
		if((nodes & 255) == 0 && std::chrono::steady_clock::now() >= deadline)
		{
			deadlineHit = true;
			return;
		}
		if(nodes >= maxNodes)
		{
			deadlineHit = true;
			return;
		}
		++nodes;

		if(curVal > bestValue)
		{
			bestValue = curVal;
			bestArmy = curArmy;
			bestChosen = chosen;
			bestSpent = spent;
		}
		if(pos >= order.size())
			return;
		if(curVal + suffixMax[pos] <= bestValue + 1e-9)
			return;

		const int idx = order[pos];
		const KnapsackItem & item = items[static_cast<size_t>(idx)];
		const int grp = item.mutexGroup;
		const bool grpFree = (grp < 0) || (grp < static_cast<int>(groupUsed.size()) && groupUsed[static_cast<size_t>(grp)] == 0);

		if(grpFree && adjVal[static_cast<size_t>(idx)] > 0.0 && prereqsMet(idx) && fitsBudget(remaining, item.cost))
		{
			Resources nextRem = remaining;
			nextRem -= item.cost;
			Resources nextSpent = spent;
			nextSpent += item.cost;
			chosen[static_cast<size_t>(idx)] = 1;
			if(grp >= 0)
				groupUsed[static_cast<size_t>(grp)] = 1;

			dfs(pos + 1, nextRem, nextSpent, curVal + adjVal[static_cast<size_t>(idx)], curArmy + item.armyPowerDelta);

			chosen[static_cast<size_t>(idx)] = 0;
			if(grp >= 0)
				groupUsed[static_cast<size_t>(grp)] = 0;
			if(deadlineHit)
				return;
		}

		dfs(pos + 1, remaining, spent, curVal, curArmy);
	}
};

}

KnapsackSolution solveEconomyKnapsack(
	const std::vector<KnapsackItem> & items,
	const Resources & budget,
	int maxNodes,
	std::chrono::steady_clock::time_point deadline,
	double goldShadowPrice)
{
	KnapsackSolution sol;
	if(items.empty())
		return sol;

	const size_t n = items.size();
	std::vector<double> adjVal(n, 0.0);
	std::vector<double> density(n, 0.0);
	int maxGroup = -1;
	for(size_t i = 0; i < n; ++i)
	{
		adjVal[i] = adjustedValue(items[i], goldShadowPrice);
		density[i] = adjVal[i] / effectiveCost(items[i].cost, goldShadowPrice);
		maxGroup = std::max(maxGroup, items[i].mutexGroup);
	}

	std::vector<int> order(n);
	std::iota(order.begin(), order.end(), 0);
	std::stable_sort(order.begin(), order.end(), [&](int a, int b)
	{
		const auto & ia = items[static_cast<size_t>(a)];
		const auto & ib = items[static_cast<size_t>(b)];
		const bool aHasPre = !ia.prerequisites.empty();
		const bool bHasPre = !ib.prerequisites.empty();
		if(aHasPre != bHasPre)
			return !aHasPre;
		return density[static_cast<size_t>(a)] > density[static_cast<size_t>(b)];
	});

	std::vector<double> suffixMax(n + 1, 0.0);
	for(size_t i = n; i > 0; --i)
	{
		const double v = adjVal[static_cast<size_t>(order[i - 1])];
		suffixMax[i - 1] = suffixMax[i] + std::max(0.0, v);
	}

	SearchState state{
		items,
		order,
		adjVal,
		suffixMax,
		std::max(1, maxNodes),
		deadline,
		0,
		false,
		std::vector<uint8_t>(n, 0),
		std::vector<uint8_t>(n, 0),
		std::vector<int>(static_cast<size_t>(std::max(0, maxGroup + 1)), 0),
		0.0,
		0.0,
		Resources{}
	};

	state.dfs(0, budget, Resources{}, 0.0, 0.0);

	sol.nodesVisited = state.nodes;
	sol.deadlineHit = state.deadlineHit;
	sol.spent = state.bestSpent;
	sol.totalArmyDelta = state.bestArmy;
	for(size_t i = 0; i < n; ++i)
	{
		if(state.bestChosen[i])
		{
			sol.chosenIndices.push_back(static_cast<int>(i));
			sol.totalValue += items[i].value;
		}
	}
	return sol;
}

}
