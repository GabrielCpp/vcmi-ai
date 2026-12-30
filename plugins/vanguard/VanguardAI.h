#pragma once

#include "lib/callback/CAdventureAI.h"

#include "Busy.h"
#include "Foes.h"
#include "Handover.h"
#include "Survey.h"

#include "vanguard/planner.h"
#include "vanguard/bred/campaigner.h"
#include "vanguard/chooser/chooser.h"

VCMI_LIB_NAMESPACE_BEGIN
class AsyncRunner;
VCMI_LIB_NAMESPACE_END

class VanguardAI : public CAdventureAI
{
public:
	VanguardAI();
	~VanguardAI() override;

	std::string getBattleAIName() const override;

	void initGameInterface(std::shared_ptr<Environment> env, std::shared_ptr<CCallback> callback) override;
	void yourTurn(QueryID queryID) override;
	void finish() override;

	void heroGotLevel(const CGHeroInstance * hero, PrimarySkill pskill, std::vector<SecondarySkill> & skills, QueryID queryID) override;
	void commanderGotLevel(const CCommanderInstance * commander, std::vector<ui32> skills, QueryID queryID) override;
	void showBlockingDialog(const std::string & text, const std::vector<Component> & components, QueryID askID, const int soundID, bool selection, bool cancel, bool safeToAutoaccept) override;
	void showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removableUnits, QueryID queryID, const MetaString & customTitle) override;
	void showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID askID) override;
	void showMapObjectSelectDialog(QueryID askID, const Component & icon, const MetaString & title, const MetaString & description, const std::vector<ObjectInstanceID> & objects) override;
	void showWorldViewEx(const std::vector<ObjectPosInfo> & objectPositions, bool showTerrain) override;
	std::optional<BattleAction> makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState) override;

	void showRecruitmentDialog(const CGDwelling * dwelling, const CArmedInstance * dst, int level, QueryID queryID) override;
	void showTavernWindow(const CGObjectInstance * object, const CGHeroInstance * visitor, QueryID queryID) override;
	void showMarketWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID) override;
	void showUniversityWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID) override;
	void heroExchangeStarted(ObjectInstanceID hero1, ObjectInstanceID hero2, QueryID queryID) override;

	void battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed) override;
	void battleEnd(const BattleID & battleID, const BattleResult * br, QueryID queryID) override;
	void battleEnded() override;

	void playerBlocked(int reason, bool start) override;
	void heroVisit(const CGHeroInstance * visitor, const CGObjectInstance * visitedObj, bool start) override;
	void requestSent(const CPackForServer * pack, int requestID) override;
	void requestRealized(PackageApplied * pa) override;
	void gameOver(PlayerColor player, const EVictoryLossCheckResult & victoryLossCheckResult) override;

private:
	void later(const std::string & what, std::function<void()> task);
	void answerLater(const std::string & what, QueryID query, int selection);
	void answer(QueryID query, int selection);
	std::function<bool(ObjectInstanceID)> seen();
	int pickSkill(ObjectInstanceID heroId, const std::vector<SecondarySkill> & skills);
	void saveStart();
	void choosePlanner();
	vanguard::sim::Campaigner::Scout makeScout();
	void takeTurn();
	void endTurn();

	std::shared_ptr<CCallback> cb;
	std::unique_ptr<AsyncRunner> tasks;
	struct Attack
	{
		int64_t ours = 0;
		std::vector<vanguard::Troop> theirs;
	};

	vanguard::sim::Rivalry rivalry;
	Busy busy;
	Foes foes;
	Handover handover;
	std::optional<Attack> attack;
	BattleSide fighting{};
	std::set<ObjectInstanceID> visited;
	ObjectInstanceID activeVisitor;
	std::mutex visitedMx;
	std::vector<WorldViewPing> worldViewPings;
	std::mutex worldViewMx;
	bool started = false;
	std::unique_ptr<vanguard::Planner> planner;
	vanguard::sim::Campaigner * campaigner = nullptr;
	vanguard::sim::Chooser * chooser = nullptr;
};
