#pragma once

#include <AIGateway.h>

class Seasoned : public NK2AI::AIGateway
{
public:
	Seasoned(int profile, double surrenderBelow);

	void initGameInterface(std::shared_ptr<Environment> env, std::shared_ptr<CCallback> callback) override;
	std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState) override;

private:
	int profile;
	double surrenderBelow;
};
