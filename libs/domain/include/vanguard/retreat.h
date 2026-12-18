#pragma once

#include <cstdint>

namespace vanguard
{

struct BattleSituation
{
	int64_t ourStrength = 0;
	int64_t enemyStrength = 0;
	int heroLevel = 1;
	int artifacts = 0;
	bool hasEnemyHero = false;
	bool canRetreat = false;
	bool canSurrender = false;
	int64_t surrenderCost = 0;
	int64_t gold = 0;
};

enum class RetreatVerdict
{
	Fight,
	Retreat,
	Surrender
};

RetreatVerdict decideRetreat(const BattleSituation & situation);

}
