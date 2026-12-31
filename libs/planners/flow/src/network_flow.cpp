#include "vanguard/flow/network_flow.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <tuple>

namespace vanguard::sim
{
namespace
{

struct Edge
{
	int to = -1;
	int rev = -1;
	int cap = 0;
	double cost = 0.0;
	int heroIdx = -1;
	int targetIdx = -1;
	int dayBucket = 0;
};

}

NetworkFlowSolution solveLogisticsMinCostFlow(
	int numHeroes,
	int numTargets,
	const std::vector<FlowEdgeSpec> & edges,
	std::chrono::steady_clock::time_point deadline)
{
	NetworkFlowSolution sol;
	if(numHeroes <= 0 || numTargets <= 0 || edges.empty())
		return sol;

	const int src = 0;
	const int heroBase = 1;
	const int targetBase = heroBase + numHeroes;
	const int sink = targetBase + numTargets;
	const int V = sink + 1;

	std::vector<std::vector<Edge>> graph(static_cast<size_t>(V));
	auto addEdge = [&](int u, int v, int cap, double cost, int hIdx = -1, int tIdx = -1, int day = 0)
	{
		Edge fwd{v, static_cast<int>(graph[static_cast<size_t>(v)].size()), cap, cost, hIdx, tIdx, day};
		Edge bwd{u, static_cast<int>(graph[static_cast<size_t>(u)].size()), 0, -cost, -1, -1, 0};
		graph[static_cast<size_t>(u)].push_back(fwd);
		graph[static_cast<size_t>(v)].push_back(bwd);
	};

	for(int h = 0; h < numHeroes; ++h)
	{
		addEdge(src, heroBase + h, 1, 0.0);
		addEdge(heroBase + h, sink, 1, 0.0);
	}
	for(int t = 0; t < numTargets; ++t)
		addEdge(targetBase + t, sink, 1, 0.0);

	for(const FlowEdgeSpec & e : edges)
	{
		if(e.heroIdx < 0 || e.heroIdx >= numHeroes || e.targetIdx < 0 || e.targetIdx >= numTargets)
			continue;
		if(e.netCost >= 0.0)
			continue;
		addEdge(heroBase + e.heroIdx, targetBase + e.targetIdx, 1, e.netCost, e.heroIdx, e.targetIdx, e.dayBucket);
	}

	const double inf = std::numeric_limits<double>::infinity();
	std::vector<double> potential(static_cast<size_t>(V), 0.0);
	for(int h = 0; h < numHeroes; ++h)
	{
		const int hu = heroBase + h;
		for(const Edge & e : graph[static_cast<size_t>(hu)])
		{
			if(e.cap > 0 && e.targetIdx >= 0)
				potential[static_cast<size_t>(e.to)] = std::min(potential[static_cast<size_t>(e.to)], e.cost);
		}
	}
	for(int t = 0; t < numTargets; ++t)
		potential[static_cast<size_t>(sink)] = std::min(potential[static_cast<size_t>(sink)], potential[static_cast<size_t>(targetBase + t)]);

	std::vector<double> dist(static_cast<size_t>(V), inf);
	std::vector<int> prevNode(static_cast<size_t>(V), -1);
	std::vector<int> prevEdge(static_cast<size_t>(V), -1);

	for(int flow = 0; flow < numHeroes; ++flow)
	{
		if(std::chrono::steady_clock::now() >= deadline)
		{
			sol.deadlineHit = true;
			break;
		}
		std::fill(dist.begin(), dist.end(), inf);
		std::fill(prevNode.begin(), prevNode.end(), -1);
		std::fill(prevEdge.begin(), prevEdge.end(), -1);

		using QItem = std::pair<double, int>;
		std::priority_queue<QItem, std::vector<QItem>, std::greater<QItem>> pq;
		dist[static_cast<size_t>(src)] = 0.0;
		pq.emplace(0.0, src);

		const double eps = 1e-9;
		while(!pq.empty())
		{
			const auto [d, u] = pq.top();
			pq.pop();
			if(d > dist[static_cast<size_t>(u)] + eps)
				continue;
			const auto & adj = graph[static_cast<size_t>(u)];
			for(size_t ei = 0; ei < adj.size(); ++ei)
			{
				const Edge & e = adj[ei];
				if(e.cap <= 0)
					continue;
				const double nd = d + e.cost + potential[static_cast<size_t>(u)] - potential[static_cast<size_t>(e.to)];
				if(nd + eps < dist[static_cast<size_t>(e.to)])
				{
					dist[static_cast<size_t>(e.to)] = nd;
					prevNode[static_cast<size_t>(e.to)] = u;
					prevEdge[static_cast<size_t>(e.to)] = static_cast<int>(ei);
					pq.emplace(nd, e.to);
				}
			}
		}

		if(!std::isfinite(dist[static_cast<size_t>(sink)]))
			break;

		for(int v = 0; v < V; ++v)
		{
			if(std::isfinite(dist[static_cast<size_t>(v)]))
				potential[static_cast<size_t>(v)] += dist[static_cast<size_t>(v)];
		}

		const double pathCost = potential[static_cast<size_t>(sink)] - potential[static_cast<size_t>(src)];
		if(pathCost >= -eps)
			break;

		int cur = sink;
		while(cur != src)
		{
			const int p = prevNode[static_cast<size_t>(cur)];
			const int ei = prevEdge[static_cast<size_t>(cur)];
			Edge & e = graph[static_cast<size_t>(p)][static_cast<size_t>(ei)];
			e.cap -= 1;
			graph[static_cast<size_t>(cur)][static_cast<size_t>(e.rev)].cap += 1;
			cur = p;
		}
		sol.totalCost += pathCost;
	}

	for(int h = 0; h < numHeroes; ++h)
	{
		for(const Edge & e : graph[static_cast<size_t>(heroBase + h)])
		{
			if(e.targetIdx >= 0 && e.cap == 0)
				sol.assignments.push_back(FlowAssignment{e.heroIdx, e.targetIdx, e.dayBucket, e.cost});
		}
	}
	return sol;
}

}
