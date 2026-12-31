#pragma once

#include "vanguard/game.h"
#include "vanguard/planner.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace vanguard::sim
{

struct FlowHeroProfileWeights
{
	double townPortalValue = 1.0;
	double earthMagicWeight = 1.0;
	double logisticsWeight = 1.0;
	double necromancyWeight = 1.0;
	double artifactWeight = 1.0;
};

struct FlowOptions
{
	int rounds = 6;
	int flowHorizon = 7;
	int maxTargets = 48;
	int maxLagrangianIters = 8;
	int maxKnapsackNodes = 50000;
	int maxHeroes = 8;
	int turnBudgetMs = 2000;
	double discountRate = 0.08;
	double riskAversion = 2.0;
	double travelCostPerDay = 250.0;
	double caution = 0.62;
	double strikeBar = 0.72;
	double maxArmyLossRatio = 0.12;
	FlowHeroProfileWeights weights;
};

struct FlowDiagnostics
{
	double evalMs = 0.0;
	int knapsackNodes = 0;
	int lagrangianIters = 0;
	int candidateTargets = 0;
	double totalObjective = 0.0;
	bool deadlineHit = false;
	std::vector<Order> lastOrders;

	std::string signature() const;
};

class FlowPlanner final : public Planner
{
public:
	using Scout = std::function<Start()>;

	FlowPlanner(Scout scout, std::shared_ptr<Meeting> odds, FlowOptions options = {});

	TurnReport takeTurn(Game & game) override;

	std::vector<Order> planDayWithAtlas(const Start & start, const Atlas & atlas);

	const FlowDiagnostics & lastDiagnostics() const { return diagnostics_; }
	const FlowOptions & options() const { return options_; }

private:
	Scout scout_;
	std::shared_ptr<Meeting> odds_;
	FlowOptions options_;
	FlowDiagnostics diagnostics_;
	int lastDay_ = -1;
	int lastWeek_ = -1;
	bool blockedOutLastTurn_ = false;
	std::set<ObjectId> haltedToday_;
	std::set<Tile> visitedToday_;
	std::set<Tile> visitedThisWeek_;
	std::set<Tile> stuckTiles_;
	std::set<std::pair<ObjectId, int>> failedBuildsToday_;
	std::set<std::pair<ObjectId, Tile>> blockedTargets_;
	std::set<std::pair<ObjectId, Tile>> enlistedToday_;
	std::set<std::pair<ObjectId, ObjectId>> blockedCarries_;
	std::set<std::pair<ObjectId, Tile>> visitedPerHero_;
	std::map<ObjectId, int64_t> lastHeroArmy_;
	std::map<ObjectId, Tile> activeTarget_;
};

}
