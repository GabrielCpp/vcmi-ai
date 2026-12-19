#include "vanguard/marshal/marshal.h"

#include "economy.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace vanguard::sim
{

namespace
{

constexpr int MaxHops = 48;
constexpr int MaxStopsPerHero = 10;
constexpr int MinMoveLeft = 100;

const KnownSpell * findSpell(const Captain & hero, const std::string & key)
{
	for(const KnownSpell & sp : hero.spells)
		if(sp.key == key || sp.key == "core:" + key)
			return &sp;
	return nullptr;
}

int64_t nodeGuard(const Rulebook & rulebook, const Position & position, Node node)
{
	if(node == NoNode || !rulebook.atlas().place(node) || (position.marks[node] & Fallen))
		return 0;
	return rulebook.guardAt(position, node);
}

struct PathCheck
{
	bool reachable = false;
	int cost = 0;
	double minOdds = 1.0;
	double totalLoss = 0.0;
	int64_t maxGuard = 0;
};

PathCheck inspectPath(const Rulebook & rulebook, const Position & position, int captain, Node target)
{
	PathCheck out;
	const Atlas & atlas = rulebook.atlas();
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.at == NoNode || target == NoNode)
		return out;
	if(hero.at == target)
	{
		out.reachable = true;
		return out;
	}
	double force = hero.battleForce();
	Node cur = hero.at;
	for(int hop = 0; hop < MaxHops && cur != target; ++hop)
	{
		const Node step = atlas.next(cur, target);
		if(step == NoNode || step == cur)
			return out;
		const Way * way = atlas.way(cur, step);
		if(!way)
			return out;
		out.cost += rulebook.cost(hero, *way);
		for(const Stop & stop : atlas.stops(*way))
		{
			if(stop.guard == target)
				continue;
			const int64_t g = nodeGuard(rulebook, position, stop.guard);
			if(g <= 0)
				continue;
			const double odds = rulebook.meeting().chance(static_cast<int64_t>(force), g);
			const double loss = rulebook.meeting().loss(static_cast<int64_t>(force), g);
			out.minOdds = std::min(out.minOdds, odds);
			out.totalLoss = 1.0 - (1.0 - out.totalLoss) * (1.0 - loss);
			out.maxGuard = std::max(out.maxGuard, g);
			force *= std::max(0.0, 1.0 - loss);
		}
		if(const int64_t g = nodeGuard(rulebook, position, step); g > 0)
		{
			const double odds = rulebook.meeting().chance(static_cast<int64_t>(force), g);
			const double loss = rulebook.meeting().loss(static_cast<int64_t>(force), g);
			out.minOdds = std::min(out.minOdds, odds);
			out.totalLoss = 1.0 - (1.0 - out.totalLoss) * (1.0 - loss);
			out.maxGuard = std::max(out.maxGuard, g);
			force *= std::max(0.0, 1.0 - loss);
		}
		cur = step;
	}
	out.reachable = cur == target;
	return out;
}

int pickGeneral(const Position & position, const Start & start, ObjectId kept)
{
	int best = -1;
	double bestScore = -1.0;
	int keptIdx = -1;
	int highestLevel = -1;
	for(int i = 0; i < static_cast<int>(position.captains.size()); ++i)
	{
		const Captain & h = position.captains[i];
		if(!h.alive)
			continue;
		const double s = h.battleForce() * (1.0 + 0.15 * std::max(0, h.level - 1)) + 18000.0 * h.level;
		if(i < static_cast<int>(start.heroes.size()) && start.heroes[i].id == kept)
			keptIdx = i;
		if(h.level > highestLevel)
			highestLevel = h.level;
		if(best < 0 || s > bestScore)
		{
			best = i;
			bestScore = s;
		}
	}
	if(keptIdx >= 0 && best >= 0 && keptIdx != best)
	{
		const Captain & kh = position.captains[keptIdx];
		const Captain & bh = position.captains[best];
		if(bh.level < kh.level + 3)
			return keptIdx;
	}
	return best;
}

void equipAtArrival(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int captain, int general)
{
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.at == NoNode)
		return;
	const Atlas & atlas = rulebook.atlas();
	const Start & start = atlas.start();
	const int seat = rulebook.seatUnder(position, captain);
	if(seat >= 0)
	{
		if(!hero.book && (captain == general || hero.army.total() >= 1000) && rulebook.teaches(position, captain))
		{
			if(rulebook.bindBook(position, captain))
				orders.push_back(Study{captain, seat});
		}
		if(captain == general)
		{
			const std::vector<Machine> & machines = start.towns[seat].machines;
			for(int i = 0; i < static_cast<int>(machines.size()); ++i)
			{
				if(std::find(hero.machines.begin(), hero.machines.end(), machines[i].key) != hero.machines.end())
					continue;
				if(rulebook.forge(position, captain, seat, i))
					orders.push_back(Forge{captain, seat, machines[i].key});
			}
			for(int kind : rulebook.refit(position, seat, 0))
				orders.push_back(Refit{seat, kind});
		}
	}
	const Tile tile = atlas.node(hero.at).tile;
	for(int index : atlas.merchants())
	{
		const PlaceSpec & place = start.places[index];
		if(place.tile != tile)
			continue;
		for(int oi = 0; oi < static_cast<int>(place.offers.size()); ++oi)
		{
			const Offer & offer = place.offers[oi];
			if(offer.cost <= position.purse[Res::Gold] && offer.might > 1.02 && captain == general)
			{
				if(rulebook.shop(position, captain, index, oi))
					orders.push_back(Shop{captain, index, offer.key});
			}
		}
	}
}

bool rivalNearHero(const Rulebook & rulebook, const Position & position, Node at, int maxDays)
{
	if(at == NoNode)
		return false;
	for(Node rival : rulebook.atlas().rivals())
	{
		if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
			continue;
		const int eta = rulebook.threat(position, rival, at);
		if(eta >= 0 && eta <= maxDays)
			return true;
	}
	return false;
}

bool tryDimensionDoor(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int captain, Node goal, int currentWalk)
{
	const Captain & hero = position.captains[captain];
	const KnownSpell * dd = findSpell(hero, "dimensionDoor");
	if(!dd || currentWalk < 1200)
		return false;
	const Atlas & atlas = rulebook.atlas();
	const SpellCost & sc = dd->mastery >= 3 ? atlas.start().rules.doorExpert : atlas.start().rules.door;
	const int manaReserve = rivalNearHero(rulebook, position, hero.at, 3) ? 16 : 0;
	if(hero.mana < dd->mana + manaReserve || hero.points <= sc.taken)
		return false;
	Node bestJump = NoNode;
	int bestGain = 900;
	for(Node candidate : atlas.within(hero.at, 9, 8))
	{
		if(candidate == hero.at || !(position.marks[candidate] & Known))
			continue;
		if(nodeGuard(rulebook, position, candidate) > 0)
			continue;
		const int remain = candidate == goal ? 0 : atlas.far(candidate, goal);
		if(remain < 0)
			continue;
		const int gain = currentWalk - (remain + sc.taken);
		if(gain > bestGain)
		{
			bestGain = gain;
			bestJump = candidate;
		}
	}
	if(bestJump == NoNode)
		return false;
	if(!rulebook.door(position, captain, bestJump))
		return false;
	orders.push_back(Cast{captain, "dimensionDoor", bestJump});
	return true;
}

bool tryPortal(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int captain, int seat)
{
	const Captain & hero = position.captains[captain];
	const KnownSpell * tp = findSpell(hero, "townPortal");
	if(!tp || !rulebook.holds(position, seat))
		return false;
	if(rulebook.seatUnder(position, captain) == seat)
		return false;
	if(!rulebook.portal(position, captain, seat))
		return false;
	orders.push_back(Cast{captain, "townPortal", rulebook.atlas().seatNode(seat)});
	return true;
}

bool marchTo(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int captain, Node target, bool learn, int general)
{
	const Atlas & atlas = rulebook.atlas();
	Captain & hero = position.captains[captain];
	if(!hero.alive || hero.points <= 0 || hero.at == NoNode || target == NoNode || hero.at == target)
		return false;

	const int fullDist = atlas.far(hero.at, target);
	if(fullDist >= 1200)
		tryDimensionDoor(rulebook, position, orders, captain, target, fullDist);

	bool progressed = false;
	for(int hop = 0; hop < MaxHops; ++hop)
	{
		Captain & h = position.captains[captain];
		if(!h.alive || h.points <= 0 || h.at == target)
			break;
		const Node step = atlas.next(h.at, target);
		if(step == NoNode || step == h.at)
			break;
		const Way * way = atlas.way(h.at, step);
		if(!way)
			break;
		if(!h.flying && way->flight > 0 && way->cost - way->flight >= 500)
		{
			if(const KnownSpell * fl = findSpell(h, "fly"))
			{
				const int manaReserve = rivalNearHero(rulebook, position, h.at, 3) ? 16 : 0;
				if(h.mana >= fl->mana + manaReserve && rulebook.fly(position, captain))
					orders.push_back(Cast{captain, "fly", NoNode});
			}
		}
		if(!h.afloat && way->wet && findSpell(h, "waterWalk"))
		{
			if(rulebook.waterWalk(position, captain))
				orders.push_back(Cast{captain, "waterWalk", NoNode});
		}
		if(!rulebook.go(position, captain, step, learn))
			break;
		const std::optional<Tile> edge = atlas.edge(*way);
		for(const Stop & stop : atlas.stops(*way))
			if(stop.guard != step && !(position.marks[stop.guard] & Fallen) && (!edge || stop.at <= way->edgeAt))
				orders.push_back(Leg{captain, stop.guard, learn});
		if(!edge)
			orders.push_back(Leg{captain, step, learn});
		else if(way->edgeAt > 0)
			orders.push_back(Venture{captain, *edge});
		const bool reached = rulebook.march(position, captain);
		progressed = true;
		if(reached && position.captains[captain].alive)
		{
			equipAtArrival(rulebook, position, orders, captain, general);
			if(captain == general)
				rulebook.muster(position, captain);
		}
		if(!reached || position.captains[captain].to != NoNode || edge)
			break;
	}
	return progressed;
}

bool executeCarry(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int giver, int receiver)
{
	if(giver < 0 || receiver < 0 || giver == receiver)
		return false;
	if(!position.captains[giver].alive || !position.captains[receiver].alive)
		return false;
	if(position.captains[giver].points <= 0)
		return false;
	if(!rulebook.carry(position, giver, receiver))
		return false;
	orders.push_back(Carry{giver, receiver});
	for(int hop = 0; hop < MaxHops; ++hop)
	{
		if(!rulebook.march(position, giver))
			break;
		if(position.captains[giver].to == NoNode)
		{
			if(position.captains[giver].alive)
				rulebook.deliver(position, giver);
			break;
		}
		if(position.captains[giver].points <= 0)
			break;
	}
	return true;
}

bool safeFor(const PathCheck & check, double minOdds, double maxLoss)
{
	return check.reachable && check.minOdds >= minOdds && check.totalLoss <= maxLoss;
}

bool safeDestination(const Rulebook & rulebook, const Position & position, int captain, Node node)
{
	if(node == NoNode)
		return false;
	const Atlas & atlas = rulebook.atlas();
	if(const int seat = atlas.seatAt(node); seat >= 0 && rulebook.holds(position, seat))
		return true;
	Captain there = position.captains[captain];
	there.at = node;
	there.to = NoNode;
	there.gone = 0;
	return !rulebook.exposed(position, there);
}

bool safeAtHorizon(const Rulebook & rulebook, const Position & position, int captain, Node node, int horizonDays, double minChance = 0.55)
{
	if(node == NoNode)
		return false;
	const Atlas & atlas = rulebook.atlas();
	if(const int seat = atlas.seatAt(node); seat >= 0 && rulebook.holds(position, seat))
		return true;
	const Captain & hero = position.captains[captain];
	const int64_t force = static_cast<int64_t>(hero.battleForce());
	for(Node rival : atlas.rivals())
	{
		if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
			continue;
		const int eta = rulebook.threat(position, rival, node);
		if(eta >= 0 && eta <= horizonDays && rulebook.meeting().chance(force, rulebook.guardAt(position, rival)) < minChance)
			return false;
	}
	return true;
}

bool safeCorridor(const Rulebook & rulebook, const Position & position, int captain, Node target, int horizonDays, double minChance = 0.55)
{
	const Atlas & atlas = rulebook.atlas();
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.at == NoNode || target == NoNode)
		return false;
	Node cur = hero.at;
	int rem = hero.points;
	for(int hop = 0; hop < MaxHops && cur != target; ++hop)
	{
		const Node step = atlas.next(cur, target);
		if(step == NoNode || step == cur)
			break;
		const Way * way = atlas.way(cur, step);
		if(!way)
			break;
		const int stepCost = rulebook.cost(hero, *way);
		if(stepCost <= rem)
		{
			cur = step;
			rem -= stepCost;
		}
		else
		{
			if(rem >= 300 && stepCost <= std::max(1, hero.daily) * 2 && !safeAtHorizon(rulebook, position, captain, step, horizonDays, minChance))
				return false;
			break;
		}
	}
	return safeAtHorizon(rulebook, position, captain, cur, horizonDays, minChance);
}

bool safeTurnEnd(const Rulebook & rulebook, const Position & position, int captain, Node target)
{
	const Atlas & atlas = rulebook.atlas();
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.at == NoNode || target == NoNode)
		return false;
	Node cur = hero.at;
	int rem = hero.points;
	for(int hop = 0; hop < MaxHops && cur != target; ++hop)
	{
		const Node step = atlas.next(cur, target);
		if(step == NoNode || step == cur)
			break;
		const Way * way = atlas.way(cur, step);
		if(!way)
			break;
		const int stepCost = rulebook.cost(hero, *way);
		if(stepCost <= rem)
		{
			cur = step;
			rem -= stepCost;
		}
		else
		{
			if(rem >= 300 && stepCost <= std::max(1, hero.daily) * 2 && !safeDestination(rulebook, position, captain, step))
				return false;
			break;
		}
	}
	return safeDestination(rulebook, position, captain, cur);
}

ObjectId heroObjectId(const Atlas & atlas, int captain)
{
	if(captain < 0 || captain >= static_cast<int>(atlas.start().heroes.size()))
		return NoObject;
	return atlas.start().heroes[captain].id;
}

void pruneStuck(MarshalState & state, int day)
{
	for(auto it = state.stuckCarries.begin(); it != state.stuckCarries.end();)
	{
		if(day - it->second >= 3)
			it = state.stuckCarries.erase(it);
		else
			++it;
	}
	for(auto it = state.stuckObjects.begin(); it != state.stuckObjects.end();)
	{
		if(day - it->second >= 5)
			it = state.stuckObjects.erase(it);
		else
			++it;
	}
	for(auto it = state.stuckTiles.begin(); it != state.stuckTiles.end();)
	{
		if(day - it->second >= 7)
			it = state.stuckTiles.erase(it);
		else
			++it;
	}
}

bool isCarryStuck(const Atlas & atlas, const MarshalState & state, int giver, int receiver)
{
	const ObjectId gId = heroObjectId(atlas, giver);
	const ObjectId rId = heroObjectId(atlas, receiver);
	if(gId == NoObject || rId == NoObject)
		return false;
	return state.stuckCarries.count({gId, rId}) > 0;
}

bool isNodeStuck(const Atlas & atlas, const Position & position, const MarshalState & state, int captain, Node node)
{
	const ObjectId hId = heroObjectId(atlas, captain);
	if(hId == NoObject || node == NoNode)
		return false;
	if(const PlaceSpec * place = atlas.place(node))
		if(state.stuckObjects.count({hId, place->id}) > 0)
			return true;
	if(const int seat = atlas.seatAt(node); seat >= 0)
		if(state.stuckObjects.count({hId, atlas.start().towns[seat].id}) > 0)
			return true;
	if(state.stuckTiles.count({hId, atlas.node(node).tile}) > 0)
		return true;
	if(captain >= 0 && captain < static_cast<int>(position.captains.size()))
	{
		const Node from = position.captains[captain].at;
		if(from != NoNode && from != node)
		{
			const Node step = atlas.next(from, node);
			if(step != NoNode)
			{
				if(const Way * way = atlas.way(from, step))
					if(const std::optional<Tile> edge = atlas.edge(*way))
						if(state.stuckTiles.count({hId, *edge}) > 0)
							return true;
			}
		}
	}
	return false;
}

void runMagicRefillAndDefense(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int general, const MarshalOptions & options, std::vector<uint8_t> & busy)
{
	if(general < 0 || !position.captains[general].alive || position.captains[general].at == NoNode)
		return;
	const Atlas & atlas = rulebook.atlas();
	const Captain & gen = position.captains[general];
	const int seats = static_cast<int>(position.seats.size());
	int heldCount = 0;
	for(int seat = 0; seat < seats; ++seat)
		heldCount += rulebook.holds(position, seat) ? 1 : 0;
	const int watchHorizon = heldCount <= 1 ? 3 : 2;
	const int64_t realThreatFloor = std::max<int64_t>(8000, static_cast<int64_t>(gen.army.total() * 0.22));

	int defendSeat = -1;
	Node interceptRival = NoNode;
	int soonest = 100;
	for(int seat = 0; seat < seats; ++seat)
	{
		if(!rulebook.holds(position, seat))
			continue;
		const Node home = atlas.seatNode(seat);
		const int64_t garrison = position.seats[seat].garrison.total();
		for(Node rival : atlas.rivals())
		{
			if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
				continue;
			const int eta = rulebook.threat(position, rival, home);
			const int64_t foe = rulebook.guardAt(position, rival);
			if(eta < 0 || eta > watchHorizon || foe < realThreatFloor || rulebook.meeting().chance(foe, garrison) < 0.40)
				continue;
			if(rulebook.meeting().chance(static_cast<int64_t>(gen.battleForce()) + garrison, foe) < options.townDefendOdds)
				continue;
			if(eta < soonest)
			{
				soonest = eta;
				defendSeat = seat;
				interceptRival = rival;
			}
		}
	}
	if(defendSeat >= 0)
	{
		const Node home = atlas.seatNode(defendSeat);
		if(interceptRival != NoNode)
		{
			const PathCheck toFoe = inspectPath(rulebook, position, general, interceptRival);
			const int64_t foe = rulebook.guardAt(position, interceptRival);
			if(toFoe.reachable && toFoe.cost <= gen.points && rulebook.meeting().chance(static_cast<int64_t>(gen.battleForce()), foe) >= 0.58)
			{
				marchTo(rulebook, position, orders, general, interceptRival, true, general);
				busy[general] = 1;
				return;
			}
		}
		const int walk = atlas.far(gen.at, home);
		const int days = walk < 0 ? 99 : (walk + std::max(1, gen.daily) - 1) / std::max(1, gen.daily);
		if(days > soonest || days > 1)
		{
			if(tryPortal(rulebook, position, orders, general, defendSeat))
			{
				equipAtArrival(rulebook, position, orders, general, general);
				rulebook.muster(position, general);
				if(interceptRival != NoNode)
				{
					const PathCheck toFoe = inspectPath(rulebook, position, general, interceptRival);
					const int64_t foe = rulebook.guardAt(position, interceptRival);
					if(toFoe.reachable && toFoe.cost <= position.captains[general].points && rulebook.meeting().chance(static_cast<int64_t>(position.captains[general].battleForce()), foe) >= 0.54)
						marchTo(rulebook, position, orders, general, interceptRival, true, general);
				}
				busy[general] = 1;
				return;
			}
		}
		if(walk >= 0 && days <= soonest + 1)
		{
			marchTo(rulebook, position, orders, general, home, true, general);
			busy[general] = 1;
			return;
		}
	}

	if(rulebook.seatUnder(position, general) < 0)
	{
		bool doomed = false;
		const int64_t genForce = static_cast<int64_t>(gen.battleForce());
		for(Node rival : atlas.rivals())
		{
			if(!(position.marks[rival] & Known) || (position.marks[rival] & Fallen))
				continue;
			const int eta = rulebook.threat(position, rival, gen.at);
			if(eta >= 0 && eta <= 1 && rulebook.meeting().chance(genForce, rulebook.guardAt(position, rival)) < 0.38)
			{
				doomed = true;
				break;
			}
		}
		if(doomed)
		{
			for(int seat = 0; seat < seats; ++seat)
			{
				if(tryPortal(rulebook, position, orders, general, seat))
				{
					equipAtArrival(rulebook, position, orders, general, general);
					rulebook.muster(position, general);
					busy[general] = 1;
					return;
				}
			}
			const Node refuge = atlas.nearest(gen.at, [&](Node node)
			{
				if(node == gen.at || !(position.marks[node] & Known))
					return false;
				if(nodeGuard(rulebook, position, node) > 0)
					return false;
				const int dist = atlas.far(gen.at, node);
				if(dist < 0 || dist > gen.points)
					return false;
				return safeDestination(rulebook, position, general, node);
			});
			if(refuge != NoNode)
			{
				marchTo(rulebook, position, orders, general, refuge, false, general);
				busy[general] = 1;
				return;
			}
		}
	}

	if(const KnownSpell * tp = findSpell(gen, "townPortal"))
	{
		const SpellCost & sc = tp->mastery >= 3 ? atlas.start().rules.portalExpert : atlas.start().rules.portal;
		if(gen.mana >= tp->mana + 15 && gen.points >= sc.taken + 500)
		{
			int strikeSeat = -1;
			Node strikeTarget = NoNode;
			double bestStrike = 0.0;
			for(int seat = 0; seat < seats; ++seat)
			{
				if(!rulebook.holds(position, seat) || rulebook.seatUnder(position, general) == seat)
					continue;
				if(tp->mastery < 3)
					break;
				const Node home = atlas.seatNode(seat);
				const int remMp = gen.points - sc.taken;
				const int64_t boostForce = static_cast<int64_t>(gen.battleForce()) + position.seats[seat].garrison.total();
				for(Node n = 0; n < atlas.size(); ++n)
				{
					const PlaceSpec * p = atlas.place(n);
					if(!p || !(position.marks[n] & Known))
						continue;
					const bool isRival = p->kind == "rival" && !(position.marks[n] & Fallen);
					const bool isEnemyTown = p->kind == "town" && p->owner == Owner::Other && !(position.marks[n] & Ours);
					if(!isRival && !isEnemyTown)
						continue;
					const int distFromSeat = atlas.far(home, n);
					if(distFromSeat < 0 || distFromSeat > remMp)
						continue;
					const int directWalk = atlas.far(gen.at, n);
					if(directWalk >= 0 && directWalk <= gen.points)
						continue;
					const int64_t foe = rulebook.guardAt(position, n);
					if(isRival && foe < std::max<int64_t>(10000, static_cast<int64_t>(gen.army.total() * 0.15)))
						continue;
					const double odds = rulebook.meeting().chance(boostForce, foe);
					if(odds < (isRival ? 0.58 : options.townCaptureOdds))
						continue;
					const double val = isRival ? (150000.0 + static_cast<double>(foe)) : 120000.0;
					if(val > bestStrike)
					{
						bestStrike = val;
						strikeSeat = seat;
						strikeTarget = n;
					}
				}
			}
			if(strikeSeat >= 0 && strikeTarget != NoNode && tryPortal(rulebook, position, orders, general, strikeSeat))
			{
				equipAtArrival(rulebook, position, orders, general, general);
				rulebook.muster(position, general);
				marchTo(rulebook, position, orders, general, strikeTarget, true, general);
				busy[general] = 1;
				return;
			}
		}
	}

	if(findSpell(gen, "townPortal") && gen.points >= 300)
	{
		int bestSeat = -1;
		int64_t bestGar = 0;
		const bool lowMana = gen.casts && gen.manaCap >= 20 && (gen.mana < 15 || gen.mana * 100 < gen.manaCap * 35);
		for(int seat = 0; seat < seats; ++seat)
		{
			if(!rulebook.holds(position, seat) || rulebook.seatUnder(position, general) == seat)
				continue;
			const int walk = atlas.far(gen.at, atlas.seatNode(seat));
			if(walk >= 0 && walk <= gen.daily)
				continue;
			const int64_t gar = position.seats[seat].garrison.total();
			const bool hugePickup = gar >= std::max<int64_t>(15000, static_cast<int64_t>(gen.army.total() * 0.18));
			const bool manaRefill = lowMana && rulebook.guildOf(position, seat) >= 1;
			if((hugePickup || manaRefill) && gar >= bestGar)
			{
				bestGar = gar;
				bestSeat = seat;
			}
		}
		if(bestSeat >= 0 && tryPortal(rulebook, position, orders, general, bestSeat))
		{
			equipAtArrival(rulebook, position, orders, general, general);
			rulebook.muster(position, general);
		}
	}
}

void runRelayLogistics(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int general, const MarshalState & state, const std::vector<uint8_t> & collectors, std::vector<uint8_t> & busy)
{
	if(general < 0 || !position.captains[general].alive || position.captains[general].at == NoNode)
		return;
	const Atlas & atlas = rulebook.atlas();
	const int seats = static_cast<int>(position.seats.size());
	const int count = static_cast<int>(position.captains.size());
	const int64_t genArmy = position.captains[general].army.total();
	const int64_t minDeliver = position.day <= 14
		? 800
		: std::max<int64_t>(2000, static_cast<int64_t>(genArmy * 0.08));

	auto relayToGeneral = [&](int carrier)
	{
		if(carrier < 0 || carrier == general || !position.captains[carrier].alive || position.captains[carrier].at == NoNode)
			return;
		if(carrier >= static_cast<int>(atlas.start().heroes.size()))
			return;
		const Captain & c = position.captains[carrier];
		if(c.points <= 0 || c.army.total() < minDeliver)
			return;
		const Node gAt = position.captains[general].at;
		const PathCheck directChk = inspectPath(rulebook, position, carrier, gAt);
		if(!isCarryStuck(atlas, state, carrier, general) && directChk.reachable && directChk.maxGuard == 0 && directChk.cost <= c.points)
		{
			if(executeCarry(rulebook, position, orders, carrier, general))
				busy[carrier] = 1;
			return;
		}
		int bestRelay = -1;
		int bestRemain = (directChk.reachable && directChk.maxGuard == 0 && !isCarryStuck(atlas, state, carrier, general))
			? directChk.cost - 400
			: std::numeric_limits<int>::max();
		for(int mid = 0; mid < count; ++mid)
		{
			if(mid == carrier || mid == general || busy[mid] || collectors[mid])
				continue;
			if(mid >= static_cast<int>(atlas.start().heroes.size()))
				continue;
			if(isCarryStuck(atlas, state, carrier, mid) || isCarryStuck(atlas, state, mid, general))
				continue;
			const Captain & m = position.captains[mid];
			if(!m.alive || m.at == NoNode || m.points <= 200)
				continue;
			const PathCheck toMid = inspectPath(rulebook, position, carrier, m.at);
			if(!toMid.reachable || toMid.maxGuard > 0 || toMid.cost > c.points)
				continue;
			const PathCheck midToGen = inspectPath(rulebook, position, mid, gAt);
			if(midToGen.reachable && midToGen.maxGuard == 0 && midToGen.cost < bestRemain)
			{
				if(c.army.total() >= 8000 && midToGen.cost > m.points && !safeTurnEnd(rulebook, position, mid, gAt))
					continue;
				bestRemain = midToGen.cost;
				bestRelay = mid;
			}
		}
		if(bestRelay >= 0)
		{
			if(executeCarry(rulebook, position, orders, carrier, bestRelay))
			{
				busy[carrier] = 1;
				if(executeCarry(rulebook, position, orders, bestRelay, general))
					busy[bestRelay] = 1;
				return;
			}
		}
		if(!isCarryStuck(atlas, state, carrier, general) && directChk.reachable && directChk.maxGuard == 0)
		{
			const bool threatArea = rivalNearHero(rulebook, position, c.at, 4) || rivalNearHero(rulebook, position, gAt, 4);
			const int maxCarryDist = (c.army.total() >= 15000 && threatArea) ? c.daily * 4 : c.daily * 8;
			const bool safeNow = c.army.total() < 12000 || safeCorridor(rulebook, position, carrier, gAt, 2);
			if(directChk.cost <= maxCarryDist && safeNow && executeCarry(rulebook, position, orders, carrier, general))
				busy[carrier] = 1;
		}
	};

	const bool genHasPortal = findSpell(position.captains[general], "townPortal") != nullptr;
	for(int seat = 0; seat < seats; ++seat)
	{
		if(!rulebook.holds(position, seat))
			continue;
		const int64_t gar = position.seats[seat].garrison.total();
		if(gar < minDeliver)
			continue;
		const Node townNode = atlas.seatNode(seat);
		const int genDist = atlas.far(position.captains[general].at, townNode);
		if(genDist >= 0 && genDist <= 400)
		{
			if(genDist > 0 && position.captains[general].points >= genDist && !isNodeStuck(atlas, position, state, general, townNode))
				marchTo(rulebook, position, orders, general, townNode, true, general);
			else
				rulebook.muster(position, general);
			continue;
		}
		if(genHasPortal && gar >= std::max<int64_t>(15000, static_cast<int64_t>(genArmy * 0.18)) && (genDist < 0 || genDist > position.captains[general].daily))
			continue;
		int fetcher = -1;
		int bestCost = std::numeric_limits<int>::max();
		int farFetcher = -1;
		int bestFarCost = std::numeric_limits<int>::max();
		for(int c = 0; c < count; ++c)
		{
			if(c == general || busy[c] || collectors[c])
				continue;
			if(c >= static_cast<int>(atlas.start().heroes.size()))
				continue;
			if(isNodeStuck(atlas, position, state, c, townNode))
				continue;
			const Captain & h = position.captains[c];
			if(!h.alive || h.at == NoNode || h.points <= 0)
				continue;
			const PathCheck chk = inspectPath(rulebook, position, c, townNode);
			if(!chk.reachable || chk.maxGuard > 0)
				continue;
			if(chk.cost <= h.points && chk.cost < bestCost)
			{
				bestCost = chk.cost;
				fetcher = c;
			}
			else if(chk.cost <= h.daily * 3 && chk.cost < bestFarCost)
			{
				bestFarCost = chk.cost;
				farFetcher = c;
			}
		}
		if(fetcher >= 0)
		{
			const Captain & fh = position.captains[fetcher];
			const Node gAt = position.captains[general].at;
			const PathCheck toGen = inspectPath(rulebook, position, fetcher, gAt);
			const int remAfterFetch = fh.points - bestCost;
			const bool oneTurnDirect = !isCarryStuck(atlas, state, fetcher, general) && toGen.reachable && toGen.maxGuard == 0 && toGen.cost <= remAfterFetch;
			bool hasRelay = false;
			if(!oneTurnDirect)
			{
				for(int mid = 0; mid < count; ++mid)
				{
					if(mid == fetcher || mid == general || busy[mid] || collectors[mid])
						continue;
					if(mid >= static_cast<int>(atlas.start().heroes.size()))
						continue;
					const Captain & m = position.captains[mid];
					if(!m.alive || m.at == NoNode || m.points <= 200)
						continue;
					if(isCarryStuck(atlas, state, fetcher, mid) || isCarryStuck(atlas, state, mid, general))
						continue;
					const PathCheck tToM = inspectPath(rulebook, position, fetcher, m.at);
					const PathCheck mToG = inspectPath(rulebook, position, mid, gAt);
					if(tToM.reachable && tToM.maxGuard == 0 && tToM.cost <= remAfterFetch && mToG.reachable && mToG.maxGuard == 0)
					{
						hasRelay = true;
						break;
					}
				}
			}
			bool multiSafe = false;
			const bool threatArea = rivalNearHero(rulebook, position, townNode, 4) || rivalNearHero(rulebook, position, gAt, 4);
			const int maxCarryDist = (gar >= 15000 && threatArea) ? fh.daily * 4 : fh.daily * 8;
			if(!oneTurnDirect && !hasRelay && !isCarryStuck(atlas, state, fetcher, general) && toGen.reachable && toGen.maxGuard == 0 && toGen.cost <= maxCarryDist)
			{
				if(gar < 12000)
					multiSafe = true;
				else
				{
					Position preview = position;
					preview.captains[fetcher].at = townNode;
					preview.captains[fetcher].points = std::max(0, remAfterFetch);
					rulebook.muster(preview, fetcher);
					multiSafe = safeCorridor(rulebook, preview, fetcher, gAt, 2);
				}
			}
			if(oneTurnDirect || hasRelay || multiSafe)
			{
				if(position.captains[fetcher].at != townNode)
					marchTo(rulebook, position, orders, fetcher, townNode, false, general);
				if(position.captains[fetcher].alive && position.captains[fetcher].at == townNode)
				{
					rulebook.muster(position, fetcher);
					relayToGeneral(fetcher);
				}
			}
		}
		else if(farFetcher >= 0 && gar >= std::max<int64_t>(25000, static_cast<int64_t>(genArmy * 0.25)) && bestFarCost <= position.captains[farFetcher].daily * 2)
		{
			if(safeTurnEnd(rulebook, position, farFetcher, townNode) && marchTo(rulebook, position, orders, farFetcher, townNode, false, general))
				busy[farFetcher] = 1;
		}
	}

	for(int c = 0; c < count; ++c)
	{
		if(c == general || busy[c] || collectors[c])
			continue;
		if(c >= static_cast<int>(atlas.start().heroes.size()))
			continue;
		const Captain & h = position.captains[c];
		if(!h.alive || h.at == NoNode)
			continue;
		const bool hasTroops = h.army.total() >= minDeliver;
		const int distGen = atlas.far(h.at, position.captains[general].at);
		const bool hasArts = h.artifacts >= 1 && distGen >= 0 && distGen <= h.points;
		if(hasTroops)
		{
			relayToGeneral(c);
			if(!busy[c] && position.captains[c].alive && position.captains[c].army.total() >= 12000 && rulebook.seatUnder(position, c) < 0 && rulebook.exposed(position, position.captains[c]))
			{
				int bestSeat = -1;
				int bestDist = std::numeric_limits<int>::max();
				for(int s = 0; s < seats; ++s)
				{
					if(!rulebook.holds(position, s))
						continue;
					const Node sn = atlas.seatNode(s);
					if(isNodeStuck(atlas, position, state, c, sn))
						continue;
					const PathCheck chk = inspectPath(rulebook, position, c, sn);
					if(chk.reachable && chk.maxGuard == 0 && chk.cost <= position.captains[c].points && chk.cost < bestDist)
					{
						bestDist = chk.cost;
						bestSeat = s;
					}
				}
				if(bestSeat >= 0 && marchTo(rulebook, position, orders, c, atlas.seatNode(bestSeat), false, general))
				{
					if(rulebook.seatUnder(position, c) == bestSeat)
						rulebook.leave(position, c);
					busy[c] = 1;
				}
			}
		}
		else if(hasArts && !isCarryStuck(atlas, state, c, general))
		{
			const PathCheck chk = inspectPath(rulebook, position, c, position.captains[general].at);
			if(chk.reachable && chk.maxGuard == 0 && executeCarry(rulebook, position, orders, c, general))
				busy[c] = 1;
		}
	}
}

bool townTeachesNew(const Rulebook & rulebook, const Position & position, int captain, int seat)
{
	if(seat < 0 || !rulebook.holds(position, seat))
		return false;
	const Captain & hero = position.captains[captain];
	const int reach = std::min(rulebook.guildOf(position, seat), hero.guildCap);
	if(reach <= 0)
		return false;
	if(!hero.book)
		return position.purse[Res::Gold] >= rulebook.atlas().start().rules.bookCost;
	const TownSpec & town = rulebook.atlas().start().towns[seat];
	int highestCombat = 0;
	for(const GuildSpell & spell : town.spells)
	{
		if(spell.level > reach)
			continue;
		if(spell.combat)
			highestCombat = std::max(highestCombat, spell.level);
		if(spell.adventure)
		{
			const size_t colon = spell.key.find(':');
			const std::string name = colon == std::string::npos ? spell.key : spell.key.substr(colon + 1);
			if((name == "townPortal" || name == "dimensionDoor" || name == "fly" || name == "waterWalk") && !findSpell(hero, name))
				return true;
		}
	}
	if(!hero.casts && highestCombat > 0)
		return true;
	return highestCombat > hero.spellTier;
}

double strategicValue(const Rulebook & rulebook, const Position & position, int captain, Node node, bool isGeneral)
{
	const Atlas & atlas = rulebook.atlas();
	const NodeInfo & info = atlas.node(node);
	const Captain & hero = position.captains[captain];

	if(info.kind == NodeKind::Seat)
	{
		const int seat = info.spec;
		if(!rulebook.holds(position, seat))
			return 0.0;
		double val = 0.0;
		if(isGeneral && townTeachesNew(rulebook, position, captain, seat))
		{
			const int guild = rulebook.guildOf(position, seat);
			val += guild >= 4 ? 36000.0 : (guild >= 3 ? 22000.0 : 14000.0);
		}
		if(isGeneral && hero.casts && hero.manaCap >= 20 && rulebook.guildOf(position, seat) >= 1)
		{
			if(hero.mana < 15 || hero.mana * 100 < hero.manaCap * 35)
				val += 48000.0;
			else if(hero.mana * 100 < hero.manaCap * 55)
				val += 14000.0;
		}
		const int64_t gar = position.seats[seat].garrison.total();
		const int64_t bigPull = std::max<int64_t>(18000, static_cast<int64_t>(hero.army.total() * 0.20));
		if(isGeneral && gar >= bigPull)
			val += static_cast<double>(gar) * 1.40;
		return val;
	}
	if(info.kind == NodeKind::Lookout)
	{
		if(info.unseen <= 0 || (position.marks[node] & Taken))
			return 0.0;
		return 1600.0 + 40.0 * std::min(info.unseen, 60);
	}
	if(info.kind != NodeKind::Place)
		return 0.0;

	const PlaceSpec * place = atlas.place(node);
	if(!place)
		return 0.0;
	const uint8_t m = position.marks[node];
	if(!(m & Known))
		return 0.0;
	if(place->renewal == Renewal::PerHero)
	{
		const uint8_t bit = static_cast<uint8_t>(1u << (captain % 8));
		if(position.visitedBy[node] & bit)
			return 0.0;
	}
	else if(m & Taken)
		return 0.0;
	if(place->kind == "rival")
	{
		if(m & Fallen)
			return 0.0;
		return isGeneral ? 180000.0 + static_cast<double>(rulebook.guardAt(position, node)) * 1.5 : 0.0;
	}
	if(place->kind == "town")
	{
		if(m & Ours)
			return 0.0;
		if(!isGeneral)
			return 88000.0;
		return place->owner == Owner::Other ? 85000.0 : 76000.0;
	}
	if(place->kind == "mine")
	{
		if(m & Ours)
			return 0.0;
		if(place->gift.daily[Res::Gold] > 0)
			return 26000.0;
		const bool earlyWoodOre = position.day <= 7 && (place->gift.daily[Res::Wood] > 0 || place->gift.daily[Res::Ore] > 0);
		return earlyWoodOre ? 22000.0 : 14000.0;
	}
	if(place->kind == "dwelling" || place->kind == "seller")
	{
		const int base = atlas.unitsBase(node);
		Resources spare = position.purse;
		int64_t harvestStrength = 0;
		bool anyFree = false;
		for(size_t i = 0; i < place->gift.units.size(); ++i)
		{
			const int avail = position.stock[base + static_cast<int>(i)];
			if(avail <= 0)
				continue;
			const Units & u = place->gift.units[i];
			int canBuy = avail;
			bool freeUnit = true;
			for(int r = 0; r < ResCount; ++r)
			{
				if(u.unitCost.amount[r] > 0)
				{
					freeUnit = false;
					canBuy = std::min(canBuy, static_cast<int>(spare.amount[r] / u.unitCost.amount[r]));
				}
			}
			if(canBuy <= 0)
				continue;
			if(freeUnit)
				anyFree = true;
			for(int r = 0; r < ResCount; ++r)
				spare.amount[r] -= u.unitCost.amount[r] * canBuy;
			harvestStrength += static_cast<int64_t>(canBuy) * u.unitStrength;
		}
		if(place->kind == "seller" || (m & Ours))
		{
			if(harvestStrength < 600 && !anyFree)
				return 0.0;
			return 3500.0 + static_cast<double>(harvestStrength) * 2.4;
		}
		double dwellVal = 14000.0;
		for(const Units & u : place->gift.units)
			dwellVal += static_cast<double>(u.growth) * static_cast<double>(u.unitStrength) * 2.5;
		return dwellVal + static_cast<double>(harvestStrength) * 1.5;
	}
	if(place->kind == "well")
	{
		if(!isGeneral || !hero.casts || hero.manaCap < 20)
			return 0.0;
		if(hero.mana < 15 || hero.mana * 100 < hero.manaCap * 35)
			return 55000.0;
		if(hero.mana * 100 < hero.manaCap * 60)
			return 24000.0 * (1.0 - static_cast<double>(hero.mana) / std::max(1, hero.manaCap));
		return 0.0;
	}
	if(place->kind == "artifact")
		return isGeneral ? 24000.0 : 14000.0;
	if(place->kind == "boost")
	{
		if(!isGeneral)
			return 0.0;
		return 28000.0 + (place->gift.might - 1.0) * 90000.0 + static_cast<double>(place->gift.experience) * 3.5;
	}
	if(place->kind == "bank")
		return isGeneral ? 28000.0 + static_cast<double>(goldValue(place->gift.once)) * 1.8 : 0.0;
	if(place->kind == "chest")
		return isGeneral ? 6500.0 : 5500.0;
	if(place->kind == "pile")
	{
		const int64_t g = goldValue(place->gift.once);
		if(g <= 0 && place->gift.experience <= 0)
			return 0.0;
		return 3200.0 + static_cast<double>(g) * 1.4;
	}
	if(place->kind == "merchant")
	{
		if(!isGeneral)
			return 0.0;
		for(const Offer & o : place->offers)
			if(o.cost <= position.purse[Res::Gold] && o.might > 1.03)
				return 12000.0;
		return 0.0;
	}
	if(place->kind == "monster")
	{
		if(m & Fallen)
			return 0.0;
		if(!isGeneral)
			return 0.0;
		double unlock = 0.0;
		for(Node around : atlas.around(node))
		{
			const PlaceSpec * adj = atlas.place(around);
			if(!adj || (position.marks[around] & (Taken | Ours)))
				continue;
			if(adj->kind == "town")
				unlock += 24000.0;
			else if(adj->kind == "mine" || adj->kind == "dwelling")
				unlock += 9000.0;
			else if(adj->kind == "artifact" || adj->kind == "boost")
				unlock += 6000.0;
			else
				unlock += 2000.0;
		}
		double breakout = 0.0;
		if(place->zone && atlas.start().ground.unseenWithin(place->tile, 10) >= 14)
		{
			int held = 0;
			for(int s = 0; s < static_cast<int>(position.seats.size()); ++s)
				held += rulebook.holds(position, s) ? 1 : 0;
			breakout = held <= 1 ? 24000.0 : 16000.0;
		}
		return 3500.0 + static_cast<double>(place->guardExperience) * 2.2 + unlock + breakout;
	}
	return 0.0;
}

Node findEnRouteBonus(const Rulebook & rulebook, const Position & position, int captain, Node goal, bool isGeneral, const MarshalState & state, const std::set<Node> & claimed)
{
	const Atlas & atlas = rulebook.atlas();
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.at == NoNode)
		return NoNode;
	const int direct = atlas.far(hero.at, goal);
	if(direct < 0)
		return NoNode;
	Node best = NoNode;
	double bestScore = 0.0;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		if(node == goal || node == hero.at || claimed.count(node) || isNodeStuck(atlas, position, state, captain, node))
			continue;
		const PlaceSpec * place = atlas.place(node);
		if(!place)
			continue;
		const double val = strategicValue(rulebook, position, captain, node, isGeneral);
		if(val < 2500.0)
			continue;
		const PathCheck toNode = inspectPath(rulebook, position, captain, node);
		if(!toNode.reachable || toNode.cost > hero.points)
			continue;
		if(toNode.maxGuard > 0 && (!isGeneral || toNode.minOdds < 0.94 || toNode.totalLoss > 0.05))
			continue;
		const int after = atlas.far(node, goal);
		if(after < 0)
			continue;
		const int detour = toNode.cost + after - direct;
		if(detour > 350)
			continue;
		const double score = val / static_cast<double>(detour + 100);
		if(score > bestScore)
		{
			bestScore = score;
			best = node;
		}
	}
	return best;
}

void runGeneralTurn(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int general, MarshalState & state, const MarshalOptions & options, std::set<Node> & claimed)
{
	const Atlas & atlas = rulebook.atlas();
	const double lossCap = position.day <= 10 ? options.earlyLossCap : options.midLossCap;
	int heldTowns = 0;
	for(int s = 0; s < static_cast<int>(position.seats.size()); ++s)
		heldTowns += rulebook.holds(position, s) ? 1 : 0;

	for(int stop = 0; stop < MaxStopsPerHero; ++stop)
	{
		const Captain & hero = position.captains[general];
		if(!hero.alive || hero.at == NoNode || hero.points <= MinMoveLeft)
			break;

		Node chosen = NoNode;
		double bestScore = 0.0;

		if(heldTowns == 0)
		{
			for(Node node = 0; node < atlas.size(); ++node)
			{
				const PlaceSpec * place = atlas.place(node);
				if(!place || place->kind != "town" || (position.marks[node] & Ours) || isNodeStuck(atlas, position, state, general, node))
					continue;
				const PathCheck chk = inspectPath(rulebook, position, general, node);
				if(!chk.reachable || chk.minOdds < 0.35)
					continue;
				const double days = static_cast<double>(chk.cost) / static_cast<double>(std::max(1, hero.daily));
				const double score = (100000.0 * chk.minOdds) / (days + 0.5);
				if(score > bestScore)
				{
					bestScore = score;
					chosen = node;
				}
			}
		}

		if(chosen == NoNode && state.goalObject != NoObject && position.day - state.goalDay <= 5)
		{
			for(Node node = 0; node < atlas.size(); ++node)
			{
				const PlaceSpec * place = atlas.place(node);
				if(!place || place->id != state.goalObject)
					continue;
				if((position.marks[node] & (Taken | Ours | Fallen)) || isNodeStuck(atlas, position, state, general, node))
				{
					state.goalObject = NoObject;
					break;
				}
				const PathCheck chk = inspectPath(rulebook, position, general, node);
				const double reqOdds = place->kind == "town" ? options.townCaptureOdds : (place->kind == "rival" ? options.heroAttackOdds : options.neutralOdds);
				const double reqLoss = place->kind == "town" ? 0.30 : (place->kind == "rival" ? 0.40 : lossCap);
				const bool offensive = place->kind == "rival" || (place->kind == "town" && place->owner == Owner::Other);
				if(safeFor(chk, reqOdds, reqLoss) && chk.cost <= hero.daily * 5 && (offensive || safeTurnEnd(rulebook, position, general, node)))
				{
					chosen = node;
					bestScore = 1e9;
				}
				break;
			}
		}

		if(chosen == NoNode)
		{
			bool anyEnemyVisible = false;
			for(Node n = 0; n < atlas.size(); ++n)
			{
				const PlaceSpec * p = atlas.place(n);
				if(!p || !(position.marks[n] & Known))
					continue;
				if((p->kind == "rival" && !(position.marks[n] & Fallen)) || (p->kind == "town" && p->owner == Owner::Other && !(position.marks[n] & Ours)))
				{
					anyEnemyVisible = true;
					break;
				}
			}
			const bool huntFog = position.day >= 50 && !anyEnemyVisible;
			const int64_t bigCourierFloor = std::max<int64_t>(25000, static_cast<int64_t>(hero.army.total() * 0.25));
			for(int c = 0; c < static_cast<int>(position.captains.size()); ++c)
			{
				if(c == general || !position.captains[c].alive || position.captains[c].at == NoNode)
					continue;
				const int64_t cArmy = position.captains[c].army.total();
				if(cArmy < bigCourierFloor)
					continue;
				const Node cNode = position.captains[c].at;
				if(cNode == hero.at)
					continue;
				const PathCheck chk = inspectPath(rulebook, position, general, cNode);
				if(!chk.reachable || chk.maxGuard > 0 || chk.cost <= 400 || chk.cost > hero.daily * 4)
					continue;
				Node meetNode = NoNode;
				Node cur = hero.at;
				for(int hop = 0; hop < MaxHops && cur != cNode; ++hop)
				{
					const Node nxt = atlas.next(cur, cNode);
					if(nxt == NoNode || nxt == cur)
						break;
					if(nxt == cNode)
					{
						meetNode = cur;
						break;
					}
					cur = nxt;
				}
				if(meetNode == NoNode || meetNode == hero.at || isNodeStuck(atlas, position, state, general, meetNode))
					continue;
				const double days = static_cast<double>(chk.cost) / static_cast<double>(std::max(1, hero.daily));
				const double score = (static_cast<double>(cArmy) * 1.4) / (days + 0.30);
				if(score > bestScore && safeTurnEnd(rulebook, position, general, meetNode))
				{
					bestScore = score;
					chosen = meetNode;
				}
			}
			for(Node node = 0; node < atlas.size(); ++node)
			{
				if(node == hero.at || claimed.count(node) || isNodeStuck(atlas, position, state, general, node))
					continue;
				double val = strategicValue(rulebook, position, general, node, true);
				if(huntFog && atlas.node(node).kind == NodeKind::Lookout && atlas.node(node).unseen > 0 && !(position.marks[node] & Taken))
					val = std::max(val, 18000.0 + 200.0 * std::min(atlas.node(node).unseen, 60));
				if(val <= 0.0)
					continue;
				const PathCheck chk = inspectPath(rulebook, position, general, node);
				if(!chk.reachable)
					continue;
				const PlaceSpec * place = atlas.place(node);
				if(huntFog && place && place->kind == "monster" && place->zone && atlas.start().ground.unseenWithin(place->tile, 12) >= 10)
					val += 30000.0;
				double reqOdds = options.neutralOdds;
				double reqLoss = lossCap;
				double maxDays = huntFog && atlas.node(node).kind == NodeKind::Lookout ? 10.0 : 4.5;
				if(place && place->kind == "rival")
				{
					reqOdds = chk.cost <= hero.points ? 0.54 : options.heroAttackOdds;
					reqLoss = 0.55;
					maxDays = 8.0;
				}
				else if(place && place->kind == "town")
				{
					reqOdds = options.townCaptureOdds;
					reqLoss = 0.35;
					maxDays = place->owner == Owner::Other ? 14.0 : 8.0;
				}
				else if(place && place->kind == "bank")
				{
					reqOdds = 0.86;
					reqLoss = 0.28;
				}
				else if(place && place->kind == "monster" && place->zone && position.day >= 8)
					reqLoss = position.day >= 14 ? 0.30 : 0.24;
				else if(atlas.node(node).kind == NodeKind::Seat)
					maxDays = 7.0;
				const double days = static_cast<double>(chk.cost) / static_cast<double>(std::max(1, hero.daily));
				if(days > maxDays || !safeFor(chk, reqOdds, reqLoss))
					continue;
				const bool offensive = place && (place->kind == "rival" || (place->kind == "town" && place->owner == Owner::Other));
				if(!offensive && !safeCorridor(rulebook, position, general, node, 1, 0.72))
					continue;
				const double lossPenalty = 1.0 - chk.totalLoss * 1.4;
				const double score = (val * std::max(0.25, lossPenalty)) / (days + 0.30);
				if(score > bestScore)
				{
					bestScore = score;
					chosen = node;
				}
			}
			if(chosen != NoNode)
			{
				const PlaceSpec * place = atlas.place(chosen);
				if(place && (place->kind == "town" || place->kind == "rival" || place->kind == "dwelling"))
				{
					state.goalObject = place->id;
					state.goalDay = position.day;
				}
			}
		}

		if(chosen == NoNode)
			break;

		const Node bonus = findEnRouteBonus(rulebook, position, general, chosen, true, state, claimed);
		const Node nextTarget = bonus != NoNode ? bonus : chosen;
		claimed.insert(nextTarget);

		if(!marchTo(rulebook, position, orders, general, nextTarget, true, general))
			break;
		if(position.captains[general].at == chosen && state.goalObject != NoObject)
		{
			const PlaceSpec * place = atlas.place(chosen);
			if(place && place->id == state.goalObject)
				state.goalObject = NoObject;
		}
	}
}

void runHelperTurn(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int captain, bool collector, int scoutSlot, int scoutCount, int general, const MarshalState & state, const MarshalOptions & options, std::set<Node> & claimed)
{
	const Atlas & atlas = rulebook.atlas();
	Tile homeTile{};
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
		if(rulebook.holds(position, seat))
		{
			homeTile = atlas.start().towns[seat].tile;
			break;
		}
	const double sectorAngle = scoutCount > 0 ? (6.283185307 * scoutSlot / scoutCount) - 3.141592653 : 0.0;
	const bool pioneer = !collector && (scoutSlot == 0 || (position.day <= 24 && scoutSlot % 2 == 0));

	for(int stop = 0; stop < MaxStopsPerHero; ++stop)
	{
		const Captain & hero = position.captains[captain];
		if(!hero.alive || hero.at == NoNode || hero.points <= MinMoveLeft)
			break;

		Node chosen = NoNode;
		double bestScore = 0.0;
		for(Node node = 0; node < atlas.size(); ++node)
		{
			if(node == hero.at || claimed.count(node) || isNodeStuck(atlas, position, state, captain, node))
				continue;
			double val = strategicValue(rulebook, position, captain, node, collector);
			if(val <= 0.0)
				continue;
			const PathCheck chk = inspectPath(rulebook, position, captain, node);
			if(!chk.reachable)
				continue;
			if(collector)
			{
				if(!safeFor(chk, options.collectorOdds, options.collectorLossCap))
					continue;
			}
			else
			{
				if(chk.maxGuard > 0)
					continue;
			}
			const double days = static_cast<double>(chk.cost) / static_cast<double>(std::max(1, hero.daily));
			if(days > 4.0)
				continue;
			if(hero.army.total() >= 8000 ? !safeTurnEnd(rulebook, position, captain, node) : !safeDestination(rulebook, position, captain, node))
				continue;
			if(!collector && atlas.node(node).kind == NodeKind::Lookout)
			{
				if(pioneer)
					val = (position.day > 24 ? 6500.0 : 4800.0) + (position.day > 24 ? 130.0 : 110.0) * std::min(atlas.node(node).unseen, 60);
				if(scoutCount > 1)
				{
					const Tile t = atlas.node(node).tile;
					const double ang = std::atan2(static_cast<double>(t.y - homeTile.y), static_cast<double>(t.x - homeTile.x));
					double diff = std::abs(ang - sectorAngle);
					if(diff > 3.141592653)
						diff = 6.283185307 - diff;
					val *= (1.45 - 0.35 * (diff / 3.141592653));
				}
			}
			const double score = val / (days + 0.25);
			if(score > bestScore)
			{
				bestScore = score;
				chosen = node;
			}
		}
		if(chosen == NoNode)
			break;
		claimed.insert(chosen);
		if(!marchTo(rulebook, position, orders, captain, chosen, collector, general))
			break;
	}
}

void shelterExposed(const Rulebook & rulebook, Position & position, std::vector<Order> & orders, int general)
{
	const Atlas & atlas = rulebook.atlas();
	for(int c = 0; c < static_cast<int>(position.captains.size()); ++c)
	{
		const Captain & hero = position.captains[c];
		if(!hero.alive || hero.at == NoNode || hero.points <= 0 || !rulebook.exposed(position, hero))
			continue;
		bool escaped = false;
		for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
			if(tryPortal(rulebook, position, orders, c, seat))
			{
				escaped = true;
				break;
			}
		if(escaped)
			continue;
		const Node refuge = atlas.nearest(hero.at, [&](Node node)
		{
			if(!(position.marks[node] & Known))
				return false;
			if(nodeGuard(rulebook, position, node) > 0)
				return false;
			if(const int seat = atlas.seatAt(node); seat >= 0 && rulebook.holds(position, seat))
				return true;
			Captain there = hero;
			there.at = node;
			there.to = NoNode;
			there.gone = 0;
			return !rulebook.exposed(position, there);
		});
		if(refuge != NoNode && refuge != hero.at)
			marchTo(rulebook, position, orders, c, refuge, false, general);
	}
}

}

std::vector<Order> planMarshalDay(const Rulebook & rulebook, Position position, MarshalState & state, const MarshalOptions & options)
{
	pruneStuck(state, position.day);
	std::vector<Order> orders;
	const Start & start = rulebook.atlas().start();
	const int general = pickGeneral(position, start, state.general);
	if(general >= 0 && general < static_cast<int>(start.heroes.size()))
		state.general = start.heroes[general].id;

	marshal::runEconomy(rulebook, position, orders, general);

	const int count = static_cast<int>(position.captains.size());
	std::vector<uint8_t> collectors(count, 0);
	std::vector<uint8_t> busy(count, 0);
	int heldTowns = 0;
	for(int s = 0; s < static_cast<int>(position.seats.size()); ++s)
		heldTowns += rulebook.holds(position, s) ? 1 : 0;
	if(position.day >= 24 && heldTowns >= 2 && general >= 0 && position.captains[general].alive && position.captains[general].at != NoNode)
	{
		const int64_t genArmy = position.captains[general].army.total();
		int assigned = 0;
		for(int c = 0; c < count && assigned < 1; ++c)
		{
			if(c == general || !position.captains[c].alive || position.captains[c].at == NoNode)
				continue;
			const int64_t army = position.captains[c].army.total();
			const int dist = rulebook.atlas().far(position.captains[c].at, position.captains[general].at);
			if(army >= 10000 && army * 100 <= genArmy * 20 && !rulebook.exposed(position, position.captains[c]) && (dist < 0 || dist > position.captains[c].daily * 3))
			{
				collectors[c] = 1;
				++assigned;
			}
		}
	}

	runMagicRefillAndDefense(rulebook, position, orders, general, options, busy);
	for(int c = 0; c < count; ++c)
	{
		if(c == general || busy[c] || !position.captains[c].alive || position.captains[c].at == NoNode)
			continue;
		const Captain & h = position.captains[c];
		const int seat = rulebook.seatUnder(position, c);
		if(seat >= 0 && marshal::townThreatened(rulebook, position, seat, 2))
		{
			busy[c] = 1;
			continue;
		}
		if(findSpell(h, "townPortal") && (rulebook.exposed(position, h) || h.army.total() >= 10000))
		{
			for(int s = 0; s < static_cast<int>(position.seats.size()); ++s)
				if(tryPortal(rulebook, position, orders, c, s))
				{
					rulebook.leave(position, c);
					busy[c] = 1;
					break;
				}
		}
	}
	runRelayLogistics(rulebook, position, orders, general, state, collectors, busy);

	std::set<Node> claimed;
	if(general >= 0 && !busy[general])
		runGeneralTurn(rulebook, position, orders, general, state, options, claimed);

	int scoutCount = 0;
	for(int c = 0; c < count; ++c)
		if(c != general && !busy[c] && !collectors[c] && position.captains[c].alive)
			++scoutCount;

	int scoutIdx = 0;
	for(int c = 0; c < count; ++c)
	{
		if(c == general || busy[c] || !position.captains[c].alive || position.captains[c].at == NoNode)
			continue;
		const bool isCol = collectors[c] != 0;
		runHelperTurn(rulebook, position, orders, c, isCol, isCol ? 0 : scoutIdx++, scoutCount, general, state, options, claimed);
	}

	shelterExposed(rulebook, position, orders, general);
	return orders;
}

Marshal::Marshal(Scout scout, std::shared_ptr<const Meeting> meeting, MarshalOptions options)
	: scout(std::move(scout))
	, meeting(std::move(meeting))
	, options(options)
{
}

TurnReport Marshal::takeTurn(Game & game)
{
	TurnReport report;
	const int limit = std::max(1, options.rounds);
	for(int round = 0; round < limit; ++round)
		if(!playRound(game, round, report))
			break;
	return report;
}

bool Marshal::playRound(Game & game, int round, TurnReport & report)
{
	Start start = scout();
	const int today = start.day;
	Atlas atlas(std::move(start));
	const Position pos = first(atlas, 1);
	const Rulebook rulebook(atlas, *meeting);
	const std::vector<Order> orders = planMarshalDay(rulebook, pos, state, options);

	int leadIdx = -1;
	for(int i = 0; i < static_cast<int>(atlas.start().heroes.size()); ++i)
		if(atlas.start().heroes[i].id == state.general)
			leadIdx = i;

	const bool looksAgain = round + 1 < std::max(1, options.rounds);
	Herald herald(atlas, game, *meeting, 0.60, 2.0, leadIdx, looksAgain, leadIdx);
	TurnReport step = herald.carryOut(orders);
	bool anyStuck = false;
	for(const auto & ev : step.events)
	{
		const auto * moved = std::get_if<Step>(&ev);
		if(!moved || moved->result != MoveResult::Stuck)
			continue;
		anyStuck = true;
		if(moved->aim.kind == AimKind::Carry)
			state.stuckCarries[{moved->aim.hero, moved->aim.target}] = today;
		else
		{
			if(moved->aim.target != NoObject)
				state.stuckObjects[{moved->aim.hero, moved->aim.target}] = today;
			state.stuckTiles[{moved->aim.hero, moved->aim.tile}] = today;
			if(moved->aim.hero == state.general && moved->aim.target == state.goalObject)
				state.goalObject = NoObject;
		}
	}
	report.events.insert(report.events.end(), step.events.begin(), step.events.end());
	report.rounds = round + 1;
	if(!looksAgain)
		return false;
	if(herald.sawMore())
		return true;
	if(!anyStuck)
		return false;
	for(const Hero & h : game.heroes())
		if(h.movePoints > MinMoveLeft)
			return true;
	return false;
}

}
