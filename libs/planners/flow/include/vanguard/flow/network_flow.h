#pragma once

#include <chrono>
#include <vector>

namespace vanguard::sim
{

struct FlowEdgeSpec
{
	int heroIdx = -1;
	int targetIdx = -1;
	int dayBucket = 0;
	double netCost = 0.0;
};

struct FlowAssignment
{
	int heroIdx = -1;
	int targetIdx = -1;
	int dayBucket = 0;
	double netCost = 0.0;
};

struct NetworkFlowSolution
{
	std::vector<FlowAssignment> assignments;
	double totalCost = 0.0;
	bool deadlineHit = false;
};

NetworkFlowSolution solveLogisticsMinCostFlow(
	int numHeroes,
	int numTargets,
	const std::vector<FlowEdgeSpec> & edges,
	std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::time_point::max());

}
