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
