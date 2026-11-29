#include "vanguard/intent.h"

#include <algorithm>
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

}

double Aim::rate() const
{
	return (worth - losses) / (days + StepDays);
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
	return !other || hero.strength > other->strength || (hero.strength == other->strength && hero.id < other->id);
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
		const int64_t gain = town.garrisonStrength + Outlay::enlist(town, copy).strength;
		if(gain <= 0)
			continue;
		if(hero.strength != 0 && gain * 4 < hero.strength)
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

std::vector<Aim> ExploreSource::propose(const Hero & hero, const Situation & situation) const
{
	std::vector<Aim> aims;
	const double perTile = situation.yield.density(situation.land, situation.prizes);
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
			Aim aim;
			aim.kind = AimKind::Explore;
			aim.hero = hero.id;
			aim.target = NoObject;
			aim.tile = t;
			aim.days = *days + count * StepDays;
			aim.worth = perTile * count;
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

std::vector<Purchase> Outlay::plan(const std::vector<Town> & towns, int heroes, Purse & purse, const Yield & yield)
{
	std::vector<const Town *> order;
	for(const Town & t : towns)
		order.push_back(&t);
	std::sort(order.begin(), order.end(), [](const Town * a, const Town * b) {
		return a->id < b->id;
	});

	const int cap = HeroesBeyondTowns + HeroesPerTown * static_cast<int>(towns.size());
	int count = heroes;
	std::vector<Purchase> purchases;
	for(const Town * town : order)
	{
		if(town->canHire && count < cap && purse.pay(town->hireCost))
		{
			purchases.push_back(Hire{town->id});
			++count;
		}

		if(town->canBuildToday)
			if(const BuildOption * built = chooseBuild(*town, order, purse, yield))
				purchases.push_back(Build{town->id, built->id});
	}
	return purchases;
}

Enlistment Outlay::enlist(const Town & town, Purse & purse)
{
	std::vector<const RecruitOption *> levels;
	for(const RecruitOption & r : town.recruits)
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
			enlistment.recruits.push_back(Recruit{town.id, option->level, count});
			enlistment.strength += count * option->unitStrength;
		}
	}
	return enlistment;
}

}
