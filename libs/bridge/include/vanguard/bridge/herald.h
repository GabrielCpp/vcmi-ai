#pragma once

#include "vanguard/game.h"
#include "vanguard/planner.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"

#include <set>
#include <vector>

namespace vanguard::sim
{

constexpr double StrikeCeiling = 0.995;
constexpr double StrikeFloor = 0.985;

class Herald
{
public:
	Herald(const Atlas & atlas, Game & game, const Meeting & meeting, double caution, double strikeBar, int lead, bool looksAgain, int quester = -1, bool autoRally = true);

	TurnReport carryOut(const std::vector<Order> & orders);
	bool sawMore() const;

private:
	const Atlas & atlas;
	const Start & start;
	Game & game;
	const Meeting & meeting;
	double caution;
	double strikeBar;
	int lead;
	bool looksAgain;
	int quester;
	bool autoRally;
	bool stale = true;
	bool scouted = false;
	TurnReport report;
	struct Summons
	{
		int captain = 0;
		int seat = 0;
	};

	std::vector<ObjectId> heroes;
	std::vector<Node> at;
	std::vector<Summons> summoned;
	std::set<int> halted;
	std::set<int> levied;
	std::set<int> failedStations;
	std::set<ObjectId> looked;
	std::set<Tile> clearedTiles;
	std::set<int> carriers;
	bool isCarrier(ObjectId hero) const;

	void give(const Sell & sell);
	void give(const Buy & buy);
	void give(const Raise & raise);
	void give(const Call & call);
	void answer(bool last);
	void give(const Levy & levy);
	void give(const Study & study);
	void give(const Forge & forge);
	void give(const Shop & shop);
	void give(const Cast & cast);
	void give(const Refit & refit);
	void give(const Station & station);
	void give(const Kit & kit);
	bool marches(int captain);
	void give(const Venture & venture);
	void strike();
	bool sheltered(const Guard & guard, double after) const;
	bool dares(const Leg & leg) const;
	void give(const Leg & leg);
	void give(const Carry & order);
	ObjectId general() const;
	bool arrive(const Aim & aim);
	void muster();
	void rally(ObjectId chief);
};

}
