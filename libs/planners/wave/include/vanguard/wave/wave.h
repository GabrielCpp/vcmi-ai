#pragma once

#include "vanguard/game.h"
#include "vanguard/planner.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/position.h"
#include "vanguard/sim/rulebook.h"
#include "vanguard/sim/start.h"
#include "vanguard/sim/threat.h"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace vanguard::sim
{

struct WaveOptions
{
	int rounds = 8;
	int maxZoneDpDepth = 4;
	int zoneBeamWidth = 10;
	int sweepDepth = 3;
	double caution = 0.56;
	double strikeBar = 0.94;
};

struct EscrowTradePlan
{
	bool solvable = false;
	Resources sellAmounts;
	Resources buyAmounts;
	Resources postPurse;
};

struct BuildingChainOption
{
	int seat = -1;
	int goalBuilding = -1;
	int step1Building = -1;
	int step1Index = -1;
	int chainDays = 0;
	bool isIncomeChain = false;
	Resources chainCost;
	Resources step1Cost;
	double npv = 0.0;
	double npvPerBuildDay = 0.0;
	double cashflowCoverageRho = 1.0;
};

struct ChokeZone
{
	int id = -1;
	Tile centroid;
	std::vector<Node> nodes;
	std::vector<Node> rewardNodes;
	std::vector<Node> hubNodes;
	std::vector<Node> rivalNodes;
	bool isArticulationBounded = false;
	bool containsOwnedHub = false;
	bool containsEnemyHub = false;
	double weeklyOwnReproDelta = 0.0;
	double weeklyRivalReproDelta = 0.0;
	double oneShotPulseValue = 0.0;
	double internalSweepDays = 0.5;
	int64_t internalGuardSum = 0;
};

struct ZoneEdge
{
	int toZone = -1;
	int minMpCost = 0;
	int64_t chokeGuardForce = 0;
	Node entryNode = NoNode;
	bool viaPortalOrSpell = false;
};

struct ZoneDagPlan
{
	std::vector<int> zoneSequence;
	double totalDpValue = 0.0;
	double totalDays = 0.0;
	bool stageWaveFirst = false;
};

struct CohortWaveRelay
{
	int courierCaptain = -1;
	int fromSeat = -1;
	int toSeat = -1;
	bool directToVector = false;
	int64_t cohortStrength = 0;
};

enum class WaveActionKind
{
	DrainChokeZone,
	ColonizeZoneHub,
	ExciseRivalHub,
	DecapitateRivalVector,
	FrontierIntercept,
	StageFrontierWave,
	BoundaryTownRefit
};

struct WaveStep
{
	Node node = NoNode;
	Tile tile;
	int zoneId = -1;
	double arrivalDay = 0.0;
	double stepValue = 0.0;
	bool teleport = false;
	std::string spell;
	int portalSeat = -1;
	bool studyBook = false;
	std::string forgeMachine;
	int shopPlace = -1;
	std::string shopArtifact;
	int mobilizeSeat = -1;
};

struct WaveVectorPlan
{
	int captain = -1;
	WaveActionKind actionKind = WaveActionKind::DrainChokeZone;
	int targetZoneId = -1;
	int interceptSeat = -1;
	std::vector<WaveStep> steps;
	double totalDays = 0.0;
	double totalScore = 0.0;
};

struct WaveDiagnostics
{
	double contactDays = 12.0;
	double horizonDays = 24.0;
	double lambdaFfa = 1.0;
	double cashflowCoverageRho = 1.0;
	bool inCarrierContact = false;
	bool isWaveDay = false;
	int primaryVectorHeroId = -1;
	int secondaryVectorHeroId = -1;
	int frontierHubSeat = -1;
	int activeZoneId = -1;
	std::map<int, int> townSpanningParent;
	std::vector<ChokeZone> zones;
	ZoneDagPlan zoneDagPlan;
	std::vector<CohortWaveRelay> cohortRelays;
	WaveActionKind chosenAction = WaveActionKind::DrainChokeZone;
	std::vector<int> bastionTownIds;
	std::set<int> doomedTownIds;
	WaveVectorPlan primaryPlan;
	std::vector<WaveVectorPlan> secondaryPlans;
	int chosenBuildSeat = -1;
	int chosenBuildGoal = -1;
	int chosenBuildStep1 = -1;
	bool usedEscrow = false;
};

class WavePlanner : public Planner
{
public:
	WavePlanner(Scout scout, std::shared_ptr<const Meeting> odds, WaveOptions options = {});

	TurnReport takeTurn(Game & game) override;
	std::vector<Order> planDay(const Start & start);
	std::vector<Order> planDayWithAtlas(const Start & start, const Atlas & atlas, bool emitScoutingCasts = false);
	const WaveDiagnostics & lastDiagnostics() const;

	static std::vector<ChokeZone> condenseChokeZones(
		const Atlas & atlas,
		const Position & position,
		const Rulebook & rulebook,
		std::vector<int> & nodeToZoneOut,
		std::vector<std::vector<ZoneEdge>> & zoneAdjOut,
		const std::map<Tile, int> & visitedRenewables = {},
		const std::map<Tile, int> & stuckTiles = {});

	static EscrowTradePlan tryAtomicEscrow(
		const Resources & purse,
		const Resources & reserved,
		const Resources & targetCost,
		const Resources & salePrices,
		const Resources & buyPrices);

	static std::vector<BuildingChainOption> rankBuildingChains(
		const Start & start,
		const Position & position,
		const Rulebook & rulebook,
		double horizonDays,
		int leadCaptain,
		const std::set<int> & doomedSeats = {});

private:
	Scout scout_;
	std::shared_ptr<const Meeting> odds_;
	WaveOptions options_;
	WaveDiagnostics lastDiag_;

	int activeDay_ = -1;
	int roundInDay_ = 0;
	bool escrowUsedToday_ = false;
	int nonHallBuildsToday_ = 0;
	std::set<int> builtSeatsToday_;
	int persistedPrimaryHeroId_ = -1;
	Tile persistedActiveZoneAnchor_{-1, -1, -1};
	std::vector<Tile> persistedZoneStops_;
	std::map<Tile, int> visitedRenewables_;
	std::map<Tile, int> stuckTiles_;
	std::map<std::pair<int, int>, int> carryCooldown_;
	std::set<std::pair<int, Tile>> visitedHeroTilesToday_;
	std::set<Tile> failedDoorTiles_;
	std::set<Tile> failedPortalTiles_;
	std::set<Tile> overnightHoldTownTiles_;
	std::set<int> haltedToday_;
	std::set<std::pair<int, Tile>> haltedHeroTilesToday_;
	std::set<std::string> castToday_;
	std::set<int> slainRivalIds_;
	std::map<std::pair<int, int>, int> visitedGuilds_;
	std::set<std::pair<int, int>> failedStationToday_;
	std::set<std::pair<int, int>> failedKitToday_;
	std::set<std::tuple<int, int, int, bool>> completedStationKitToday_;
	std::set<std::pair<int, Tile>> stuckHeroTilesToday_;
	std::set<Tile> claimedTilesToday_;
	std::map<int, Tile> prevHeroPositions_;
	int heroLossCooldownUntilDay_ = -1;
};

}
