#pragma once

#include "vanguard/sim/start.h"

#include "lib/constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN
class CCallback;
VCMI_LIB_NAMESPACE_END

class Foes;

vanguard::sim::Start survey(CCallback & cb, PlayerColor player, const Foes & foes, bool pastFog);
