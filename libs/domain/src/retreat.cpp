#include "vanguard/retreat.h"

namespace vanguard
{

namespace
{

constexpr double HeroFleeRatio = 0.45;
constexpr double HopelessRatio = 0.15;
constexpr double NeutralFleeRatio = 0.25;
constexpr double SurrenderValueRatio = 0.85;
constexpr int64_t MajorArmyFloor = 8000;
constexpr int64_t SurrenderMinArmy = 8000;
constexpr int64_t SurrenderMajorArmy = 20000;
constexpr int64_t HireReserve = 2500;

}

RetreatVerdict decideRetreat(const BattleSituation & situation)
{
	if(!situation.canRetreat && !situation.canSurrender)
		return RetreatVerdict::Fight;
	if(situation.enemyStrength <= 0)
		return RetreatVerdict::Fight;

	const double ratio = static_cast<double>(situation.ourStrength) / static_cast<double>(situation.enemyStrength);
	if(situation.hasEnemyHero)
	{
		if(ratio >= HeroFleeRatio)
			return RetreatVerdict::Fight;
		if(situation.canSurrender && situation.surrenderCost >= 0 && situation.gold >= situation.surrenderCost)
		{
			const bool affordable = situation.gold - situation.surrenderCost >= HireReserve || situation.ourStrength >= SurrenderMajorArmy;
			const bool worthCost = situation.ourStrength >= SurrenderMinArmy
				&& static_cast<double>(situation.surrenderCost) <= static_cast<double>(situation.ourStrength) * SurrenderValueRatio;
			if(affordable && worthCost)
				return RetreatVerdict::Surrender;
		}
		if(situation.ourStrength >= MajorArmyFloor && ratio >= HopelessRatio)
			return RetreatVerdict::Fight;
		if(situation.canRetreat)
			return RetreatVerdict::Retreat;
		return RetreatVerdict::Fight;
	}

	if(situation.canRetreat && ratio < NeutralFleeRatio && situation.ourStrength < MajorArmyFloor && (situation.heroLevel >= 3 || situation.artifacts >= 2))
		return RetreatVerdict::Retreat;
	return RetreatVerdict::Fight;
}

}
