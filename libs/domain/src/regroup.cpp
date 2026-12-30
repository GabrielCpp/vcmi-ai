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

std::vector<Shift> expeditionPeel(std::vector<KitStack> expedition, std::vector<KitStack> vault, int slots, int minSpeed, int primaryFaction)
{
	if(expedition.size() <= 1 || slots <= 0)
		return {};
	int64_t initialPower = 0;
	int64_t undeadPower = 0;
	for(const KitStack & stack : expedition)
	{
		const int64_t power = stack.count * stack.worth;
		initialPower += power;
		if(stack.undead)
			undeadPower += power;
	}
	if(initialPower <= 0)
		return {};

	const bool livingCore = undeadPower * 2 <= initialPower;
	int chosenFaction = primaryFaction;
	if(chosenFaction < 0)
	{
		int64_t bestPower = -1;
		for(const KitStack & candidate : expedition)
		{
			if(livingCore && candidate.undead)
				continue;
			int64_t sum = 0;
			for(const KitStack & other : expedition)
				if(other.faction == candidate.faction)
					sum += other.count * other.worth;
			if(sum > bestPower)
			{
				bestPower = sum;
				chosenFaction = candidate.faction;
			}
		}
	}

	const auto distinctFactions = [](const std::vector<KitStack> & army)
	{
		std::vector<int> seen;
		for(const KitStack & stack : army)
			if(std::find(seen.begin(), seen.end(), stack.faction) == seen.end())
				seen.push_back(stack.faction);
		return static_cast<int>(seen.size());
	};

	const auto freeVaultSlot = [&](const std::vector<KitStack> & currentVault)
	{
		for(int slot = 0; slot < slots; ++slot)
		{
			const bool occupied = std::any_of(currentVault.begin(), currentVault.end(), [slot](const KitStack & each)
			{
				return each.slot == slot;
			});
			if(!occupied)
				return slot;
		}
		return NoSlot;
	};

	std::stable_sort(expedition.begin(), expedition.end(), [&](const KitStack & one, const KitStack & other)
	{
		const bool oneSlow = one.speed > 0 && one.speed < minSpeed;
		const bool otherSlow = other.speed > 0 && other.speed < minSpeed;
		if(oneSlow != otherSlow)
			return oneSlow;
		if(oneSlow && one.speed != other.speed)
			return one.speed < other.speed;
		const bool oneUndeadSpoiler = livingCore && one.undead;
		const bool otherUndeadSpoiler = livingCore && other.undead;
		if(oneUndeadSpoiler != otherUndeadSpoiler)
			return oneUndeadSpoiler;
		return one.count * one.worth < other.count * other.worth;
	});

	std::vector<Shift> shifts;
	int64_t remainingPower = initialPower;
	for(size_t i = 0; i < expedition.size();)
	{
		if(expedition.size() <= 1)
			break;
		const KitStack stack = expedition[i];
		const int64_t power = stack.count * stack.worth;
		const bool slowDrag = stack.speed > 0 && stack.speed < minSpeed && power * 100 <= initialPower * 22;
		const bool undeadDrag = livingCore && stack.undead && power * 100 <= initialPower * 18;
		const bool factionDrag = distinctFactions(expedition) >= 3 && stack.faction != chosenFaction && power * 100 <= initialPower * 12;
		if((!slowDrag && !undeadDrag && !factionDrag) || (remainingPower - power) * 100 < initialPower * 70)
		{
			++i;
			continue;
		}

		const auto match = std::find_if(vault.begin(), vault.end(), [&](const KitStack & held)
		{
			return held.kind == stack.kind;
		});
		if(match != vault.end())
		{
			match->count += stack.count;
			shifts.push_back({stack.slot, match->slot, stack.count, false});
			remainingPower -= power;
			expedition.erase(expedition.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		if(const int free = freeVaultSlot(vault); free != NoSlot)
		{
			vault.push_back({free, stack.kind, stack.count, stack.worth, stack.speed, stack.faction, stack.undead});
			shifts.push_back({stack.slot, free, stack.count, false});
			remainingPower -= power;
			expedition.erase(expedition.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}
		++i;
	}
	return shifts;
}

}
