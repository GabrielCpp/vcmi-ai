#pragma once

#include "lib/constants/EntityIdentifiers.h"
#include "lib/int3.h"
#include "lib/mapObjects/MiscObjects.h"

#include <mutex>
#include <optional>
#include <vector>

struct Transfer
{
	ObjectInstanceID from;
	ObjectInstanceID to;
	SlotID keep;
};

class Handover
{
public:
	void expect(const Transfer & transfer);
	void forget();
	std::optional<Transfer> claim(ObjectInstanceID one, ObjectInstanceID other);
	void expectPortal(ObjectInstanceID town);
	void forgetPortal();
	std::optional<ObjectInstanceID> claimPortal(const std::vector<ObjectInstanceID> & choices);
	void expectTeleport(const int3 & exitPos);
	void forgetTeleport();
	std::optional<int> claimTeleport(const TTeleportExitsList & exits);

private:
	std::mutex mx;
	std::optional<Transfer> pending;
	std::optional<ObjectInstanceID> portalTown;
	std::optional<int3> teleportExit;
};
