#pragma once

#include "vanguard/bridge/herald.h"
#include "vanguard/planner.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/rulebook.h"

#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace vanguard::sim
{

struct MarshalOptions
{
	int rounds = 6;
	double neutralOdds = 0.84;
	double earlyLossCap = 0.16;
	double midLossCap = 0.26;
	double heroAttackOdds = 0.64;
	double townCaptureOdds = 0.78;
	double townDefendOdds = 0.60;
	double collectorOdds = 0.88;
	double collectorLossCap = 0.14;
};

struct MarshalState
{
	ObjectId general = NoObject;
	ObjectId goalObject = NoObject;
	int goalDay = 0;
	std::map<std::pair<ObjectId, ObjectId>, int> stuckCarries;
	std::map<std::pair<ObjectId, ObjectId>, int> stuckObjects;
	std::map<std::pair<ObjectId, Tile>, int> stuckTiles;
};

std::vector<Order> planMarshalDay(const Rulebook & rulebook, Position position, MarshalState & state, const MarshalOptions & options = {});

class Marshal : public Planner
{
public:
	Marshal(Scout scout, std::shared_ptr<const Meeting> meeting, MarshalOptions options = {});

	TurnReport takeTurn(Game & game) override;

private:
	bool playRound(Game & game, int round, TurnReport & report);

	Scout scout;
	std::shared_ptr<const Meeting> meeting;
	MarshalOptions options;
	MarshalState state;
};

}
