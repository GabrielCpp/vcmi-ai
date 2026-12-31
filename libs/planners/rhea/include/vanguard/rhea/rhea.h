#pragma once

#include "vanguard/game.h"
#include "vanguard/planner.h"
#include "vanguard/rhea/model.h"
#include "vanguard/rhea/profile.h"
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
#include <tuple>
#include <utility>
#include <vector>

namespace vanguard::sim
{

struct RheaOptions
{
	int rounds = 6;
	int population = 24;
	int horizon = 5;
	int maxGenerations = 40;
	int maxRollouts = 960;
	int eliteCount = 2;
	int tournamentSize = 3;
	int maxCandidatesPerHero = 16;
	int turnDeadlineMs = 12000;
	double crossoverRate = 0.6;
	double mutationRate = 0.20;
	double caution = 0.56;
	double strikeBar = 0.72;
	uint64_t seed = 0x5EED1234ULL;
	RheaProfileWeights weights;
};

struct RheaDiagnostics
{
	double evalMs = 0.0;
	int generations = 0;
	int rollouts = 0;
	bool deadlineHit = false;
	double bestFitness = 0.0;
	TerminalBreakdown bestBreakdown;
	Genome bestGenome;
	std::vector<double> generationBestHistory;

	std::string signature() const;
};

class RheaPlanner final : public Planner
{
public:
	using Scout = std::function<Start()>;

	RheaPlanner(Scout scout, std::shared_ptr<Meeting> odds, RheaOptions options = {});

	TurnReport takeTurn(Game & game) override;

	std::vector<Order> planDayWithAtlas(const Start & start, const Atlas & atlas);

	const RheaDiagnostics & lastDiagnostics() const { return diagnostics_; }
	const RheaOptions & options() const { return options_; }

private:
	Scout scout_;
	std::shared_ptr<Meeting> odds_;
	RheaOptions options_;
	RheaDiagnostics diagnostics_;
	int lastDay_ = -1;
	bool hasPrevGenome_ = false;
	Genome prevBestGenome_;
	std::set<ObjectId> haltedToday_;
	std::set<Tile> visitedToday_;
	std::set<std::pair<ObjectId, int>> failedBuildsToday_;
	std::set<std::tuple<ObjectId, int, int, int, int, int, int>> blockedLegs_;
};

}
