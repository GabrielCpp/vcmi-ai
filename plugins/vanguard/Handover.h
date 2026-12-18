#pragma once

#include "lib/constants/EntityIdentifiers.h"

#include <mutex>
#include <optional>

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

private:
	std::mutex mx;
	std::optional<Transfer> pending;
	std::optional<ObjectInstanceID> portalTown;
};
