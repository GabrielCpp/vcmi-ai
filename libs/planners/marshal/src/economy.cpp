#include "economy.h"

#include <algorithm>
#include <limits>

namespace vanguard::sim::marshal
{

namespace
{

bool replaced(const TownSpec & town, const Seat & seat, int buildingId)
{
	for(size_t i = 0; i < town.buildings.size(); ++i)
		if(seat.built[i] && town.buildings[i].replaces == buildingId)
			return true;
	return false;
}

int livingHeroes(const Position & position)
{
	int count = 0;
	for(const Captain & hero : position.captains)
		count += hero.alive ? 1 : 0;
	return count;
}

int ownedTowns(const Rulebook & rulebook, const Position & position)
{
	int count = 0;
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		count += rulebook.holds(position, seat) ? 1 : 0;
	return count;
}

int capitolSeat(const Rulebook & rulebook, const Position & position)
{
	const Start & start = rulebook.atlas().start();
	int best = -1;
	int64_t bestIncome = -1;
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
	{
		if(!rulebook.holds(position, seat))
			continue;
		const TownSpec & town = start.towns[seat];
		int64_t inc = 0;
		for(size_t i = 0; i < town.buildings.size(); ++i)
			if(position.seats[seat].built[i] && !replaced(town, position.seats[seat], town.buildings[i].id))
				inc += town.buildings[i].daily[Res::Gold];
		if(best < 0 || inc > bestIncome)
		{
			best = seat;
			bestIncome = inc;
		}
	}
	return best;
}

int stepToward(const Rulebook & rulebook, const Position & position, int seat, int goal, int depth = 0)
{
	if(depth > 16 || goal < 0)
		return -1;
	const Atlas & atlas = rulebook.atlas();
	const TownSpec & town = atlas.start().towns[seat];
	if(goal >= static_cast<int>(town.buildings.size()) || position.seats[seat].built[goal])
		return -1;
	if(rulebook.heldElsewhere(position, seat, goal))
		return -1;
	if(rulebook.needsMet(position, seat, goal))
		return goal;
	for(const int needId : town.buildings[goal].needs)
	{
		const int need = atlas.buildingIndex(seat, needId);
		if(need < 0)
			return -1;
		if(!position.seats[seat].built[need])
			return stepToward(rulebook, position, seat, need, depth + 1);
	}
	return -1;
}

int findHallAt(const TownSpec & town, const Seat & state, int64_t dailyGold)
{
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
	{
		const BuildingSpec & b = town.buildings[i];
		if(!state.built[i] && !replaced(town, state, b.id) && b.daily[Res::Gold] == dailyGold)
			return i;
	}
	return -1;
}

int findFortAt(const TownSpec & town, const Seat & state, int fortLevel)
{
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
	{
		const BuildingSpec & b = town.buildings[i];
		if(!state.built[i] && !replaced(town, state, b.id) && b.fort == fortLevel)
			return i;
	}
	return -1;
}

int findGuildAt(const TownSpec & town, const Seat & state, int guildLevel)
{
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
	{
		const BuildingSpec & b = town.buildings[i];
		if(!state.built[i] && !replaced(town, state, b.id) && b.guild == guildLevel)
			return i;
	}
	return -1;
}

int findMarket(const TownSpec & town, const Seat & state)
{
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
		if(!state.built[i] && town.buildings[i].market)
			return i;
	return -1;
}

int findDwelling(const TownSpec & town, const Seat & state, int tier, bool upgraded)
{
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
	{
		const BuildingSpec & b = town.buildings[i];
		if(state.built[i] || replaced(town, state, b.id) || b.level != tier)
			continue;
		const bool isUp = b.replaces >= 0;
		if(isUp == upgraded)
			return i;
	}
	return -1;
}

int findHorde(const TownSpec & town, const Seat & state)
{
	for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
		if(!state.built[i] && town.buildings[i].hordeLevel >= 2)
			return i;
	return -1;
}

int64_t waitingValue(const Rulebook & rulebook, const Position & position, int seat, int minLevel)
{
	const TownSpec & town = rulebook.atlas().start().towns[seat];
	const Seat & state = position.seats[seat];
	int64_t cost = 0;
	for(int level = minLevel; level < static_cast<int>(state.waiting.size()); ++level)
	{
		if(state.waiting[level] <= 0)
			continue;
		const int dw = rulebook.dwellingOf(position, seat, level);
		if(dw < 0)
			continue;
		cost += town.buildings[dw].unitCost[Res::Gold] * state.waiting[level];
	}
	return cost;
}

bool generalHasSpell(const Position & position, int general, const std::string & name)
{
	if(general < 0 || general >= static_cast<int>(position.captains.size()) || !position.captains[general].alive)
		return false;
	for(const KnownSpell & sp : position.captains[general].spells)
		if(sp.key == name || sp.key == "core:" + name)
			return true;
	return false;
}

std::vector<int> buildRoadmap(const Rulebook & rulebook, const Position & position, int seat, bool isCapitol, bool needMagic)
{
	const TownSpec & town = rulebook.atlas().start().towns[seat];
	const Seat & state = position.seats[seat];
	std::vector<int> goals;
	auto add = [&](int idx)
	{
		if(idx >= 0 && std::find(goals.begin(), goals.end(), idx) == goals.end())
			goals.push_back(idx);
	};

	const int day = position.day;
	const int dayOfWeek = ((day - 1) % 7) + 1;
	const bool threatened = townThreatened(rulebook, position, seat, 3);

	if(isCapitol)
	{
		add(findHallAt(town, state, 1000));
		if(day <= 7)
		{
			if(dayOfWeek >= 5)
				add(findFortAt(town, state, 2));
			add(findHallAt(town, state, 2000));
			add(findMarket(town, state));
			add(findGuildAt(town, state, 1));
			add(findFortAt(town, state, 2));
			for(int tier = 0; tier <= 3; ++tier)
				add(findDwelling(town, state, tier, false));
			add(findDwelling(town, state, 0, true));
			add(findDwelling(town, state, 1, true));
		}
		else if(day <= 14)
		{
			add(findHallAt(town, state, 2000));
			if(dayOfWeek >= 5)
				add(findFortAt(town, state, 3));
			add(findHallAt(town, state, 4000));
			add(findFortAt(town, state, 3));
			for(int tier = 3; tier <= 5; ++tier)
				add(findDwelling(town, state, tier, false));
			add(findGuildAt(town, state, 2));
			add(findDwelling(town, state, 6, false));
		}
		else
		{
			add(findHallAt(town, state, 2000));
			add(findHallAt(town, state, 4000));
			add(findFortAt(town, state, 3));
			add(findDwelling(town, state, 6, false));
			add(findDwelling(town, state, 5, false));
			add(findDwelling(town, state, 4, false));
			add(findGuildAt(town, state, 2));
			add(findGuildAt(town, state, 3));
			add(findGuildAt(town, state, 4));
			add(findGuildAt(town, state, 5));
			add(findDwelling(town, state, 6, true));
			add(findDwelling(town, state, 5, true));
			add(findDwelling(town, state, 4, true));
			add(findDwelling(town, state, 3, false));
			const int64_t allTroops = waitingValue(rulebook, position, seat, 0);
			if(position.purse[Res::Gold] >= allTroops + 15000)
			{
				add(findHorde(town, state));
				for(int tier = 3; tier >= 0; --tier)
				{
					add(findDwelling(town, state, tier, false));
					add(findDwelling(town, state, tier, true));
				}
			}
		}
	}
	else
	{
		add(findHallAt(town, state, 1000));
		add(findHallAt(town, state, 2000));
		add(findGuildAt(town, state, 1));
		add(findMarket(town, state));
		if(!threatened)
		{
			if(needMagic && day >= 14)
			{
				add(findGuildAt(town, state, 2));
				add(findGuildAt(town, state, 3));
				add(findGuildAt(town, state, 4));
				add(findGuildAt(town, state, 5));
			}
			const int cap = capitolSeat(rulebook, position);
			const int64_t mainWaiting = cap >= 0 ? waitingValue(rulebook, position, cap, 2) : 0;
			if(position.purse[Res::Gold] >= mainWaiting + 6000 && day >= 15)
			{
				add(findGuildAt(town, state, 2));
				add(findGuildAt(town, state, 3));
				add(findGuildAt(town, state, 4));
				add(findGuildAt(town, state, 5));
				add(findFortAt(town, state, 1));
				add(findFortAt(town, state, 2));
				add(findFortAt(town, state, 3));
				add(findDwelling(town, state, 6, false));
				add(findDwelling(town, state, 5, false));
				add(findDwelling(town, state, 4, false));
				add(findDwelling(town, state, 6, true));
				add(findDwelling(town, state, 5, true));
			}
		}
	}
	return goals;
}

bool fundCost(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, const Resources & cost, const Resources & protect, bool allowResourceBuy, int64_t maxBuyGold)
{
	if(position.purse.covers(cost))
		return true;
	const Rules & rules = rulebook.atlas().start().rules;
	Resources needBuy;
	int64_t buyGold = 0;
	for(int i = 0; i < ResCount; ++i)
	{
		if(i == static_cast<int>(Res::Gold))
			continue;
		const int64_t lack = std::max<int64_t>(0, cost.amount[i] - position.purse.amount[i]);
		if(lack > 0)
		{
			if(!allowResourceBuy || rules.price.amount[i] <= 0)
				return false;
			needBuy.amount[i] = lack;
			buyGold += lack * rules.price.amount[i];
		}
	}
	if(buyGold > maxBuyGold)
		return false;
	const int64_t totalGoldNeed = cost[Res::Gold] + buyGold;
	int64_t goldShort = std::max<int64_t>(0, totalGoldNeed - position.purse[Res::Gold]);
	if(goldShort > 0)
	{
		Resources sellable;
		int64_t maxGain = 0;
		for(int i = 0; i < ResCount; ++i)
		{
			if(i == static_cast<int>(Res::Gold) || rules.sale.amount[i] <= 0)
				continue;
			const int64_t keepAmt = std::max(cost.amount[i], protect.amount[i]);
			const int64_t spare = std::max<int64_t>(0, position.purse.amount[i] - keepAmt);
			sellable.amount[i] = spare;
			maxGain += spare * rules.sale.amount[i];
		}
		if(maxGain < goldShort)
			return false;
		const int order[6] = {
			static_cast<int>(Res::Mercury),
			static_cast<int>(Res::Sulfur),
			static_cast<int>(Res::Crystal),
			static_cast<int>(Res::Gems),
			static_cast<int>(Res::Wood),
			static_cast<int>(Res::Ore),
		};
		for(int idx : order)
		{
			if(goldShort <= 0)
				break;
			const int64_t spare = sellable.amount[idx];
			const int64_t rate = rules.sale.amount[idx];
			if(spare <= 0 || rate <= 0)
				continue;
			const int64_t units = std::min(spare, (goldShort + rate - 1) / rate);
			if(units > 0)
			{
				position.purse.amount[idx] -= units;
				position.purse[Res::Gold] += units * rate;
				orders.push_back(Sell{static_cast<Res>(idx), units});
				goldShort -= units * rate;
			}
		}
	}
	if(position.purse[Res::Gold] < totalGoldNeed)
		return false;
	for(int i = 0; i < ResCount; ++i)
	{
		if(needBuy.amount[i] > 0)
		{
			if(!rulebook.buy(position, static_cast<Res>(i), needBuy.amount[i]))
				return false;
			orders.push_back(Buy{static_cast<Res>(i), needBuy.amount[i]});
		}
	}
	return position.purse.covers(cost);
}

void recruitSeat(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int seat, int64_t keepGold, const Resources & protect, bool tradeForTroops)
{
	if(!rulebook.holds(position, seat))
		return;
	const TownSpec & town = rulebook.atlas().start().towns[seat];
	const int levels = static_cast<int>(position.seats[seat].waiting.size());
	for(int level = levels - 1; level >= 0; --level)
	{
		const int available = position.seats[seat].waiting[level];
		if(available <= 0)
			continue;
		const int dw = rulebook.dwellingOf(position, seat, level);
		if(dw < 0)
			continue;
		const Resources & unit = town.buildings[dw].unitCost;
		int count = available;
		if(tradeForTroops)
		{
			for(; count > 0; --count)
			{
				Resources total;
				for(int i = 0; i < ResCount; ++i)
					total.amount[i] = unit.amount[i] * count;
				total[Res::Gold] += keepGold;
				if(position.purse.covers(total))
					break;
				Resources exact;
				for(int i = 0; i < ResCount; ++i)
					exact.amount[i] = unit.amount[i] * count;
				Resources withKeep = exact;
				withKeep[Res::Gold] += keepGold;
				if(fundCost(rulebook, position, orders, withKeep, protect, false, 0))
					break;
			}
		}
		if(count <= 0)
			continue;
		const int before = position.seats[seat].waiting[level];
		rulebook.enlist(position, seat, level, count, keepGold);
		const int bought = before - position.seats[seat].waiting[level];
		if(bought > 0)
			orders.push_back(Levy{seat, level, bought});
	}
}

void equipTownHeroes(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int general, int64_t keepGold)
{
	const Start & start = rulebook.atlas().start();
	for(int captain = 0; captain < static_cast<int>(position.captains.size()); ++captain)
	{
		const Captain & hero = position.captains[captain];
		if(!hero.alive)
			continue;
		const int seat = rulebook.seatUnder(position, captain);
		if(seat < 0)
			continue;
		if(!hero.book && (captain == general || hero.army.total() >= 1000) && rulebook.teaches(position, captain))
		{
			if(position.purse[Res::Gold] - keepGold >= start.rules.bookCost && rulebook.bindBook(position, captain))
				orders.push_back(Study{captain, seat});
		}
		if(captain == general)
		{
			const std::vector<Machine> & machines = start.towns[seat].machines;
			for(int i = 0; i < static_cast<int>(machines.size()); ++i)
			{
				if(std::find(hero.machines.begin(), hero.machines.end(), machines[i].key) != hero.machines.end())
					continue;
				if(position.purse[Res::Gold] - keepGold >= machines[i].cost && rulebook.forge(position, captain, seat, i))
					orders.push_back(Forge{captain, seat, machines[i].key});
			}
		}
		if(position.day >= 8)
		{
			for(int kind : rulebook.refit(position, seat, keepGold))
				orders.push_back(Refit{seat, kind});
		}
	}
}

}

bool townThreatened(const Rulebook & rulebook, const Position & position, int seat, int withinDays)
{
	if(!rulebook.holds(position, seat))
		return false;
	const Atlas & atlas = rulebook.atlas();
	const Node home = atlas.seatNode(seat);
	const int64_t garrison = position.seats[seat].garrison.total();
	for(Node rival : atlas.rivals())
	{
		if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
			continue;
		const int eta = rulebook.threat(position, rival, home);
		if(eta >= 0 && eta <= withinDays && rulebook.meeting().chance(rulebook.guardAt(position, rival), garrison) >= 0.35)
			return true;
	}
	return false;
}

void runEconomy(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int general)
{
	const Start & start = rulebook.atlas().start();
	const int seats = static_cast<int>(position.seats.size());
	const int cap = capitolSeat(rulebook, position);

	Resources nextBuildReserve;
	int64_t holdForBuild = 0;

	const int towns = ownedTowns(rulebook, position);
	int targetHeroes = 3;
	if(position.day >= 15)
		targetHeroes = std::min(start.rules.heroCap, std::min(8, 4 + std::max(0, towns - 1) * 2));
	else if(position.day >= 8)
		targetHeroes = std::min(start.rules.heroCap, std::min(6, 4 + std::max(0, towns - 1)));
	else if(position.day >= 3)
		targetHeroes = std::min(start.rules.heroCap, 4);

	if(seats > 0 && start.rules.hireArmy >= 10000 && livingHeroes(position) < start.rules.heroCap)
	{
		if(position.purse[Res::Gold] < start.rules.hireCost[Res::Gold])
			fundCost(rulebook, position, orders, start.rules.hireCost, nextBuildReserve, false, 0);
		if(position.purse.covers(start.rules.hireCost))
		{
			if(cap >= 0 && cap < seats && rulebook.holds(position, cap) && !townThreatened(rulebook, position, cap, 1) && rulebook.hire(position, cap))
				orders.push_back(Call{cap});
			else
				for(int seat = 0; seat < seats; ++seat)
					if(rulebook.holds(position, seat) && !townThreatened(rulebook, position, seat, 1) && rulebook.hire(position, seat))
					{
						orders.push_back(Call{seat});
						break;
					}
		}
	}

	auto tryHireHero = [&](bool allowSell)
	{
		if(seats == 0 || position.hiredToday || livingHeroes(position) >= targetHeroes)
			return;
		const int64_t hireGold = start.rules.hireCost[Res::Gold];
		const int64_t extra = livingHeroes(position) >= 4 ? 1000 : 0;
		const int64_t minPurse = hireGold + extra;
		if(position.purse[Res::Gold] < minPurse && allowSell && livingHeroes(position) < 4)
		{
			Resources need = start.rules.hireCost;
			need[Res::Gold] = minPurse;
			fundCost(rulebook, position, orders, need, nextBuildReserve, false, 0);
		}
		if(position.purse[Res::Gold] < minPurse)
			return;
		if(cap >= 0 && cap < seats && rulebook.holds(position, cap) && !townThreatened(rulebook, position, cap, 1) && rulebook.hire(position, cap))
		{
			orders.push_back(Call{cap});
			return;
		}
		for(int seat = 0; seat < seats; ++seat)
			if(rulebook.holds(position, seat) && !townThreatened(rulebook, position, seat, 1) && rulebook.hire(position, seat))
			{
				orders.push_back(Call{seat});
				return;
			}
	};

	const bool needMagic = !generalHasSpell(position, general, "townPortal")
		|| (!generalHasSpell(position, general, "dimensionDoor") && !generalHasSpell(position, general, "fly"));

	for(int pass = 0; pass < 2; ++pass)
	{
		if(pass == 1)
			tryHireHero(position.day <= 14);
		for(int seat = 0; seat < seats; ++seat)
		{
			if(!rulebook.holds(position, seat))
				continue;
			const bool isCap = seat == cap;
			if((pass == 0) != isCap)
				continue;
			if(position.seats[seat].builtToday)
				continue;
			if(!isCap && livingHeroes(position) < std::min(targetHeroes, 4) && position.purse[Res::Gold] < start.rules.hireCost[Res::Gold] + 2000)
				continue;

			const std::vector<int> goals = buildRoadmap(rulebook, position, seat, isCap, needMagic);
			const TownSpec & town = start.towns[seat];
			bool built = false;
			int firstWanted = -1;
			for(int goal : goals)
			{
				const int step = stepToward(rulebook, position, seat, goal);
				if(step < 0)
					continue;
				if(firstWanted < 0)
					firstWanted = step;
				const Resources & cost = town.buildings[step].cost;
				const bool highPriority = town.buildings[step].daily[Res::Gold] >= 1000
					|| town.buildings[step].fort >= 2
					|| town.buildings[step].level >= 4
					|| town.buildings[step].guild >= 1
					|| town.buildings[step].market;
				if(position.purse.covers(cost))
				{
					if(rulebook.build(position, seat, step))
					{
						orders.push_back(Raise{seat, step});
						built = true;
						break;
					}
				}
				else if(highPriority)
				{
					const bool milestone = town.buildings[step].daily[Res::Gold] >= 2000
						|| town.buildings[step].fort >= 2
						|| town.buildings[step].level >= 5
						|| town.buildings[step].guild >= 3
						|| town.buildings[step].market;
					const int64_t maxBuy = milestone ? 6000 : 2000;
					if(fundCost(rulebook, position, orders, cost, nextBuildReserve, milestone, maxBuy) && rulebook.build(position, seat, step))
					{
						orders.push_back(Raise{seat, step});
						built = true;
						break;
					}
				}
				if(isCap && highPriority && step == firstWanted)
					break;
			}
			if(!built && firstWanted >= 0)
			{
				const Resources & cost = town.buildings[firstWanted].cost;
				for(int i = 0; i < ResCount; ++i)
					if(i != static_cast<int>(Res::Gold))
						nextBuildReserve.amount[i] = std::max(nextBuildReserve.amount[i], cost.amount[i]);
				const int64_t daily = std::max<int64_t>(500, position.income[Res::Gold]);
				if(isCap && position.day > 1)
				{
					const int64_t need = cost[Res::Gold];
					if(position.purse[Res::Gold] + daily * 2 >= need)
						holdForBuild = std::max(holdForBuild, std::max<int64_t>(0, need - daily));
				}
			}
		}
	}

	for(int seat = 0; seat < seats; ++seat)
	{
		if(!townThreatened(rulebook, position, seat, 1))
			continue;
		const int64_t gar = position.seats[seat].garrison.total();
		if(gar < 8000)
			continue;
		const Node home = rulebook.atlas().seatNode(seat);
		int64_t biggestFoe = 0;
		for(Node rival : rulebook.atlas().rivals())
		{
			if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
				continue;
			const int eta = rulebook.threat(position, rival, home);
			if(eta >= 0 && eta <= 1)
				biggestFoe = std::max(biggestFoe, rulebook.guardAt(position, rival));
		}
		if(biggestFoe > 0 && rulebook.meeting().chance(gar, biggestFoe) < 0.30)
			continue;
		bool defenderPresent = false;
		for(int c = 0; c < static_cast<int>(position.captains.size()); ++c)
			if(position.captains[c].alive && rulebook.seatUnder(position, c) == seat)
				defenderPresent = true;
		if(!defenderPresent && livingHeroes(position) < start.rules.heroCap && position.purse.covers(start.rules.hireCost))
		{
			if(rulebook.hire(position, seat))
				orders.push_back(Call{seat});
		}
	}

	tryHireHero(position.day <= 14);

	equipTownHeroes(rulebook, position, orders, general, holdForBuild);

	auto doomedTown = [&](int seat)
	{
		if(towns <= 1)
			return false;
		if(general >= 0 && rulebook.seatUnder(position, general) == seat)
			return false;
		if(!townThreatened(rulebook, position, seat, 2))
			return false;
		const Node home = rulebook.atlas().seatNode(seat);
		int64_t biggestFoe = 0;
		for(Node rival : rulebook.atlas().rivals())
		{
			if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
				continue;
			const int eta = rulebook.threat(position, rival, home);
			if(eta >= 0 && eta <= 2)
				biggestFoe = std::max(biggestFoe, rulebook.guardAt(position, rival));
		}
		const int64_t gar = position.seats[seat].garrison.total();
		const int64_t potential = gar + waitingValue(rulebook, position, seat, 0);
		return biggestFoe > 0 && rulebook.meeting().chance(potential, biggestFoe) < 0.55;
	};

	const bool tradeForTroops = position.day <= 14 || ((position.day - 1) % 7 == 0) || position.day >= 21;
	int64_t outsideDwellingGold = 0;
	if(position.day >= 14)
	{
		const Atlas & atlas = rulebook.atlas();
		for(Node n = 0; n < atlas.size(); ++n)
		{
			const PlaceSpec * p = atlas.place(n);
			if(!p || p->kind != "dwelling" || !(position.marks[n] & Ours))
				continue;
			const int base = atlas.unitsBase(n);
			for(size_t i = 0; i < p->gift.units.size(); ++i)
			{
				const int avail = position.stock[base + static_cast<int>(i)];
				const Units & u = p->gift.units[i];
				if(avail > 0 && u.unitStrength >= 400)
					outsideDwellingGold += static_cast<int64_t>(avail) * u.unitCost[Res::Gold];
			}
		}
		outsideDwellingGold = std::min<int64_t>(outsideDwellingGold, 6000);
	}
	const int64_t troopKeep = holdForBuild + (position.purse[Res::Gold] > holdForBuild + outsideDwellingGold + 4000 ? outsideDwellingGold : 0);
	if(cap >= 0 && !doomedTown(cap))
		recruitSeat(rulebook, position, orders, cap, troopKeep, nextBuildReserve, tradeForTroops);
	for(int seat = 0; seat < seats; ++seat)
		if(seat != cap && rulebook.holds(position, seat) && !doomedTown(seat))
			recruitSeat(rulebook, position, orders, seat, troopKeep, nextBuildReserve, tradeForTroops);

	if(position.purse[Res::Gold] >= holdForBuild + 2 * start.rules.hireCost[Res::Gold])
	{
		targetHeroes = start.rules.heroCap;
		tryHireHero(false);
	}
}

}
