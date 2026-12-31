#pragma once

#include "vanguard/game.h"
#include "vanguard/planner.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/position.h"
#include "vanguard/sim/start.h"
#include "vanguard/utility/profiles.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace vanguard::sim
{

struct UtilityOptions
{
	int rounds = 6;
	int maxTargetsPerHero = 32;
	double caution = 0.56;
	double strikeBar = 0.72;
	double curveSlope = 2.0;
	double urgencyWeight = 1.0;
	double inertiaWeight = 0.12;
	HeroProfileWeights profileWeights;
};

enum class UtilityActionKind
{
	None,
	Collect,
	MineCapture,
	FlagDwelling,
	VisitBoost,
	Explore,
	StrikeGuard,
	Carry,
	AdvCast,
	BuildStructure,
	RecruitUnits,
	UpgradeStack,
	HireHero,
	BuySpellbook,
	MarketSwap
};

struct UtilityCandidate
{
	UtilityActionKind kind = UtilityActionKind::None;
	int actor = -1;
	Node node = NoNode;
	int seat = -1;
	int building = -1;
	int level = -1;
	int count = 0;
	double rawValue = 0.0;
	double days = 1.0;
	double reasonScore = 1.0;
	double valueScore = 0.0;
	double utility = 0.0;
	double payoffPerDay = 0.0;
};

struct UtilityDiagnostics
{
	double evalMs = 0.0;
	double lambdaGold = 0.5;
	double lambdaTempo = 0.5;
	std::vector<UtilityCandidate> feasibleHeroCandidates;
	std::vector<UtilityCandidate> chosenHeroCandidates;
	std::vector<UtilityCandidate> chosenEconomyCandidates;
	double chosenUtilitySum = 0.0;

	std::string signature() const;
};

class UtilityPlanner final : public Planner
{
public:
	using Scout = std::function<Start()>;

	UtilityPlanner(Scout scout, std::shared_ptr<Meeting> odds, UtilityOptions options = {});

	TurnReport takeTurn(Game & game) override;

	std::vector<Order> planDayWithAtlas(const Start & start, const Atlas & atlas);

	const UtilityDiagnostics & lastDiagnostics() const { return diagnostics_; }
	const UtilityOptions & options() const { return options_; }

private:
	Scout scout_;
	std::shared_ptr<Meeting> odds_;
	UtilityOptions options_;
	UtilityDiagnostics diagnostics_;
	int lastDay_ = -1;
	std::map<int, Node> prevHeroTarget_;
	std::set<Node> claimedNodesToday_;
	std::set<ObjectId> haltedToday_;
	std::set<Tile> visitedToday_;
	std::set<std::pair<ObjectId, int>> failedBuildsToday_;
	struct BlockedLeg
	{
		ObjectId hero = NoObject;
		Tile origin;
		Tile target;
		bool operator<(const BlockedLeg & other) const
		{
			if(hero != other.hero)
				return hero < other.hero;
			if(!(origin == other.origin))
				return std::tie(origin.x, origin.y, origin.z) < std::tie(other.origin.x, other.origin.y, other.origin.z);
			return std::tie(target.x, target.y, target.z) < std::tie(other.target.x, other.target.y, other.target.z);
		}
	};
	std::set<BlockedLeg> blockedLegs_;
};

}
