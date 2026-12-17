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

private:
	std::mutex mx;
	std::optional<Transfer> pending;
};
