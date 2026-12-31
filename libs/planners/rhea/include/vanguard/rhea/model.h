#pragma once

#include "vanguard/rhea/profile.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace vanguard::sim
{

enum class MacroKind : uint8_t
{
	None = 0,
	Collect,
	Open,
	Enlist,
	Explore,
	Carry,
	Regroup
};

struct HeroGene
{
	MacroKind kind = MacroKind::None;
	int slot = -1;
};

struct EconomyGene
{
	int priority = 0;
};

struct Genome
{
	std::vector<std::vector<HeroGene>> heroes;
	std::vector<EconomyGene> towns;
};

struct CandidateEntry
{
	MacroKind kind = MacroKind::None;
	int placeIndex = -1;
	int seatIndex = -1;
	int targetHero = -1;
	Node node = NoNode;
	double rawValue = 0.0;
	double days = 1.0;
	double winChance = 1.0;
	double guardForce = 0.0;
	double priorWeight = 1.0;
};

struct HeroCandidateTable
{
	Node origin = NoNode;
	int64_t armyForce = 0;
	double dailyMp = 1500.0;
	HeroRheaProfile profile;
	std::vector<CandidateEntry> entries;
};

struct CandidateSet
{
	int leadHero = 0;
	std::vector<HeroCandidateTable> byHero;
	std::vector<int> townSeats;
	std::vector<std::vector<int>> feasibleBuildIndices;
};

struct TerminalBreakdown
{
	double total = 0.0;
	double army = 0.0;
	double income = 0.0;
	double growth = 0.0;
	double mapControl = 0.0;
	double tempo = 0.0;
	double necro = 0.0;
	double lossPenalty = 0.0;
	double rivalPenalty = 0.0;
};

CandidateSet buildCandidateSet(
	const Start & start,
	const Atlas & atlas,
	const Meeting & odds,
	const RheaProfileWeights & baseWeights,
	int maxCandidatesPerHero,
	const std::set<ObjectId> & haltedHeroes,
	const std::set<Tile> & visitedToday,
	const std::set<std::pair<ObjectId, int>> & failedBuildsToday,
	const std::set<std::tuple<ObjectId, int, int, int, int, int, int>> & blockedLegs);

TerminalBreakdown evaluateGenome(
	const Start & start,
	const CandidateSet & candidates,
	const Genome & genome,
	const Meeting & odds,
	const RheaProfileWeights & weights,
	int horizon);

}
