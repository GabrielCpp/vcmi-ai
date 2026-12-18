#include "StdInc.h"
#include "Handover.h"

void Handover::expect(const Transfer & transfer)
{
	std::lock_guard lock(mx);
	pending = transfer;
}

void Handover::forget()
{
	std::lock_guard lock(mx);
	pending.reset();
}

std::optional<Transfer> Handover::claim(ObjectInstanceID one, ObjectInstanceID other)
{
	std::lock_guard lock(mx);
	if(!pending)
		return std::nullopt;
	const bool forward = pending->from == one && pending->to == other;
	const bool backward = pending->from == other && pending->to == one;
	if(!forward && !backward)
		return std::nullopt;
	std::optional<Transfer> out = pending;
	pending.reset();
	return out;
}

void Handover::expectPortal(ObjectInstanceID town)
{
	std::lock_guard lock(mx);
	portalTown = town;
}

void Handover::forgetPortal()
{
	std::lock_guard lock(mx);
	portalTown.reset();
}

std::optional<ObjectInstanceID> Handover::claimPortal(const std::vector<ObjectInstanceID> & choices)
{
	std::lock_guard lock(mx);
	if(!portalTown)
		return std::nullopt;
	const ObjectInstanceID wanted = *portalTown;
	portalTown.reset();
	for(const ObjectInstanceID & each : choices)
		if(each == wanted)
			return each;
	return std::nullopt;
}
