#include "vanguard/sim/army.h"

#include "vanguard/regroup.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace vanguard::sim
{

namespace
{

std::vector<Stack> stacksOf(const Army & army)
{
	std::vector<Stack> stacks;
	for(int slot = 0; slot < ArmySlots; ++slot)
	{
		const Troop & troop = army.troops[slot];
		if(troop.strength > 0)
			stacks.push_back({slot, troop.kind, troop.strength, 1});
	}
	return stacks;
}

}

Army::Army(int64_t strength)
{
	if(strength > 0)
		troops[0] = Troop{NoKind, strength};
}

int64_t Army::total() const
{
	int64_t sum = 0;
	for(const Troop & troop : troops)
		sum += troop.strength;
	return sum;
}

bool Army::empty() const
{
	return total() <= 0;
}

Troop Army::weakest() const
{
	Troop least;
	for(const Troop & troop : troops)
		if(troop.strength > 0 && (least.strength <= 0 || troop.strength < least.strength))
			least = troop;
	return least;
}

Troop Army::take(int kind, int64_t strength)
{
	for(Troop & troop : troops)
	{
		if(troop.strength <= 0 || troop.kind != kind)
			continue;
		const Troop taken{kind, std::min(troop.strength, strength)};
		troop.strength -= taken.strength;
		if(troop.strength <= 0)
			troop = Troop{};
		return taken;
	}
	return Troop{};
}

int64_t Army::lose(double share)
{
	int64_t lost = 0;
	for(Troop & troop : troops)
	{
		if(troop.strength <= 0)
			continue;
		const int64_t fallen = std::clamp<int64_t>(std::llround(static_cast<double>(troop.strength) * share), 0, troop.strength);
		troop.strength -= fallen;
		lost += fallen;
		if(troop.strength <= 0)
			troop = Troop{};
	}
	return lost;
}

void pass(Army & giver, Army & receiver)
{
	if(giver.empty())
		return;
	for(const Shift & shift : regroup(stacksOf(giver), stacksOf(receiver), ArmySlots, NoSlot))
	{
		Troop & from = giver.troops[shift.from];
		Troop & to = receiver.troops[shift.to];
		if(shift.swap)
		{
			std::swap(from, to);
			continue;
		}
		to = Troop{from.kind, to.strength + from.strength};
		from = Troop{};
	}
}

bool join(Army & army, Troop troop)
{
	Army offered;
	offered.troops[0] = troop;
	pass(offered, army);
	return offered.troops[0] != troop;
}

}
