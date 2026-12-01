#pragma once

#include "lib/constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN
class CCallback;
class CArmedInstance;
VCMI_LIB_NAMESPACE_END

bool makeRoom(CCallback & cb, const CArmedInstance & army, CreatureID creature, int count, const std::function<void()> & settled);
void regroup(CCallback & cb, const CArmedInstance & giver, const CArmedInstance & receiver, SlotID keep, const std::function<void()> & settled);
