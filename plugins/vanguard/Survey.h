#pragma once

#include "vanguard/sim/start.h"

#include "lib/constants/EntityIdentifiers.h"
#include "lib/int3.h"

#include <vector>

VCMI_LIB_NAMESPACE_BEGIN
class CCallback;
VCMI_LIB_NAMESPACE_END

class Foes;

struct WorldViewPing
{
	int day = 0;
	int3 pos;
	Obj id = Obj::NO_OBJ;
	si32 subId = -1;
	PlayerColor owner = PlayerColor::CANNOT_DETERMINE;
};

vanguard::sim::Start survey(CCallback & cb, PlayerColor player, const Foes & foes, bool pastFog, const std::vector<WorldViewPing> & worldViewPings = {});
