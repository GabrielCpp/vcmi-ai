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

struct MctsProfileWeights
{
	double warWeight = 1.0;
	double economyWeight = 1.2;
	double revealWeight = 1.0;
	double logisticsWeight = 1.0;
	double earthMagicWeight = 1.0;
	double artifactWeight = 1.0;
	double necromancyWeight = 1.0;
};

struct MctsOptions
{
	int rounds = 6;
	int maxIterations = 240;
	int rolloutDepth = 5;
	int turnBudgetMs = 2000;
	int maxHeroes = 4;
	int maxTargets = 40;
	int maxLookouts = 32;
	int determinizations = 4;
	double explorationC = 1.4;
	double pwCoeff = 2.0;
	double pwAlpha = 0.5;
	double caution = 0.72;
	double strikeBar = 0.65;
	double discountRate = 0.04;
	uint64_t seed = 42;
	MctsProfileWeights weights;
};

struct MctsDiagnostics
{
	int iterations = 0;
	int rootExpanded = 0;
	int candidateActions = 0;
	double evalMs = 0.0;
	double bestValue = 0.0;
	bool deadlineHit = false;
	std::vector<Order> lastOrders;

	std::string signature() const;
};

class MctsPlanner final : public Planner
{
public:
	using Scout = std::function<Start()>;

	MctsPlanner(Scout scout, std::shared_ptr<Meeting> odds, MctsOptions options = {});

	TurnReport takeTurn(Game & game) override;
	std::vector<Order> planDayWithAtlas(const Start & start, const Atlas & atlas);

	const MctsDiagnostics & lastDiagnostics() const { return diagnostics_; }
	const MctsOptions & options() const { return options_; }
	void setOptions(const MctsOptions & options) { options_ = options; }

private:
	Scout scout_;
	std::shared_ptr<Meeting> odds_;
	MctsOptions options_;
	MctsDiagnostics diagnostics_;

	int lastDay_ = -1;
	std::set<int> haltedToday_;
	std::set<Tile> visitedToday_;
	std::set<std::pair<int, int>> failedBuildsToday_;
	std::set<std::pair<int, Tile>> blockedTargets_;
	std::map<int, int64_t> lastHeroArmy_;
};

}
