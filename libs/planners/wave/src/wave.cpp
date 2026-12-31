#include "vanguard/wave/wave.h"

#include "vanguard/bridge/herald.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <tuple>
#include <utility>

namespace vanguard::sim
{

namespace
{

constexpr double ArmyGoldRate = 0.72;
constexpr int DefaultDailyMove = 1500;
constexpr int MaxGraphMp = 100000000;

int chebyshevTiles(Tile a, Tile b)
{
	if(a.z != b.z)
		return 999;
	return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y));
}

double euclideanTiles(Tile a, Tile b)
{
	if(a.z != b.z)
		return 180.0;
	const double dx = static_cast<double>(a.x - b.x);
	const double dy = static_cast<double>(a.y - b.y);
	return std::sqrt(dx * dx + dy * dy);
}

bool isAutoMarkerBuilding(const BuildingSpec & b)
{
	if(b.name.rfind("extra", 0) == 0 && b.cost == Resources{})
		return true;
	if(b.cost == Resources{} && b.daily == Resources{} && b.growth <= 0 && b.fort <= 0 && b.guild <= 0 && !b.market && b.hordeGrowth <= 0)
		return true;
	return false;
}

double resourceShadowGold(const Resources & res, const Start & start)
{
	double total = static_cast<double>(res[Res::Gold]);
	for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
	{
		const Res r = static_cast<Res>(i);
		if(r == Res::Gold || res[r] == 0)
			continue;
		const int64_t mid = (r == Res::Wood || r == Res::Ore) ? 125 : 250;
		const int64_t sale = start.rules.sale[r] > 0 ? start.rules.sale[r] : (mid / 2);
		const int64_t buy = start.rules.price[r] > 0 ? start.rules.price[r] : (mid * 3);
		const double unitVal = 0.55 * static_cast<double>(sale) + 0.45 * std::min<double>(static_cast<double>(mid * 2), static_cast<double>(buy));
		total += static_cast<double>(res[r]) * unitVal;
	}
	return total;
}

const KnownSpell * findKnownSpell(const Captain & cap, const std::string & key)
{
	for(const KnownSpell & sp : cap.spells)
		if(sp.key == key || sp.key == "core:" + key)
			return &sp;
	return nullptr;
}

bool isTavernBuildingName(const std::string & name)
{
	return name.find("tavern") != std::string::npos || name.find("Tavern") != std::string::npos;
}

bool hasBuiltTavern(const TownSpec & town, const Seat & seat)
{
	bool definesTavern = false;
	for(size_t i = 0; i < town.buildings.size() && i < seat.built.size(); ++i)
	{
		if(isTavernBuildingName(town.buildings[i].name))
		{
			definesTavern = true;
			if(seat.built[i] != 0)
				return true;
		}
	}
	return !definesTavern;
}

bool hasBuiltMarket(const Start & start, const Position & pos, const Rulebook & rulebook)
{
	for(int s = 0; s < static_cast<int>(start.towns.size()) && s < static_cast<int>(pos.seats.size()); ++s)
	{
		if(!rulebook.holds(pos, s))
			continue;
		const auto & specs = start.towns[s].buildings;
		const auto & built = pos.seats[s].built;
		for(size_t i = 0; i < specs.size() && i < built.size(); ++i)
			if(built[i] != 0 && specs[i].market)
				return true;
	}
	return false;
}

int countBuiltTaverns(const Start & start, const Position & pos, const Rulebook & rulebook)
{
	int count = 0;
	for(int s = 0; s < static_cast<int>(start.towns.size()) && s < static_cast<int>(pos.seats.size()); ++s)
		if(rulebook.holds(pos, s) && hasBuiltTavern(start.towns[s], pos.seats[s]))
			++count;
	return count;
}

double mpToDays(const Captain & cap, int mpCost)
{
	const int daily = std::max(1200, cap.daily);
	if(mpCost <= cap.points)
		return static_cast<double>(mpCost) / static_cast<double>(daily);
	const int rem = mpCost - std::max(0, cap.points);
	return 1.0 + static_cast<double>(rem) / static_cast<double>(daily);
}

bool captainHasMachine(const Captain & cap, const std::string & key)
{
	for(const std::string & m : cap.machines)
		if(m == key)
			return true;
	return false;
}

bool isRivalPlaceKind(const std::string & kind)
{
	return kind == "rival" || kind == "hero";
}

double captainMoraleFactor(const Start & start, const Army & army)
{
	std::set<int> factions;
	bool hasUndead = false;
	for(const Troop & tr : army.troops)
	{
		if(tr.strength <= 0 || tr.kind < 0 || tr.kind >= static_cast<int>(start.rules.alignments.size()))
			continue;
		const uint8_t code = start.rules.alignments[tr.kind];
		if(code == 0)
			continue;
		if((code & 1u) != 0)
			hasUndead = true;
		const int fac = static_cast<int>(code >> 1u);
		if(fac > 0)
			factions.insert(fac);
	}
	double penalty = 0.0;
	if(factions.size() > 2)
		penalty += 0.05 * static_cast<double>(factions.size() - 2);
	if(hasUndead && factions.size() >= 2)
		penalty += 0.05;
	return std::clamp(1.0 - penalty, 0.80, 1.0);
}

bool captainCanAbsorbUnitOffer(const Captain * cap, int unitKind)
{
	if(!cap || cap->army.troops.size() < 7 || unitKind < 0)
		return true;
	for(const Troop & tr : cap->army.troops)
		if(tr.kind == unitKind && tr.strength > 0)
			return true;
	return false;
}

int wallFortTier(const Start & start, const Position & pos, int seat)
{
	if(seat < 0 || seat >= static_cast<int>(start.towns.size()) || seat >= static_cast<int>(pos.seats.size()))
		return 0;
	int best = 0;
	const auto & specs = start.towns[seat].buildings;
	const auto & built = pos.seats[seat].built;
	for(size_t i = 0; i < specs.size() && i < built.size(); ++i)
		if(built[i] != 0)
			best = std::max(best, specs[i].fort);
	return best;
}

double wallMultiplier(int fortTier)
{
	if(fortTier >= 3)
		return 1.35;
	if(fortTier == 2)
		return 1.20;
	if(fortTier == 1)
		return 1.10;
	return 1.0;
}

double wallFlatBonus(int fortTier)
{
	if(fortTier >= 3)
		return 3000.0;
	if(fortTier == 2)
		return 1500.0;
	if(fortTier == 1)
		return 500.0;
	return 0.0;
}

struct SeatWaitingSummary
{
	int64_t fullStrength = 0;
	int64_t fullGoldCost = 0;
	int64_t affordableStrength = 0;
	int64_t affordableGoldCost = 0;
	std::vector<Levy> affordableLevies;
};

SeatWaitingSummary summarizeWaitingTroops(
	const Start & start,
	const Position & pos,
	const Rulebook & rulebook,
	int seat,
	Resources budget)
{
	SeatWaitingSummary out;
	if(seat < 0 || seat >= static_cast<int>(start.towns.size()) || seat >= static_cast<int>(pos.seats.size()))
		return out;
	if(!rulebook.holds(pos, seat))
		return out;

	struct TierOffer
	{
		int level = 0;
		int dwellingIdx = -1;
		int waiting = 0;
		int64_t unitStrength = 0;
		Resources unitCost;
	};
	std::vector<TierOffer> tiers;
	const auto & town = start.towns[seat];
	const auto & seatPos = pos.seats[seat];
	for(int lvl = 7; lvl >= 0; --lvl)
	{
		if(lvl >= static_cast<int>(seatPos.waiting.size()) || seatPos.waiting[lvl] <= 0)
			continue;
		const int dw = rulebook.dwellingOf(pos, seat, lvl);
		if(dw < 0 || dw >= static_cast<int>(town.buildings.size()))
			continue;
		const BuildingSpec & b = town.buildings[dw];
		if(b.unitStrength <= 0)
			continue;
		tiers.push_back(TierOffer{lvl, dw, seatPos.waiting[lvl], b.unitStrength, b.unitCost});
		out.fullStrength += static_cast<int64_t>(seatPos.waiting[lvl]) * b.unitStrength;
		out.fullGoldCost += static_cast<int64_t>(seatPos.waiting[lvl]) * b.unitCost[Res::Gold];
	}

	std::sort(tiers.begin(), tiers.end(), [](const TierOffer & a, const TierOffer & b)
	{
		const double effA = static_cast<double>(a.unitStrength) / std::max<double>(1.0, static_cast<double>(a.unitCost[Res::Gold]));
		const double effB = static_cast<double>(b.unitStrength) / std::max<double>(1.0, static_cast<double>(b.unitCost[Res::Gold]));
		if(std::abs(effA - effB) > 0.05)
			return effA > effB;
		return a.unitStrength > b.unitStrength;
	});

	for(const TierOffer & t : tiers)
	{
		int maxCount = t.waiting;
		for(size_t rIdx = 0; rIdx < static_cast<size_t>(ResCount); ++rIdx)
		{
			const Res r = static_cast<Res>(rIdx);
			if(t.unitCost[r] > 0)
				maxCount = std::min<int>(maxCount, static_cast<int>(std::max<int64_t>(0, budget[r]) / t.unitCost[r]));
		}
		if(maxCount <= 0)
			continue;
		for(size_t rIdx = 0; rIdx < static_cast<size_t>(ResCount); ++rIdx)
		{
			const Res r = static_cast<Res>(rIdx);
			budget[r] -= static_cast<int64_t>(maxCount) * t.unitCost[r];
		}
		out.affordableStrength += static_cast<int64_t>(maxCount) * t.unitStrength;
		out.affordableGoldCost += static_cast<int64_t>(maxCount) * t.unitCost[Res::Gold];
		out.affordableLevies.push_back(Levy{seat, t.level, maxCount});
	}
	return out;
}

int stationedHolderAtSeat(const Atlas & atlas, const Position & pos, int seat)
{
	const Node sNode = atlas.seatNode(seat);
	if(sNode == NoNode)
		return -1;
	for(int i = 0; i < static_cast<int>(pos.captains.size()); ++i)
	{
		const Captain & c = pos.captains[i];
		if(c.alive && c.garrisoned && c.at == sNode)
			return i;
	}
	return -1;
}

int visitingCaptainAtSeat(const Atlas & atlas, const Position & pos, int seat)
{
	const Node sNode = atlas.seatNode(seat);
	if(sNode == NoNode)
		return -1;
	for(int i = 0; i < static_cast<int>(pos.captains.size()); ++i)
	{
		const Captain & c = pos.captains[i];
		if(c.alive && !c.garrisoned && c.at == sNode)
			return i;
	}
	return -1;
}

int64_t seatStoredCohortMass(const Atlas & atlas, const Position & pos, int seat)
{
	if(seat < 0 || seat >= static_cast<int>(pos.seats.size()))
		return 0;
	int64_t mass = pos.seats[seat].garrison.total();
	const int holder = stationedHolderAtSeat(atlas, pos, seat);
	if(holder >= 0)
		mass += pos.captains[holder].army.total();
	return mass;
}

int64_t transferableMergedGain(const Army & carrier, const Army & garrison, const Army * upperHolder)
{
	Army pool = garrison;
	if(upperHolder)
	{
		for(const Troop & tr : upperHolder->troops)
			if(tr.strength > 0)
				join(pool, tr);
	}
	if(pool.empty())
		return 0;
	Army merged = carrier;
	pass(pool, merged);
	return std::max<int64_t>(0, merged.total() - carrier.total());
}

void emitSeatRefits(
	const Position & pos,
	const Rulebook & rulebook,
	int seat,
	int64_t keepGold,
	Resources & livePurse,
	std::vector<Order> & orders)
{
	Position refitPos = pos;
	refitPos.purse = livePurse;
	for(int kind : rulebook.refit(refitPos, seat, keepGold))
		orders.push_back(Refit{seat, kind});
}

bool placeAlreadyUsedByCaptain(const Atlas & atlas, const Position & pos, int captain, Node n)
{
	const PlaceSpec * p = atlas.place(n);
	if(!p)
		return false;
	if(p->spent)
		return true;
	if(n >= 0 && n < static_cast<int>(pos.marks.size()))
	{
		const uint8_t m = pos.marks[n];
		if(p->renewal == Renewal::Never && (m & Taken) != 0)
			return true;
		if(p->renewal == Renewal::Weekly && (m & Taken) != 0)
			return true;
		if(p->renewal == Renewal::Owned && (m & Ours) != 0 && p->gift.units.empty())
			return true;
	}
	if(p->renewal == Renewal::PerHero && captain >= 0 && captain < static_cast<int>(atlas.start().heroes.size()))
	{
		const int heroId = atlas.start().heroes[captain].id;
		for(int usedId : p->usedBy)
			if(usedId == heroId)
				return true;
		if(captain < 8 && n >= 0 && n < static_cast<int>(pos.visitedBy.size()))
		{
			if((pos.visitedBy[n] & static_cast<uint8_t>(1u << captain)) != 0)
				return true;
		}
	}
	return false;
}

bool isStockedOwnedOutsideDwelling(const Atlas & atlas, const Position & pos, Node n)
{
	const PlaceSpec * p = atlas.place(n);
	if(!p || p->kind != "dwelling")
		return false;
	const bool owned = p->owner == Owner::Us || (n >= 0 && n < static_cast<int>(pos.marks.size()) && (pos.marks[n] & Ours) != 0);
	if(!owned)
		return false;
	int base = atlas.unitsBase(n);
	for(size_t i = 0; i < p->gift.units.size(); ++i)
	{
		const int avail = (base >= 0 && base + static_cast<int>(i) < static_cast<int>(pos.stock.size()))
			? pos.stock[base + static_cast<int>(i)]
			: p->gift.units[i].available;
		if(avail > 0)
			return true;
	}
	return false;
}

int64_t effectiveNodeGuard(const Atlas & atlas, const Position & pos, const Rulebook & rulebook, Node n)
{
	if(n < 0 || n >= atlas.size())
		return 0;
	int64_t g = 0;
	const PlaceSpec * p = atlas.place(n);
	if(p && (pos.marks[n] & Fallen) == 0 && (pos.marks[n] & Ours) == 0 && p->owner != Owner::Us)
	{
		g = rulebook.guardAt(pos, n);
		if(p->kind == "town" && p->owner == Owner::Other)
			g = static_cast<int64_t>(std::llround(static_cast<double>(std::max<int64_t>(g, 1500)) * 1.25));
	}
	const int seat = atlas.seatAt(n);
	if(seat >= 0 && !rulebook.holds(pos, seat) && seat < static_cast<int>(pos.seats.size()))
		g = std::max(g, pos.seats[seat].garrison.total());
	for(Node co : atlas.colocated(n))
	{
		const PlaceSpec * cp = atlas.place(co);
		if(cp && isRivalPlaceKind(cp->kind) && cp->owner == Owner::Other && (pos.marks[co] & Fallen) == 0)
			g = std::max(g, rulebook.guardAt(pos, co));
	}
	return std::max<int64_t>(0, g);
}

bool nodeBlocksUnguardedPassage(const Atlas & atlas, const Position & pos, const Rulebook & rulebook, Node n)
{
	if(n < 0 || n >= atlas.size())
		return true;
	if(effectiveNodeGuard(atlas, pos, rulebook, n) > 0)
		return true;
	const int seat = atlas.seatAt(n);
	if(seat >= 0 && !rulebook.holds(pos, seat))
		return true;
	const PlaceSpec * p = atlas.place(n);
	if(!p)
		return false;
	if(isRivalPlaceKind(p->kind) && p->owner == Owner::Other && (pos.marks[n] & Fallen) == 0)
		return true;
	if(p->kind == "town" && p->owner != Owner::Us && (pos.marks[n] & Ours) == 0)
		return true;
	if(p->kind == "monolith" || p->kind == "oneway" || p->kind == "portal" || p->kind == "gate" || p->kind == "border_gate" || p->kind == "border_guard")
		return true;
	return false;
}

struct NodeValuation
{
	double weeklyOwnRepro = 0.0;
	double weeklyRivalRepro = 0.0;
	double dailyGold = 0.0;
	double oneShotPulse = 0.0;
	int precedenceTier = 3;
	bool actionable = false;
	bool isHub = false;
	bool isEnemyHub = false;
	bool isRivalHero = false;
};

int selectStickyLeadCaptain(const Start & start, const Position & pos, int persistedPrimaryHeroId)
{
	int persistedIdx = -1;
	int bestIdx = -1;
	double bestScore = -1.0;
	for(int i = 0; i < static_cast<int>(pos.captains.size()); ++i)
	{
		const Captain & cap = pos.captains[i];
		if(!cap.alive || cap.garrisoned)
			continue;
		if(i < static_cast<int>(start.heroes.size()) && start.heroes[i].id == persistedPrimaryHeroId)
			persistedIdx = i;
		const double sc = cap.battleForce()
			+ 4000.0 * static_cast<double>(std::max(0, cap.level - 1))
			+ (cap.book ? 2000.0 : 0.0)
			+ 500.0 * static_cast<double>(cap.artifacts);
		if(sc > bestScore)
		{
			bestScore = sc;
			bestIdx = i;
		}
	}
	if(persistedIdx >= 0)
	{
		const Captain & pCap = pos.captains[persistedIdx];
		for(int i = 0; i < static_cast<int>(pos.captains.size()); ++i)
		{
			if(i == persistedIdx)
				continue;
			const Captain & c = pos.captains[i];
			if(!c.alive || c.garrisoned)
				continue;
			if(c.level >= pCap.level && c.battleForce() > pCap.battleForce() * 2.25 + 12000.0)
				return i;
		}
		return persistedIdx;
	}
	return bestIdx;
}

double dynamicGuardWinBar(int day, double carrierForce, int precedenceTier, bool isHub, bool isEnemyHub, bool isRivalHero, double baseStrikeBar)
{
	if(isRivalHero)
		return 0.62;
	if(isEnemyHub)
		return 0.84;
	if(isHub)
		return 0.90;
	if(day <= 14 || carrierForce < 25000.0)
		return precedenceTier <= 1 ? std::max(baseStrikeBar, 0.945) : std::max(baseStrikeBar, 0.958);
	return precedenceTier <= 1 ? std::max(baseStrikeBar, 0.910) : std::max(baseStrikeBar, 0.925);
}

bool hasVisibleEnemyTown(const Atlas & atlas, const Position & pos)
{
	for(int u = 0; u < atlas.size(); ++u)
	{
		const PlaceSpec * p = atlas.place(u);
		if(p && p->kind == "town" && p->owner == Owner::Other && (pos.marks[u] & Ours) == 0)
			return true;
	}
	return false;
}

NodeValuation evaluateNodeForVector(
	const Atlas & atlas,
	const Position & pos,
	const Rulebook & rulebook,
	int captain,
	double carrierMass,
	Node n,
	const std::map<Tile, int> & visitedRenewables,
	const std::map<Tile, int> & stuckTiles,
	bool huntingHiddenEnemy = false,
	bool isScout = false)
{
	NodeValuation val;
	if(n < 0 || n >= atlas.size())
		return val;
	const NodeInfo & info = atlas.node(n);
	auto stuckIt = stuckTiles.find(info.tile);
	if(stuckIt != stuckTiles.end() && pos.day - stuckIt->second <= 6)
		return val;

	if(info.kind == NodeKind::Lookout)
	{
		if(info.unseen >= 4)
		{
			if(isScout)
			{
				const bool scoutHunt = (atlas.start().rules.aliveRivals > 0 && pos.day >= 15 && !hasVisibleEnemyTown(atlas, pos));
				const double perTile = scoutHunt
					? (info.frontier ? 250.0 : 165.0)
					: (info.frontier ? 195.0 : 130.0);
				val.oneShotPulse = static_cast<double>(info.unseen) * perTile + (info.frontier ? (scoutHunt ? 1100.0 : 650.0) : 0.0);
				val.precedenceTier = scoutHunt ? 1 : 2;
			}
			else if(huntingHiddenEnemy)
			{
				val.oneShotPulse = static_cast<double>(info.unseen) * (info.frontier ? 340.0 : 210.0) + (info.unseen >= 6 ? 3600.0 : 1000.0);
				val.precedenceTier = 1;
			}
			else
			{
				const double perTile = info.frontier ? 115.0 : 55.0;
				val.oneShotPulse = static_cast<double>(info.unseen) * perTile + (info.frontier && info.unseen >= 7 ? 750.0 : 0.0);
				val.precedenceTier = info.frontier ? 3 : 4;
			}
			val.actionable = true;
		}
		return val;
	}

	const int seat = atlas.seatAt(n);
	if(seat >= 0)
	{
		if(rulebook.holds(pos, seat))
			return val;
		val.isHub = true;
		val.dailyGold = 2000.0;
		val.weeklyOwnRepro = 8500.0 * ArmyGoldRate;
		val.oneShotPulse = 14000.0;
		val.precedenceTier = 0;
		val.actionable = true;
		return val;
	}

	const PlaceSpec * p = atlas.place(n);
	if(!p || p->kind.empty())
		return val;

	const int64_t guardForceHere = (!isScout) ? effectiveNodeGuard(atlas, pos, rulebook, n) : 0;
	const int64_t guardXpBase = std::max<int64_t>(guardForceHere / 2, p->guardExperience);
	const double combatXpBonus = (!isScout && guardXpBase > 0)
		? (std::min(9000.0, static_cast<double>(guardXpBase)) * (pos.day <= 35 ? 0.38 : 0.18))
		: 0.0;

	if(isRivalPlaceKind(p->kind))
	{
		if(p->owner == Owner::Other && p->seen && (pos.marks[n] & Fallen) == 0 && p->guard > 0)
		{
			val.isRivalHero = true;
			val.oneShotPulse = static_cast<double>(p->guard) * ArmyGoldRate;
			val.precedenceTier = 0;
			val.actionable = true;
		}
		return val;
	}

	if(p->kind == "town")
	{
		const bool ours = p->owner == Owner::Us || (pos.marks[n] & Ours) != 0;
		if(ours)
			return val;
		val.isHub = true;
		val.isEnemyHub = (p->owner == Owner::Other);
		const double townDaily = p->gift.daily[Res::Gold] > 0 ? static_cast<double>(p->gift.daily[Res::Gold]) : 2250.0;
		val.dailyGold = townDaily;
		val.weeklyOwnRepro = 9200.0 * ArmyGoldRate;
		if(val.isEnemyHub)
			val.weeklyRivalRepro = 9500.0 * ArmyGoldRate + 7.0 * townDaily * 0.65;
		val.oneShotPulse = (val.isEnemyHub ? 18000.0 : 14000.0) + combatXpBonus;
		val.precedenceTier = 0;
		val.actionable = true;
		return val;
	}

	if(placeAlreadyUsedByCaptain(atlas, pos, captain, n))
		return val;

	if(p->renewal == Renewal::Weekly || p->kind == "dwelling" || p->kind == "seller")
	{
		auto renIt = visitedRenewables.find(info.tile);
		if(renIt != visitedRenewables.end() && (pos.day - 1) / 7 == (renIt->second - 1) / 7)
			return val;
	}

	if(p->kind == "mine")
	{
		const bool ours = p->owner == Owner::Us || (pos.marks[n] & Ours) != 0;
		if(ours)
			return val;
		const double dailyEq = resourceShadowGold(p->gift.daily, atlas.start());
		val.dailyGold = std::max(360.0, dailyEq);
		if(p->owner == Owner::Other)
			val.weeklyRivalRepro = 7.0 * val.dailyGold * 0.65;
		const bool safeEasyGuard = !isScout && guardForceHere > 0
			&& captain >= 0 && captain < static_cast<int>(pos.captains.size())
			&& pos.captains[captain].battleForce() >= 3.0 * static_cast<double>(guardForceHere);
		val.oneShotPulse = 750.0 + combatXpBonus + (safeEasyGuard ? 2200.0 : 0.0);
		val.precedenceTier = safeEasyGuard ? 1 : 2;
		val.actionable = true;
		return val;
	}

	if(p->kind == "dwelling" || p->kind == "seller")
	{
		const Captain * capPtr = (captain >= 0 && captain < static_cast<int>(pos.captains.size())) ? &pos.captains[captain] : nullptr;
		const bool isDwelling = (p->kind == "dwelling");
		const bool ours = isDwelling && (p->owner == Owner::Us || (pos.marks[n] & Ours) != 0);
		double weeklyStrength = 0.0;
		double availNet = 0.0;
		bool canAbsorbAny = false;
		const int base = atlas.unitsBase(n);
		for(size_t i = 0; i < p->gift.units.size(); ++i)
		{
			const Units & u = p->gift.units[i];
			weeklyStrength += static_cast<double>(u.growth) * static_cast<double>(u.unitStrength);
			const int avail = (base >= 0 && base + static_cast<int>(i) < static_cast<int>(pos.stock.size()))
				? pos.stock[base + static_cast<int>(i)]
				: u.available;
			if(avail > 0 && captainCanAbsorbUnitOffer(capPtr, u.kind))
			{
				canAbsorbAny = true;
				const double netUnit = std::max(20.0, static_cast<double>(u.unitStrength) * 1.10 - static_cast<double>(u.unitCost[Res::Gold]) * 0.55);
				availNet += static_cast<double>(avail) * netUnit;
			}
		}
		if(isDwelling && !ours)
		{
			val.weeklyOwnRepro = std::max(1100.0, weeklyStrength * 0.95);
			if(p->owner == Owner::Other)
				val.weeklyRivalRepro = val.weeklyOwnRepro * 0.75;
			val.oneShotPulse = 950.0 + availNet + combatXpBonus;
			val.precedenceTier = 2;
			val.actionable = true;
		}
		else if(canAbsorbAny && availNet >= 900.0 && pos.purse[Res::Gold] >= 2500)
		{
			val.oneShotPulse = availNet;
			val.precedenceTier = 2;
			val.actionable = true;
		}
		return val;
	}

	double onceGold = resourceShadowGold(p->gift.once, atlas.start());
	double armyGift = static_cast<double>(p->gift.army.total()) * 1.15;
	double xpVal = static_cast<double>(p->gift.experience) * (isScout ? 0.25 : (pos.day <= 28 ? 1.25 : 0.75));
	if(p->gift.either && onceGold > 0.0 && xpVal > 0.0)
		onceGold = std::max(onceGold, xpVal * (isScout ? 0.85 : 1.15)), xpVal = 0.0;
	double mightDelta = std::max(0.0, p->gift.might - 1.0);
	double statBoostVal = isScout ? 0.0 : (mightDelta * std::max(18000.0, carrierMass) * 0.95);

	if(!isScout && !p->offers.empty() && pos.purse[Res::Gold] >= 2500)
	{
		for(const Offer & off : p->offers)
		{
			if(off.cost <= pos.purse[Res::Gold] && off.might > 1.01)
			{
				const double netOff = (off.might - 1.0) * std::max(20000.0, carrierMass) * 0.95 - static_cast<double>(off.cost) * 0.5;
				statBoostVal = std::max(statBoostVal, netOff);
			}
		}
	}

	double totalOnce = onceGold + armyGift + xpVal + statBoostVal;
	if(totalOnce > 80.0)
	{
		if(isScout && p->guard == 0)
			totalOnce *= 1.30;
		const bool minorWeeklyPickup = (!isScout
			&& p->renewal == Renewal::Weekly
			&& guardForceHere == 0
			&& statBoostVal <= 0.0
			&& armyGift <= 0.0
			&& (pos.day > 14 || carrierMass >= 18000.0));
		if(minorWeeklyPickup)
			totalOnce *= 0.18;
		val.oneShotPulse = totalOnce + combatXpBonus;
		val.precedenceTier = minorWeeklyPickup ? 4 : ((statBoostVal >= 1200.0 || armyGift >= 2500.0) ? 1 : 2);
		val.actionable = true;
		return val;
	}

	if(!isScout && p->kind == "monster" && (pos.marks[n] & Fallen) == 0)
	{
		if(p->zone || guardXpBase > 0)
		{
			val.oneShotPulse = (p->zone ? 1100.0 : 480.0) + combatXpBonus;
			val.precedenceTier = p->zone ? 2 : 3;
			val.actionable = true;
		}
	}
	return val;
}

struct DijkstraTree
{
	std::vector<int> dist;
	std::vector<Node> firstHop;
	std::vector<Node> parent;
	std::vector<int64_t> maxEdgeGuard;
};

DijkstraTree computeCaptainDijkstra(
	const Atlas & atlas,
	const Position & pos,
	const Rulebook & rulebook,
	int captain,
	Node source,
	int64_t maxAllowedGuard,
	const std::vector<int64_t> * precomputedGuards = nullptr)
{
	const int n = atlas.size();
	DijkstraTree tree;
	tree.dist.assign(n, MaxGraphMp);
	tree.firstHop.assign(n, NoNode);
	tree.parent.assign(n, NoNode);
	tree.maxEdgeGuard.assign(n, 0);
	if(source < 0 || source >= n)
		return tree;

	std::vector<int64_t> localGuards;
	if(!precomputedGuards || static_cast<int>(precomputedGuards->size()) != n)
	{
		localGuards.resize(n, 0);
		for(int u = 0; u < n; ++u)
			localGuards[u] = effectiveNodeGuard(atlas, pos, rulebook, u);
		precomputedGuards = &localGuards;
	}
	const std::vector<int64_t> & guards = *precomputedGuards;

	const Captain * cap = (captain >= 0 && captain < static_cast<int>(pos.captains.size())) ? &pos.captains[captain] : nullptr;
	using QItem = std::pair<int, Node>;
	std::priority_queue<QItem, std::vector<QItem>, std::greater<QItem>> pq;
	tree.dist[source] = 0;
	pq.push({0, source});

	while(!pq.empty())
	{
		const auto [d, u] = pq.top();
		pq.pop();
		if(d != tree.dist[u])
			continue;
		if(u != source && guards[u] > maxAllowedGuard)
			continue;

		for(const Way & w : atlas.ways(u))
		{
			if(w.to < 0 || w.to >= n)
				continue;
			if(w.wet && (!cap || !cap->afloat))
				continue;
			if(atlas.edge(w).has_value() && w.edgeAt == 0)
				continue;
			int64_t edgeGuard = 0;
			for(const Stop & st : atlas.stops(w))
				if(st.guard >= 0 && st.guard < n)
					edgeGuard = std::max(edgeGuard, guards[st.guard]);
			const int64_t destGuard = guards[w.to];
			const int64_t peakGuard = std::max({tree.maxEdgeGuard[u], edgeGuard, destGuard});
			if(edgeGuard > maxAllowedGuard)
				continue;
			const int stepCost = cap ? std::max(60, rulebook.cost(*cap, w)) : std::max(60, w.cost);
			const int nd = d + stepCost;
			if(nd < tree.dist[w.to])
			{
				tree.dist[w.to] = nd;
				tree.parent[w.to] = u;
				tree.firstHop[w.to] = (u == source) ? w.to : tree.firstHop[u];
				tree.maxEdgeGuard[w.to] = peakGuard;
				pq.push({nd, w.to});
			}
		}
	}
	return tree;
}

struct CorridorSurvival
{
	bool survivable = false;
	double minChance = 1.0;
	double finalMass = 0.0;
	double totalLossMass = 0.0;
	Node firstBlocker = NoNode;
};

CorridorSurvival simulateCorridorBattles(
	const Atlas & atlas,
	const Position & pos,
	const Rulebook & rulebook,
	const Meeting & odds,
	double heroMight,
	double startMass,
	Node from,
	Node to,
	const DijkstraTree & tree,
	double minChanceBar)
{
	CorridorSurvival res;
	res.finalMass = startMass;
	if(from == to)
	{
		res.survivable = true;
		return res;
	}

	std::vector<Node> guardSequence;
	std::set<Node> seenGuards;
	auto appendStopGuards = [&](Node a, Node b)
	{
		if(const Way * w = atlas.way(a, b))
		{
			for(const Stop & st : atlas.stops(*w))
			{
				if(st.guard != NoNode && seenGuards.insert(st.guard).second)
				{
					if(effectiveNodeGuard(atlas, pos, rulebook, st.guard) > 0)
						guardSequence.push_back(st.guard);
				}
			}
		}
		if(effectiveNodeGuard(atlas, pos, rulebook, b) > 0 && seenGuards.insert(b).second)
			guardSequence.push_back(b);
	};

	if(const Way * direct = atlas.way(from, to))
	{
		for(const Stop & st : atlas.stops(*direct))
		{
			if(st.guard != NoNode && seenGuards.insert(st.guard).second)
			{
				if(effectiveNodeGuard(atlas, pos, rulebook, st.guard) > 0)
					guardSequence.push_back(st.guard);
			}
		}
		if(effectiveNodeGuard(atlas, pos, rulebook, to) > 0 && seenGuards.insert(to).second)
			guardSequence.push_back(to);
	}
	else if(to >= 0 && to < static_cast<int>(tree.parent.size()) && tree.dist[to] < MaxGraphMp)
	{
		std::vector<Node> chain;
		for(Node cur = to; cur != NoNode && cur != from; cur = tree.parent[cur])
		{
			chain.push_back(cur);
			if(chain.size() > 64)
				break;
		}
		chain.push_back(from);
		std::reverse(chain.begin(), chain.end());
		for(size_t i = 0; i + 1 < chain.size(); ++i)
			appendStopGuards(chain[i], chain[i + 1]);
	}
	else
	{
		return res;
	}

	double curMass = startMass;
	for(Node gNode : guardSequence)
	{
		const int64_t gForce = effectiveNodeGuard(atlas, pos, rulebook, gNode);
		if(gForce <= 0)
			continue;
		const int64_t ourForce = static_cast<int64_t>(curMass * std::max(1.0, heroMight));
		const double winChance = odds.chance(ourForce, gForce);
		const double lossFrac = odds.loss(ourForce, gForce);
		res.minChance = std::min(res.minChance, winChance);
		if(winChance < minChanceBar)
		{
			res.firstBlocker = gNode;
			res.finalMass = curMass * std::max(0.0, 1.0 - lossFrac);
			res.totalLossMass = startMass - res.finalMass;
			return res;
		}
		const double lost = curMass * std::clamp(lossFrac, 0.0, 0.95);
		curMass = std::max(1.0, curMass - lost);
	}

	res.survivable = true;
	res.finalMass = curMass;
	res.totalLossMass = std::max(0.0, startMass - curMass);
	return res;
}

bool isLocalCutTile(const Ground & ground, Tile center)
{
	if(!ground.holds(center))
		return true;
	std::vector<Tile> ring;
	for(int dy = -1; dy <= 1; ++dy)
	{
		for(int dx = -1; dx <= 1; ++dx)
		{
			if(dx == 0 && dy == 0)
				continue;
			const Tile nb{center.x + dx, center.y + dy, center.z};
			if(!ground.holds(nb))
				continue;
			const size_t idx = ground.index(nb);
			if(idx < ground.step.size() && ground.step[idx] > 0 && !ground.wet(idx))
				ring.push_back(nb);
		}
	}
	if(ring.size() <= 1)
		return false;

	std::vector<uint8_t> vis(ring.size(), 0);
	std::queue<size_t> q;
	vis[0] = 1;
	q.push(0);
	size_t reached = 1;
	while(!q.empty())
	{
		const size_t i = q.front();
		q.pop();
		const size_t fromIdx = ground.index(ring[i]);
		for(size_t j = 0; j < ring.size(); ++j)
		{
			if(vis[j])
				continue;
			const int dx = ring[j].x - ring[i].x;
			const int dy = ring[j].y - ring[i].y;
			if(std::abs(dx) <= 1 && std::abs(dy) <= 1 && (dx != 0 || dy != 0))
			{
				const size_t toIdx = ground.index(ring[j]);
				if(fromIdx < ground.sides.size() && toIdx < ground.sides.size() && ground.joins(fromIdx, toIdx, dx, dy))
				{
					vis[j] = 1;
					++reached;
					q.push(j);
				}
			}
		}
	}
	return reached < ring.size();
}

bool isUnwantedIntermediateStop(const Atlas & atlas, const Position & pos, const Rulebook & rulebook, int captain, Node hop, Node finalGoal)
{
	if(hop == NoNode || hop == finalGoal)
		return false;
	const int seat = atlas.seatAt(hop);
	if(seat >= 0 && rulebook.holds(pos, seat))
		return true;
	const PlaceSpec * p = atlas.place(hop);
	if(!p)
		return false;
	if(p->kind == "town" && (p->owner == Owner::Us || (pos.marks[hop] & Ours) != 0))
		return true;
	if(placeAlreadyUsedByCaptain(atlas, pos, captain, hop))
		return true;
	if(isStockedOwnedOutsideDwelling(atlas, pos, hop))
		return true;
	return false;
}

Node chooseCleanRouteStep(
	const Atlas & atlas,
	const Position & pos,
	const Rulebook & rulebook,
	int captain,
	Node from,
	Node goal,
	const DijkstraTree & tree)
{
	if(from == NoNode || goal == NoNode || from == goal)
		return NoNode;
	if(atlas.way(from, goal) != nullptr)
		return goal;

	Node hop = (goal >= 0 && goal < static_cast<int>(tree.firstHop.size())) ? tree.firstHop[goal] : NoNode;
	if(hop == NoNode)
		hop = atlas.next(from, goal);
	if(hop == NoNode)
		return NoNode;

	if(!isUnwantedIntermediateStop(atlas, pos, rulebook, captain, hop, goal))
		return hop;

	const Tile hopTile = atlas.node(hop).tile;
	if(!isLocalCutTile(atlas.start().ground, hopTile))
	{
		Node bestAlt = NoNode;
		int bestScore = MaxGraphMp;
		const int baseDist = (goal >= 0 && goal < static_cast<int>(tree.dist.size())) ? tree.dist[goal] : MaxGraphMp;
		for(const Way & w : atlas.ways(from))
		{
			if(w.to == hop || w.to == from)
				continue;
			if(atlas.edge(w).has_value() && w.edgeAt == 0)
				continue;
			if(isUnwantedIntermediateStop(atlas, pos, rulebook, captain, w.to, goal))
				continue;
			int64_t guardOnWay = 0;
			for(const Stop & st : atlas.stops(w))
				guardOnWay = std::max(guardOnWay, effectiveNodeGuard(atlas, pos, rulebook, st.guard));
			if(guardOnWay > 0)
				continue;
			if(effectiveNodeGuard(atlas, pos, rulebook, w.to) > 0 && w.to != goal)
				continue;
			const int rem = atlas.far(w.to, goal);
			if(rem > 0)
			{
				const int total = w.cost + rem;
				if(total < bestScore && (baseDist >= MaxGraphMp || total <= baseDist + 900))
				{
					bestScore = total;
					bestAlt = w.to;
				}
			}
		}
		if(bestAlt != NoNode)
			return bestAlt;

		const Node afterHop = atlas.next(hop, goal);
		if(afterHop != NoNode && atlas.way(from, afterHop) != nullptr)
			return afterHop;
	}
	return hop;
}

bool emitRouteStepOrders(
	const Atlas & atlas,
	const Position & pos,
	const Rulebook & rulebook,
	int captain,
	Node from,
	Node stepNode,
	bool shouldLearn,
	std::vector<Order> & orders,
	const std::map<Tile, int> * stuckTiles)
{
	if(from == NoNode || stepNode == NoNode || from == stepNode)
		return false;
	const Way * way = atlas.way(from, stepNode);
	if(!way)
	{
		const Node nx = atlas.next(from, stepNode);
		if(nx != NoNode && nx != from)
		{
			stepNode = nx;
			way = atlas.way(from, stepNode);
		}
	}
	if(!way)
		return false;

	const std::optional<Tile> edge = atlas.edge(*way);
	if(!edge && stuckTiles != nullptr)
	{
		const auto it = stuckTiles->find(atlas.node(stepNode).tile);
		if(it != stuckTiles->end() && pos.day - it->second < 2)
			return false;
	}
	for(const Stop & stop : atlas.stops(*way))
	{
		if(stop.guard != NoNode
			&& stop.guard != stepNode
			&& (pos.marks[stop.guard] & Fallen) == 0
			&& effectiveNodeGuard(atlas, pos, rulebook, stop.guard) > 0
			&& (!edge || stop.at <= way->edgeAt))
		{
			orders.push_back(Leg{captain, stop.guard, false});
		}
	}
	if(!edge)
	{
		orders.push_back(Leg{captain, stepNode, shouldLearn});
		return true;
	}
	if(way->edgeAt > 0 && !way->wet && way->cost > 0 && way->cost < MaxGraphMp)
	{
		const Ground & g = atlas.start().ground;
		const bool inBounds = edge->x >= 0 && edge->y >= 0 && edge->z >= 0
			&& edge->x < g.size.x && edge->y < g.size.y && edge->z < g.size.z;
		if(!inBounds)
			return false;
		const size_t idx = static_cast<size_t>((edge->z * g.size.y + edge->y) * g.size.x + edge->x);
		if(idx >= g.step.size() || g.step[idx] <= 0 || (idx < g.water.size() && g.water[idx] != 0))
			return false;
		if(stuckTiles != nullptr)
		{
			const auto it = stuckTiles->find(*edge);
			if(it != stuckTiles->end() && pos.day - it->second < 2)
				return false;
		}
		orders.push_back(Venture{captain, *edge});
		return true;
	}
	return false;
}

bool canTownPortalToSeat(
	const Atlas & atlas,
	const Position & pos,
	const Rulebook & rulebook,
	int captain,
	int targetSeat,
	const std::set<Tile> & failedPortalTiles)
{
	if(captain < 0 || captain >= static_cast<int>(pos.captains.size()))
		return false;
	if(targetSeat < 0 || targetSeat >= static_cast<int>(atlas.start().towns.size()))
		return false;
	if(!rulebook.holds(pos, targetSeat))
		return false;
	const Captain & cap = pos.captains[captain];
	if(!cap.alive || cap.garrisoned || !cap.book || cap.at == NoNode)
		return false;
	const Node sNode = atlas.seatNode(targetSeat);
	if(sNode == NoNode || sNode == cap.at)
		return false;
	const Tile sTile = atlas.node(sNode).tile;
	if(failedPortalTiles.count(sTile) != 0)
		return false;

	const KnownSpell * tp = findKnownSpell(cap, "townPortal");
	if(!tp)
		return false;
	const SpellCost & sc = tp->mastery >= 2 ? atlas.start().rules.portalExpert : atlas.start().rules.portal;
	const int manaNeed = tp->mana > 0 ? tp->mana : 16;
	if(cap.mana < manaNeed || cap.points < sc.needed)
		return false;

	const int visitor = visitingCaptainAtSeat(atlas, pos, targetSeat);
	if(visitor >= 0 && visitor != captain)
	{
		if(stationedHolderAtSeat(atlas, pos, targetSeat) >= 0)
			return false;
	}

	if(tp->mastery < 2)
	{
		const Tile heroTile = atlas.node(cap.at).tile;
		int nearestSeat = -1;
		int bestDistSq = std::numeric_limits<int>::max();
		for(int s = 0; s < static_cast<int>(atlas.start().towns.size()); ++s)
		{
			if(!rulebook.holds(pos, s))
				continue;
			const Node sn = atlas.seatNode(s);
			if(sn == NoNode)
				continue;
			const Tile st = atlas.node(sn).tile;
			if(st.z != heroTile.z)
				continue;
			const int vis = visitingCaptainAtSeat(atlas, pos, s);
			if(vis >= 0 && vis != captain)
				continue;
			const int dx = st.x - heroTile.x;
			const int dy = st.y - heroTile.y;
			const int d2 = dx * dx + dy * dy;
			if(d2 < bestDistSq)
			{
				bestDistSq = d2;
				nearestSeat = s;
			}
		}
		if(nearestSeat != targetSeat)
			return false;
	}
	return true;
}

bool townTeachesUsefulSpell(const Start & start, const Position & pos, const Rulebook & rulebook, int captain, int seat)
{
	if(captain < 0 || captain >= static_cast<int>(pos.captains.size()))
		return false;
	if(seat < 0 || seat >= static_cast<int>(start.towns.size()))
		return false;
	if(!rulebook.holds(pos, seat))
		return false;
	const Captain & cap = pos.captains[captain];
	if(!cap.book && pos.purse[Res::Gold] < start.rules.bookCost)
		return false;
	const int guildLvl = rulebook.guildOf(pos, seat);
	if(guildLvl <= 0)
		return false;
	for(const GuildSpell & gs : start.towns[seat].spells)
	{
		if(gs.level > std::min(guildLvl, cap.guildCap))
			continue;
		if(findKnownSpell(cap, gs.key) == nullptr)
			return true;
	}
	return rulebook.teachesAt(pos, captain, seat);
}

}

WavePlanner::WavePlanner(Scout scout, std::shared_ptr<const Meeting> odds, WaveOptions options)
	: scout_(std::move(scout))
	, odds_(std::move(odds))
	, options_(options)
{
}

const WaveDiagnostics & WavePlanner::lastDiagnostics() const
{
	return lastDiag_;
}

EscrowTradePlan WavePlanner::tryAtomicEscrow(
	const Resources & purse,
	const Resources & reserved,
	const Resources & targetCost,
	const Resources & salePrices,
	const Resources & buyPrices)
{
	EscrowTradePlan plan;
	plan.postPurse = purse;

	bool anyDeficit = false;
	int64_t goldNeededForBuys = std::max<int64_t>(0, targetCost[Res::Gold] - purse[Res::Gold]);
	if(goldNeededForBuys > 0)
		anyDeficit = true;

	for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
	{
		const Res r = static_cast<Res>(i);
		if(r == Res::Gold)
			continue;
		const int64_t need = targetCost[r] - purse[r];
		if(need > 0)
		{
			anyDeficit = true;
			if(buyPrices[r] <= 0)
				return EscrowTradePlan{};
			plan.buyAmounts[r] = need;
			goldNeededForBuys += need * buyPrices[r];
			plan.postPurse[r] += need;
		}
	}

	if(!anyDeficit)
	{
		plan.solvable = true;
		for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
		{
			const Res r = static_cast<Res>(i);
			plan.postPurse[r] -= targetCost[r];
		}
		return plan;
	}

	struct SellCandidate
	{
		Res res = Res::Wood;
		int64_t surplus = 0;
		int64_t salePrice = 0;
	};
	std::vector<SellCandidate> sellPool;
	for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
	{
		const Res r = static_cast<Res>(i);
		if(r == Res::Gold || plan.buyAmounts[r] > 0 || salePrices[r] <= 0)
			continue;
		const int64_t keep = std::max(targetCost[r], reserved[r]);
		const int64_t avail = purse[r] - keep;
		if(avail > 0)
			sellPool.push_back(SellCandidate{r, avail, salePrices[r]});
	}

	std::sort(sellPool.begin(), sellPool.end(), [](const SellCandidate & a, const SellCandidate & b)
	{
		const bool basicA = (a.res == Res::Wood || a.res == Res::Ore);
		const bool basicB = (b.res == Res::Wood || b.res == Res::Ore);
		if(basicA != basicB)
			return basicA > basicB;
		if(a.surplus != b.surplus)
			return a.surplus > b.surplus;
		return a.salePrice > b.salePrice;
	});

	int64_t raisedGold = 0;
	for(const SellCandidate & sc : sellPool)
	{
		if(raisedGold >= goldNeededForBuys)
			break;
		const int64_t stillShort = goldNeededForBuys - raisedGold;
		const int64_t unitsNeeded = (stillShort + sc.salePrice - 1) / sc.salePrice;
		const int64_t unitsSold = std::min(sc.surplus, unitsNeeded);
		if(unitsSold <= 0)
			continue;
		plan.sellAmounts[sc.res] = unitsSold;
		plan.postPurse[sc.res] -= unitsSold;
		raisedGold += unitsSold * sc.salePrice;
	}

	if(raisedGold < goldNeededForBuys)
		return EscrowTradePlan{};

	int64_t buyBillGold = 0;
	for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
	{
		const Res r = static_cast<Res>(i);
		if(r != Res::Gold && plan.buyAmounts[r] > 0)
			buyBillGold += plan.buyAmounts[r] * buyPrices[r];
	}

	plan.postPurse[Res::Gold] = purse[Res::Gold] + raisedGold - buyBillGold;
	for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
	{
		const Res r = static_cast<Res>(i);
		if(plan.postPurse[r] < targetCost[r])
			return EscrowTradePlan{};
		plan.postPurse[r] -= targetCost[r];
	}
	if(plan.postPurse[Res::Gold] < reserved[Res::Gold])
		return EscrowTradePlan{};

	plan.solvable = true;
	return plan;
}

std::vector<BuildingChainOption> WavePlanner::rankBuildingChains(
	const Start & start,
	const Position & position,
	const Rulebook & rulebook,
	double horizonDays,
	int leadCaptain,
	const std::set<int> & doomedSeats)
{
	std::vector<BuildingChainOption> options;
	const int seatCount = static_cast<int>(start.towns.size());
	if(seatCount == 0)
		return options;

	int heldTownCount = 0;
	int tavernCount = 0;
	int marketCount = 0;
	int maxGuildBuilt = 0;
	double totalDailyGold = static_cast<double>(std::max<int64_t>(0, position.income[Res::Gold]));
	double currentWeeklyBill = 0.0;
	std::vector<double> seatBaseWeeklyStrength(seatCount, 0.0);
	std::vector<int> seatCoreDwellingsBuilt(seatCount, 0);

	for(int s = 0; s < seatCount; ++s)
	{
		if(!rulebook.holds(position, s) || doomedSeats.count(s) != 0)
			continue;
		++heldTownCount;
		const auto & town = start.towns[s];
		const auto & seatPos = position.seats[s];
		if(hasBuiltTavern(town, seatPos) && !town.tavernEmpty)
			++tavernCount;
		maxGuildBuilt = std::max(maxGuildBuilt, rulebook.guildOf(position, s));

		int fortTier = wallFortTier(start, position, s);
		double fortGrowthMult = fortTier >= 3 ? 2.0 : (fortTier == 2 ? 1.5 : 1.0);
		for(size_t i = 0; i < town.buildings.size() && i < seatPos.built.size(); ++i)
		{
			const BuildingSpec & b = town.buildings[i];
			if(seatPos.built[i] != 0)
			{
				if(b.market)
					++marketCount;
			}
		}
		for(int lvl = 0; lvl < 8; ++lvl)
		{
			const int dw = rulebook.dwellingOf(position, s, lvl);
			if(dw >= 0 && dw < static_cast<int>(town.buildings.size()))
			{
				if(lvl < 7)
					++seatCoreDwellingsBuilt[s];
				const BuildingSpec & b = town.buildings[dw];
				const double wkGrowth = std::max(1.0, std::floor(static_cast<double>(b.growth) * fortGrowthMult));
				seatBaseWeeklyStrength[s] += static_cast<double>(b.growth) * static_cast<double>(b.unitStrength);
				currentWeeklyBill += wkGrowth * static_cast<double>(b.unitCost[Res::Gold]);
			}
			else
			{
				for(const BuildingSpec & b : town.buildings)
				{
					if(b.level == lvl && b.replaces < 0 && b.growth > 0 && b.unitStrength > 0)
					{
						seatBaseWeeklyStrength[s] += 0.45 * static_cast<double>(b.growth) * static_cast<double>(b.unitStrength);
						break;
					}
				}
			}
		}
	}

	if(totalDailyGold <= 0.0)
		totalDailyGold = static_cast<double>(heldTownCount) * 1000.0;

	const double freeWeeklyGold = 7.0 * totalDailyGold;
	const double baseRho = std::clamp(freeWeeklyGold / std::max(3500.0, currentWeeklyBill), 0.08, 1.0);

	const Captain * lead = (leadCaptain >= 0 && leadCaptain < static_cast<int>(position.captains.size()))
		? &position.captains[leadCaptain]
		: nullptr;
	const double heroManaFactor = (!lead || lead->manaCap >= 20) ? 1.18 : 1.00;
	int64_t nonGoldSurplus = 0;
	for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
	{
		const Res r = static_cast<Res>(i);
		if(r != Res::Gold)
			nonGoldSurplus += std::max<int64_t>(0, position.purse[r] - 5);
	}

	for(int s = 0; s < seatCount; ++s)
	{
		if(!rulebook.holds(position, s) || doomedSeats.count(s) != 0)
			continue;
		if(s < static_cast<int>(position.seats.size()) && position.seats[s].builtToday)
			continue;

		const auto & town = start.towns[s];
		const auto & built = position.seats[s].built;
		std::map<int, int> idToIdx;
		for(int i = 0; i < static_cast<int>(town.buildings.size()); ++i)
			idToIdx[town.buildings[i].id] = i;

		int currentDailyGoldAtSeat = 0;
		auto seatUnreplacedDaily = [&](const std::vector<uint8_t> & mask) -> Resources
		{
			Resources sum;
			for(size_t i = 0; i < town.buildings.size() && i < mask.size(); ++i)
			{
				if(mask[i] == 0)
					continue;
				bool replaced = false;
				for(size_t j = 0; j < town.buildings.size() && j < mask.size(); ++j)
				{
					if(mask[j] != 0 && town.buildings[j].replaces == town.buildings[i].id)
					{
						replaced = true;
						break;
					}
				}
				if(!replaced)
					sum += town.buildings[i].daily;
			}
			return sum;
		};
		const Resources baseSeatDaily = seatUnreplacedDaily(built);
		currentDailyGoldAtSeat = static_cast<int>(baseSeatDaily[Res::Gold]);

		const int curFort = wallFortTier(start, position, s);
		const int curGuild = rulebook.guildOf(position, s);

		for(int gIdx = 0; gIdx < static_cast<int>(town.buildings.size()); ++gIdx)
		{
			const BuildingSpec & g = town.buildings[gIdx];
			if(gIdx < static_cast<int>(built.size()) && built[gIdx] != 0)
				continue;
			if(isAutoMarkerBuilding(g))
				continue;
			if(g.lone && rulebook.heldElsewhere(position, s, gIdx))
				continue;

			bool superseded = false;
			if(g.level >= 0 && g.growth > 0)
			{
				const int curDw = rulebook.dwellingOf(position, s, g.level);
				if(curDw >= 0 && curDw < static_cast<int>(town.buildings.size()))
				{
					const BuildingSpec & existingDw = town.buildings[curDw];
					if(existingDw.unitStrength >= g.unitStrength && existingDw.id != g.replaces)
						superseded = true;
				}
			}
			if(superseded)
				continue;

			std::vector<int> postOrder;
			std::set<int> visited;
			std::set<int> activeStack;
			bool validChain = true;

			std::function<bool(int, int)> hasBootstrapOrGoldInSubtree = [&](int bId, int depth) -> bool
			{
				if(depth > 12)
					return false;
				auto it = idToIdx.find(bId);
				if(it == idToIdx.end())
					return false;
				const int idx = it->second;
				if(idx < static_cast<int>(built.size()) && built[idx] != 0)
					return false;
				const BuildingSpec & sp = town.buildings[idx];
				if(sp.daily[Res::Gold] > 0 || sp.market || (tavernCount == 0 && isTavernBuildingName(sp.name)))
					return true;
				if(sp.replaces >= 0 && hasBootstrapOrGoldInSubtree(sp.replaces, depth + 1))
					return true;
				for(int req : sp.needs)
					if(hasBootstrapOrGoldInSubtree(req, depth + 1))
						return true;
				return false;
			};

			std::function<void(int)> collectPrereqs = [&](int bId)
			{
				if(!validChain || visited.count(bId) != 0)
					return;
				auto it = idToIdx.find(bId);
				if(it == idToIdx.end())
				{
					validChain = false;
					return;
				}
				const int idx = it->second;
				if(idx < static_cast<int>(built.size()) && built[idx] != 0)
					return;
				if(activeStack.count(bId) != 0)
				{
					validChain = false;
					return;
				}
				const BuildingSpec & spec = town.buildings[idx];
				if(spec.lone && rulebook.heldElsewhere(position, s, idx))
				{
					validChain = false;
					return;
				}
				activeStack.insert(bId);
				if(spec.replaces >= 0)
					collectPrereqs(spec.replaces);
				std::vector<int> sortedNeeds = spec.needs;
				std::sort(sortedNeeds.begin(), sortedNeeds.end(), [&](int aId, int bReqId)
				{
					const bool aGold = hasBootstrapOrGoldInSubtree(aId, 0);
					const bool bGold = hasBootstrapOrGoldInSubtree(bReqId, 0);
					if(aGold != bGold)
						return aGold > bGold;
					auto aIt = idToIdx.find(aId);
					auto bIt = idToIdx.find(bReqId);
					const double aCost = (aIt != idToIdx.end()) ? resourceShadowGold(town.buildings[aIt->second].cost, start) : 1e9;
					const double bCost = (bIt != idToIdx.end()) ? resourceShadowGold(town.buildings[bIt->second].cost, start) : 1e9;
					return aCost < bCost;
				});
				for(int req : sortedNeeds)
					collectPrereqs(req);
				activeStack.erase(bId);
				visited.insert(bId);
				if(!isAutoMarkerBuilding(spec))
					postOrder.push_back(idx);
			};

			collectPrereqs(g.id);
			if(!validChain || postOrder.empty())
				continue;

			int step1Idx = -1;
			for(int idx : postOrder)
			{
				if(rulebook.needsMet(position, s, idx))
				{
					step1Idx = idx;
					break;
				}
			}
			if(step1Idx < 0)
				continue;

			Resources chainCost;
			for(int idx : postOrder)
				chainCost += town.buildings[idx].cost;
			const int dChain = static_cast<int>(postOrder.size());
			const double wPost = std::max(2.0, horizonDays - static_cast<double>(dChain));
			const double chainGoldCost = resourceShadowGold(chainCost, start);

			double deltaWeeklyBill = 0.0;
			if(g.fort > curFort)
			{
				const double curMult = curFort >= 3 ? 2.0 : (curFort == 2 ? 1.5 : 1.0);
				const double newMult = g.fort >= 3 ? 2.0 : (g.fort == 2 ? 1.5 : 1.0);
				deltaWeeklyBill += std::max(0.0, newMult - curMult) * std::max(1800.0, currentWeeklyBill / std::max(1, heldTownCount));
			}
			if(g.level >= 0 && g.growth > 0)
			{
				const double fortMult = curFort >= 3 ? 2.0 : (curFort == 2 ? 1.5 : 1.0);
				double prevCost = 0.0;
				if(g.replaces >= 0)
				{
					auto repIt = idToIdx.find(g.replaces);
					if(repIt != idToIdx.end())
						prevCost = static_cast<double>(town.buildings[repIt->second].unitCost[Res::Gold]);
				}
				const double netUnitBill = (g.replaces >= 0) ? std::max(0.0, static_cast<double>(g.unitCost[Res::Gold]) - prevCost) : static_cast<double>(g.unitCost[Res::Gold]);
				deltaWeeklyBill += static_cast<double>(g.growth) * fortMult * netUnitBill;
			}

			const double optionRho = (deltaWeeklyBill > 0.0)
				? std::clamp(freeWeeklyGold / std::max(3500.0, currentWeeklyBill + deltaWeeklyBill), 0.08, 1.0)
				: baseRho;
			const double capacityPremium = 0.42 + 1.98 * optionRho;

			std::vector<uint8_t> afterMask = built;
			if(afterMask.size() < town.buildings.size())
				afterMask.resize(town.buildings.size(), 0);
			for(int idx : postOrder)
				if(idx >= 0 && idx < static_cast<int>(afterMask.size()))
					afterMask[idx] = 1;
			const Resources afterSeatDaily = seatUnreplacedDaily(afterMask);
			Resources netChainDaily;
			for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
			{
				const Res r = static_cast<Res>(i);
				netChainDaily[r] = std::max<int64_t>(0, afterSeatDaily[r] - baseSeatDaily[r]);
			}
			const bool chainProducesIncome = (netChainDaily[Res::Gold] > 0 || g.market || town.buildings[step1Idx].daily[Res::Gold] > 0 || town.buildings[step1Idx].market);

			double benefit = 0.0;
			if(netChainDaily != Resources{})
			{
				double dailyDelta = static_cast<double>(netChainDaily[Res::Gold]);
				Resources nonGoldDaily = netChainDaily;
				nonGoldDaily[Res::Gold] = 0;
				dailyDelta += resourceShadowGold(nonGoldDaily, start);
				const double baseUrgency = (optionRho < 0.85 && netChainDaily[Res::Gold] > 0) ? (1.95 - 0.85 * optionRho) : 1.12;
				const double urgencyMult = (netChainDaily[Res::Gold] > 0 && totalDailyGold < 2500.0)
					? std::max(baseUrgency, 2.25)
					: ((netChainDaily[Res::Gold] > 0 && totalDailyGold < 4000.0) ? std::max(baseUrgency, 1.85) : baseUrgency);
				benefit += dailyDelta * std::max(wPost, 16.0) * urgencyMult;
				if(currentDailyGoldAtSeat < 2000 && netChainDaily[Res::Gold] >= 500)
					benefit += 9000.0;
				else if(currentDailyGoldAtSeat < 4000 && netChainDaily[Res::Gold] >= 1000)
					benefit += 8000.0;
			}

			if(g.fort > curFort)
			{
				const double curMult = curFort >= 3 ? 2.0 : (curFort == 2 ? 1.5 : (curFort == 1 ? 1.0 : 0.85));
				const double newMult = g.fort >= 3 ? 2.0 : (g.fort == 2 ? 1.5 : 1.0);
				const double baseWk = std::max(2800.0, seatBaseWeeklyStrength[s]);
				const double addedWeeklyStrength = std::max(0.0, newMult - curMult) * baseWk;
				const double wallGain = (wallFlatBonus(g.fort) - wallFlatBonus(curFort)) * 1.15;
				benefit += (addedWeeklyStrength * capacityPremium * ArmyGoldRate * (wPost / 7.0) + wallGain) * optionRho;
				if(curFort == 0 && g.fort == 1)
					benefit += 2200.0;
			}

			if(g.level >= 0 && g.growth > 0 && g.unitStrength > 0)
			{
				const double fortMult = curFort >= 3 ? 2.0 : (curFort == 2 ? 1.5 : 1.0);
				double prevStrength = 0.0;
				double prevGold = 0.0;
				if(g.replaces >= 0)
				{
					auto repIt = idToIdx.find(g.replaces);
					if(repIt != idToIdx.end())
					{
						prevStrength = static_cast<double>(town.buildings[repIt->second].unitStrength);
						prevGold = static_cast<double>(town.buildings[repIt->second].unitCost[Res::Gold]);
					}
				}
				const double deltaStrength = std::max(0.0, static_cast<double>(g.unitStrength) - prevStrength);
				const double deltaUnitGold = std::max(0.0, static_cast<double>(g.unitCost[Res::Gold]) - prevGold);
				const double netPerUnit = std::max(0.0, capacityPremium * deltaStrength * ArmyGoldRate - 0.52 * deltaUnitGold);
				double waitingUpgradeBonus = 0.0;
				if(g.replaces >= 0 && g.level < static_cast<int>(position.seats[s].waiting.size()))
					waitingUpgradeBonus = static_cast<double>(position.seats[s].waiting[g.level]) * deltaStrength * ArmyGoldRate * optionRho;
				benefit += (static_cast<double>(g.growth) * fortMult * netPerUnit * (wPost / 7.0) + waitingUpgradeBonus) * (0.35 + 0.65 * optionRho);
			}

			if(g.hordeLevel >= 0 && g.hordeGrowth > 0)
			{
				const int dw = rulebook.dwellingOf(position, s, g.hordeLevel);
				if(dw >= 0 && dw < static_cast<int>(town.buildings.size()))
				{
					const BuildingSpec & db = town.buildings[dw];
					benefit += static_cast<double>(g.hordeGrowth) * static_cast<double>(db.unitStrength) * capacityPremium * ArmyGoldRate * (wPost / 7.0) * optionRho;
				}
			}

			if(g.market)
				benefit += (marketCount == 0 ? 4600.0 : 900.0) + 85.0 * static_cast<double>(nonGoldSurplus);

			if(g.guild > curGuild)
			{
				const double incomeReadyFactor = (totalDailyGold >= 4000.0) ? 1.20 : (totalDailyGold >= 2500.0 ? 1.00 : 0.62);
				double guildSum = 0.0;
				for(int lvl = curGuild + 1; lvl <= g.guild; ++lvl)
				{
					const double lvlWorth = (lvl == 1) ? 5200.0 : (lvl == 2 ? 8200.0 : (lvl == 3 ? 10800.0 : (lvl == 4 ? 14800.0 : 16800.0)));
					const double noveltyMult = (lvl > maxGuildBuilt) ? 1.25 : 0.62;
					const double econGate = (lvl >= 2 && (totalDailyGold < 2500.0 || seatCoreDwellingsBuilt[s] < 4)) ? 0.18 : 1.0;
					guildSum += lvlWorth * noveltyMult * econGate;
				}
				benefit += guildSum * heroManaFactor * incomeReadyFactor;
			}

			if(isTavernBuildingName(g.name))
				benefit += (tavernCount == 0 ? 8500.0 : 1600.0);

			if(g.name.find("Blacksmith") != std::string::npos || g.name.find("blacksmith") != std::string::npos)
				benefit += (lead && lead->machines.empty() ? 2400.0 : 1100.0);

			const double npv = benefit - chainGoldCost;
			if(npv <= 50.0)
				continue;

			const BuildingSpec & step1Spec = town.buildings[step1Idx];
			BuildingChainOption opt;
			opt.seat = s;
			opt.goalBuilding = g.id;
			opt.step1Building = step1Spec.id;
			opt.step1Index = step1Idx;
			opt.chainDays = dChain;
			opt.isIncomeChain = chainProducesIncome;
			opt.chainCost = chainCost;
			opt.step1Cost = step1Spec.cost;
			opt.npv = npv;
			opt.npvPerBuildDay = npv / static_cast<double>(dChain);
			opt.cashflowCoverageRho = optionRho;
			options.push_back(opt);
		}
	}

	std::sort(options.begin(), options.end(), [](const BuildingChainOption & a, const BuildingChainOption & b)
	{
		if(std::abs(a.npvPerBuildDay - b.npvPerBuildDay) > 1.0)
			return a.npvPerBuildDay > b.npvPerBuildDay;
		return a.npv > b.npv;
	});
	return options;
}

std::vector<ChokeZone> WavePlanner::condenseChokeZones(
	const Atlas & atlas,
	const Position & position,
	const Rulebook & rulebook,
	std::vector<int> & nodeToZoneOut,
	std::vector<std::vector<ZoneEdge>> & zoneAdjOut,
	const std::map<Tile, int> & visitedRenewables,
	const std::map<Tile, int> & stuckTiles)
{
	const int n = atlas.size();
	nodeToZoneOut.assign(n, -1);
	zoneAdjOut.clear();
	if(n == 0)
		return {};

	std::vector<uint8_t> passable(n, 0);
	for(int u = 0; u < n; ++u)
		passable[u] = nodeBlocksUnguardedPassage(atlas, position, rulebook, u) ? 0 : 1;

	std::vector<std::vector<int>> ugAdj(n);
	std::vector<uint8_t> touchesGuardedWay(n, 0);
	for(int u = 0; u < n; ++u)
	{
		for(const Way & w : atlas.ways(u))
		{
			if(w.to < 0 || w.to >= n || w.wet)
				continue;
			int64_t stopGuard = 0;
			for(const Stop & st : atlas.stops(w))
				stopGuard = std::max(stopGuard, effectiveNodeGuard(atlas, position, rulebook, st.guard));
			if(stopGuard > 0 || !passable[w.to])
			{
				touchesGuardedWay[u] = 1;
				continue;
			}
			if(!passable[u])
				continue;
			if(w.cost <= 2200 && atlas.node(u).tile.z == atlas.node(w.to).tile.z)
			{
				ugAdj[u].push_back(w.to);
				ugAdj[w.to].push_back(u);
			}
		}
	}
	for(int u = 0; u < n; ++u)
	{
		auto & nbrs = ugAdj[u];
		std::sort(nbrs.begin(), nbrs.end());
		nbrs.erase(std::unique(nbrs.begin(), nbrs.end()), nbrs.end());
	}

	std::vector<int> disc(n, -1);
	std::vector<int> low(n, -1);
	std::vector<int> dfsParent(n, -1);
	std::vector<int> subSize(n, 0);
	std::vector<uint8_t> isArticulation(n, 0);
	std::set<std::pair<int, int>> bridgeEdges;
	int timer = 0;

	std::function<void(int)> tarjanDfs = [&](int u)
	{
		disc[u] = low[u] = timer++;
		subSize[u] = 1;
		int children = 0;
		for(int v : ugAdj[u])
		{
			if(disc[v] == -1)
			{
				++children;
				dfsParent[v] = u;
				tarjanDfs(v);
				subSize[u] += subSize[v];
				low[u] = std::min(low[u], low[v]);
				if(dfsParent[u] == -1 && children > 1)
					isArticulation[u] = 1;
				if(dfsParent[u] != -1 && low[v] >= disc[u] && subSize[v] >= 2)
					isArticulation[u] = 1;
				if(low[v] > disc[u] && subSize[v] >= 2)
					bridgeEdges.insert(std::minmax(u, v));
			}
			else if(v != dfsParent[u])
			{
				low[u] = std::min(low[u], disc[v]);
			}
		}
	};

	for(int u = 0; u < n; ++u)
		if(passable[u] && disc[u] == -1)
			tarjanDfs(u);

	std::vector<std::vector<int>> rawBlocks;
	std::vector<uint8_t> assigned(n, 0);
	for(int u = 0; u < n; ++u)
	{
		if(!passable[u] || assigned[u] || isArticulation[u])
			continue;
		std::vector<int> block;
		std::queue<int> q;
		assigned[u] = 1;
		q.push(u);
		while(!q.empty())
		{
			const int cur = q.front();
			q.pop();
			block.push_back(cur);
			for(int nb : ugAdj[cur])
			{
				if(!passable[nb] || assigned[nb] || isArticulation[nb])
					continue;
				if(bridgeEdges.count(std::minmax(cur, nb)) != 0)
					continue;
				assigned[nb] = 1;
				q.push(nb);
			}
		}
		rawBlocks.push_back(std::move(block));
	}

	std::vector<ChokeZone> zones;
	auto createSubZonesFromBlock = [&](const std::vector<int> & block, bool artBounded)
	{
		if(block.empty())
			return;
		std::vector<int> unassignedInBlock = block;
		std::sort(unassignedInBlock.begin(), unassignedInBlock.end(), [&](int a, int b)
		{
			const Tile ta = atlas.node(a).tile;
			const Tile tb = atlas.node(b).tile;
			if(ta.z != tb.z) return ta.z < tb.z;
			if(ta.y != tb.y) return ta.y < tb.y;
			if(ta.x != tb.x) return ta.x < tb.x;
			return a < b;
		});
		while(!unassignedInBlock.empty())
		{
			const int seedNode = unassignedInBlock.front();
			const Tile seedTile = atlas.node(seedNode).tile;
			const int zId = static_cast<int>(zones.size());
			ChokeZone z;
			z.id = zId;
			z.isArticulationBounded = artBounded;
			std::vector<int> remaining;
			for(int v : unassignedInBlock)
			{
				if(chebyshevTiles(seedTile, atlas.node(v).tile) <= 16)
				{
					nodeToZoneOut[v] = zId;
					z.nodes.push_back(v);
					if(touchesGuardedWay[v] || isArticulation[v])
						z.isArticulationBounded = true;
				}
				else
				{
					remaining.push_back(v);
				}
			}
			zones.push_back(std::move(z));
			unassignedInBlock = std::move(remaining);
		}
	};

	for(const auto & blk : rawBlocks)
	{
		bool artBounded = false;
		for(int v : blk)
		{
			if(touchesGuardedWay[v])
				artBounded = true;
			for(int nb : ugAdj[v])
				if(isArticulation[nb] || bridgeEdges.count(std::minmax(v, nb)) != 0)
					artBounded = true;
		}
		createSubZonesFromBlock(blk, artBounded);
	}

	for(int u = 0; u < n; ++u)
	{
		if(!passable[u] || nodeToZoneOut[u] != -1)
			continue;
		int bestZone = -1;
		int bestCost = MaxGraphMp;
		for(int nb : ugAdj[u])
		{
			if(nodeToZoneOut[nb] >= 0)
			{
				const Way * w = atlas.way(u, nb);
				const int c = w ? w->cost : (chebyshevTiles(atlas.node(u).tile, atlas.node(nb).tile) * 100);
				if(c < bestCost)
				{
					bestCost = c;
					bestZone = nodeToZoneOut[nb];
				}
			}
		}
		if(bestZone >= 0)
		{
			nodeToZoneOut[u] = bestZone;
			zones[bestZone].nodes.push_back(u);
			zones[bestZone].isArticulationBounded = true;
		}
		else
		{
			const int zId = static_cast<int>(zones.size());
			ChokeZone z;
			z.id = zId;
			z.isArticulationBounded = true;
			z.nodes.push_back(u);
			nodeToZoneOut[u] = zId;
			zones.push_back(std::move(z));
		}
	}

	for(int u = 0; u < n; ++u)
	{
		if(nodeToZoneOut[u] != -1)
			continue;
		const PlaceSpec * p = atlas.place(u);
		const int seat = atlas.seatAt(u);
		const bool isUnownedTown = (seat >= 0 && !rulebook.holds(position, seat))
			|| (p && p->kind == "town" && p->owner != Owner::Us && (position.marks[u] & Ours) == 0);

		int bestZone = -1;
		int bestCost = MaxGraphMp;
		if(!isUnownedTown)
		{
			for(const Way & w : atlas.ways(u))
			{
				if(w.to < 0 || w.to >= n || nodeToZoneOut[w.to] < 0)
					continue;
				int64_t stopGuard = 0;
				for(const Stop & st : atlas.stops(w))
					if(st.guard != u)
						stopGuard = std::max(stopGuard, effectiveNodeGuard(atlas, position, rulebook, st.guard));
				if(stopGuard == 0 && w.cost < bestCost && w.cost <= 1600)
				{
					bestCost = w.cost;
					bestZone = nodeToZoneOut[w.to];
				}
			}
		}
		if(bestZone >= 0)
		{
			nodeToZoneOut[u] = bestZone;
			zones[bestZone].nodes.push_back(u);
			zones[bestZone].isArticulationBounded = true;
		}
		else
		{
			const int zId = static_cast<int>(zones.size());
			ChokeZone z;
			z.id = zId;
			z.isArticulationBounded = true;
			z.nodes.push_back(u);
			nodeToZoneOut[u] = zId;
			zones.push_back(std::move(z));
		}
	}

	int leadCap = general(position);
	double carrierMass = (leadCap >= 0 && leadCap < static_cast<int>(position.captains.size()))
		? static_cast<double>(position.captains[leadCap].army.total())
		: 15000.0;
	int heldCount = 0;
	for(int s = 0; s < static_cast<int>(atlas.start().towns.size()); ++s)
		if(rulebook.holds(position, s))
			++heldCount;
	const bool huntingHiddenEnemy = (atlas.start().rules.aliveRivals > 0
		&& !hasVisibleEnemyTown(atlas, position)
		&& (position.day >= 70 || (position.day >= 42 && carrierMass >= 60000.0 && heldCount >= 2)));

	for(ChokeZone & z : zones)
	{
		int64_t sumX = 0;
		int64_t sumY = 0;
		int levelZ = 0;
		int actionableCount = 0;
		for(Node u : z.nodes)
		{
			const Tile t = atlas.node(u).tile;
			sumX += t.x;
			sumY += t.y;
			levelZ = t.z;

			const int seat = atlas.seatAt(u);
			if(seat >= 0 && rulebook.holds(position, seat))
			{
				z.containsOwnedHub = true;
				z.hubNodes.push_back(u);
				continue;
			}
			const PlaceSpec * p = atlas.place(u);
			if(p && p->kind == "town" && (p->owner == Owner::Us || (position.marks[u] & Ours) != 0))
			{
				z.containsOwnedHub = true;
				z.hubNodes.push_back(u);
				continue;
			}

			const NodeValuation nv = evaluateNodeForVector(atlas, position, rulebook, leadCap, carrierMass, u, visitedRenewables, stuckTiles, huntingHiddenEnemy, false);
			if(nv.isRivalHero)
			{
				z.rivalNodes.push_back(u);
				continue;
			}
			if(!nv.actionable)
				continue;

			const PlaceSpec * rp = atlas.place(u);
			const bool isPureBlockerMonster = (rp && rp->kind == "monster" && rp->gift.once == Resources{} && rp->gift.army.empty() && rp->gift.might <= 1.0 && rp->offers.empty());
			if(isPureBlockerMonster && !rp->zone && z.nodes.size() <= 1 && rp->guard < 1500)
				continue;

			z.rewardNodes.push_back(u);
			++actionableCount;
			if(nv.isHub)
				z.hubNodes.push_back(u);
			if(nv.isEnemyHub)
				z.containsEnemyHub = true;

			z.weeklyOwnReproDelta += nv.weeklyOwnRepro + 7.0 * nv.dailyGold;
			z.weeklyRivalReproDelta += nv.weeklyRivalRepro;
			z.oneShotPulseValue += nv.oneShotPulse;
			z.internalGuardSum += effectiveNodeGuard(atlas, position, rulebook, u);
		}
		if(!z.nodes.empty())
		{
			z.centroid = Tile{
				static_cast<int>(sumX / static_cast<int64_t>(z.nodes.size())),
				static_cast<int>(sumY / static_cast<int64_t>(z.nodes.size())),
				levelZ
			};
		}
		z.internalSweepDays = std::clamp(0.30 + 0.36 * static_cast<double>(actionableCount), 0.30, 3.20);
	}

	const int zCount = static_cast<int>(zones.size());
	zoneAdjOut.assign(zCount, {});
	std::map<std::pair<int, int>, ZoneEdge> bestEdges;

	auto considerZoneEdge = [&](int zFrom, int zTo, int mpCost, int64_t chokeGuard, Node entryNode, bool viaPortal)
	{
		if(zFrom < 0 || zTo < 0 || zFrom >= zCount || zTo >= zCount || zFrom == zTo)
			return;
		const auto key = std::make_pair(zFrom, zTo);
		auto it = bestEdges.find(key);
		const double newMetric = static_cast<double>(mpCost) + 0.12 * static_cast<double>(chokeGuard);
		if(it == bestEdges.end())
		{
			ZoneEdge e;
			e.toZone = zTo;
			e.minMpCost = mpCost;
			e.chokeGuardForce = chokeGuard;
			e.entryNode = entryNode;
			e.viaPortalOrSpell = viaPortal;
			bestEdges[key] = e;
			if(chokeGuard > 0)
			{
				zones[zFrom].isArticulationBounded = true;
				zones[zTo].isArticulationBounded = true;
			}
		}
		else
		{
			const double oldMetric = static_cast<double>(it->second.minMpCost) + 0.12 * static_cast<double>(it->second.chokeGuardForce);
			if(newMetric < oldMetric)
			{
				it->second.minMpCost = mpCost;
				it->second.chokeGuardForce = chokeGuard;
				it->second.entryNode = entryNode;
				it->second.viaPortalOrSpell = viaPortal;
			}
		}
	};

	for(int u = 0; u < n; ++u)
	{
		const int zU = nodeToZoneOut[u];
		if(zU < 0)
			continue;
		for(const Way & w : atlas.ways(u))
		{
			if(w.to < 0 || w.to >= n || w.wet)
				continue;
			const int zV = nodeToZoneOut[w.to];
			if(zV < 0 || zV == zU)
				continue;
			int64_t guard = 0;
			for(const Stop & st : atlas.stops(w))
				guard = std::max(guard, effectiveNodeGuard(atlas, position, rulebook, st.guard));
			guard = std::max(guard, effectiveNodeGuard(atlas, position, rulebook, w.to));
			considerZoneEdge(zU, zV, std::max(100, w.cost), guard, w.to, false);
		}
	}

	for(const PortalLink & pl : atlas.start().ground.portals)
	{
		Node nFrom = NoNode;
		Node nTo = NoNode;
		int bestFromDist = 3;
		int bestToDist = 3;
		for(int u = 0; u < n; ++u)
		{
			const Tile ut = atlas.node(u).tile;
			const int df = chebyshevTiles(ut, pl.from);
			if(df < bestFromDist)
			{
				bestFromDist = df;
				nFrom = u;
			}
			const int dt = chebyshevTiles(ut, pl.to);
			if(dt < bestToDist)
			{
				bestToDist = dt;
				nTo = u;
			}
		}
		if(nFrom != NoNode && nTo != NoNode && nodeToZoneOut[nFrom] != nodeToZoneOut[nTo])
		{
			const int64_t g = std::max(effectiveNodeGuard(atlas, position, rulebook, nFrom), effectiveNodeGuard(atlas, position, rulebook, nTo));
			considerZoneEdge(nodeToZoneOut[nFrom], nodeToZoneOut[nTo], std::max(100, pl.cost), g, nTo, true);
			if(!pl.oneWay)
				considerZoneEdge(nodeToZoneOut[nTo], nodeToZoneOut[nFrom], std::max(100, pl.cost), g, nFrom, true);
		}
	}

	for(const auto & [key, edge] : bestEdges)
		zoneAdjOut[key.first].push_back(edge);
	for(auto & adj : zoneAdjOut)
	{
		std::sort(adj.begin(), adj.end(), [](const ZoneEdge & a, const ZoneEdge & b)
		{
			if(a.minMpCost != b.minMpCost)
				return a.minMpCost < b.minMpCost;
			return a.chokeGuardForce < b.chokeGuardForce;
		});
	}

	return zones;
}

std::vector<Order> WavePlanner::planDay(const Start & start)
{
	const Atlas atlas(start);
	return planDayWithAtlas(start, atlas, false);
}

TurnReport WavePlanner::takeTurn(Game & game)
{
	TurnReport total;
	const int maxRounds = std::max(1, options_.rounds);
	for(int r = 0; r < maxRounds; ++r)
	{
		Start start = scout_();
		if(start.day != activeDay_)
		{
			activeDay_ = start.day;
			roundInDay_ = 0;
			escrowUsedToday_ = false;
			nonHallBuildsToday_ = 0;
			builtSeatsToday_.clear();
			visitedHeroTilesToday_.clear();
			failedDoorTiles_.clear();
			failedPortalTiles_.clear();
			overnightHoldTownTiles_.clear();
			haltedToday_.clear();
			haltedHeroTilesToday_.clear();
			castToday_.clear();
		}
		else
		{
			++roundInDay_;
		}

		const Atlas atlas(start);
		Position pos = first(atlas, 1);
		for(int c = 0; c < static_cast<int>(pos.captains.size()) && c < static_cast<int>(start.heroes.size()); ++c)
		{
			if(pos.captains[c].alive && pos.captains[c].at != NoNode)
			{
				visitedHeroTilesToday_.insert({start.heroes[c].id, atlas.node(pos.captains[c].at).tile});
				const int stSeat = atlas.seatAt(pos.captains[c].at);
				if(stSeat >= 0 && !pos.captains[c].garrisoned)
					visitedGuilds_[{start.heroes[c].id, stSeat}] = start.day;
			}
		}

		const std::vector<Order> orders = planDayWithAtlas(start, atlas, r + 1 < maxRounds);
		if(orders.empty())
			break;

		int leadIdx = selectStickyLeadCaptain(start, pos, persistedPrimaryHeroId_);
		if(leadIdx < 0)
			leadIdx = general(pos);
		Herald herald(atlas, game, *odds_, options_.caution, options_.strikeBar, leadIdx, false, leadIdx, false);
		const TurnReport rep = herald.carryOut(orders);

		total.events.insert(total.events.end(), rep.events.begin(), rep.events.end());
		++total.rounds;
		total.roundEnds.push_back(total.events.size());

		int actionsTaken = 0;
		int arrivedCount = 0;
		int hiredCount = 0;
		int castCount = 0;
		int blockedStateChanges = 0;
		bool kitOrStationChanged = false;

		for(const Event & ev : rep.events)
		{
			if(const auto * sp = std::get_if<Spent>(&ev))
			{
				if(sp->done > 0)
				{
					++actionsTaken;
					if(std::holds_alternative<vanguard::Hire>(sp->purchase))
						++hiredCount;
					if(const auto * vc = std::get_if<vanguard::Cast>(&sp->purchase))
					{
						++castCount;
						if(vc->spell == "viewAir" || vc->spell == "viewEarth" || vc->spell == "visions")
							castToday_.insert(vc->spell);
					}
				}
				else if(const auto * vc = std::get_if<vanguard::Cast>(&sp->purchase))
				{
					if(vc->spell == "townPortal")
						failedPortalTiles_.insert(vc->target);
					else if(vc->spell == "dimensionDoor")
						failedDoorTiles_.insert(vc->target);
					else
						castToday_.insert(vc->spell);
				}
			}
			else if(const auto * stp = std::get_if<Step>(&ev))
			{
				if(stp->aim.kind == AimKind::Enlist)
				{
					const int isKit = stp->aim.worth > 0.0 ? 1 : 0;
					if(stp->result == MoveResult::Arrived)
					{
						if(completedStationKitToday_.insert({stp->aim.hero, stp->aim.target, isKit, stp->garrisonTaken}).second)
						{
							++actionsTaken;
							kitOrStationChanged = true;
						}
					}
					else if(stp->result == MoveResult::Stuck)
					{
						if(isKit == 0)
						{
							if(failedStationToday_.insert({stp->aim.hero, stp->aim.target}).second)
								++blockedStateChanges;
						}
						else
						{
							if(failedKitToday_.insert({stp->aim.hero, stp->aim.target}).second)
								++blockedStateChanges;
						}
					}
				}
				else if(stp->result == MoveResult::Stuck)
				{
					stuckTiles_[stp->aim.tile] = start.day;
					if(stuckHeroTilesToday_.insert({stp->aim.hero, stp->aim.tile}).second)
						++blockedStateChanges;
					if(stp->aim.kind == AimKind::Carry)
						carryCooldown_[{stp->aim.hero, stp->aim.target}] = start.day;
				}
				else if(stp->result == MoveResult::Halted)
				{
					haltedToday_.insert(stp->aim.hero);
					++blockedStateChanges;
					const bool repeatedHalt = !haltedHeroTilesToday_.insert({stp->aim.hero, stp->aim.tile}).second;
					if(repeatedHalt || stp->aim.hero != persistedPrimaryHeroId_)
						stuckTiles_[stp->aim.tile] = start.day;
				}
				else if(stp->result == MoveResult::OnTheWay)
				{
					++actionsTaken;
					claimedTilesToday_.insert(stp->aim.tile);
				}
				else if(stp->result == MoveResult::Arrived)
				{
					++actionsTaken;
					++arrivedCount;
					if(stp->aim.kind == AimKind::Carry)
						carryCooldown_[{stp->aim.hero, stp->aim.target}] = start.day;
					for(const PlaceSpec & pl : start.places)
					{
						if(pl.tile == stp->aim.tile && (pl.renewal == Renewal::Weekly || pl.kind == "dwelling" || pl.kind == "seller"))
							visitedRenewables_[stp->aim.tile] = start.day;
					}
					for(int st = 0; st < static_cast<int>(start.towns.size()); ++st)
					{
						if(start.towns[st].tile == stp->aim.tile)
							visitedGuilds_[{stp->aim.hero, st}] = start.day;
					}
				}
			}
			else if(const auto * sd = std::get_if<Sold>(&ev))
			{
				if(sd->done)
					++actionsTaken;
			}
			else if(const auto * bt = std::get_if<Bought>(&ev))
			{
				if(bt->done)
					++actionsTaken;
			}
		}

		if(actionsTaken == 0 && !kitOrStationChanged && !herald.sawMore() && blockedStateChanges == 0)
			break;
		if(!herald.sawMore() && arrivedCount == 0 && hiredCount == 0 && castCount == 0 && !kitOrStationChanged && blockedStateChanges == 0)
			break;
	}
	return total;
}

std::vector<Order> WavePlanner::planDayWithAtlas(const Start & start, const Atlas & atlas, bool emitScoutingCasts)
{
	if(start.day != activeDay_)
	{
		activeDay_ = start.day;
		roundInDay_ = 0;
		escrowUsedToday_ = false;
		nonHallBuildsToday_ = 0;
		builtSeatsToday_.clear();
		visitedHeroTilesToday_.clear();
		failedDoorTiles_.clear();
		failedPortalTiles_.clear();
		overnightHoldTownTiles_.clear();
		haltedToday_.clear();
		haltedHeroTilesToday_.clear();
		castToday_.clear();
		failedStationToday_.clear();
		failedKitToday_.clear();
		completedStationKitToday_.clear();
		stuckHeroTilesToday_.clear();
		claimedTilesToday_.clear();
	}

	WaveDiagnostics diag;
	Rulebook rulebook(atlas, *odds_);
	Position pos = first(atlas, 1);
	ThreatMap threat = ThreatMap::build(rulebook, pos);

	if(!prevHeroPositions_.empty())
	{
		for(const auto & [prevHeroId, prevTile] : prevHeroPositions_)
		{
			bool stillAlive = false;
			for(const HeroSpec & h : start.heroes)
			{
				if(h.id == prevHeroId)
				{
					stillAlive = true;
					break;
				}
			}
			if(stillAlive)
				continue;
			int minHomeDist = 1000000;
			for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
			{
				if(rulebook.holds(pos, s))
					minHomeDist = std::min(minHomeDist, chebyshevTiles(prevTile, start.towns[s].tile));
			}
			if(minHomeDist <= 20)
			{
				bool enemyNear = false;
				for(Node rNode : atlas.rivals())
				{
					const PlaceSpec * rp = atlas.place(rNode);
					if(!rp || (pos.marks[rNode] & Fallen) != 0)
						continue;
					if(chebyshevTiles(rp->tile, prevTile) <= 20)
					{
						enemyNear = true;
						break;
					}
				}
				if(!enemyNear)
				{
					for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
					{
						if(!rulebook.holds(pos, s))
							continue;
						const Node sn = atlas.seatNode(s);
						if(sn != NoNode && threat.danger(sn, 2) > 0 && chebyshevTiles(start.towns[s].tile, prevTile) <= 20)
						{
							enemyNear = true;
							break;
						}
					}
				}
				if(enemyNear)
					heroLossCooldownUntilDay_ = std::max(heroLossCooldownUntilDay_, start.day + 3);
			}
		}
	}
	prevHeroPositions_.clear();
	for(const HeroSpec & h : start.heroes)
		prevHeroPositions_[h.id] = h.tile;

	std::vector<Order> orders;

	if(emitScoutingCasts)
	{
		const std::array<std::string, 3> scoutSpells = {"viewAir", "viewEarth", "visions"};
		for(int i = 0; i < static_cast<int>(pos.captains.size()); ++i)
		{
			const Captain & cap = pos.captains[i];
			if(!cap.alive || cap.garrisoned || !cap.book || cap.at == NoNode)
				continue;
			const int reserveMana = threat.danger(cap.at, 1) > 0 ? std::max(14, cap.manaCap / 3) : 6;
			for(const std::string & spName : scoutSpells)
			{
				if(castToday_.count(spName) != 0)
					continue;
				const KnownSpell * ks = findKnownSpell(cap, spName);
				if(!ks)
					continue;
				const int manaCost = ks->mana > 0 ? ks->mana : 4;
				if(cap.mana >= reserveMana + manaCost)
				{
					orders.push_back(Cast{i, spName, NoNode});
					castToday_.insert(spName);
					i = static_cast<int>(pos.captains.size());
					break;
				}
			}
		}
	}

	const int mapSpan = std::max(start.ground.size.x, start.ground.size.y);
	diag.lambdaFfa = 1.0 / static_cast<double>(std::max(1, start.rules.aliveRivals));
	diag.isWaveDay = (start.day % 7 == 1);

	int activeFieldCount = 0;
	int heldTownCount = 0;
	for(const Captain & cap : pos.captains)
		if(cap.alive && !cap.garrisoned)
			++activeFieldCount;
	for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
		if(rulebook.holds(pos, s))
			++heldTownCount;

	int nextSummonedCaptain = static_cast<int>(pos.captains.size());
	Resources livePurse = pos.purse;

	if(activeFieldCount == 0 && heldTownCount > 0 && livePurse[Res::Gold] >= start.rules.hireCost[Res::Gold] && !pos.hiredToday)
	{
		int bestSafeSeat = -1;
		double bestSafeScore = -1.0;
		int bestAnySeat = -1;
		double bestAnyScore = -1.0;

		for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
		{
			if(!rulebook.holds(pos, s) || !hasBuiltTavern(start.towns[s], pos.seats[s]) || start.towns[s].tavernEmpty)
				continue;
			const Node sNode = atlas.seatNode(s);
			if(sNode == NoNode || visitingCaptainAtSeat(atlas, pos, s) >= 0)
				continue;
			Resources afterHire = livePurse;
			afterHire -= start.rules.hireCost;
			const SeatWaitingSummary waitSum = summarizeWaitingTroops(start, pos, rulebook, s, afterHire);
			const double massScore = static_cast<double>(seatStoredCohortMass(atlas, pos, s) + waitSum.affordableStrength)
				+ 1500.0 * static_cast<double>(wallFortTier(start, pos, s));
			if(massScore > bestAnyScore)
			{
				bestAnyScore = massScore;
				bestAnySeat = s;
			}
			if(threat.danger(sNode, 1) == 0 && massScore > bestSafeScore)
			{
				bestSafeScore = massScore;
				bestSafeSeat = s;
			}
		}

		const int reconSeat = bestSafeSeat >= 0 ? bestSafeSeat : bestAnySeat;
		if(reconSeat >= 0)
		{
			livePurse -= start.rules.hireCost;
			const SeatWaitingSummary waitSum = summarizeWaitingTroops(start, pos, rulebook, reconSeat, livePurse);
			for(const Levy & lv : waitSum.affordableLevies)
			{
				orders.push_back(lv);
				if(lv.level >= 0 && lv.level < static_cast<int>(pos.seats[reconSeat].waiting.size()))
					pos.seats[reconSeat].waiting[lv.level] = std::max(0, pos.seats[reconSeat].waiting[lv.level] - lv.count);
			}
			livePurse[Res::Gold] = std::max<int64_t>(0, livePurse[Res::Gold] - waitSum.affordableGoldCost);
			emitSeatRefits(pos, rulebook, reconSeat, 0, livePurse, orders);
			const int newCap = nextSummonedCaptain++;
			const Node sNode = atlas.seatNode(reconSeat);
			const int64_t immDanger = (sNode != NoNode) ? threat.danger(sNode, 1) : 0;
			const bool homeThreatened2 = (sNode != NoNode && threat.danger(sNode, 2) > 0);
			const int fort = wallFortTier(start, pos, reconSeat);
			const double estForce = static_cast<double>(seatStoredCohortMass(atlas, pos, reconSeat) + waitSum.affordableStrength + start.rules.hireArmy)
				* start.rules.hireMight * wallMultiplier(fort) + wallFlatBonus(fort);
			const bool willStation = immDanger > 0 && stationedHolderAtSeat(atlas, pos, reconSeat) < 0 && estForce < static_cast<double>(immDanger) * 1.05;
			orders.push_back(Call{reconSeat});
			orders.push_back(Kit{newCap, reconSeat, 0, -1, willStation || !homeThreatened2});
			if(willStation)
				orders.push_back(Station{newCap, reconSeat, true});
			lastDiag_ = diag;
			return orders;
		}
	}

	const int leadIdx = selectStickyLeadCaptain(start, pos, persistedPrimaryHeroId_);
	if(leadIdx >= 0 && leadIdx < static_cast<int>(start.heroes.size()))
	{
		persistedPrimaryHeroId_ = start.heroes[leadIdx].id;
		diag.primaryVectorHeroId = persistedPrimaryHeroId_;
	}

	const int leadStandingSeat = (leadIdx >= 0 && pos.captains[leadIdx].at != NoNode) ? atlas.seatAt(pos.captains[leadIdx].at) : -1;
	int64_t leadStandingDeltaMass = 0;
	bool leadStandingGetsBook = false;
	if(leadIdx >= 0 && leadStandingSeat >= 0 && rulebook.holds(pos, leadStandingSeat))
	{
		visitedGuilds_[{persistedPrimaryHeroId_, leadStandingSeat}] = start.day;
		const SeatWaitingSummary stWait = summarizeWaitingTroops(start, pos, rulebook, leadStandingSeat, livePurse);
		Army garPlus = pos.seats[leadStandingSeat].garrison;
		for(const Levy & lv : stWait.affordableLevies)
		{
			const int dw = rulebook.dwellingOf(pos, leadStandingSeat, lv.level);
			if(dw >= 0 && dw < static_cast<int>(start.towns[leadStandingSeat].buildings.size()))
			{
				const BuildingSpec & b = start.towns[leadStandingSeat].buildings[dw];
				join(garPlus, Troop{b.kind, static_cast<int64_t>(lv.count) * b.unitStrength});
			}
		}
		const int holder = stationedHolderAtSeat(atlas, pos, leadStandingSeat);
		leadStandingDeltaMass = transferableMergedGain(pos.captains[leadIdx].army, garPlus, holder >= 0 ? &pos.captains[holder].army : nullptr);
		leadStandingGetsBook = (!pos.captains[leadIdx].book
			&& livePurse[Res::Gold] >= start.rules.bookCost + stWait.affordableGoldCost
			&& rulebook.guildOf(pos, leadStandingSeat) > 0);
	}
	const int64_t leadEffectiveMass = (leadIdx >= 0) ? (pos.captains[leadIdx].army.total() + std::max<int64_t>(0, leadStandingDeltaMass)) : 0;
	const double leadMoraleMult = (leadIdx >= 0) ? captainMoraleFactor(start, pos.captains[leadIdx].army) : 1.0;
	const double leadCombatMight = (leadIdx >= 0) ? (pos.captains[leadIdx].might * leadMoraleMult) : 1.0;
	const double leadEffectiveForce = (leadIdx >= 0)
		? (static_cast<double>(leadEffectiveMass) * leadCombatMight + static_cast<double>(pos.captains[leadIdx].extra))
		: 0.0;
	const bool huntingHiddenEnemy = (start.rules.aliveRivals > 0
		&& !hasVisibleEnemyTown(atlas, pos)
		&& (pos.day >= 56
			|| (pos.day >= 25 && leadEffectiveForce >= 30000.0)
			|| (pos.day >= 18 && leadEffectiveForce >= 45000.0 && heldTownCount >= 2)));

	std::vector<int64_t> nodeGuards(atlas.size(), 0);
	for(int u = 0; u < atlas.size(); ++u)
		nodeGuards[u] = effectiveNodeGuard(atlas, pos, rulebook, u);

	const int64_t leadMaxSingleGuard = (leadIdx >= 0)
		? static_cast<int64_t>(leadEffectiveForce * 1.15)
		: (INT64_MAX / 4);
	DijkstraTree leadFullTree;
	if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
		leadFullTree = computeCaptainDijkstra(atlas, pos, rulebook, leadIdx, pos.captains[leadIdx].at, leadMaxSingleGuard, &nodeGuards);

	std::vector<DijkstraTree> seatTrees(start.towns.size());
	std::vector<uint8_t> seatTreeReady(start.towns.size(), 0);
	auto getSeatTree = [&](int s) -> const DijkstraTree &
	{
		if(!seatTreeReady[s])
		{
			if(rulebook.holds(pos, s) && atlas.seatNode(s) != NoNode)
				seatTrees[s] = computeCaptainDijkstra(atlas, pos, rulebook, leadIdx, atlas.seatNode(s), leadMaxSingleGuard, &nodeGuards);
			seatTreeReady[s] = 1;
		}
		return seatTrees[s];
	};

	std::vector<Node> anchorOrigins;
	if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
		anchorOrigins.push_back(pos.captains[leadIdx].at);
	for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
	{
		if(rulebook.holds(pos, s) && atlas.seatNode(s) != NoNode)
			anchorOrigins.push_back(atlas.seatNode(s));
	}

	double minContactDays = (mapSpan >= 144) ? 12.0 : (mapSpan >= 72 ? 6.0 : 2.5);
	double maxKnownEnemyForce = 0.0;
	bool hasEnemyOrPin = false;
	for(int u = 0; u < atlas.size(); ++u)
	{
		const PlaceSpec * p = atlas.place(u);
		if(!p)
			continue;
		const bool enemyObj = (isRivalPlaceKind(p->kind) && p->owner == Owner::Other && p->seen && (pos.marks[u] & Fallen) == 0)
			|| (p->kind == "town" && p->owner == Owner::Other);
		if(!enemyObj)
			continue;
		hasEnemyOrPin = true;
		if(isRivalPlaceKind(p->kind))
			maxKnownEnemyForce = std::max(maxKnownEnemyForce, static_cast<double>(p->guard));
		if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
		{
			const int mp = (u < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[u] < MaxGraphMp) ? leadFullTree.dist[u] : -1;
			const double d = (mp > 0)
				? (static_cast<double>(mp) / static_cast<double>(DefaultDailyMove))
				: (euclideanTiles(atlas.node(pos.captains[leadIdx].at).tile, atlas.node(u).tile) / 14.0);
			minContactDays = std::min(minContactDays, std::max(0.4, d));
		}
		for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
		{
			const Node sn = atlas.seatNode(s);
			if(!rulebook.holds(pos, s) || sn == NoNode)
				continue;
			const double euclidBound = euclideanTiles(atlas.node(sn).tile, atlas.node(u).tile) / 16.0;
			if(euclidBound >= minContactDays)
				continue;
			const auto & sTree = getSeatTree(s);
			const int mp = (u < static_cast<int>(sTree.dist.size()) && sTree.dist[u] < MaxGraphMp) ? sTree.dist[u] : -1;
			const double d = (mp > 0)
				? (static_cast<double>(mp) / static_cast<double>(DefaultDailyMove))
				: (euclideanTiles(atlas.node(sn).tile, atlas.node(u).tile) / 14.0);
			minContactDays = std::min(minContactDays, std::max(0.4, d));
		}
	}
	for(const FogPin & pin : start.fogPins)
	{
		if(!isRivalPlaceKind(pin.kind) && pin.kind != "town")
			continue;
		hasEnemyOrPin = true;
		for(Node orig : anchorOrigins)
		{
			const double d = euclideanTiles(atlas.node(orig).tile, pin.tile) / 14.0;
			minContactDays = std::min(minContactDays, std::max(0.8, d));
		}
	}

	diag.contactDays = minContactDays;
	diag.horizonDays = std::clamp(3.2 * minContactDays, 8.0, 24.0);
	diag.inCarrierContact = (hasEnemyOrPin && minContactDays < 4.8);

	int secIdx = -1;
	if(mapSpan >= 144 && !diag.inCarrierContact && leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
	{
		const Tile leadTile = atlas.node(pos.captains[leadIdx].at).tile;
		double bestSecScore = 0.0;
		for(int i = 0; i < static_cast<int>(pos.captains.size()); ++i)
		{
			if(i == leadIdx)
				continue;
			const Captain & cap = pos.captains[i];
			if(!cap.alive || cap.garrisoned || cap.at == NoNode || cap.army.total() < 3500)
				continue;
			const Tile ct = atlas.node(cap.at).tile;
			if(chebyshevTiles(leadTile, ct) < 45)
				continue;
			bool rivalTooClose = false;
			for(Node rNode : atlas.rivals())
			{
				const PlaceSpec * rp = atlas.place(rNode);
				if(!rp || (pos.marks[rNode] & Fallen) != 0)
					continue;
				if(static_cast<double>(rp->guard) >= 0.35 * cap.battleForce() && euclideanTiles(ct, rp->tile) <= 63.0)
				{
					rivalTooClose = true;
					break;
				}
			}
			if(rivalTooClose)
				continue;
			if(cap.battleForce() > bestSecScore)
			{
				bestSecScore = cap.battleForce();
				secIdx = i;
			}
		}
	}
	if(secIdx >= 0 && secIdx < static_cast<int>(start.heroes.size()))
		diag.secondaryVectorHeroId = start.heroes[secIdx].id;

	int urgentInterceptSeat = -1;
	double urgentInterceptPriority = -1.0;

	for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
	{
		if(!rulebook.holds(pos, s))
			continue;
		const Node sNode = atlas.seatNode(s);
		if(sNode == NoNode)
			continue;
		const int64_t danger1 = threat.danger(sNode, 1);
		const int64_t danger2 = threat.danger(sNode, 2);
		const int64_t threatForce = danger1 > 0 ? danger1 : danger2;
		if(threatForce <= 0)
			continue;
		const int eta = danger1 > 0 ? 1 : 2;
		const int fort = wallFortTier(start, pos, s);
		const double wMult = wallMultiplier(fort);
		const double wFlat = wallFlatBonus(fort);

		const int stationed = stationedHolderAtSeat(atlas, pos, s);
		const int visitor = visitingCaptainAtSeat(atlas, pos, s);
		const double unheroedDefMight = stationed >= 0
			? pos.captains[stationed].might
			: (visitor >= 0 ? pos.captains[visitor].might : 1.0);
		const int64_t existingMass = seatStoredCohortMass(atlas, pos, s)
			+ (visitor >= 0 && visitor != leadIdx ? pos.captains[visitor].army.total() : 0);

		const double currentWalled = (existingMass > 0)
			? (static_cast<double>(existingMass) * unheroedDefMight * wMult + wFlat)
			: 0.0;
		if(currentWalled >= 1.20 * static_cast<double>(threatForce) && (stationed >= 0 || fort >= 1))
		{
			diag.bastionTownIds.push_back(start.towns[s].id);
			continue;
		}

		const bool canHireHere = hasBuiltTavern(start.towns[s], pos.seats[s])
			&& !start.towns[s].tavernEmpty
			&& !pos.hiredToday
			&& activeFieldCount < start.rules.heroCap
			&& livePurse[Res::Gold] >= start.rules.hireCost[Res::Gold]
			&& (visitor < 0 || stationed < 0);

		const bool hiringBastionHero = (canHireHere && stationed < 0 && visitor < 0);
		const double projectedDefMight = hiringBastionHero ? start.rules.hireMight : unheroedDefMight;
		Resources budgetForBastion = livePurse;
		if(hiringBastionHero)
			budgetForBastion -= start.rules.hireCost;
		const SeatWaitingSummary waitSum = summarizeWaitingTroops(start, pos, rulebook, s, budgetForBastion);
		const int64_t projectedMass = existingMass + waitSum.affordableStrength + (hiringBastionHero ? start.rules.hireArmy : 0);
		const double projectedWalled = static_cast<double>(projectedMass) * projectedDefMight * wMult + wFlat;

		if(projectedWalled >= 1.20 * static_cast<double>(threatForce) || (heldTownCount == 1 && (danger1 > 0 || danger2 > 0)))
		{
			diag.bastionTownIds.push_back(start.towns[s].id);
			for(const Levy & lv : waitSum.affordableLevies)
			{
				orders.push_back(lv);
				if(lv.level >= 0 && lv.level < static_cast<int>(pos.seats[s].waiting.size()))
					pos.seats[s].waiting[lv.level] = std::max(0, pos.seats[s].waiting[lv.level] - lv.count);
			}
			livePurse[Res::Gold] = std::max<int64_t>(0, livePurse[Res::Gold] - waitSum.affordableGoldCost);
			emitSeatRefits(pos, rulebook, s, hiringBastionHero ? start.rules.hireCost[Res::Gold] : 0, livePurse, orders);

			if(stationed < 0 && visitor >= 0 && visitor != leadIdx)
			{
				orders.push_back(Kit{visitor, s, 0, -1, true});
				orders.push_back(Station{visitor, s, true});
				overnightHoldTownTiles_.insert(atlas.node(sNode).tile);
			}
			else if(hiringBastionHero)
			{
				livePurse -= start.rules.hireCost;
				pos.hiredToday = true;
				const int defCap = nextSummonedCaptain++;
				orders.push_back(Call{s});
				orders.push_back(Kit{defCap, s, 0, -1, true});
				orders.push_back(Station{defCap, s, true});
				overnightHoldTownTiles_.insert(atlas.node(sNode).tile);
			}
			else if(stationed >= 0)
			{
				orders.push_back(Kit{stationed, s, 0, -1, true});
			}
			continue;
		}

		bool leadCanSave = false;
		if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
		{
			const Captain & lead = pos.captains[leadIdx];
			const bool viaTp = canTownPortalToSeat(atlas, pos, rulebook, leadIdx, s, failedPortalTiles_);
			const int mp = (sNode < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[sNode] < MaxGraphMp) ? leadFullTree.dist[sNode] : -1;
			const double arrDays = (lead.at == sNode) ? 0.0 : (viaTp ? 0.15 : (mp > 0 ? static_cast<double>(mp) / std::max(1000, lead.daily) : 99.0));
			const double combinedWalled = (static_cast<double>(lead.army.total() + existingMass + waitSum.affordableStrength) * lead.might) * wMult + wFlat;
			if(arrDays <= static_cast<double>(eta) + 0.15 && combinedWalled >= 1.05 * static_cast<double>(threatForce))
			{
				leadCanSave = true;
				const bool needsImmediateMarch = (eta == 1) || (heldTownCount == 1 && eta <= 2) || (!viaTp && arrDays > 0.85);
				if(needsImmediateMarch)
				{
					const double prio = (start.towns[s].buildings.size() * 100.0) + (heldTownCount == 1 ? 50000.0 : 9000.0) / std::max(0.2, arrDays);
					if(prio > urgentInterceptPriority)
					{
						urgentInterceptPriority = prio;
						urgentInterceptSeat = s;
					}
				}
			}
		}

		if(!leadCanSave && heldTownCount > 1 && danger1 > 0)
			diag.doomedTownIds.insert(s);
	}

	std::vector<int> nodeToZone;
	std::vector<std::vector<ZoneEdge>> zoneAdj;
	diag.zones = condenseChokeZones(
		atlas,
		pos,
		rulebook,
		nodeToZone,
		zoneAdj,
		visitedRenewables_,
		stuckTiles_);

	if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode && pos.captains[leadIdx].at < static_cast<int>(nodeToZone.size()))
		diag.activeZoneId = nodeToZone[pos.captains[leadIdx].at];

	int bestStagingSeat = -1;
	int64_t bestStagingDeltaMass = 0;
	double bestStagingDays = 99.0;
	bool bestStagingViaTp = false;
	if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
	{
		const Captain & lead = pos.captains[leadIdx];
		for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
		{
			if(!rulebook.holds(pos, s) || diag.doomedTownIds.count(s) != 0)
				continue;
			const Node sNode = atlas.seatNode(s);
			if(sNode == NoNode || sNode == lead.at)
				continue;
			const bool viaTp = canTownPortalToSeat(atlas, pos, rulebook, leadIdx, s, failedPortalTiles_);
			const int mpToStage = (sNode < static_cast<int>(leadFullTree.dist.size())) ? leadFullTree.dist[sNode] : MaxGraphMp;
			const double dDays = viaTp
				? 0.18
				: (mpToStage < MaxGraphMp ? mpToDays(lead, mpToStage) : 99.0);
			if(roundInDay_ > 0 && !viaTp && (mpToStage > lead.points || dDays > 0.40))
				continue;
			if(dDays > 2.40)
				continue;
			const SeatWaitingSummary waitSum = summarizeWaitingTroops(start, pos, rulebook, s, livePurse);
			Army garrisonPlusWaiting = pos.seats[s].garrison;
			for(const Levy & lv : waitSum.affordableLevies)
			{
				const int dw = rulebook.dwellingOf(pos, s, lv.level);
				if(dw >= 0 && dw < static_cast<int>(start.towns[s].buildings.size()))
				{
					const BuildingSpec & b = start.towns[s].buildings[dw];
					join(garrisonPlusWaiting, Troop{b.kind, static_cast<int64_t>(lv.count) * b.unitStrength});
				}
			}
			const int holder = stationedHolderAtSeat(atlas, pos, s);
			const Army * upperPtr = holder >= 0 ? &pos.captains[holder].army : nullptr;
			const int64_t deltaMass = transferableMergedGain(lead.army, garrisonPlusWaiting, upperPtr);
			if(dDays > 1.35 && deltaMass < std::max<int64_t>(8500, leadEffectiveMass * 45 / 100))
				continue;
			if(deltaMass > bestStagingDeltaMass)
			{
				bestStagingDeltaMass = deltaMass;
				bestStagingSeat = s;
				bestStagingDays = dDays;
				bestStagingViaTp = viaTp;
			}
		}
	}

	struct PrecomputedZoneRewards
	{
		double freeWeeklyOwn = 0.0;
		double freeWeeklyRival = 0.0;
		double freePulse = 0.0;
		int freeCount = 0;
		struct GuardedItem
		{
			int64_t guard = 0;
			double weeklyOwn = 0.0;
			double weeklyRival = 0.0;
			double pulse = 0.0;
			bool isHub = false;
			bool isEnemyHub = false;
		};
		std::vector<GuardedItem> guarded;
	};

	std::vector<PrecomputedZoneRewards> zoneRewards(diag.zones.size());
	for(size_t zIdx = 0; zIdx < diag.zones.size(); ++zIdx)
	{
		const ChokeZone & z = diag.zones[zIdx];
		PrecomputedZoneRewards & zr = zoneRewards[zIdx];
		for(Node rn : z.rewardNodes)
		{
			const NodeValuation nv = evaluateNodeForVector(
				atlas,
				pos,
				rulebook,
				leadIdx,
				static_cast<double>(leadEffectiveMass),
				rn,
				visitedRenewables_,
				stuckTiles_,
				huntingHiddenEnemy,
				false);
			if(!nv.actionable)
				continue;
			const int64_t gForce = (rn >= 0 && rn < static_cast<int>(nodeGuards.size())) ? nodeGuards[rn] : 0;
			const double wkOwn = nv.weeklyOwnRepro + 7.0 * nv.dailyGold;
			if(gForce <= 0)
			{
				zr.freeWeeklyOwn += wkOwn;
				zr.freeWeeklyRival += nv.weeklyRivalRepro;
				zr.freePulse += nv.oneShotPulse;
				++zr.freeCount;
			}
			else
			{
				zr.guarded.push_back(PrecomputedZoneRewards::GuardedItem{
					gForce,
					wkOwn,
					nv.weeklyRivalRepro,
					nv.oneShotPulse,
					nv.isHub,
					nv.isEnemyHub
				});
			}
		}
		std::sort(zr.guarded.begin(), zr.guarded.end(), [](const auto & a, const auto & b)
		{
			return a.guard < b.guard;
		});
	}

	auto solveZoneDagDp = [&](int startZone, double startMass, double startDays, bool stagedPrefix) -> ZoneDagPlan
	{
		ZoneDagPlan best;
		if(startZone < 0 || startZone >= static_cast<int>(diag.zones.size()) || leadIdx < 0)
			return best;
		const Captain & lead = pos.captains[leadIdx];
		const double heroMight = std::max(0.85, leadCombatMight);

		struct DpState
		{
			std::vector<int> seq;
			double elapsedDays = 0.0;
			double remMass = 0.0;
			double cumVal = 0.0;
		};

		auto evaluateZoneGain = [&](int zId, double curMass, double arrivalDay, bool isCurrentZone) -> std::pair<double, std::pair<double, double>>
		{
			const ChokeZone & z = diag.zones[zId];
			const PrecomputedZoneRewards & zr = zoneRewards[zId];
			double afterMass = curMass;
			double totalWkOwn = zr.freeWeeklyOwn;
			double totalWkRival = zr.freeWeeklyRival;
			double totalPulse = zr.freePulse;
			double totalLossPenalty = 0.0;
			int takenCount = zr.freeCount;
			bool takesEnemyHub = false;

			const double estRemWeeks = std::max(1.25, (diag.horizonDays - (arrivalDay + 0.8)) / 7.0);
			for(const auto & gi : zr.guarded)
			{
				const int64_t ourForce = static_cast<int64_t>(afterMass * heroMight);
				const double bar = dynamicGuardWinBar(pos.day, static_cast<double>(ourForce), 2, gi.isHub, gi.isEnemyHub, false, options_.strikeBar);
				const double winChance = odds_->chance(ourForce, gi.guard);
				if(winChance < bar)
					continue;
				const double lost = afterMass * std::clamp(odds_->loss(ourForce, gi.guard), 0.0, 0.90);
				const double itemLossPen = lost * ArmyGoldRate * (2.0 - diag.lambdaFfa);
				const double itemReward = gi.weeklyOwn * estRemWeeks
					+ diag.lambdaFfa * gi.weeklyRival * (1.65 * estRemWeeks)
					+ gi.pulse / (1.0 + 0.07 * (arrivalDay + 0.6))
					+ (gi.isEnemyHub ? (9500.0 * diag.lambdaFfa) : 0.0);
				if(itemReward <= itemLossPen)
					continue;
				afterMass = std::max(1.0, afterMass - lost);
				totalWkOwn += gi.weeklyOwn;
				totalWkRival += gi.weeklyRival;
				totalPulse += gi.pulse;
				totalLossPenalty += itemLossPen;
				if(gi.isEnemyHub)
					takesEnemyHub = true;
				++takenCount;
			}

			if(takenCount == 0)
				return {0.0, {curMass, 0.15}};

			const double baseSweep = std::clamp(0.30 + 0.34 * static_cast<double>(takenCount), 0.30, 3.20);
			const double sweepDays = isCurrentZone ? (0.55 * baseSweep) : baseSweep;
			const double finishDay = arrivalDay + sweepDays;
			const double remWeeks = std::max(1.25, (diag.horizonDays - finishDay) / 7.0);
			double gain = totalWkOwn * remWeeks
				+ diag.lambdaFfa * totalWkRival * (1.65 * remWeeks)
				+ totalPulse / (1.0 + 0.07 * finishDay)
				+ (takesEnemyHub ? (9500.0 * diag.lambdaFfa) : 0.0)
				- totalLossPenalty;
			if(isCurrentZone && takenCount > 0)
				gain *= 1.22;
			if(persistedActiveZoneAnchor_.z >= 0 && chebyshevTiles(z.centroid, persistedActiveZoneAnchor_) <= 14 && takenCount > 0)
				gain *= 1.15;
			return {gain, {afterMass, sweepDays}};
		};

		std::vector<DpState> beam;
		{
			DpState root;
			root.seq = {startZone};
			root.elapsedDays = startDays;
			root.remMass = startMass;
			if(!diag.zones[startZone].rewardNodes.empty())
			{
				auto [g0, post0] = evaluateZoneGain(startZone, startMass, startDays, true);
				if(g0 > 0.0)
				{
					root.cumVal = g0;
					root.remMass = post0.first;
					root.elapsedDays += post0.second;
					best.zoneSequence = root.seq;
					best.totalDpValue = root.cumVal / (root.elapsedDays + 0.35);
					best.totalDays = root.elapsedDays;
					best.stageWaveFirst = stagedPrefix;
				}
			}
			beam.push_back(std::move(root));
		}

		const int maxDepth = std::clamp(options_.maxZoneDpDepth, 1, 4);
		const int beamW = std::max(4, options_.zoneBeamWidth);

		for(int depth = 1; depth <= maxDepth; ++depth)
		{
			std::vector<DpState> nextBeam;
			for(const DpState & st : beam)
			{
				const int curZ = st.seq.back();
				if(curZ < 0 || curZ >= static_cast<int>(zoneAdj.size()))
					continue;
				for(const ZoneEdge & edge : zoneAdj[curZ])
				{
					if(std::find(st.seq.begin(), st.seq.end(), edge.toZone) != st.seq.end())
						continue;
					double massAfterChoke = st.remMass;
					double chokeLossWorth = 0.0;
					if(edge.chokeGuardForce > 0)
					{
						const int64_t ourForce = static_cast<int64_t>(st.remMass * heroMight);
						const double chokeWin = odds_->chance(ourForce, edge.chokeGuardForce);
						const double bar = dynamicGuardWinBar(
							pos.day,
							static_cast<double>(ourForce),
							2,
							false,
							diag.zones[edge.toZone].containsEnemyHub,
							false,
							options_.strikeBar);
						if(chokeWin < bar)
							continue;
						const double lost = st.remMass * std::clamp(odds_->loss(ourForce, edge.chokeGuardForce), 0.0, 0.90);
						massAfterChoke = std::max(1.0, st.remMass - lost);
						chokeLossWorth = lost * ArmyGoldRate * (2.0 - diag.lambdaFfa);
					}
					const double edgeDays = static_cast<double>(std::max(100, edge.minMpCost)) / std::max(1000, lead.daily);
					const double arrDay = st.elapsedDays + edgeDays;
					if(arrDay > diag.horizonDays + 2.0)
						continue;

					auto [zGain, post] = evaluateZoneGain(edge.toZone, massAfterChoke, arrDay, false);
					const double netDelta = zGain - chokeLossWorth;
					DpState cand;
					cand.seq = st.seq;
					cand.seq.push_back(edge.toZone);
					cand.elapsedDays = arrDay + (zGain > 0.0 ? post.second : 0.15);
					cand.remMass = (zGain > 0.0 ? post.first : massAfterChoke);
					cand.cumVal = st.cumVal + std::max(0.0, netDelta);

					if(cand.cumVal > 0.0)
					{
						const double rate = cand.cumVal / (cand.elapsedDays + 0.35);
						if(rate > best.totalDpValue)
						{
							best.zoneSequence = cand.seq;
							best.totalDpValue = rate;
							best.totalDays = cand.elapsedDays;
							best.stageWaveFirst = stagedPrefix;
						}
					}
					nextBeam.push_back(std::move(cand));
				}
			}
			if(nextBeam.empty())
				break;
			std::sort(nextBeam.begin(), nextBeam.end(), [](const DpState & a, const DpState & b)
			{
				const double ra = a.cumVal / (a.elapsedDays + 0.35);
				const double rb = b.cumVal / (b.elapsedDays + 0.35);
				return ra > rb;
			});
			if(static_cast<int>(nextBeam.size()) > beamW)
				nextBeam.resize(beamW);
			beam = std::move(nextBeam);
		}
		return best;
	};

	if(leadIdx >= 0 && diag.activeZoneId >= 0)
	{
		const double curMass = static_cast<double>(leadEffectiveMass);
		ZoneDagPlan directDp = solveZoneDagDp(diag.activeZoneId, curMass, 0.0, false);

		const int64_t minStageThreshold = std::max<int64_t>(8500, leadEffectiveMass * 22 / 100);
		if(bestStagingSeat >= 0 && bestStagingDeltaMass >= minStageThreshold)
		{
			const Node stNode = atlas.seatNode(bestStagingSeat);
			const int stZone = (stNode != NoNode && stNode < static_cast<int>(nodeToZone.size())) ? nodeToZone[stNode] : diag.activeZoneId;
			ZoneDagPlan stagedDp = solveZoneDagDp(stZone, curMass + static_cast<double>(bestStagingDeltaMass), bestStagingDays + 0.10, true);
			if(stagedDp.totalDpValue > directDp.totalDpValue * 1.08)
				directDp = std::move(stagedDp);
		}
		diag.zoneDagPlan = std::move(directDp);
	}

	Tile frontTargetTile = (leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
		? atlas.node(pos.captains[leadIdx].at).tile
		: (start.towns.empty() ? Tile{0, 0, 0} : start.towns.front().tile);
	if(!diag.zoneDagPlan.zoneSequence.empty())
	{
		for(int zId : diag.zoneDagPlan.zoneSequence)
		{
			if(zId >= 0 && zId < static_cast<int>(diag.zones.size()) && !diag.zones[zId].rewardNodes.empty())
			{
				frontTargetTile = diag.zones[zId].centroid;
				break;
			}
		}
	}

	int frontierHubSeat = -1;
	double bestFrontierDist = 1e18;
	for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
	{
		if(!rulebook.holds(pos, s) || diag.doomedTownIds.count(s) != 0)
			continue;
		const Node sNode = atlas.seatNode(s);
		if(sNode == NoNode)
			continue;
		double d = euclideanTiles(atlas.node(sNode).tile, frontTargetTile) * 100.0;
		if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
		{
			const int mp = (sNode < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[sNode] < MaxGraphMp) ? leadFullTree.dist[sNode] : -1;
			if(mp > 0)
				d = 0.55 * static_cast<double>(mp) + 0.45 * d;
		}
		d -= 120.0 * static_cast<double>(rulebook.guildOf(pos, s)) + 150.0 * static_cast<double>(wallFortTier(start, pos, s));
		if(d < bestFrontierDist)
		{
			bestFrontierDist = d;
			frontierHubSeat = s;
		}
	}
	diag.frontierHubSeat = frontierHubSeat;

	if(frontierHubSeat >= 0)
	{
		std::vector<int> heldSeats;
		for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
			if(rulebook.holds(pos, s) && diag.doomedTownIds.count(s) == 0 && atlas.seatNode(s) != NoNode)
				heldSeats.push_back(s);

		std::map<int, double> distToFront;
		for(int s : heldSeats)
			distToFront[s] = 1e18;
		distToFront[frontierHubSeat] = 0.0;
		diag.townSpanningParent[frontierHubSeat] = -1;

		auto seatEdgeCost = [&](int fromS, int toS) -> double
		{
			const Node na = atlas.seatNode(fromS);
			const Node nb = atlas.seatNode(toS);
			const auto & treeTo = getSeatTree(toS);
			const int mp = (na < static_cast<int>(treeTo.dist.size()) && treeTo.dist[na] < MaxGraphMp) ? treeTo.dist[na] : -1;
			if(mp > 0)
				return static_cast<double>(mp);
			return euclideanTiles(atlas.node(na).tile, atlas.node(nb).tile) * 165.0 + 1200.0;
		};

		std::set<int> settled;
		while(settled.size() < heldSeats.size())
		{
			int bestS = -1;
			double bestD = 1e18;
			for(int s : heldSeats)
			{
				if(settled.count(s) == 0 && distToFront[s] < bestD)
				{
					bestD = distToFront[s];
					bestS = s;
				}
			}
			if(bestS < 0)
				break;
			settled.insert(bestS);
			const Tile bestTile = atlas.node(atlas.seatNode(bestS)).tile;
			for(int nb : heldSeats)
			{
				if(settled.count(nb) != 0)
					continue;
				if(bestD + euclideanTiles(atlas.node(atlas.seatNode(nb)).tile, bestTile) * 90.0 >= distToFront[nb])
					continue;
				const double nd = bestD + seatEdgeCost(nb, bestS);
				if(nd < distToFront[nb])
				{
					distToFront[nb] = nd;
					diag.townSpanningParent[nb] = bestS;
				}
			}
		}
	}

	WaveVectorPlan primaryPlan;
	if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
	{
		const Captain & lead = pos.captains[leadIdx];
		primaryPlan.captain = leadIdx;

		if(urgentInterceptSeat >= 0)
		{
			const Node sNode = atlas.seatNode(urgentInterceptSeat);
			primaryPlan.actionKind = WaveActionKind::FrontierIntercept;
			primaryPlan.interceptSeat = urgentInterceptSeat;
			WaveStep st;
			st.node = sNode;
			st.tile = atlas.node(sNode).tile;
			st.zoneId = (sNode < static_cast<int>(nodeToZone.size())) ? nodeToZone[sNode] : -1;
			st.mobilizeSeat = urgentInterceptSeat;
			if(canTownPortalToSeat(atlas, pos, rulebook, leadIdx, urgentInterceptSeat, failedPortalTiles_))
			{
				st.teleport = true;
				st.spell = "townPortal";
				st.portalSeat = urgentInterceptSeat;
				st.arrivalDay = 0.15;
			}
			else
			{
				const int mp = (sNode < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[sNode] < MaxGraphMp) ? leadFullTree.dist[sNode] : 2000;
				st.arrivalDay = (lead.at == sNode) ? 0.0 : (static_cast<double>(std::max(100, mp)) / std::max(1000, lead.daily));
			}
			st.stepValue = urgentInterceptPriority;
			primaryPlan.steps.push_back(st);
			primaryPlan.totalDays = st.arrivalDay;
			primaryPlan.totalScore = urgentInterceptPriority;
		}

		double bestDecapScore = 0.0;
		WaveStep bestDecapStep;
		int bestDecapPortalSeat = -1;
		if(primaryPlan.steps.empty())
		{
			for(int rNode = 0; rNode < atlas.size(); ++rNode)
			{
				const PlaceSpec * rp = atlas.place(rNode);
				if(!rp || !isRivalPlaceKind(rp->kind) || rp->owner != Owner::Other || !rp->seen || (pos.marks[rNode] & Fallen) != 0 || rp->guard <= 0)
					continue;
				if(haltedToday_.count(persistedPrimaryHeroId_) != 0)
					continue;

				double bestArrDays = 99.0;
				int launchSeat = -1;
				bool useDoor = false;

				if(rNode < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[rNode] < MaxGraphMp)
					bestArrDays = static_cast<double>(leadFullTree.dist[rNode]) / std::max(1000, lead.daily);

				const KnownSpell * dd = findKnownSpell(lead, "dimensionDoor");
				const Tile rTile = atlas.node(rNode).tile;
				if(dd && lead.doors == 0 && failedDoorTiles_.count(rTile) == 0 && chebyshevTiles(atlas.node(lead.at).tile, rTile) <= 9)
				{
					const SpellCost & dCost = dd->mastery >= 2 ? start.rules.doorExpert : start.rules.door;
					const int ddMana = dd->mana > 0 ? dd->mana : 25;
					if(lead.mana >= ddMana + std::max(12, lead.manaCap / 4) && lead.points >= dCost.taken + 250)
					{
						if(0.35 < bestArrDays)
						{
							bestArrDays = 0.35;
							useDoor = true;
							launchSeat = -1;
						}
					}
				}

				for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
				{
					if(!canTownPortalToSeat(atlas, pos, rulebook, leadIdx, s, failedPortalTiles_))
						continue;
					const auto & sTree = getSeatTree(s);
					const int mp = (rNode < static_cast<int>(sTree.dist.size()) && sTree.dist[rNode] < MaxGraphMp) ? sTree.dist[rNode] : -1;
					if(mp > 0)
					{
						const double tpDays = 0.20 + static_cast<double>(mp) / std::max(1000, lead.daily);
						if(tpDays < bestArrDays)
						{
							bestArrDays = tpDays;
							launchSeat = s;
							useDoor = false;
						}
					}
				}

				if(bestArrDays > 1.45)
					continue;

				const double leadStrikeMass = static_cast<double>(leadEffectiveMass);
				const CorridorSurvival surv = (launchSeat >= 0)
					? simulateCorridorBattles(atlas, pos, rulebook, *odds_, leadCombatMight, leadStrikeMass, atlas.seatNode(launchSeat), rNode, getSeatTree(launchSeat), 0.76)
					: (useDoor
						? [&]()
						{
							CorridorSurvival cs;
							const int64_t ourForce = static_cast<int64_t>(leadEffectiveForce);
							const double winChance = odds_->chance(ourForce, rp->guard);
							const double lossFrac = odds_->loss(ourForce, rp->guard);
							cs.minChance = winChance;
							cs.survivable = winChance >= 0.78;
							cs.finalMass = leadStrikeMass * std::max(0.05, 1.0 - lossFrac);
							cs.totalLossMass = leadStrikeMass - cs.finalMass;
							return cs;
						}()
						: simulateCorridorBattles(atlas, pos, rulebook, *odds_, leadCombatMight, leadStrikeMass, lead.at, rNode, leadFullTree, 0.76));

				if(!surv.survivable || surv.minChance < 0.76)
					continue;

				ThreatMap postStrikeThreat = ThreatMap::build(rulebook, pos, rNode);
				if(!postStrikeThreat.safeNode(*odds_, static_cast<int64_t>(surv.finalMass * leadCombatMight), rNode, 1, 0.52))
					continue;

				const double heroMightFactor = std::max(1.0, rp->gift.might);
				const double commandBonusMass = static_cast<double>(rp->guard) - static_cast<double>(rp->guard) / heroMightFactor;
				const double decay = std::pow(0.35, std::max(0.0, bestArrDays - 1.0));
				const double decapVal = ((1.0 + diag.lambdaFfa) * static_cast<double>(rp->guard) + 0.55 * diag.lambdaFfa * commandBonusMass)
					* ArmyGoldRate * decay
					- (2.0 - diag.lambdaFfa) * surv.totalLossMass * ArmyGoldRate;
				const double decapRate = decapVal / (bestArrDays + 0.25);

				if(decapVal > 1800.0 && decapRate > bestDecapScore)
				{
					bestDecapScore = decapRate;
					bestDecapPortalSeat = launchSeat;
					WaveStep ws;
					ws.node = rNode;
					ws.tile = rTile;
					ws.zoneId = (rNode < static_cast<int>(nodeToZone.size())) ? nodeToZone[rNode] : -1;
					ws.arrivalDay = bestArrDays;
					ws.stepValue = decapVal;
					if(useDoor)
					{
						ws.teleport = true;
						ws.spell = "dimensionDoor";
					}
					bestDecapStep = ws;
				}
			}
		}

		const bool decapPreempts = (bestDecapScore >= diag.zoneDagPlan.totalDpValue * 0.45)
			|| (bestDecapStep.arrivalDay <= 1.15 && bestDecapStep.stepValue >= 4000.0);
		if(primaryPlan.steps.empty() && bestDecapScore > 0.0 && decapPreempts)
		{
			primaryPlan.actionKind = WaveActionKind::DecapitateRivalVector;
			primaryPlan.targetZoneId = bestDecapStep.zoneId;
			if(bestDecapPortalSeat >= 0)
			{
				const Node sn = atlas.seatNode(bestDecapPortalSeat);
				WaveStep tpStep;
				tpStep.node = sn;
				tpStep.tile = atlas.node(sn).tile;
				tpStep.teleport = true;
				tpStep.spell = "townPortal";
				tpStep.portalSeat = bestDecapPortalSeat;
				tpStep.mobilizeSeat = bestDecapPortalSeat;
				tpStep.arrivalDay = 0.18;
				primaryPlan.steps.push_back(tpStep);
			}
			primaryPlan.steps.push_back(bestDecapStep);
			primaryPlan.totalDays = bestDecapStep.arrivalDay;
			primaryPlan.totalScore = bestDecapScore;
		}

		if(primaryPlan.steps.empty() && diag.zoneDagPlan.stageWaveFirst && bestStagingSeat >= 0)
		{
			const Node sn = atlas.seatNode(bestStagingSeat);
			primaryPlan.actionKind = WaveActionKind::StageFrontierWave;
			primaryPlan.interceptSeat = bestStagingSeat;
			WaveStep ws;
			ws.node = sn;
			ws.tile = atlas.node(sn).tile;
			ws.zoneId = (sn < static_cast<int>(nodeToZone.size())) ? nodeToZone[sn] : -1;
			ws.arrivalDay = bestStagingDays;
			ws.mobilizeSeat = bestStagingSeat;
			ws.studyBook = (!lead.book && livePurse[Res::Gold] >= start.rules.bookCost && rulebook.guildOf(pos, bestStagingSeat) > 0);
			if(bestStagingViaTp && sn != lead.at)
			{
				ws.teleport = true;
				ws.spell = "townPortal";
				ws.portalSeat = bestStagingSeat;
			}
			ws.stepValue = static_cast<double>(bestStagingDeltaMass) * ArmyGoldRate;
			primaryPlan.steps.push_back(ws);
			primaryPlan.totalDays = bestStagingDays;
			primaryPlan.totalScore = diag.zoneDagPlan.totalDpValue;
		}

		const bool activeZoneDrained = (diag.activeZoneId < 0 || diag.activeZoneId >= static_cast<int>(diag.zones.size()))
			? true
			: diag.zones[diag.activeZoneId].rewardNodes.empty();
		const bool rivalFrontClose = (minContactDays < 3.0);

		if(primaryPlan.steps.empty())
		{
			int bestRefitSeat = -1;
			double bestRefitRate = 0.0;
			bool bestRefitTp = false;
			double bestRefitDays = 99.0;

			for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
			{
				if(!rulebook.holds(pos, s) || diag.doomedTownIds.count(s) != 0)
					continue;
				const Node sn = atlas.seatNode(s);
				if(sn == NoNode)
					continue;
				const bool atHere = (sn == lead.at);
				if(atHere)
				{
					const bool endOfDayManaHold = (rulebook.guildOf(pos, s) > 0
						&& (lead.book || leadStandingGetsBook)
						&& lead.manaCap >= 25
						&& lead.mana < (lead.manaCap * 25 / 100)
						&& lead.points < (lead.daily * 35 / 100));
					if(!endOfDayManaHold)
						continue;
					bestRefitRate = 1e9;
					bestRefitSeat = s;
					bestRefitTp = false;
					bestRefitDays = 0.0;
					break;
				}
				const bool viaTp = canTownPortalToSeat(atlas, pos, rulebook, leadIdx, s, failedPortalTiles_);
				const int mpToRefit = (sn < static_cast<int>(leadFullTree.dist.size())) ? leadFullTree.dist[sn] : MaxGraphMp;
				const double arrDays = viaTp
					? 0.18
					: (mpToRefit < MaxGraphMp ? mpToDays(lead, mpToRefit) : 99.0);
				if(roundInDay_ > 0 && !viaTp && (mpToRefit > lead.points || arrDays > 0.40))
					continue;

				const bool boundaryAllowed = viaTp
					|| arrDays <= 0.65
					|| (activeZoneDrained && !rivalFrontClose && arrDays <= 1.35);
				if(!boundaryAllowed)
					continue;

				const SeatWaitingSummary waitSum = summarizeWaitingTroops(start, pos, rulebook, s, livePurse);
				Army garPlus = pos.seats[s].garrison;
				for(const Levy & lv : waitSum.affordableLevies)
				{
					const int dw = rulebook.dwellingOf(pos, s, lv.level);
					if(dw >= 0 && dw < static_cast<int>(start.towns[s].buildings.size()))
					{
						const BuildingSpec & b = start.towns[s].buildings[dw];
						join(garPlus, Troop{b.kind, static_cast<int64_t>(lv.count) * b.unitStrength});
					}
				}
				const int holder = stationedHolderAtSeat(atlas, pos, s);
				const int64_t deltaMass = transferableMergedGain(lead.army, garPlus, holder >= 0 ? &pos.captains[holder].army : nullptr);
				const bool wantsBookHere = (!(lead.book || leadStandingGetsBook) && livePurse[Res::Gold] >= start.rules.bookCost && rulebook.guildOf(pos, s) > 0);
				auto gVisitIt = visitedGuilds_.find({persistedPrimaryHeroId_, s});
				const bool freshGuild = (gVisitIt == visitedGuilds_.end() || start.day - gVisitIt->second >= 3);
				const bool learnsHere = freshGuild && townTeachesUsefulSpell(start, pos, rulebook, leadIdx, s);

				double refitBenefit = 0.0;
				if(deltaMass >= std::max<int64_t>(4500, leadEffectiveMass * 18 / 100))
					refitBenefit += static_cast<double>(deltaMass) * ArmyGoldRate * 1.15;
				if(wantsBookHere)
					refitBenefit += std::max(5500.0, static_cast<double>(leadEffectiveMass) * 0.22);
				if(learnsHere)
				{
					const int guildLvl = rulebook.guildOf(pos, s);
					if(guildLvl <= 1)
					{
						if(refitBenefit > 0.0)
							refitBenefit += 700.0;
					}
					else if(guildLvl == 2)
						refitBenefit += std::max(2200.0, static_cast<double>(leadEffectiveMass) * 0.08);
					else
						refitBenefit += std::max(4200.0, static_cast<double>(leadEffectiveMass) * 0.16 * static_cast<double>(guildLvl) / 3.0);
				}

				if(refitBenefit <= 0.0)
					continue;
				const double rate = refitBenefit / (arrDays + 0.25);
				if(rate > std::max(bestRefitRate, diag.zoneDagPlan.totalDpValue * 1.12))
				{
					bestRefitRate = rate;
					bestRefitSeat = s;
					bestRefitTp = viaTp;
					bestRefitDays = arrDays;
				}
			}

			if(bestRefitSeat >= 0)
			{
				const Node sn = atlas.seatNode(bestRefitSeat);
				primaryPlan.actionKind = WaveActionKind::BoundaryTownRefit;
				primaryPlan.interceptSeat = bestRefitSeat;
				WaveStep ws;
				ws.node = sn;
				ws.tile = atlas.node(sn).tile;
				ws.zoneId = (sn < static_cast<int>(nodeToZone.size())) ? nodeToZone[sn] : -1;
				ws.arrivalDay = bestRefitDays;
				ws.mobilizeSeat = bestRefitSeat;
				ws.studyBook = (!lead.book && livePurse[Res::Gold] >= start.rules.bookCost);
				for(const Machine & m : start.towns[bestRefitSeat].machines)
				{
					if(!captainHasMachine(lead, m.key) && m.cost <= livePurse[Res::Gold] - 1500)
					{
						ws.forgeMachine = m.key;
						break;
					}
				}
				if(bestRefitTp)
				{
					ws.teleport = true;
					ws.spell = "townPortal";
					ws.portalSeat = bestRefitSeat;
				}
				ws.stepValue = bestRefitRate * (bestRefitDays + 0.25);
				primaryPlan.steps.push_back(ws);
				primaryPlan.totalDays = bestRefitDays;
				primaryPlan.totalScore = bestRefitRate;
			}
		}

		if(primaryPlan.steps.empty())
		{
			std::vector<int> targetZones = diag.zoneDagPlan.zoneSequence;
			if(targetZones.empty() && diag.activeZoneId >= 0)
				targetZones.push_back(diag.activeZoneId);

			std::vector<Node> candidateTargets;
			std::set<Node> seenCand;
			for(int zId : targetZones)
			{
				if(zId < 0 || zId >= static_cast<int>(diag.zones.size()))
					continue;
				for(Node rn : diag.zones[zId].rewardNodes)
					if(seenCand.insert(rn).second)
						candidateTargets.push_back(rn);
				if(static_cast<int>(candidateTargets.size()) >= 36)
					break;
			}
			if(candidateTargets.empty())
			{
				for(int u = 0; u < atlas.size(); ++u)
					if(seenCand.insert(u).second)
						candidateTargets.push_back(u);
			}

			for(int pass = 0; pass < 2 && primaryPlan.steps.empty(); ++pass)
			{
				if(pass == 1)
				{
					candidateTargets.clear();
					seenCand.clear();
					for(int u = 0; u < atlas.size(); ++u)
					{
						if(u < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[u] < MaxGraphMp && seenCand.insert(u).second)
							candidateTargets.push_back(u);
					}
				}

				Node curFrom = lead.at;
				double curMass = static_cast<double>(leadEffectiveMass);
				double cumDays = 0.0;
				std::set<Node> chosenSet;
				const int maxSweepSteps = (pass == 0) ? std::clamp(options_.sweepDepth, 1, 3) : 1;

				for(int stepIdx = 0; stepIdx < maxSweepSteps; ++stepIdx)
				{
					const DijkstraTree stepTree = (stepIdx == 0)
						? leadFullTree
						: computeCaptainDijkstra(atlas, pos, rulebook, leadIdx, curFrom, static_cast<int64_t>(curMass * lead.might * 1.15), &nodeGuards);

					Node bestNode = NoNode;
					double bestStepScore = -1.0;
					double bestArrDay = 0.0;
					double bestPostMass = curMass;
					double bestRawVal = 0.0;
					bool bestUseTp = false;
					int bestTpSeat = -1;
					bool bestUseDoor = false;
					WaveActionKind bestKind = WaveActionKind::DrainChokeZone;

					for(Node cand : candidateTargets)
					{
						if(cand == curFrom || chosenSet.count(cand) != 0)
							continue;
						if(visitedHeroTilesToday_.count({persistedPrimaryHeroId_, atlas.node(cand).tile}) != 0)
							continue;

						const NodeValuation nv = evaluateNodeForVector(atlas, pos, rulebook, leadIdx, curMass, cand, visitedRenewables_, stuckTiles_, huntingHiddenEnemy, false);
						if(!nv.actionable)
							continue;

						double legDays = 99.0;
						bool viaTp = false;
						int tpSeat = -1;
						bool viaDoor = false;

						if(cand < static_cast<int>(stepTree.dist.size()) && stepTree.dist[cand] < MaxGraphMp)
						{
							legDays = (stepIdx == 0)
								? mpToDays(lead, stepTree.dist[cand])
								: (static_cast<double>(stepTree.dist[cand]) / std::max(1200, lead.daily));
						}

						if(stepIdx == 0)
						{
							for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
							{
								if(!canTownPortalToSeat(atlas, pos, rulebook, leadIdx, s, failedPortalTiles_))
									continue;
								const Node sn = atlas.seatNode(s);
								if(sn != NoNode && 0.20 + (euclideanTiles(atlas.node(sn).tile, atlas.node(cand).tile) * 90.0) / std::max(1000, lead.daily) + 0.45 >= legDays)
									continue;
								const auto & sTree = getSeatTree(s);
								const int mp = (cand < static_cast<int>(sTree.dist.size()) && sTree.dist[cand] < MaxGraphMp) ? sTree.dist[cand] : -1;
								if(mp > 0)
								{
									const double tpD = 0.20 + static_cast<double>(mp) / std::max(1000, lead.daily);
									if(tpD + 0.45 < legDays)
									{
										legDays = tpD;
										viaTp = true;
										tpSeat = s;
									}
								}
							}

							const KnownSpell * dd = findKnownSpell(lead, "dimensionDoor");
							const Tile cTile = atlas.node(cand).tile;
							if(dd && !viaTp && lead.doors == 0 && failedDoorTiles_.count(cTile) == 0
								&& chebyshevTiles(atlas.node(curFrom).tile, cTile) <= 9 && legDays > 1.10)
							{
								const SpellCost & dCost = dd->mastery >= 2 ? start.rules.doorExpert : start.rules.door;
								const int ddMana = dd->mana > 0 ? dd->mana : 25;
								if(lead.mana >= ddMana + std::max(12, lead.manaCap / 4) && lead.points >= dCost.taken + 200)
								{
									legDays = 0.35;
									viaDoor = true;
								}
							}
						}

						if(legDays > 16.0)
							continue;

						const double minBar = dynamicGuardWinBar(
							pos.day,
							curMass * leadCombatMight,
							nv.precedenceTier,
							nv.isHub,
							nv.isEnemyHub,
							nv.isRivalHero,
							options_.strikeBar);
						CorridorSurvival surv;
						if(viaDoor)
						{
							const int64_t gForce = nodeGuards[cand];
							if(gForce > 0)
							{
								const int64_t ourForce = static_cast<int64_t>(curMass * leadCombatMight);
								const double winChance = odds_->chance(ourForce, gForce);
								const double lossFrac = odds_->loss(ourForce, gForce);
								surv.minChance = winChance;
								surv.survivable = winChance >= minBar;
								surv.finalMass = curMass * std::max(0.05, 1.0 - lossFrac);
								surv.totalLossMass = curMass - surv.finalMass;
							}
							else
							{
								surv.survivable = true;
								surv.finalMass = curMass;
							}
						}
						else if(viaTp && tpSeat >= 0)
						{
							surv = simulateCorridorBattles(atlas, pos, rulebook, *odds_, leadCombatMight, curMass, atlas.seatNode(tpSeat), cand, getSeatTree(tpSeat), minBar);
						}
						else
						{
							surv = simulateCorridorBattles(atlas, pos, rulebook, *odds_, leadCombatMight, curMass, curFrom, cand, stepTree, minBar);
						}

						if(!surv.survivable)
							continue;

						const bool isCriticalFight = nv.isRivalHero || nv.isHub || (nv.dailyGold >= 1000.0 && pos.day <= 10);
						if(!isCriticalFight && curMass > 0.0 && surv.totalLossMass > 0.35 * curMass)
							continue;

						if(stepIdx == 0 && legDays <= 1.10 && !nv.isRivalHero)
						{
							if(!threat.safeNode(*odds_, static_cast<int64_t>(surv.finalMass * leadCombatMight), cand, 1, 0.50))
								continue;
						}

						const double arrDay = cumDays + legDays;
						const double remWeeks = std::max(1.2, (diag.horizonDays - arrDay) / 7.0);
						const double remDays = std::max(3.0, diag.horizonDays - arrDay);
						double grossReward = nv.weeklyOwnRepro * remWeeks
							+ diag.lambdaFfa * nv.weeklyRivalRepro * (1.65 * remWeeks)
							+ nv.dailyGold * remDays
							+ nv.oneShotPulse;
						const bool distantLoosePile = (activeFieldCount >= 2
							&& nodeGuards[cand] <= 0
							&& !nv.isHub
							&& !nv.isRivalHero
							&& nv.dailyGold <= 0.0
							&& nv.weeklyOwnRepro <= 0.0
							&& nv.precedenceTier >= 2
							&& legDays > 1.15);
						if(distantLoosePile)
							grossReward *= 0.42;
						double val = grossReward - (2.0 - diag.lambdaFfa) * surv.totalLossMass * ArmyGoldRate;
						if(val <= 50.0)
							continue;

						const double precBoost = (nv.precedenceTier == 0) ? 1.45 : (nv.precedenceTier == 1 ? 1.20 : (nv.precedenceTier == 4 ? 0.60 : 1.0));
						const int candZ = (cand < static_cast<int>(nodeToZone.size())) ? nodeToZone[cand] : -1;
						double zoneAlignBoost = 1.0;
						if(!targetZones.empty())
						{
							if(candZ == targetZones[0])
								zoneAlignBoost = 1.30;
							else if(targetZones.size() > 1 && candZ == targetZones[1])
								zoneAlignBoost = 1.14;
						}
						for(const Tile & pt : persistedZoneStops_)
							if(pt == atlas.node(cand).tile)
								zoneAlignBoost *= 1.16;

						const double score = (val * precBoost * zoneAlignBoost) / (legDays + 0.30);
						if(score > bestStepScore)
						{
							bestStepScore = score;
							bestNode = cand;
							bestArrDay = arrDay;
							bestPostMass = surv.finalMass;
							bestRawVal = val;
							bestUseTp = viaTp;
							bestTpSeat = tpSeat;
							bestUseDoor = viaDoor;
							bestKind = nv.isEnemyHub
								? WaveActionKind::ExciseRivalHub
								: (nv.isHub ? WaveActionKind::ColonizeZoneHub : WaveActionKind::DrainChokeZone);
						}
					}

					if(bestNode == NoNode)
						break;

					if(stepIdx == 0)
					{
						primaryPlan.actionKind = bestKind;
						primaryPlan.targetZoneId = (bestNode < static_cast<int>(nodeToZone.size())) ? nodeToZone[bestNode] : -1;
						if(bestUseTp && bestTpSeat >= 0)
						{
							const Node sn = atlas.seatNode(bestTpSeat);
							WaveStep tpWs;
							tpWs.node = sn;
							tpWs.tile = atlas.node(sn).tile;
							tpWs.teleport = true;
							tpWs.spell = "townPortal";
							tpWs.portalSeat = bestTpSeat;
							tpWs.mobilizeSeat = bestTpSeat;
							tpWs.arrivalDay = 0.18;
							primaryPlan.steps.push_back(tpWs);
						}
					}

					WaveStep ws;
					ws.node = bestNode;
					ws.tile = atlas.node(bestNode).tile;
					ws.zoneId = (bestNode < static_cast<int>(nodeToZone.size())) ? nodeToZone[bestNode] : -1;
					ws.arrivalDay = bestArrDay;
					ws.stepValue = bestRawVal;
					if(bestUseDoor)
					{
						ws.teleport = true;
						ws.spell = "dimensionDoor";
					}
					const PlaceSpec * bp = atlas.place(bestNode);
					if(bp && !bp->offers.empty() && bestNode == lead.at)
					{
						for(const Offer & off : bp->offers)
						{
							if(off.cost <= livePurse[Res::Gold] - 1500 && off.might > 1.01)
							{
								ws.shopPlace = atlas.node(bestNode).spec;
								ws.shopArtifact = off.key;
								break;
							}
						}
					}

					primaryPlan.steps.push_back(ws);
					primaryPlan.totalDays = bestArrDay;
					primaryPlan.totalScore += bestStepScore;
					chosenSet.insert(bestNode);
					curFrom = bestNode;
					curMass = bestPostMass;
					cumDays = bestArrDay;
				}
			}
		}

		persistedZoneStops_.clear();
		for(const WaveStep & st : primaryPlan.steps)
			persistedZoneStops_.push_back(st.tile);
		if(primaryPlan.targetZoneId >= 0 && primaryPlan.targetZoneId < static_cast<int>(diag.zones.size()))
			persistedActiveZoneAnchor_ = diag.zones[primaryPlan.targetZoneId].centroid;
	}

	diag.chosenAction = primaryPlan.actionKind;
	diag.primaryPlan = primaryPlan;

	std::vector<int64_t> seatQueuedLevyMass(start.towns.size(), 0);
	auto availableSeatCohort = [&](int s) -> int64_t
	{
		if(s < 0 || s >= static_cast<int>(start.towns.size()))
			return 0;
		return seatStoredCohortMass(atlas, pos, s) + seatQueuedLevyMass[s];
	};

	auto levyAndKitStandingSeat = [&](int captainIdx, int seatIdx, bool fullMob, int64_t reserveGold)
	{
		if(seatIdx < 0 || seatIdx >= static_cast<int>(start.towns.size()) || !rulebook.holds(pos, seatIdx))
			return;
		if(diag.doomedTownIds.count(seatIdx) != 0)
			return;
		Resources levyBudget = livePurse;
		levyBudget[Res::Gold] = std::max<int64_t>(0, levyBudget[Res::Gold] - reserveGold);
		const SeatWaitingSummary waitSum = summarizeWaitingTroops(start, pos, rulebook, seatIdx, levyBudget);
		for(const Levy & lv : waitSum.affordableLevies)
		{
			orders.push_back(lv);
			if(lv.level >= 0 && lv.level < static_cast<int>(pos.seats[seatIdx].waiting.size()))
				pos.seats[seatIdx].waiting[lv.level] = std::max(0, pos.seats[seatIdx].waiting[lv.level] - lv.count);
		}
		livePurse[Res::Gold] = std::max<int64_t>(0, livePurse[Res::Gold] - waitSum.affordableGoldCost);
		emitSeatRefits(pos, rulebook, seatIdx, reserveGold, livePurse, orders);
		const bool hasTroopsToMerge = (waitSum.affordableStrength > 0
			|| pos.seats[seatIdx].garrison.total() > 0
			|| stationedHolderAtSeat(atlas, pos, seatIdx) >= 0);
		const Node seatNode = atlas.seatNode(seatIdx);
		const bool homeThreatened = (seatNode != NoNode && threat.danger(seatNode, 2) > 0);
		const bool allowFullMob = fullMob && (captainIdx == leadIdx) && !homeThreatened;
		if(captainIdx >= 0 && hasTroopsToMerge)
		{
			orders.push_back(Kit{captainIdx, seatIdx, 0, -1, allowFullMob});
			seatQueuedLevyMass[seatIdx] = 0;
		}
	};

	int64_t totalWaitingBillGold = 0;
	for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
	{
		if(!rulebook.holds(pos, s) || diag.doomedTownIds.count(s) != 0)
			continue;
		const SeatWaitingSummary ws = summarizeWaitingTroops(start, pos, rulebook, s, livePurse);
		totalWaitingBillGold += ws.fullGoldCost;
	}

	const int targetFieldHeroes = std::clamp(
		2 + heldTownCount + (mapSpan >= 72 ? 1 : 0) + (mapSpan >= 144 ? 1 : 0),
		3,
		std::min(6, start.rules.heroCap));

	const bool emergencyCombatContact = (urgentInterceptSeat >= 0)
		|| !diag.bastionTownIds.empty()
		|| (diag.inCarrierContact && diag.contactDays <= 1.8 && maxKnownEnemyForce >= 0.65 * leadEffectiveForce);

	auto tryHireFieldHero = [&](int maxCountTarget, int64_t goldFloor, int64_t extraKeepGold) -> bool
	{
		if(pos.hiredToday || activeFieldCount >= maxCountTarget || start.day < heroLossCooldownUntilDay_)
			return false;
		const int64_t hireGold = start.rules.hireCost[Res::Gold];
		const int64_t lowIncomeHallReserve = (pos.income[Res::Gold] < 1000 && activeFieldCount >= 2) ? 2500 : 0;
		const int64_t effectiveFloor = std::max(goldFloor, lowIncomeHallReserve);
		if(livePurse[Res::Gold] - effectiveFloor < hireGold + extraKeepGold)
			return false;
		int hireSeat = -1;
		double bestHireScore = -1.0;
		for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
		{
			if(!rulebook.holds(pos, s) || !hasBuiltTavern(start.towns[s], pos.seats[s]) || start.towns[s].tavernEmpty || diag.doomedTownIds.count(s) != 0)
				continue;
			const Node sn = atlas.seatNode(s);
			if(sn == NoNode || threat.danger(sn, 1) > 0 || visitingCaptainAtSeat(atlas, pos, s) >= 0)
				continue;
			const double sc = static_cast<double>(availableSeatCohort(s)) + (s == frontierHubSeat ? 800.0 : 1200.0);
			if(sc > bestHireScore)
			{
				bestHireScore = sc;
				hireSeat = s;
			}
		}
		if(hireSeat < 0)
			return false;
		livePurse -= start.rules.hireCost;
		pos.hiredToday = true;
		++activeFieldCount;
		const int hiredCap = nextSummonedCaptain++;
		orders.push_back(Call{hireSeat});
		const Node hireNode = atlas.seatNode(hireSeat);
		if(hireSeat != frontierHubSeat && availableSeatCohort(hireSeat) >= 4000 && hireNode != NoNode && threat.danger(hireNode, 2) == 0)
		{
			orders.push_back(Kit{hiredCap, hireSeat, 0, -1, false});
			seatQueuedLevyMass[hireSeat] = 0;
		}
		return true;
	};

	const int leadStandingSeatNow = (leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
		? atlas.seatAt(pos.captains[leadIdx].at)
		: -1;
	bool standingLeadLeviedEarly = false;
	if(emergencyCombatContact && leadIdx >= 0 && leadStandingSeatNow >= 0 && rulebook.holds(pos, leadStandingSeatNow))
	{
		const bool bastionLocked = std::find(diag.bastionTownIds.begin(), diag.bastionTownIds.end(), start.towns[leadStandingSeatNow].id) != diag.bastionTownIds.end();
		if(!bastionLocked || primaryPlan.actionKind == WaveActionKind::FrontierIntercept)
		{
			levyAndKitStandingSeat(leadIdx, leadStandingSeatNow, true, 0);
			standingLeadLeviedEarly = true;
		}
	}

	int64_t earlyHallReserveGold = 0;
	if(!emergencyCombatContact && pos.income[Res::Gold] < 4000)
	{
		const int64_t dailyInc = std::max<int64_t>(1000 * std::max(1, heldTownCount), pos.income[Res::Gold]);
		for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
		{
			if(!rulebook.holds(pos, s) || diag.doomedTownIds.count(s) != 0 || pos.seats[s].builtToday)
				continue;
			for(size_t bi = 0; bi < start.towns[s].buildings.size(); ++bi)
			{
				const BuildingSpec & b = start.towns[s].buildings[bi];
				const bool isBuilt = b.built || (bi < pos.seats[s].built.size() && pos.seats[s].built[bi] != 0);
				if(isBuilt || b.daily[Res::Gold] < 1000 || !rulebook.needsMet(pos, s, static_cast<int>(bi)))
					continue;
				if(b.cost[Res::Gold] > livePurse[Res::Gold] && b.cost[Res::Gold] - livePurse[Res::Gold] <= 5 * dailyInc)
					earlyHallReserveGold = std::max(earlyHallReserveGold, b.cost[Res::Gold]);
			}
		}
	}

	int64_t targetSeatBookReserve = 0;
	const int plannedTargetSeat = (primaryPlan.actionKind == WaveActionKind::StageFrontierWave
		|| primaryPlan.actionKind == WaveActionKind::BoundaryTownRefit
		|| primaryPlan.actionKind == WaveActionKind::FrontierIntercept)
		? primaryPlan.interceptSeat
		: -1;
	if(plannedTargetSeat >= 0
		&& plannedTargetSeat < static_cast<int>(start.towns.size())
		&& rulebook.holds(pos, plannedTargetSeat)
		&& diag.doomedTownIds.count(plannedTargetSeat) == 0)
	{
		if(!primaryPlan.steps.empty()
			&& primaryPlan.steps.front().studyBook
			&& livePurse[Res::Gold] >= start.rules.bookCost)
		{
			targetSeatBookReserve = start.rules.bookCost;
		}
		const int64_t preBuildLevyReserve = std::max(targetSeatBookReserve, earlyHallReserveGold);
		if(plannedTargetSeat == leadStandingSeatNow)
		{
			if(!standingLeadLeviedEarly)
			{
				levyAndKitStandingSeat(leadIdx, leadStandingSeatNow, true, preBuildLevyReserve);
				standingLeadLeviedEarly = true;
			}
		}
		else
		{
			Resources targetBudget = livePurse;
			targetBudget[Res::Gold] = std::max<int64_t>(0, targetBudget[Res::Gold] - preBuildLevyReserve);
			const SeatWaitingSummary tWait = summarizeWaitingTroops(start, pos, rulebook, plannedTargetSeat, targetBudget);
			if(tWait.affordableStrength > 0)
			{
				for(const Levy & lv : tWait.affordableLevies)
				{
					orders.push_back(lv);
					if(lv.level >= 0 && lv.level < static_cast<int>(pos.seats[plannedTargetSeat].waiting.size()))
						pos.seats[plannedTargetSeat].waiting[lv.level] = std::max(0, pos.seats[plannedTargetSeat].waiting[lv.level] - lv.count);
				}
				livePurse[Res::Gold] = std::max<int64_t>(0, livePurse[Res::Gold] - tWait.affordableGoldCost);
				totalWaitingBillGold = std::max<int64_t>(0, totalWaitingBillGold - tWait.affordableGoldCost);
				emitSeatRefits(pos, rulebook, plannedTargetSeat, targetSeatBookReserve, livePurse, orders);
				seatQueuedLevyMass[plannedTargetSeat] += tWait.affordableStrength;
			}
		}
	}

	const bool marketBuiltNow = hasBuiltMarket(start, pos, rulebook);
	const int builtTavernsNow = countBuiltTaverns(start, pos, rulebook);

	if(urgentInterceptSeat < 0 && builtTavernsNow > 0)
		tryHireFieldHero(std::min(3, targetFieldHeroes), 0, 0);

	Position econPos = pos;
	econPos.purse = livePurse;
	const std::vector<BuildingChainOption> buildChains = rankBuildingChains(
		start,
		econPos,
		rulebook,
		diag.horizonDays,
		leadIdx,
		diag.doomedTownIds);
	if(!buildChains.empty())
		diag.cashflowCoverageRho = buildChains.front().cashflowCoverageRho;

	Resources rareReserved;
	if(start.day <= 21)
	{
		for(Res rr : {Res::Mercury, Res::Sulfur, Res::Crystal, Res::Gems})
			rareReserved[rr] = std::min<int64_t>(4, livePurse[rr]);
	}
	for(const BuildingChainOption & bOpt : buildChains)
	{
		if(bOpt.chainDays <= 4)
		{
			for(Res rr : {Res::Mercury, Res::Sulfur, Res::Crystal, Res::Gems})
				rareReserved[rr] = std::max(rareReserved[rr], (bOpt.chainCost[rr] + 1) / 2);
			break;
		}
	}

	std::map<int, size_t> topBuildIdxBySeat;
	for(size_t bi = 0; bi < buildChains.size(); ++bi)
		if(topBuildIdxBySeat.find(buildChains[bi].seat) == topBuildIdxBySeat.end())
			topBuildIdxBySeat[buildChains[bi].seat] = bi;

	std::set<int> escrowedBuildSeats;
	int64_t hallReserveGold = targetSeatBookReserve;

	for(size_t bi = 0; bi < buildChains.size(); ++bi)
	{
		const BuildingChainOption & bOpt = buildChains[bi];
		if(builtSeatsToday_.count(bOpt.seat) != 0 || escrowedBuildSeats.count(bOpt.seat) != 0)
			continue;
		if(bOpt.seat < 0 || bOpt.seat >= static_cast<int>(pos.seats.size()) || pos.seats[bOpt.seat].builtToday)
			continue;
		const auto & tSpecs = start.towns[bOpt.seat].buildings;
		if(bOpt.step1Index < 0 || bOpt.step1Index >= static_cast<int>(tSpecs.size()))
			continue;
		const BuildingSpec & stepSpec = tSpecs[bOpt.step1Index];
		const bool isIncomeOrBootstrap = bOpt.isIncomeChain
			|| stepSpec.daily[Res::Gold] > 0
			|| (stepSpec.market && !marketBuiltNow)
			|| (isTavernBuildingName(stepSpec.name) && builtTavernsNow == 0);

		const int64_t availGoldForDirect = std::max<int64_t>(0, livePurse[Res::Gold] - hallReserveGold);
		if(!isIncomeOrBootstrap && nonHallBuildsToday_ >= 1 && (totalWaitingBillGold > 0 || availGoldForDirect < stepSpec.cost[Res::Gold] + 6000))
			continue;

		bool directAffordable = (availGoldForDirect >= stepSpec.cost[Res::Gold]);
		for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
		{
			const Res r = static_cast<Res>(i);
			if(r != Res::Gold && livePurse[r] < stepSpec.cost[r])
				directAffordable = false;
		}
		if(directAffordable)
		{
			orders.push_back(Raise{bOpt.seat, bOpt.step1Index});
			livePurse -= stepSpec.cost;
			builtSeatsToday_.insert(bOpt.seat);
			if(!isIncomeOrBootstrap)
				++nonHallBuildsToday_;
			if(diag.chosenBuildSeat < 0)
			{
				diag.chosenBuildSeat = bOpt.seat;
				diag.chosenBuildGoal = bOpt.goalBuilding;
				diag.chosenBuildStep1 = bOpt.step1Building;
			}
			continue;
		}

		if(!escrowUsedToday_ && marketBuiltNow && builtSeatsToday_.empty() && escrowedBuildSeats.empty())
		{
			Resources escrowReserve = rareReserved;
			escrowReserve[Res::Gold] = std::max(escrowReserve[Res::Gold], hallReserveGold);
			for(Res rr : {Res::Mercury, Res::Sulfur, Res::Crystal, Res::Gems})
			{
				if(stepSpec.cost[rr] > 0)
					escrowReserve[rr] = std::max<int64_t>(escrowReserve[rr], 0);
				else
					escrowReserve[rr] = std::max<int64_t>(escrowReserve[rr], 2);
			}
			for(Res br : {Res::Wood, Res::Ore})
			{
				if(stepSpec.cost[br] == 0)
					escrowReserve[br] = std::max<int64_t>(escrowReserve[br], 5);
			}
			const EscrowTradePlan esc = tryAtomicEscrow(livePurse, escrowReserve, stepSpec.cost, start.rules.sale, start.rules.price);
			int64_t buyMarkupGold = 0;
			int sellTypes = 0;
			for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
			{
				const Res r = static_cast<Res>(i);
				if(r != Res::Gold)
				{
					buyMarkupGold += esc.buyAmounts[r] * start.rules.price[r];
					if(esc.sellAmounts[r] > 0)
						++sellTypes;
				}
			}
			const bool sellCountSafe = (sellTypes <= 2);
			const bool isLowPriorityGuild = (stepSpec.guild == 1);
			const bool markupWorthwhile = (!isLowPriorityGuild && isIncomeOrBootstrap && buyMarkupGold == 0)
				|| (bOpt.npv >= 2.2 * static_cast<double>(buyMarkupGold) && (!isLowPriorityGuild || sellTypes <= 1));
			if(esc.solvable && sellCountSafe && markupWorthwhile && esc.postPurse[Res::Gold] >= hallReserveGold)
			{
				for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
				{
					const Res r = static_cast<Res>(i);
					if(r != Res::Gold && esc.sellAmounts[r] > 0)
						orders.push_back(Sell{r, esc.sellAmounts[r]});
				}
				for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
				{
					const Res r = static_cast<Res>(i);
					if(r != Res::Gold && esc.buyAmounts[r] > 0)
						orders.push_back(Buy{r, esc.buyAmounts[r]});
				}
				orders.push_back(Raise{bOpt.seat, bOpt.step1Index});
				livePurse = esc.postPurse;
				escrowUsedToday_ = true;
				diag.usedEscrow = true;
				builtSeatsToday_.insert(bOpt.seat);
				if(!isIncomeOrBootstrap)
					++nonHallBuildsToday_;
				if(diag.chosenBuildSeat < 0)
				{
					diag.chosenBuildSeat = bOpt.seat;
					diag.chosenBuildGoal = bOpt.goalBuilding;
					diag.chosenBuildStep1 = bOpt.step1Building;
				}
				continue;
			}
		}

		const auto topIt = topBuildIdxBySeat.find(bOpt.seat);
		if(topIt != topBuildIdxBySeat.end()
			&& topIt->second == bi
			&& builtSeatsToday_.empty()
			&& escrowedBuildSeats.empty()
			&& !emergencyCombatContact
			&& bOpt.npvPerBuildDay >= 1600.0
			&& stepSpec.cost[Res::Gold] >= 2000)
		{
			bool nonGoldFeasible = true;
			int64_t buyMissingGold = 0;
			for(size_t i = 0; i < static_cast<size_t>(ResCount); ++i)
			{
				const Res r = static_cast<Res>(i);
				if(r == Res::Gold || livePurse[r] >= stepSpec.cost[r])
					continue;
				const int64_t diff = stepSpec.cost[r] - livePurse[r];
				if(marketBuiltNow && start.rules.price[r] > 0)
				{
					buyMissingGold += diff * start.rules.price[r];
				}
				else if(2 * std::max<int64_t>(0, pos.income[r]) < diff)
				{
					nonGoldFeasible = false;
					break;
				}
			}
			if(nonGoldFeasible)
			{
				const int64_t neededGold = stepSpec.cost[Res::Gold] + buyMissingGold;
				const int64_t shortfall = neededGold - availGoldForDirect;
				const int64_t dailyInc = std::max<int64_t>(1000 * std::max(1, heldTownCount), pos.income[Res::Gold]);
				bool hasCheaperBuildOnSeat = false;
				for(size_t ci = bi + 1; ci < buildChains.size(); ++ci)
				{
					if(buildChains[ci].seat == bOpt.seat)
					{
						const BuildingChainOption & alt = buildChains[ci];
						if(alt.step1Index >= 0 && alt.step1Index < static_cast<int>(tSpecs.size())
							&& tSpecs[alt.step1Index].cost[Res::Gold] < stepSpec.cost[Res::Gold])
						{
							hasCheaperBuildOnSeat = true;
							break;
						}
					}
				}
				const bool isPureGoldIncome = isIncomeOrBootstrap && stepSpec.daily[Res::Gold] >= 1000;
				const int64_t maxSaveDays = isPureGoldIncome
					? 5
					: (hasCheaperBuildOnSeat ? 3 : (isIncomeOrBootstrap ? 5 : 4));
				if(shortfall > 0 && shortfall <= maxSaveDays * dailyInc)
				{
					escrowedBuildSeats.insert(bOpt.seat);
					hallReserveGold += std::min<int64_t>(availGoldForDirect, neededGold);
				}
			}
		}
	}

	if(urgentInterceptSeat < 0)
		tryHireFieldHero(targetFieldHeroes, activeFieldCount < 3 ? 0 : hallReserveGold, start.day <= 7 ? 400 : 900);

	if(leadIdx >= 0 && leadStandingSeatNow >= 0 && rulebook.holds(pos, leadStandingSeatNow))
	{
		const int64_t levyReserve = emergencyCombatContact ? 0 : hallReserveGold;
		if(!standingLeadLeviedEarly)
		{
			const bool bastionLocked = std::find(diag.bastionTownIds.begin(), diag.bastionTownIds.end(), start.towns[leadStandingSeatNow].id) != diag.bastionTownIds.end();
			if(!bastionLocked || primaryPlan.actionKind == WaveActionKind::FrontierIntercept)
				levyAndKitStandingSeat(leadIdx, leadStandingSeatNow, true, levyReserve);
		}
		if(!pos.captains[leadIdx].book && livePurse[Res::Gold] >= start.rules.bookCost && rulebook.guildOf(pos, leadStandingSeatNow) > 0)
		{
			orders.push_back(Study{leadIdx, leadStandingSeatNow});
			livePurse[Res::Gold] -= start.rules.bookCost;
		}
		for(const Machine & m : start.towns[leadStandingSeatNow].machines)
		{
			if(!captainHasMachine(pos.captains[leadIdx], m.key) && m.cost <= livePurse[Res::Gold] - std::max<int64_t>(1800, levyReserve))
			{
				orders.push_back(Forge{leadIdx, leadStandingSeatNow, m.key});
				livePurse[Res::Gold] -= m.cost;
				break;
			}
		}
	}

	if(frontierHubSeat >= 0 && (diag.isWaveDay || diag.inCarrierContact || diag.zoneDagPlan.stageWaveFirst || livePurse[Res::Gold] - hallReserveGold >= 4500))
	{
		const Node fNode = atlas.seatNode(frontierHubSeat);
		if(leadIdx < 0 || pos.captains[leadIdx].at != fNode)
		{
			Resources fBudget = livePurse;
			fBudget[Res::Gold] = std::max<int64_t>(0, fBudget[Res::Gold] - hallReserveGold);
			const SeatWaitingSummary fWait = summarizeWaitingTroops(start, pos, rulebook, frontierHubSeat, fBudget);
			if(fWait.affordableStrength >= 2500)
			{
				for(const Levy & lv : fWait.affordableLevies)
				{
					orders.push_back(lv);
					if(lv.level >= 0 && lv.level < static_cast<int>(pos.seats[frontierHubSeat].waiting.size()))
						pos.seats[frontierHubSeat].waiting[lv.level] = std::max(0, pos.seats[frontierHubSeat].waiting[lv.level] - lv.count);
				}
				livePurse[Res::Gold] = std::max<int64_t>(0, livePurse[Res::Gold] - fWait.affordableGoldCost);
				emitSeatRefits(pos, rulebook, frontierHubSeat, hallReserveGold, livePurse, orders);
				seatQueuedLevyMass[frontierHubSeat] += fWait.affordableStrength;
			}
		}
	}

	if(diag.isWaveDay || livePurse[Res::Gold] - hallReserveGold >= 6500)
	{
		for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
		{
			if(s == frontierHubSeat || !rulebook.holds(pos, s) || diag.doomedTownIds.count(s) != 0)
				continue;
			Resources spareBudget = livePurse;
			spareBudget[Res::Gold] = std::max<int64_t>(0, spareBudget[Res::Gold] - std::max<int64_t>(2500, hallReserveGold));
			const SeatWaitingSummary rWait = summarizeWaitingTroops(start, pos, rulebook, s, spareBudget);
			if(rWait.affordableStrength >= 3500)
			{
				for(const Levy & lv : rWait.affordableLevies)
				{
					orders.push_back(lv);
					if(lv.level >= 0 && lv.level < static_cast<int>(pos.seats[s].waiting.size()))
						pos.seats[s].waiting[lv.level] = std::max(0, pos.seats[s].waiting[lv.level] - lv.count);
				}
				livePurse[Res::Gold] = std::max<int64_t>(0, livePurse[Res::Gold] - rWait.affordableGoldCost);
				emitSeatRefits(pos, rulebook, s, std::max<int64_t>(2500, hallReserveGold), livePurse, orders);
				seatQueuedLevyMass[s] += rWait.affordableStrength;
			}
		}
	}

	if(leadIdx >= 0 && !primaryPlan.steps.empty())
	{
		const Captain & lead = pos.captains[leadIdx];
		const WaveStep & firstStep = primaryPlan.steps.front();
		const double leadForceNow = std::max(leadEffectiveForce, static_cast<double>(lead.army.total()) * leadCombatMight);
		const int leadHomeSeat = (lead.at != NoNode) ? atlas.seatAt(lead.at) : -1;
		const bool leadInOwnedWalledTown = (leadHomeSeat >= 0
			&& rulebook.holds(pos, leadHomeSeat)
			&& wallFortTier(start, pos, leadHomeSeat) >= 1);
		const int64_t homeThreat2 = leadInOwnedWalledTown ? threat.danger(lead.at, 2) : 0;
		const bool holdWallsAgainstLethalThreat = leadInOwnedWalledTown
			&& homeThreat2 > 0
			&& static_cast<double>(homeThreat2) > 1.5 * leadForceNow
			&& firstStep.node != lead.at
			&& primaryPlan.actionKind != WaveActionKind::FrontierIntercept;
		const bool stepIsLethalTarget = (firstStep.node != NoNode
			&& firstStep.node != lead.at
			&& static_cast<double>(threat.danger(firstStep.node, 1)) > leadForceNow);
		if(holdWallsAgainstLethalThreat)
		{
			if(stationedHolderAtSeat(atlas, pos, leadHomeSeat) < 0 && !lead.garrisoned)
				orders.push_back(Station{leadIdx, leadHomeSeat, true});
			overnightHoldTownTiles_.insert(atlas.node(lead.at).tile);
		}
		else if(stepIsLethalTarget)
		{
			if(leadInOwnedWalledTown)
			{
				if(stationedHolderAtSeat(atlas, pos, leadHomeSeat) < 0 && !lead.garrisoned)
					orders.push_back(Station{leadIdx, leadHomeSeat, true});
				overnightHoldTownTiles_.insert(atlas.node(lead.at).tile);
			}
		}
		else if(overnightHoldTownTiles_.count(atlas.node(lead.at).tile) == 0 || primaryPlan.actionKind == WaveActionKind::FrontierIntercept)
		{
			if(firstStep.shopPlace >= 0 && !firstStep.shopArtifact.empty())
				orders.push_back(Shop{leadIdx, firstStep.shopPlace, firstStep.shopArtifact});
			if(firstStep.teleport && !firstStep.spell.empty() && lead.points >= 60)
			{
				orders.push_back(Cast{leadIdx, firstStep.spell, firstStep.node});
			}
			else if(firstStep.node != NoNode && firstStep.node != lead.at && lead.points >= 60)
			{
				const KnownSpell * flySp = findKnownSpell(lead, "fly");
				if(flySp && !lead.flying && firstStep.arrivalDay > 0.85)
				{
					const int flyMana = flySp->mana > 0 ? flySp->mana : 20;
					if(lead.mana >= flyMana + 15)
						orders.push_back(Cast{leadIdx, "fly", NoNode});
				}
				const Node stepNode = chooseCleanRouteStep(atlas, pos, rulebook, leadIdx, lead.at, firstStep.node, leadFullTree);
				if(stepNode != NoNode && stepNode != lead.at)
				{
					const Way * leadWay = atlas.way(lead.at, stepNode);
					const KnownSpell * wwSp = findKnownSpell(lead, "waterWalk");
					if(wwSp && !lead.flying && leadWay && leadWay->wet)
					{
						const int wwMana = wwSp->mana > 0 ? wwSp->mana : 12;
						if(lead.mana >= wwMana + 10)
							orders.push_back(Cast{leadIdx, "waterWalk", NoNode});
					}
					const bool shouldLearn = (atlas.seatAt(stepNode) >= 0 && townTeachesUsefulSpell(start, pos, rulebook, leadIdx, atlas.seatAt(stepNode)));
					emitRouteStepOrders(atlas, pos, rulebook, leadIdx, lead.at, stepNode, shouldLearn, orders, &stuckTiles_);
				}
			}
			else if(firstStep.node == lead.at
				&& (primaryPlan.actionKind == WaveActionKind::FrontierIntercept || lead.points < (lead.daily * 35 / 100)))
			{
				overnightHoldTownTiles_.insert(atlas.node(lead.at).tile);
			}
		}
	}

	if(secIdx >= 0 && pos.captains[secIdx].at != NoNode && pos.captains[secIdx].points >= 60)
	{
		const Captain & sec = pos.captains[secIdx];
		const DijkstraTree secTree = computeCaptainDijkstra(atlas, pos, rulebook, secIdx, sec.at, static_cast<int64_t>(sec.battleForce() * 0.95), &nodeGuards);
		const int secZone = (sec.at < static_cast<int>(nodeToZone.size())) ? nodeToZone[sec.at] : -1;
		Node bestSecNode = NoNode;
		double bestSecRate = 0.0;
		for(int u = 0; u < atlas.size(); ++u)
		{
			if(u == sec.at || secTree.dist[u] >= MaxGraphMp)
				continue;
			if(leadIdx >= 0 && pos.captains[leadIdx].at != NoNode
				&& chebyshevTiles(atlas.node(u).tile, atlas.node(pos.captains[leadIdx].at).tile) < 30)
				continue;
			const NodeValuation nv = evaluateNodeForVector(atlas, pos, rulebook, secIdx, static_cast<double>(sec.army.total()), u, visitedRenewables_, stuckTiles_, huntingHiddenEnemy, false);
			if(!nv.actionable || nv.isRivalHero)
				continue;
			const double legD = static_cast<double>(secTree.dist[u]) / std::max(1000, sec.daily);
			if(legD > 5.0)
				continue;
			const CorridorSurvival surv = simulateCorridorBattles(atlas, pos, rulebook, *odds_, sec.might, static_cast<double>(sec.army.total()), sec.at, u, secTree, options_.strikeBar);
			if(!surv.survivable || !threat.safeNode(*odds_, static_cast<int64_t>(surv.finalMass * sec.might), u, 2, 0.58))
				continue;
			double val = nv.weeklyOwnRepro * 2.0 + nv.dailyGold * 10.0 + nv.oneShotPulse - surv.totalLossMass * ArmyGoldRate;
			if(secZone >= 0 && u < static_cast<int>(nodeToZone.size()) && nodeToZone[u] == secZone)
				val *= 1.25;
			const double rate = val / (legD + 0.30);
			if(rate > bestSecRate)
			{
				bestSecRate = rate;
				bestSecNode = u;
			}
		}
		if(bestSecNode != NoNode)
		{
			WaveVectorPlan secPlan;
			secPlan.captain = secIdx;
			secPlan.actionKind = WaveActionKind::DrainChokeZone;
			secPlan.targetZoneId = (bestSecNode < static_cast<int>(nodeToZone.size())) ? nodeToZone[bestSecNode] : -1;
			WaveStep ws;
			ws.node = bestSecNode;
			ws.tile = atlas.node(bestSecNode).tile;
			ws.zoneId = secPlan.targetZoneId;
			ws.arrivalDay = static_cast<double>(secTree.dist[bestSecNode]) / std::max(1000, sec.daily);
			ws.stepValue = bestSecRate * (ws.arrivalDay + 0.30);
			secPlan.steps.push_back(ws);
			secPlan.totalDays = ws.arrivalDay;
			secPlan.totalScore = bestSecRate;
			diag.secondaryPlans.push_back(secPlan);

			const Node hop = chooseCleanRouteStep(atlas, pos, rulebook, secIdx, sec.at, bestSecNode, secTree);
			if(hop != NoNode && hop != sec.at)
				emitRouteStepOrders(atlas, pos, rulebook, secIdx, sec.at, hop, false, orders, &stuckTiles_);
		}
	}

	int64_t aggregateRearCohort = 0;
	for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
	{
		if(s != frontierHubSeat && rulebook.holds(pos, s) && diag.doomedTownIds.count(s) == 0)
			aggregateRearCohort += availableSeatCohort(s);
	}
	const int64_t leadMassNow = (leadIdx >= 0) ? pos.captains[leadIdx].army.total() : 10000;
	const bool pulseAllRear = diag.isWaveDay || (aggregateRearCohort >= std::max<int64_t>(6500, leadMassNow * 16 / 100));

	bool courierMayDrainFrontierHub = false;
	if(frontierHubSeat >= 0 && leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
	{
		const Node fNode = atlas.seatNode(frontierHubSeat);
		const bool bastionAtFront = std::find(diag.bastionTownIds.begin(), diag.bastionTownIds.end(), start.towns[frontierHubSeat].id) != diag.bastionTownIds.end();
		const bool leadHeadingToFront = (primaryPlan.interceptSeat == frontierHubSeat)
			|| (!primaryPlan.steps.empty() && (primaryPlan.steps.front().node == fNode || primaryPlan.steps.front().portalSeat == frontierHubSeat));
		double leadDaysToFront = 99.0;
		if(fNode != NoNode)
		{
			if(pos.captains[leadIdx].at == fNode)
				leadDaysToFront = 0.0;
			else if(canTownPortalToSeat(atlas, pos, rulebook, leadIdx, frontierHubSeat, failedPortalTiles_))
				leadDaysToFront = 0.18;
			else if(fNode < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[fNode] < MaxGraphMp)
				leadDaysToFront = static_cast<double>(leadFullTree.dist[fNode]) / std::max(1000, pos.captains[leadIdx].daily);
		}
		if(!bastionAtFront && !leadHeadingToFront && fNode != NoNode && threat.danger(fNode, 1) == 0 && leadDaysToFront > 1.10)
			courierMayDrainFrontierHub = true;
	}
	const int64_t frontierDrainFloor = std::max<int64_t>(3200, leadMassNow * 14 / 100);

	std::set<Node> claimedScoutTargets;
	for(const WaveStep & st : primaryPlan.steps)
		if(st.node != NoNode)
			claimedScoutTargets.insert(st.node);
	if(!claimedTilesToday_.empty())
	{
		for(int u = 0; u < atlas.size(); ++u)
			if(claimedTilesToday_.count(atlas.node(u).tile) != 0)
				claimedScoutTargets.insert(u);
	}

	std::vector<Node> unguardedScoutCandidates;
	unguardedScoutCandidates.reserve(128);
	for(int u = 0; u < atlas.size(); ++u)
	{
		if(nodeGuards[u] > 0)
			continue;
		if(isStockedOwnedOutsideDwelling(atlas, pos, u))
			continue;
		if(threat.danger(u, 2) > 0)
			continue;
		unguardedScoutCandidates.push_back(u);
	}

	for(int i = 0; i < static_cast<int>(pos.captains.size()); ++i)
	{
		if(i == leadIdx || i == secIdx)
			continue;
		const Captain & cap = pos.captains[i];
		if(!cap.alive || cap.at == NoNode)
			continue;
		const int heroId = (i < static_cast<int>(start.heroes.size())) ? start.heroes[i].id : (10000 + i);
		const int standingSeat = atlas.seatAt(cap.at);

		if(cap.garrisoned)
		{
			const bool bastionHere = standingSeat >= 0
				&& std::find(diag.bastionTownIds.begin(), diag.bastionTownIds.end(), start.towns[standingSeat].id) != diag.bastionTownIds.end();
			int onMapHeroes = 0;
			for(const Captain & oc : pos.captains)
				if(oc.alive && !oc.garrisoned)
					++onMapHeroes;
			const bool canUngarrison = standingSeat >= 0
				&& onMapHeroes < 8
				&& failedStationToday_.count({heroId, start.towns[standingSeat].id}) == 0;
			const bool canKit = standingSeat >= 0
				&& failedKitToday_.count({heroId, start.towns[standingSeat].id}) == 0;
			bool released = false;
			if(standingSeat >= 0 && ((standingSeat != frontierHubSeat && pulseAllRear) || (standingSeat == frontierHubSeat && courierMayDrainFrontierHub)))
			{
				if(!bastionHere && threat.danger(cap.at, 2) == 0 && visitingCaptainAtSeat(atlas, pos, standingSeat) < 0)
				{
					const int64_t stored = availableSeatCohort(standingSeat);
					const int64_t minRelease = (standingSeat == frontierHubSeat) ? frontierDrainFloor : std::max<int64_t>(3500, leadMassNow * 8 / 100);
					if(canUngarrison && stored >= minRelease)
					{
						if(standingSeat == frontierHubSeat && leadIdx >= 0 && pos.captains[leadIdx].at != NoNode)
						{
							const DijkstraTree gTree = computeCaptainDijkstra(atlas, pos, rulebook, i, cap.at, 0, &nodeGuards);
							const Node leadAt = pos.captains[leadIdx].at;
							const int mpToLead = (leadAt < static_cast<int>(gTree.dist.size()) && gTree.dist[leadAt] < MaxGraphMp) ? gTree.dist[leadAt] : -1;
							const double dToLead = (mpToLead > 0) ? (static_cast<double>(mpToLead) / std::max(1000, cap.daily)) : 99.0;
							const Node hopToLead = (leadAt < static_cast<int>(gTree.firstHop.size())) ? gTree.firstHop[leadAt] : NoNode;
							const bool combinedSafe = threat.safeNode(*odds_, static_cast<int64_t>(static_cast<double>(leadMassNow + stored) * leadCombatMight), leadAt, 1, 0.35);
							const bool transitSafe = (dToLead <= 1.05)
								|| (hopToLead != NoNode && threat.safeNode(*odds_, static_cast<int64_t>(static_cast<double>(stored) * cap.might), hopToLead, 1, 0.45));
							auto cdIt = carryCooldown_.find({heroId, persistedPrimaryHeroId_});
							const bool cooled = (cdIt != carryCooldown_.end() && start.day - cdIt->second < 1);
							if(!cooled && dToLead <= 6.5 && combinedSafe && transitSafe)
							{
								orders.push_back(Station{i, standingSeat, false});
								if(canKit)
								{
									orders.push_back(Kit{i, standingSeat, 0, -1, false});
									seatQueuedLevyMass[standingSeat] = 0;
								}
								orders.push_back(Carry{i, leadIdx});
								diag.cohortRelays.push_back(CohortWaveRelay{i, standingSeat, -1, true, stored});
								released = true;
							}
						}
						else
						{
							orders.push_back(Station{i, standingSeat, false});
							if(canKit)
							{
								orders.push_back(Kit{i, standingSeat, 0, -1, false});
								seatQueuedLevyMass[standingSeat] = 0;
							}
							auto pIt = diag.townSpanningParent.find(standingSeat);
							const int parentSeat = (pIt != diag.townSpanningParent.end() && pIt->second >= 0) ? pIt->second : frontierHubSeat;
							const Node parentNode = (parentSeat >= 0) ? atlas.seatNode(parentSeat) : NoNode;
							if(parentNode != NoNode && parentNode != cap.at)
							{
								const DijkstraTree rTree = computeCaptainDijkstra(atlas, pos, rulebook, i, cap.at, static_cast<int64_t>(static_cast<double>(stored) * cap.might * 0.70), &nodeGuards);
								const Node hop = chooseCleanRouteStep(atlas, pos, rulebook, i, cap.at, parentNode, rTree);
								if(hop != NoNode && hop != cap.at && emitRouteStepOrders(atlas, pos, rulebook, i, cap.at, hop, false, orders, &stuckTiles_))
									diag.cohortRelays.push_back(CohortWaveRelay{i, standingSeat, parentSeat, false, stored});
							}
							released = true;
						}
					}
				}
			}
			if(!released && canUngarrison && !bastionHere && threat.danger(cap.at, 2) == 0
				&& overnightHoldTownTiles_.count(atlas.node(cap.at).tile) == 0
				&& visitingCaptainAtSeat(atlas, pos, standingSeat) < 0
				&& cap.points >= 200)
			{
				orders.push_back(Station{i, standingSeat, false});
			}
			continue;
		}

		if(standingSeat >= 0 && overnightHoldTownTiles_.count(atlas.node(cap.at).tile) != 0)
			continue;
		if(cap.points < 60)
			continue;

		const DijkstraTree scoutTree = computeCaptainDijkstra(atlas, pos, rulebook, i, cap.at, 0, &nodeGuards);
		const Node leadAt = (leadIdx >= 0) ? pos.captains[leadIdx].at : NoNode;
		const int mpToLeadNow = (leadAt != NoNode && leadAt < static_cast<int>(scoutTree.dist.size()) && scoutTree.dist[leadAt] < MaxGraphMp)
			? scoutTree.dist[leadAt]
			: -1;
		const double daysToLead = (mpToLeadNow > 0) ? (static_cast<double>(mpToLeadNow) / std::max(1000, cap.daily)) : 99.0;

		int64_t carriedMass = cap.army.total();
		if(standingSeat >= 0 && rulebook.holds(pos, standingSeat) && diag.doomedTownIds.count(standingSeat) == 0)
		{
			const bool bastionHere = std::find(diag.bastionTownIds.begin(), diag.bastionTownIds.end(), start.towns[standingSeat].id) != diag.bastionTownIds.end();
			if(!bastionHere && threat.danger(cap.at, 2) == 0)
			{
				if(standingSeat != frontierHubSeat)
				{
					const int64_t stored = availableSeatCohort(standingSeat);
					const int64_t pickupFloor = pulseAllRear ? 3200 : std::max<int64_t>(4800, leadMassNow * 10 / 100);
					if(stored >= pickupFloor)
					{
						emitSeatRefits(pos, rulebook, standingSeat, hallReserveGold, livePurse, orders);
						orders.push_back(Kit{i, standingSeat, 0, -1, false});
						seatQueuedLevyMass[standingSeat] = 0;
						carriedMass += stored;
					}
				}
				else if(courierMayDrainFrontierHub && daysToLead <= 6.5)
				{
					Resources fBudget = livePurse;
					fBudget[Res::Gold] = std::max<int64_t>(0, fBudget[Res::Gold] - hallReserveGold);
					const SeatWaitingSummary fWait = summarizeWaitingTroops(start, pos, rulebook, standingSeat, fBudget);
					const int64_t storedPlusWait = availableSeatCohort(standingSeat) + fWait.affordableStrength;
					if(storedPlusWait + carriedMass >= frontierDrainFloor && storedPlusWait > 0)
					{
						for(const Levy & lv : fWait.affordableLevies)
							orders.push_back(lv);
						livePurse[Res::Gold] = std::max<int64_t>(0, livePurse[Res::Gold] - fWait.affordableGoldCost);
						emitSeatRefits(pos, rulebook, standingSeat, hallReserveGold, livePurse, orders);
						orders.push_back(Kit{i, standingSeat, 0, -1, false});
						seatQueuedLevyMass[standingSeat] = 0;
						carriedMass += storedPlusWait;
					}
				}
			}
		}

		const int64_t baseCourierThreshold = std::max<int64_t>(3200, leadMassNow * 8 / 100);
		const int64_t courierThreshold = (start.day <= 14 && daysToLead <= 1.45)
			? std::min<int64_t>(baseCourierThreshold, 1200)
			: baseCourierThreshold;
		if(carriedMass >= courierThreshold && leadIdx >= 0 && leadAt != NoNode)
		{
			const Node hopToLead = (leadAt < static_cast<int>(scoutTree.firstHop.size())) ? scoutTree.firstHop[leadAt] : NoNode;
			const bool combinedSafe = threat.safeNode(*odds_, static_cast<int64_t>(static_cast<double>(leadMassNow + carriedMass) * leadCombatMight), leadAt, 1, 0.35);
			const bool transitSafe = (daysToLead <= 1.05)
				|| (hopToLead != NoNode && threat.safeNode(*odds_, static_cast<int64_t>(static_cast<double>(carriedMass) * cap.might), hopToLead, 1, 0.45));
			auto cdIt = carryCooldown_.find({heroId, persistedPrimaryHeroId_});
			const bool cooled = (cdIt != carryCooldown_.end() && start.day - cdIt->second < 1);
			if(standingSeat >= 0 && standingSeat == frontierHubSeat)
			{
				if(!cooled && daysToLead <= 6.8 && combinedSafe && transitSafe)
				{
					orders.push_back(Carry{i, leadIdx});
					diag.cohortRelays.push_back(CohortWaveRelay{i, frontierHubSeat, -1, true, carriedMass});
					continue;
				}
				if(stationedHolderAtSeat(atlas, pos, frontierHubSeat) < 0)
				{
					orders.push_back(Station{i, frontierHubSeat, true});
					continue;
				}
			}
			else if(standingSeat >= 0)
			{
				int relayTargetSeat = frontierHubSeat;
				auto pIt = diag.townSpanningParent.find(standingSeat);
				if(pIt != diag.townSpanningParent.end() && pIt->second >= 0)
					relayTargetSeat = pIt->second;

				const Node relayNode = (relayTargetSeat >= 0) ? atlas.seatNode(relayTargetSeat) : NoNode;
				const int mpToRelay = (relayNode != NoNode && relayNode < static_cast<int>(scoutTree.dist.size()) && scoutTree.dist[relayNode] < MaxGraphMp)
					? scoutTree.dist[relayNode]
					: -1;
				const double daysToRelay = (mpToRelay > 0) ? (static_cast<double>(mpToRelay) / std::max(1000, cap.daily)) : 99.0;

				if(!cooled && daysToLead <= 2.5 && (daysToLead <= daysToRelay + 0.35 || relayNode == NoNode) && combinedSafe && transitSafe)
				{
					orders.push_back(Carry{i, leadIdx});
					diag.cohortRelays.push_back(CohortWaveRelay{i, standingSeat, -1, true, carriedMass});
					continue;
				}
				if(relayNode != NoNode && relayNode != cap.at)
				{
					const DijkstraTree relayTree = computeCaptainDijkstra(atlas, pos, rulebook, i, cap.at, static_cast<int64_t>(cap.battleForce() * 0.70), &nodeGuards);
					const Node hop = chooseCleanRouteStep(atlas, pos, rulebook, i, cap.at, relayNode, relayTree);
					if(hop != NoNode && hop != cap.at && emitRouteStepOrders(atlas, pos, rulebook, i, cap.at, hop, false, orders, &stuckTiles_))
					{
						diag.cohortRelays.push_back(CohortWaveRelay{i, standingSeat, relayTargetSeat, false, carriedMass});
						continue;
					}
				}
			}
			else
			{
				int forwardRelaySeat = -1;
				double bestTotalMp = (mpToLeadNow > 0) ? static_cast<double>(mpToLeadNow - 750) : 1e18;
				for(const auto & [sId, pId] : diag.townSpanningParent)
				{
					(void)pId;
					const Node sn = atlas.seatNode(sId);
					if(sn == NoNode || sn == cap.at)
						continue;
					const int mpToHub = (sn < static_cast<int>(scoutTree.dist.size()) && scoutTree.dist[sn] < MaxGraphMp) ? scoutTree.dist[sn] : -1;
					const int mpHubToLead = (sn < static_cast<int>(leadFullTree.dist.size()) && leadFullTree.dist[sn] < MaxGraphMp) ? leadFullTree.dist[sn] : -1;
					if(mpToHub <= 0 || mpHubToLead <= 0)
						continue;
					if(mpToLeadNow > 0 && mpHubToLead + 750 >= mpToLeadNow)
						continue;
					const double totalMp = static_cast<double>(mpToHub + mpHubToLead);
					if(totalMp < bestTotalMp)
					{
						bestTotalMp = totalMp;
						forwardRelaySeat = sId;
					}
				}

				if(!cooled && forwardRelaySeat < 0 && daysToLead <= 7.2 && combinedSafe && transitSafe)
				{
					orders.push_back(Carry{i, leadIdx});
					diag.cohortRelays.push_back(CohortWaveRelay{i, -1, -1, true, carriedMass});
					continue;
				}
				if(forwardRelaySeat >= 0)
				{
					const Node relayNode = atlas.seatNode(forwardRelaySeat);
					const DijkstraTree relayTree = computeCaptainDijkstra(atlas, pos, rulebook, i, cap.at, static_cast<int64_t>(cap.battleForce() * 0.70), &nodeGuards);
					const Node hop = chooseCleanRouteStep(atlas, pos, rulebook, i, cap.at, relayNode, relayTree);
					if(hop != NoNode && hop != cap.at && emitRouteStepOrders(atlas, pos, rulebook, i, cap.at, hop, false, orders, &stuckTiles_))
					{
						diag.cohortRelays.push_back(CohortWaveRelay{i, -1, forwardRelaySeat, false, carriedMass});
						continue;
					}
				}
				if(!cooled && daysToLead <= 7.2 && combinedSafe && transitSafe)
				{
					orders.push_back(Carry{i, leadIdx});
					diag.cohortRelays.push_back(CohortWaveRelay{i, -1, -1, true, carriedMass});
					continue;
				}
			}
		}

		if(standingSeat >= 0 && standingSeat == frontierHubSeat && !courierMayDrainFrontierHub && carriedMass > 2000 && stationedHolderAtSeat(atlas, pos, frontierHubSeat) < 0)
		{
			orders.push_back(Station{i, frontierHubSeat, true});
			continue;
		}

		Node bestScoutNode = NoNode;
		double bestScoutScore = 0.0;

		if(courierMayDrainFrontierHub && frontierHubSeat >= 0)
		{
			const Node fNode = atlas.seatNode(frontierHubSeat);
			if(fNode != NoNode && fNode != cap.at && claimedScoutTargets.count(fNode) == 0 && scoutTree.dist[fNode] < MaxGraphMp)
			{
				Resources fBudget = livePurse;
				fBudget[Res::Gold] = std::max<int64_t>(0, fBudget[Res::Gold] - hallReserveGold);
				const SeatWaitingSummary fWait = summarizeWaitingTroops(start, pos, rulebook, frontierHubSeat, fBudget);
				const int64_t readyFrontMass = availableSeatCohort(frontierHubSeat) + fWait.affordableStrength;
				const double dToFront = static_cast<double>(scoutTree.dist[fNode]) / std::max(1000, cap.daily);
				if(readyFrontMass >= frontierDrainFloor && dToFront <= 2.2)
				{
					bestScoutNode = fNode;
					bestScoutScore = static_cast<double>(readyFrontMass) * 1.15 / (dToFront + 0.25);
				}
			}
		}

		for(Node u : unguardedScoutCandidates)
		{
			if(u == cap.at || claimedScoutTargets.count(u) != 0)
				continue;
			if(scoutTree.dist[u] >= MaxGraphMp)
				continue;
			if(visitedHeroTilesToday_.count({heroId, atlas.node(u).tile}) != 0)
				continue;
			if(threat.danger(u, 2) > 0)
				continue;
			if(u < static_cast<int>(scoutTree.firstHop.size()))
			{
				const Node hop = scoutTree.firstHop[u];
				if(hop != NoNode && hop != cap.at && threat.danger(hop, 2) > 0)
					continue;
			}

			const NodeValuation nv = evaluateNodeForVector(atlas, pos, rulebook, i, static_cast<double>(cap.army.total()), u, visitedRenewables_, stuckTiles_, huntingHiddenEnemy, true);
			if(!nv.actionable || nv.isRivalHero)
				continue;

			const double days = mpToDays(cap, scoutTree.dist[u]);
			if(days > 7.5)
				continue;
			double val = nv.weeklyOwnRepro * 1.8 + nv.dailyGold * 9.0 + nv.oneShotPulse;
			if(pos.day >= 14)
			{
				const NodeInfo & info = atlas.node(u);
				int minHomeDist = 1000;
				for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
				{
					if(rulebook.holds(pos, s))
						minHomeDist = std::min(minHomeDist, chebyshevTiles(info.tile, start.towns[s].tile));
				}
				if(info.frontier || info.unseen >= 4)
					val += 900.0 + static_cast<double>(std::min(minHomeDist, 60)) * 25.0;
				else if(minHomeDist < 30 && nv.dailyGold <= 0.0 && nv.weeklyOwnRepro <= 0.0)
					val *= 0.25;
			}
			const double sc = val / (days + 0.25);
			if(sc > bestScoutScore)
			{
				bestScoutScore = sc;
				bestScoutNode = u;
			}
		}

		if(bestScoutNode == NoNode && (pulseAllRear || courierMayDrainFrontierHub))
		{
			int bestPickupSeat = -1;
			double bestPickupRate = 0.0;
			for(int s = 0; s < static_cast<int>(start.towns.size()); ++s)
			{
				if(!rulebook.holds(pos, s) || diag.doomedTownIds.count(s) != 0)
					continue;
				if(s == frontierHubSeat && !courierMayDrainFrontierHub)
					continue;
				const Node sn = atlas.seatNode(s);
				if(sn == NoNode || sn == cap.at || claimedScoutTargets.count(sn) != 0 || scoutTree.dist[sn] >= MaxGraphMp || threat.danger(sn, 2) > 0)
					continue;
				const int64_t stored = availableSeatCohort(s);
				if(stored < 3500)
					continue;
				const double days = static_cast<double>(scoutTree.dist[sn]) / std::max(1000, cap.daily);
				if(days <= 3.5 && (static_cast<double>(stored) / (days + 0.3)) > bestPickupRate)
				{
					bestPickupRate = static_cast<double>(stored) / (days + 0.3);
					bestPickupSeat = s;
				}
			}
			if(bestPickupSeat >= 0)
				bestScoutNode = atlas.seatNode(bestPickupSeat);
		}

		if(bestScoutNode != NoNode)
		{
			claimedScoutTargets.insert(bestScoutNode);
			const Node hop = chooseCleanRouteStep(atlas, pos, rulebook, i, cap.at, bestScoutNode, scoutTree);
			if(hop != NoNode && hop != cap.at)
				emitRouteStepOrders(atlas, pos, rulebook, i, cap.at, hop, false, orders, &stuckTiles_);
		}
	}

	if(!failedKitToday_.empty() || !failedStationToday_.empty())
	{
		std::vector<Order> filtered;
		filtered.reserve(orders.size());
		for(Order & ord : orders)
		{
			if(const auto * k = std::get_if<Kit>(&ord))
			{
				const int heroId = (k->captain >= 0 && k->captain < static_cast<int>(start.heroes.size()))
					? start.heroes[k->captain].id
					: (10000 + k->captain);
				const int townId = (k->seat >= 0 && k->seat < static_cast<int>(start.towns.size()))
					? start.towns[k->seat].id
					: -1;
				if(failedKitToday_.count({heroId, townId}) != 0)
					continue;
			}
			else if(const auto * st = std::get_if<Station>(&ord))
			{
				const int heroId = (st->captain >= 0 && st->captain < static_cast<int>(start.heroes.size()))
					? start.heroes[st->captain].id
					: (10000 + st->captain);
				const int townId = (st->seat >= 0 && st->seat < static_cast<int>(start.towns.size()))
					? start.towns[st->seat].id
					: -1;
				if(failedStationToday_.count({heroId, townId}) != 0)
					continue;
			}
			filtered.push_back(std::move(ord));
		}
		orders = std::move(filtered);
	}

	lastDiag_ = std::move(diag);
	return orders;
}

}
