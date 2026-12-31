#pragma once

#include "vanguard/types.h"

#include <chrono>
#include <cstdint>
#include <vector>

namespace vanguard::sim
{

struct KnapsackItem
{
	int id = -1;
	int mutexGroup = -1;
	std::vector<int> prerequisites;
	Resources cost;
	double value = 0.0;
	double armyPowerDelta = 0.0;
};

struct KnapsackSolution
{
	std::vector<int> chosenIndices;
	double totalValue = 0.0;
	double totalArmyDelta = 0.0;
	Resources spent;
	int nodesVisited = 0;
	bool deadlineHit = false;
};

KnapsackSolution solveEconomyKnapsack(
	const std::vector<KnapsackItem> & items,
	const Resources & budget,
	int maxNodes = 50000,
	std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::time_point::max(),
	double goldShadowPrice = 0.0);

}
