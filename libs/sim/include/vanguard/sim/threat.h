#pragma once

#include "vanguard/sim/rulebook.h"

#include <array>
#include <cstdint>
#include <vector>

namespace vanguard::sim
{

struct NodeThreat
{
	int minEta = 999;
	std::array<int64_t, 4> maxForceAt = {0, 0, 0, 0};
};

class ThreatMap
{
public:
	static ThreatMap build(const Rulebook & rulebook, const Position & position, Node ignoreRival = NoNode);

	int64_t danger(Node node, int horizonDays) const;
	int eta(Node node) const;
	bool safeNode(const Meeting & meeting, int64_t ourForce, Node node, int horizonDays, double minChance = 0.55) const;
	bool safeStep(const Atlas & atlas, const Position & position, const Meeting & meeting, int64_t ourForce, Node from, Node to, int horizonDays, double minChance = 0.55) const;

private:
	std::vector<NodeThreat> nodes_;
};

}
