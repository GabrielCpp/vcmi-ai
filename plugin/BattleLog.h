#pragma once

VCMI_LIB_NAMESPACE_BEGIN
class CGHeroInstance;
class PlayerColor;
VCMI_LIB_NAMESPACE_END

void logBattleHeroes(const PlayerColor & player, const CGHeroInstance * attacker, const CGHeroInstance * defender);
