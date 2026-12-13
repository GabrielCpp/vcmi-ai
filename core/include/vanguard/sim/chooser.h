#pragma once

#include "vanguard/planner.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/campaigner.h"
#include "vanguard/sim/hazard.h"
#include "vanguard/sim/herald.h"
#include "vanguard/sim/scorer.h"

#include <chrono>
#include <memory>
#include <optional>
#include <vector>

namespace vanguard::sim
{

struct Bearing
{
	double caution = CautionFloor;
	double strikeBar = StrikeFloor;
	double experienceGold = 2.0;
	int heroes = 3;
	int perTown = 1;
	int heroCap = 8;
	int rounds = 8;
	int ahead = 14;
	int claimAhead = 14;
	int lowDwellings = 4;
	double flagFloor = 1000.0;
	int horizon = 0;
	double dayFloor = 1.0;
	double courierShare = 0.25;
	double collectorShare = 0.25;
	bool couriers = false;
	bool margin = false;
	std::optional<std::chrono::milliseconds> time = std::chrono::milliseconds(6000);
	std::optional<Hazard> hazard;
	std::optional<Scorer> scorer;
};

struct Margin
{
	int building = -1;
	double army = 0.0;
	int64_t gold = 0;

	friend bool operator==(const Margin &, const Margin &) = default;
};

std::vector<Margin> margins(const Rulebook & rulebook, const Position & position, int seat, const std::vector<int> & candidates, int horizon);
Role roleOf(int captain, double force, int lead, double leadForce, double collectorShare);
std::vector<int> hallChain(const Atlas & atlas, const Position & position, int seat, const Bearing & bearing = {});
Plan choose(const Rulebook & rulebook, const Position & position, int carriedLead, const Bearing & bearing);

class Chooser : public Planner
{
public:
	Chooser(Campaigner::Scout scout, std::shared_ptr<const Meeting> meeting, Bearing bearing = {});

	TurnReport takeTurn(Game & game) override;
	const Plan & lastPlan() const;

private:
	bool playRound(Game & game, int round, TurnReport & report);

	Campaigner::Scout scout;
	std::shared_ptr<const Meeting> meeting;
	Bearing bearing;
	Plan last;
	ObjectId lead = NoObject;
};

}
