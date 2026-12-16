#include "StdInc.h"

#include "Seasoned.h"

#include "BattleLog.h"
#include "Keepsake.h"

#include <Engine/Nullkiller.h>
#include <Engine/Settings.h>
#include <lib/battle/BattleAction.h>
#include <lib/battle/BattleStateInfoForRetreat.h>
#include <lib/battle/CPlayerBattleCallback.h>
#include <lib/constants/StringConstants.h>
#include <lib/mapObjects/CGHeroInstance.h>

Seasoned::Seasoned(int profile, double surrenderBelow, std::string battleAi)
	: profile(profile)
	, surrenderBelow(surrenderBelow)
	, battleAi(std::move(battleAi))
{
}

void Seasoned::yourTurn(QueryID queryID)
{
	keepMorning(*cc);
	NK2AI::AIGateway::yourTurn(queryID);
}

std::string Seasoned::getBattleAIName() const
{
	return battleAi.empty() ? NK2AI::AIGateway::getBattleAIName() : battleAi;
}

void Seasoned::battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed)
{
	logBattleHeroes(playerID, hero1, hero2);
	NK2AI::AIGateway::battleStart(battleID, army1, army2, tile, hero1, hero2, side, replayAllowed);
}

void Seasoned::heroVisit(const CGHeroInstance * visitor, const CGObjectInstance * visitedObj, bool start)
{
	if(start)
		logVisit(playerID, visitor, visitedObj);
	NK2AI::AIGateway::heroVisit(visitor, visitedObj, start);
}

void Seasoned::initGameInterface(std::shared_ptr<Environment> env, std::shared_ptr<CCallback> callback)
{
	NK2AI::AIGateway::initGameInterface(env, callback);
	if(profile >= 0)
		nullkiller->settings = std::make_unique<NK2AI::Settings>(profile);
	logAi->info("Vanguard %s: Nullkiller2 base with the %s profile, fighting with %s", playerID.toString(), profile >= 0 ? GameConstants::DIFFICULTY_NAMES[profile] : "game's", getBattleAIName());
}

std::optional<BattleAction> Seasoned::makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState)
{
	if(surrenderBelow > 0 && battleState.canSurrender && battleState.ourHero && battleState.enemyHero && !battleState.ourHero->patrol.patrolling)
	{
		const double ratio = static_cast<double>(battleState.getOurStrength()) / std::max<double>(1.0, static_cast<double>(battleState.getEnemyStrength()));
		const int cost = cc->getBattle(battleID)->battleGetSurrenderCost();
		if(ratio < surrenderBelow && cost >= 0 && cc->getResourceAmount(EGameResID::GOLD) >= cost)
		{
			logAi->info("Vanguard %s surrenders %s for %d gold at strength ratio %.2f", playerID.toString(), battleState.ourHero->getNameTranslated(), cost, ratio);
			return BattleAction::makeSurrender(battleState.ourSide);
		}
	}
	return NK2AI::AIGateway::makeSurrenderRetreatDecision(battleID, battleState);
}
