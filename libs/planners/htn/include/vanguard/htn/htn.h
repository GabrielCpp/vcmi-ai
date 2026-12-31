#pragma once

#include "vanguard/game.h"
#include "vanguard/htn/profile.h"
#include "vanguard/planner.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/position.h"
#include "vanguard/sim/start.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace vanguard::sim
{

enum class HtnTaskKind
{
	WinOrBreakRival,
	StabilizeEconomy,
	EmpowerLeadHero,
	ExpandAndHarvest,
	ConsolidateFleet,
	ScoutFrontier
};

struct HtnOptions
{
	int rounds = 6;
	int maxDepth = 6;
	int maxNodes = 2500;
	int turnBudgetMs = 8000;
	int maxHeroes = 4;
	double caution = 0.56;
	double strikeBar = 0.70;
	double replanThreshold = 0.15;
	HtnProfileWeights weights;
};

struct HtnUndoFrame
{
	Position snapshot;
	size_t orderWatermark = 0;
};

struct HtnDiagnostics
{
	double evalMs = 0.0;
	int expandedNodes = 0;
	int backtracks = 0;
	bool deadlineHit = false;
	std::vector<HtnTaskKind> chosenTasks;
	std::vector<Order> lastOrders;

	std::string signature() const;
};

class HtnPlanner final : public Planner
{
public:
	using Scout = std::function<Start()>;

	HtnPlanner(Scout scout, std::shared_ptr<Meeting> odds, HtnOptions options = {});

	TurnReport takeTurn(Game & game) override;

	std::vector<Order> planDayWithAtlas(const Start & start, const Atlas & atlas);

	const HtnDiagnostics & lastDiagnostics() const { return diagnostics_; }
	const HtnOptions & options() const { return options_; }

private:
	Scout scout_;
	std::shared_ptr<Meeting> odds_;
	HtnOptions options_;
	HtnDiagnostics diagnostics_;
	int lastDay_ = -1;
	std::set<ObjectId> haltedToday_;
	std::set<Tile> visitedToday_;
	std::set<std::pair<ObjectId, int>> failedBuildsToday_;
	std::set<std::pair<ObjectId, Tile>> blockedTargets_;
	std::map<ObjectId, int64_t> lastHeroArmy_;
};

}
