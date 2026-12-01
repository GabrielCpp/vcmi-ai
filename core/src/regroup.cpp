#include "vanguard/regroup.h"

#include <algorithm>

namespace vanguard
{

namespace
{

int64_t total(const Stack & stack)
{
	return stack.count * stack.worth;
}

int freeSlot(const std::vector<Stack> & army, int slots)
{
	for(int slot = 0; slot < slots; ++slot)
	{
		const bool taken = std::any_of(army.begin(), army.end(), [slot](const Stack & stack)
		{
			return stack.slot == slot;
		});
		if(!taken)
			return slot;
	}
	return NoSlot;
}

}

std::vector<Shift> regroup(std::vector<Stack> giver, std::vector<Stack> receiver, int slots, int keep)
{
	std::stable_sort(giver.begin(), giver.end(), [](const Stack & one, const Stack & other)
	{
		return total(one) > total(other);
	});
	std::stable_partition(giver.begin(), giver.end(), [&receiver](const Stack & stack)
	{
		return std::any_of(receiver.begin(), receiver.end(), [&stack](const Stack & held)
		{
			return held.kind == stack.kind;
		});
	});

	std::vector<Shift> shifts;
	bool stays = false;
	for(const Stack & stack : giver)
	{
		const auto home = std::find_if(receiver.begin(), receiver.end(), [&stack](const Stack & held)
		{
			return held.kind == stack.kind;
		});
		if(home != receiver.end())
		{
			home->count += stack.count;
			shifts.push_back({stack.slot, home->slot, stack.count, false});
			continue;
		}
		if(const int free = freeSlot(receiver, slots); free != NoSlot)
		{
			receiver.push_back({free, stack.kind, stack.count, stack.worth});
			shifts.push_back({stack.slot, free, stack.count, false});
			continue;
		}
		stays = true;
		const auto weakest = std::min_element(receiver.begin(), receiver.end(), [](const Stack & one, const Stack & other)
		{
			return total(one) < total(other);
		});
		if(weakest == receiver.end() || total(*weakest) >= total(stack))
			continue;
		shifts.push_back({stack.slot, weakest->slot, stack.count, true});
		*weakest = Stack{weakest->slot, stack.kind, stack.count, stack.worth};
	}

	if(stays || keep == NoSlot)
		return shifts;
	const auto held = std::find_if(shifts.begin(), shifts.end(), [keep](const Shift & shift)
	{
		return shift.from == keep;
	});
	if(held != shifts.end() && --held->count == 0)
		shifts.erase(held);
	return shifts;
}

}
