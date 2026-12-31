#include "vanguard/kingdom/intent.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <tuple>

namespace vanguard
{

namespace
{

constexpr int ExploreRadius = 5;
constexpr size_t ExploreStride = 3;

bool scanBefore(const Tile & a, const Tile & b)
{
	return std::tie(a.z, a.y, a.x) < std::tie(b.z, b.y, b.x);
}

std::set<int> reachableTerritories(const Hero & hero, const Situation & situation)
{
	std::set<int> reachable;
	for(const Territory & territory : situation.land.territories)
		if(!territory.tiles.empty() && situation.view.daysTo(hero.id, territory.tiles.front()))
			reachable.insert(territory.id);
	return reachable;
}

bool isBanned(const Hero & hero, ObjectId target, Tile tile, const Situation & situation)
{
	return situation.banned.count(Ban{hero.id, target, tile}) > 0;
}

int64_t regroupNetGain(const std::vector<Stack> & giverStacks, const std::vector<Stack> & receiverStacks, int slots, int keepSlot)
{
	const std::vector<Shift> shifts = regroup(giverStacks, receiverStacks, slots, keepSlot);
	int64_t netGain = 0;
	for(const Shift & shift : shifts)
	{
		const auto giver = std::find_if(giverStacks.begin(), giverStacks.end(), [&](const Stack & s) {
			return s.slot == shift.from;
		});
		if(giver == giverStacks.end())
			continue;
		netGain += shift.count * giver->worth;
		if(shift.swap)
		{
			const auto receiver = std::find_if(receiverStacks.begin(), receiverStacks.end(), [&](const Stack & s) {
				return s.slot == shift.to;
			});
			if(receiver != receiverStacks.end())
				netGain -= receiver->count * receiver->worth;
		}
	}
	return netGain;
}

int unseenAround(const View & view, Tile at)
{
	const Tile size = view.mapSize();
	int count = 0;
	for(int dy = -ExploreRadius; dy <= ExploreRadius; ++dy)
		for(int dx = -ExploreRadius; dx <= ExploreRadius; ++dx)
		{
			const Tile t{at.x + dx, at.y + dy, at.z};
			if(t.x < 0 || t.y < 0 || t.x >= size.x || t.y >= size.y)
				continue;
			if(view.tile(t).ground == Ground::Unseen)
				++count;
		}
	return count;
}

double enemyHeroWorth(const Prize & prize, const Situation & situation)
{
	double worth = static_cast<double>(prize.ownGuard) * GoldPerStrength;
	const double townWorth = static_cast<double>(situation.yield.horizonDays) * 1000.0 * 2.0;
	double threat = 0.0;
	for(const Town & town : situation.towns)
	{
		if(town.tile.z != prize.tile.z)
			continue;
		if(!situation.forecast.meet(prize.ownGuard, town.garrisonStrength).win)
			continue;
		const int dist = std::max(std::abs(prize.tile.x - town.tile.x), std::abs(prize.tile.y - town.tile.y));
		threat = std::max(threat, townWorth / (1.0 + static_cast<double>(dist)));
	}
	return worth + threat;
}

}

std::vector<Aim> CollectSource::propose(const Hero & hero, const Situation & situation) const
{
	std::vector<Aim> aims;
	for(const Prize & prize : situation.prizes)
	{
		if(!situation.land.holds(prize.id) || isBanned(hero, prize.id, prize.tile, situation))
			continue;
		const auto days = situation.view.daysTo(hero.id, prize.tile);
		if(!days)
			continue;
		const Outcome fight = situation.forecast.meet(hero.strength, prize.ownGuard);
		if(!fight.win)
			continue;
		Aim aim;
		aim.kind = AimKind::Collect;
		aim.hero = hero.id;
		aim.target = prize.id;
		aim.tile = prize.tile;
		aim.days = *days;
		aim.worth = situation.yield.prize(prize, *days);
		if(prize.kind == PrizeKind::Hero && prize.owner == Owner::Other)
			aim.worth += enemyHeroWorth(prize, situation);
		aim.losses = fight.lossShare * static_cast<double>(hero.strength) * GoldPerStrength;
		aims.push_back(aim);
	}
	return aims;
}

std::vector<Aim> OpenSource::propose(const Hero & hero, const Situation & situation) const
{
	std::vector<Aim> aims;
	const std::set<int> reachable = reachableTerritories(hero, situation);
	const int from = situation.land.territoryAt(hero.tile);
	for(const Gate & gate : situation.land.gates)
	{
		if(isBanned(hero, gate.guard, gate.tile, situation))
			continue;
		const auto days = situation.view.daysTo(hero.id, gate.tile);
		if(!days)
			continue;
		const Outcome fight = situation.forecast.meet(hero.strength, gate.strength);
		if(!fight.win)
			continue;
		Aim aim;
		aim.kind = AimKind::Open;
		aim.hero = hero.id;
		aim.target = gate.guard;
		aim.tile = gate.tile;
		aim.days = *days;
		aim.worth = situation.yield.behind(gate, from, situation.land, situation.prizes, *days, reachable);
		aim.losses = fight.lossShare * static_cast<double>(hero.strength) * GoldPerStrength;
		aims.push_back(aim);
	}
	return aims;
}

namespace
{

bool outranks(const Hero & hero, const Hero * other)
{
	if(!other)
		return true;
	return std::tie(hero.level, hero.strength, other->id) > std::tie(other->level, other->strength, hero.id);
}

const Hero * gatherer(const Town & town, const Situation & situation)
{
	const Hero * near = nullptr;
	const Hero * any = nullptr;
	for(const Hero & h : situation.heroes)
	{
		if(outranks(h, any))
			any = &h;
		const auto days = situation.view.daysTo(h.id, town.tile);
		if(days && *days <= GatherReachDays && outranks(h, near))
			near = &h;
	}
	return near ? near : any;
}

}

std::vector<Aim> GatherSource::propose(const Hero & hero, const Situation & situation) const
{
	std::vector<Aim> aims;
	const std::set<int> reachable = reachableTerritories(hero, situation);
	const int from = situation.land.territoryAt(hero.tile);
	for(const Town & town : situation.towns)
	{
		if(isBanned(hero, town.id, town.tile, situation))
			continue;
		const Hero * chosen = gatherer(town, situation);
		if(!chosen || chosen->id != hero.id)
			continue;
		Purse copy{situation.liquid, {}};
		int64_t garrisonGain = town.garrisonStrength;
		if(!town.garrisonStacks.empty() && !hero.stacks.empty())
			garrisonGain = std::max<int64_t>(0, regroupNetGain(town.garrisonStacks, hero.stacks, hero.armySlots, -1));
		const int64_t gain = garrisonGain + Outlay::muster(town, hero.id, copy).strength;
		if(gain <= 0)
			continue;
		const auto days = situation.view.daysTo(hero.id, town.tile);
		if(!days)
			continue;
		double worth = static_cast<double>(gain) * GoldPerStrength;
		for(const Gate & gate : situation.land.gates)
		{
			if(!situation.view.daysTo(hero.id, gate.tile))
				continue;
			if(situation.forecast.meet(hero.strength, gate.strength).win)
				continue;
			if(!situation.forecast.meet(hero.strength + gain, gate.strength).win)
				continue;
			worth += situation.yield.behind(gate, from, situation.land, situation.prizes, *days, reachable);
		}
		Aim aim;
		aim.kind = AimKind::Gather;
		aim.hero = hero.id;
		aim.target = town.id;
		aim.tile = town.tile;
		aim.days = *days;
		aim.worth = worth;
		aims.push_back(aim);
	}
	return aims;
}

std::vector<Aim> EnlistSource::propose(const Hero & hero, const Situation & situation) const
{
	std::vector<Aim> aims;
	for(const Dwelling & dwelling : situation.dwellings)
	{
		if(isBanned(hero, dwelling.id, dwelling.tile, situation))
			continue;
		Purse copy{situation.liquid, {}};
		const int64_t gain = Outlay::enlist(dwelling.id, dwelling.recruits, copy).strength;
		if(gain <= 0)
			continue;
		const int64_t guard = dwelling.owner == Owner::Us ? 0 : dwelling.ownGuard;
		const Outcome fight = situation.forecast.meet(hero.strength, guard);
		if(!fight.win)
			continue;
		const auto days = situation.view.daysTo(hero.id, dwelling.tile);
		if(!days)
			continue;
		Aim aim;
		aim.kind = AimKind::Enlist;
		aim.hero = hero.id;
		aim.target = dwelling.id;
		aim.tile = dwelling.tile;
		aim.days = *days;
		aim.worth = static_cast<double>(gain) * GoldPerStrength;
		aim.losses = fight.lossShare * static_cast<double>(hero.strength) * GoldPerStrength;
		aims.push_back(aim);
	}
	return aims;
}

std::vector<Aim> ExploreSource::propose(const Hero & hero, const Situation & situation) const
{
	std::vector<Aim> aims;
	const double perTile = std::min(situation.yield.density(situation.land, situation.prizes), situation.yield.unseenPerTile * 2.0);
	const bool enemyTownVisible = std::any_of(situation.prizes.begin(), situation.prizes.end(), [](const Prize & p) {
		return p.kind == PrizeKind::Town && p.owner == Owner::Other;
	});
	int totalUnseen = 0;
	if(!enemyTownVisible && !situation.towns.empty())
	{
		const Tile size = situation.view.mapSize();
		for(int z = 0; z < size.z; ++z)
			for(int y = 0; y < size.y; ++y)
				for(int x = 0; x < size.x; ++x)
					if(situation.view.tile(Tile{x, y, z}).ground == Ground::Unseen)
						++totalUnseen;
	}
	const double hiddenTownWorth = static_cast<double>(situation.yield.horizonDays) * 1000.0 * 2.0;
	for(int id : reachableTerritories(hero, situation))
	{
		const Territory & territory = situation.land.territory(id);
		std::vector<Tile> edge;
		for(const Tile & t : territory.tiles)
		{
			const Tile size = situation.view.mapSize();
			bool touches = false;
			for(int dy = -1; dy <= 1 && !touches; ++dy)
				for(int dx = -1; dx <= 1 && !touches; ++dx)
				{
					const Tile n{t.x + dx, t.y + dy, t.z};
					if(n.x < 0 || n.y < 0 || n.x >= size.x || n.y >= size.y)
						continue;
					touches = situation.view.tile(n).ground == Ground::Unseen;
				}
			if(touches)
				edge.push_back(t);
		}
		bool found = false;
		Aim best;
		for(size_t i = 0; i < edge.size(); i += ExploreStride)
		{
			const Tile & t = edge[i];
			if(isBanned(hero, NoObject, t, situation))
				continue;
			const auto days = situation.view.daysTo(hero.id, t);
			if(!days)
				continue;
			const int count = unseenAround(situation.view, t);
			double worth = perTile * count;
			if(totalUnseen > 0)
				worth += hiddenTownWorth * (static_cast<double>(count) / static_cast<double>(totalUnseen));
			Aim aim;
			aim.kind = AimKind::Explore;
			aim.hero = hero.id;
			aim.target = NoObject;
			aim.tile = t;
			aim.days = *days + count * StepDays;
			aim.worth = worth;
			if(!found || aim.rate() > best.rate() || (aim.rate() == best.rate() && scanBefore(t, best.tile)))
			{
				found = true;
				best = aim;
			}
		}
		if(found)
			aims.push_back(best);
	}
	return aims;
}

std::vector<Aim> CarrySource::propose(const Hero & hero, const Situation & situation) const
{
	int64_t cargo = hero.cargoStrength >= 0 ? hero.cargoStrength : hero.strength;
	if(cargo <= 0 && !hero.carriesArtifacts)
		return {};
	std::vector<const Hero *> receivers;
	for(const Hero & h : situation.heroes)
		if(h.id != hero.id && outranks(h, &hero))
			receivers.push_back(&h);
	std::sort(receivers.begin(), receivers.end(), [](const Hero * a, const Hero * b) {
		return outranks(*a, b);
	});
	const Hero * bestLeader = nullptr;
	bool found = false;
	Aim best;
	for(const Hero * candidate : receivers)
	{
		if(isBanned(hero, candidate->id, candidate->tile, situation))
			continue;
		int64_t candidateCargo = hero.cargoStrength >= 0 ? hero.cargoStrength : hero.strength;
		if(!hero.stacks.empty() && !candidate->stacks.empty())
		{
			const int64_t netGain = regroupNetGain(hero.stacks, candidate->stacks, candidate->armySlots, hero.keepSlot);
			if(netGain <= 0 && !hero.carriesArtifacts)
				continue;
			candidateCargo = std::max<int64_t>(0, netGain);
		}
		const auto days = situation.view.daysTo(hero.id, candidate->tile);
		if(!days)
			continue;
		double worth = static_cast<double>(candidateCargo) * GoldPerStrength;
		if(worth <= 0.0 && hero.carriesArtifacts)
			worth = GoldPerStrength;
		const std::set<int> reachable = reachableTerritories(*candidate, situation);
		const int from = situation.land.territoryAt(candidate->tile);
		for(const Gate & gate : situation.land.gates)
		{
			if(!situation.view.daysTo(candidate->id, gate.tile))
				continue;
			if(situation.forecast.meet(candidate->strength, gate.strength).win)
				continue;
			if(!situation.forecast.meet(candidate->strength + candidateCargo, gate.strength).win)
				continue;
			worth += situation.yield.behind(gate, from, situation.land, situation.prizes, *days, reachable);
		}
		for(const Prize & prize : situation.prizes)
		{
			if(prize.kind != PrizeKind::Hero || prize.owner != Owner::Other || prize.ownGuard <= 0)
				continue;
			if(!situation.view.daysTo(candidate->id, prize.tile))
				continue;
			if(situation.forecast.meet(candidate->strength, prize.ownGuard).win)
				continue;
			if(!situation.forecast.meet(candidate->strength + candidateCargo, prize.ownGuard).win)
				continue;
			worth += situation.yield.prize(prize, *days) + enemyHeroWorth(prize, situation);
		}
		Aim aim;
		aim.kind = AimKind::Carry;
		aim.hero = hero.id;
		aim.target = candidate->id;
		aim.tile = candidate->tile;
		aim.days = *days;
		aim.worth = worth;
		if(!found || aim.rate() > best.rate() || (aim.rate() == best.rate() && outranks(*candidate, bestLeader)))
		{
			found = true;
			best = aim;
			bestLeader = candidate;
		}
	}
	if(!found)
		return {};
	return {best};
}

std::vector<Aim> rank(std::vector<Aim> aims)
{
	aims.erase(std::remove_if(aims.begin(), aims.end(), [](const Aim & a) {
		return a.rate() <= 0.0;
	}), aims.end());
	std::sort(aims.begin(), aims.end(), [](const Aim & a, const Aim & b) {
		if(a.rate() != b.rate())
			return a.rate() > b.rate();
		return std::tie(a.target, a.tile, a.hero, a.kind) < std::tie(b.target, b.tile, b.hero, b.kind);
	});
	return aims;
}

std::vector<Aim> post(const std::vector<Aim> & ranked)
{
	std::vector<Aim> posted;
	std::set<ObjectId> busy;
	std::set<std::tuple<int, ObjectId, Tile>> claimed;
	for(const Aim & aim : ranked)
	{
		const auto key = std::make_tuple(static_cast<int>(aim.kind), aim.target, aim.tile);
		if(busy.count(aim.hero) || claimed.count(key))
			continue;
		busy.insert(aim.hero);
		claimed.insert(key);
		posted.push_back(aim);
	}
	return posted;
}

namespace
{

Resources scaled(const Resources & unit, int count)
{
	Resources total;
	for(int i = 0; i < ResCount; ++i)
		total.amount[i] = unit.amount[i] * count;
	return total;
}

int affordable(const Resources & free, const Resources & unit, int available)
{
	int64_t count = available;
	for(int i = 0; i < ResCount; ++i)
		if(unit.amount[i] > 0)
			count = std::min(count, free.amount[i] / unit.amount[i]);
	return static_cast<int>(std::max<int64_t>(0, count));
}

const BuildOption * chooseBuild(const Town & town, const std::vector<const Town *> & towns, Purse & purse, const Yield & yield)
{
	std::vector<const BuildOption *> listed;
	for(const BuildOption & b : town.builds)
		listed.push_back(&b);
	std::sort(listed.begin(), listed.end(), [](const BuildOption * a, const BuildOption * b) {
		return a->id < b->id;
	});

	const BuildOption * pick = nullptr;
	double pickRatio = 0.0;
	for(const BuildOption * b : listed)
	{
		const int64_t price = goldValue(b->cost);
		if(b->kind != BuildKind::Income || price > b->dailyGold * yield.horizonDays)
			continue;
		const double ratio = static_cast<double>(b->dailyGold) / static_cast<double>(std::max<int64_t>(1, price));
		if(!pick || ratio > pickRatio)
		{
			pick = b;
			pickRatio = ratio;
		}
	}
	if(!pick)
		for(const BuildOption * b : listed)
		{
			const int64_t price = goldValue(b->cost);
			if(b->opensDailyGold <= 0 || price > b->opensDailyGold * yield.horizonDays)
				continue;
			const double ratio = static_cast<double>(b->opensDailyGold) / static_cast<double>(std::max<int64_t>(1, price));
			if(!pick || ratio > pickRatio)
			{
				pick = b;
				pickRatio = ratio;
			}
		}
	if(pick)
	{
		if(purse.pay(pick->cost))
			return pick;
		purse.hold(pick->cost);
	}

	Purse spare{purse.free, {}};
	for(const Town * each : towns)
		Outlay::enlist(*each, spare);

	const BuildOption * dwelling = nullptr;
	const BuildOption * opener = nullptr;
	const BuildOption * fort = nullptr;
	for(const BuildOption * b : listed)
	{
		if(!spare.free.covers(b->cost))
			continue;
		if(b->kind == BuildKind::Dwelling && (!dwelling || b->level > dwelling->level))
			dwelling = b;
		if(b->opensLevel >= 0 && (!opener || b->opensLevel > opener->opensLevel))
			opener = b;
		if(b->kind == BuildKind::Fort && !fort)
			fort = b;
	}
	const BuildOption * chosen = dwelling ? dwelling : opener ? opener : fort;
	if(chosen && purse.pay(chosen->cost))
		return chosen;
	return nullptr;
}

}

namespace
{

double townThreat(const Town & town, const std::vector<Prize> & prizes)
{
	double best = 0.0;
	for(const Prize & prize : prizes)
	{
		if(prize.kind != PrizeKind::Hero || prize.owner != Owner::Other || prize.tile.z != town.tile.z)
			continue;
		const int dist = std::max(std::abs(town.tile.x - prize.tile.x), std::abs(town.tile.y - prize.tile.y));
		best = std::max(best, static_cast<double>(prize.ownGuard) / (1.0 + static_cast<double>(dist)));
	}
	return best;
}

bool townExposed(const Town & town, const std::vector<Prize> & prizes)
{
	for(const Prize & prize : prizes)
		if(prize.kind == PrizeKind::Hero && prize.owner == Owner::Other && prize.tile.z == town.tile.z && prize.ownGuard > town.garrisonStrength)
			return true;
	return false;
}

std::vector<const Town *> byThreat(const std::vector<Town> & towns, const std::vector<Prize> & prizes)
{
	std::vector<const Town *> order;
	for(const Town & t : towns)
		order.push_back(&t);
	std::sort(order.begin(), order.end(), [&](const Town * a, const Town * b) {
		const double ta = townThreat(*a, prizes);
		const double tb = townThreat(*b, prizes);
		if(ta != tb)
			return ta > tb;
		return a->id < b->id;
	});
	return order;
}

std::vector<const Town *> bySafe(const std::vector<Town> & towns, const std::vector<Prize> & prizes)
{
	std::vector<const Town *> order;
	for(const Town & t : towns)
		order.push_back(&t);
	std::sort(order.begin(), order.end(), [&](const Town * a, const Town * b) {
		const double ta = townThreat(*a, prizes);
		const double tb = townThreat(*b, prizes);
		if(ta != tb)
			return ta < tb;
		return a->id < b->id;
	});
	return order;
}

std::vector<const Town *> byId(const std::vector<Town> & towns)
{
	std::vector<const Town *> order;
	for(const Town & t : towns)
		order.push_back(&t);
	std::sort(order.begin(), order.end(), [](const Town * a, const Town * b) {
		return a->id < b->id;
	});
	return order;
}

int heroCap(const std::vector<Town> & towns)
{
	return HeroesBeyondTowns + HeroesPerTown * static_cast<int>(towns.size());
}

}

std::vector<Purchase> Outlay::plan(const std::vector<Town> & towns, int heroes, Purse & purse, const Yield & yield)
{
	std::vector<Purchase> purchases = hires(towns, heroes, purse);
	const std::vector<Purchase> built = builds(towns, purse, yield);
	purchases.insert(purchases.end(), built.begin(), built.end());
	return purchases;
}

std::vector<Purchase> Outlay::hires(const std::vector<Town> & towns, int heroes, Purse & purse, const std::vector<Prize> & prizes)
{
	const int cap = heroCap(towns);
	int count = heroes;
	Purse spare{purse.free, {}};
	for(const Town & town : towns)
		enlist(town, spare);
	std::vector<Purchase> purchases;
	for(const Town * town : bySafe(towns, prizes))
		if(town->canHire && count < cap && (count == 0 || (!townExposed(*town, prizes) && spare.pay(town->hireCost))) && purse.pay(town->hireCost))
		{
			purchases.push_back(Hire{town->id});
			++count;
		}
	return purchases;
}

std::vector<Purchase> Outlay::builds(const std::vector<Town> & towns, Purse & purse, const Yield & yield)
{
	const std::vector<const Town *> order = byId(towns);
	std::vector<Purchase> purchases;
	for(const Town * town : order)
		if(town->canBuildToday)
			if(const BuildOption * built = chooseBuild(*town, order, purse, yield))
				purchases.push_back(Build{town->id, built->id});
	return purchases;
}

Enlistment Outlay::enlist(const Town & town, Purse & purse)
{
	return enlist(town.id, town.recruits, purse);
}

Muster Outlay::muster(const Town & town, ObjectId hero, Purse & purse)
{
	std::vector<const UpgradeOption *> offers;
	for(const UpgradeOption & option : town.upgrades)
		if(option.gain > 0 && (option.holder == hero || option.holder == NoObject))
			offers.push_back(&option);
	const auto perGold = [](const UpgradeOption * option) {
		return static_cast<double>(option->gain) / static_cast<double>(std::max<int64_t>(1, goldValue(option->cost)));
	};
	std::stable_sort(offers.begin(), offers.end(), [&](const UpgradeOption * a, const UpgradeOption * b) {
		return perGold(a) > perGold(b);
	});

	Muster muster;
	for(const UpgradeOption * option : offers)
		if(purse.pay(option->cost))
		{
			muster.purchases.push_back(Upgrade{town.id, option->holder, option->slot});
			muster.strength += option->gain;
		}
	const Enlistment enlistment = enlist(town, purse);
	muster.purchases.insert(muster.purchases.end(), enlistment.recruits.begin(), enlistment.recruits.end());
	muster.strength += enlistment.strength;
	return muster;
}

std::vector<Purchase> Outlay::garrisons(const std::vector<Town> & towns, int heroes, Purse & purse, const std::vector<Prize> & prizes)
{
	const std::vector<const Town *> order = byThreat(towns, prizes);
	const auto hiring = std::find_if(order.begin(), order.end(), [](const Town * town) {
		return town->canHire;
	});
	if(heroes == 0 && hiring != order.end())
		purse.hold((*hiring)->hireCost);

	std::vector<Purchase> purchases;
	for(const Town * town : order)
	{
		const Muster bought = muster(*town, NoObject, purse);
		purchases.insert(purchases.end(), bought.purchases.begin(), bought.purchases.end());
	}
	return purchases;
}

Enlistment Outlay::enlist(ObjectId place, const std::vector<RecruitOption> & recruits, Purse & purse)
{
	std::vector<const RecruitOption *> levels;
	for(const RecruitOption & r : recruits)
		levels.push_back(&r);
	std::sort(levels.begin(), levels.end(), [](const RecruitOption * a, const RecruitOption * b) {
		return a->level > b->level;
	});

	Enlistment enlistment;
	for(const RecruitOption * option : levels)
	{
		const int count = affordable(purse.free, option->unitCost, option->available);
		if(count > 0 && purse.pay(scaled(option->unitCost, count)))
		{
			enlistment.recruits.push_back(Recruit{place, option->level, count});
			enlistment.strength += count * option->unitStrength;
		}
	}
	return enlistment;
}

std::vector<Sale> Outlay::sales(const std::vector<Town> & towns, const std::vector<Dwelling> & dwellings, const Resources & stock, const Resources & prices)
{
	Resources kept;
	const auto keep = [&](const std::vector<RecruitOption> & recruits) {
		for(const RecruitOption & option : recruits)
			for(int i = 0; i < ResCount; ++i)
				kept.amount[i] += option.unitCost.amount[i] * option.available;
	};
	for(const Town & town : towns)
	{
		kept += town.stillToBuild;
		keep(town.recruits);
		for(const UpgradeOption & option : town.upgrades)
			kept += option.cost;
	}
	for(const Dwelling & dwelling : dwellings)
		keep(dwelling.recruits);

	std::vector<Sale> sales;
	for(int i = 0; i < ResCount; ++i)
	{
		const Res resource = static_cast<Res>(i);
		const int64_t spare = stock.amount[i] - kept.amount[i];
		if(resource != Res::Gold && prices.amount[i] > 0 && spare > 0)
			sales.push_back(Sale{resource, spare});
	}
	return sales;
}

}
