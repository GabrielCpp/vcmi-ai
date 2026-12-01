#include "StdInc.h"
#include "Troops.h"

#include "vanguard/regroup.h"

#include "lib/CCreatureHandler.h"
#include "lib/callback/CCallback.h"
#include "lib/constants/NumericConstants.h"
#include "lib/mapObjects/army/CArmedInstance.h"

namespace
{

std::vector<vanguard::Stack> stacksOf(const CArmedInstance & army)
{
	std::vector<vanguard::Stack> stacks;
	for(const auto & slot : army.Slots())
	{
		stacks.push_back({
			slot.first.getNum(),
			slot.second->getCreatureID().getNum(),
			static_cast<int>(slot.second->getCount()),
			static_cast<int64_t>(slot.second->getCreature()->getAIValue()),
		});
	}
	return stacks;
}

}

bool makeRoom(CCallback & cb, const CArmedInstance & army, CreatureID creature, int count, const std::function<void()> & settled)
{
	if(army.getSlotFor(creature).validSlot())
		return true;
	const std::vector<vanguard::Stack> bought{{0, creature.getNum(), count, static_cast<int64_t>(creature.toCreature()->getAIValue())}};
	const std::vector<vanguard::Shift> shifts = vanguard::regroup(bought, stacksOf(army), GameConstants::ARMY_SIZE, vanguard::NoSlot);
	if(shifts.empty())
		return false;
	const SlotID weakest(shifts.front().to);
	logAi->info("Vanguard dismisses %d of %s to make room for %d of %s", army.getStackCount(weakest), army.getCreature(weakest)->getNamePluralTextID(), count, creature.toCreature()->getNamePluralTextID());
	cb.dismissCreature(&army, weakest);
	settled();
	return true;
}

void regroup(CCallback & cb, const CArmedInstance & giver, const CArmedInstance & receiver, SlotID keep, const std::function<void()> & settled)
{
	const std::vector<vanguard::Shift> shifts = vanguard::regroup(stacksOf(giver), stacksOf(receiver), GameConstants::ARMY_SIZE, keep.getNum());
	for(const vanguard::Shift & shift : shifts)
	{
		const SlotID from(shift.from);
		const SlotID to(shift.to);
		if(shift.count != giver.getStackCount(from))
			cb.splitStack(&giver, &receiver, from, to, receiver.getStackCount(to) + shift.count);
		else if(shift.swap || receiver.slotEmpty(to))
			cb.swapCreatures(&giver, &receiver, from, to);
		else
			cb.mergeStacks(&giver, &receiver, from, to);
		settled();
	}
}
