#include "vanguard/rhea/model.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace vanguard::sim
{
namespace
{

int64_t heroForce(const HeroSpec & h)
{
	return static_cast<int64_t>(std::max(0.0, static_cast<double>(h.army.total()) * std::max(0.1, h.might)));
}

bool prerequisitesMet(const TownSpec & town, const BuildingSpec & b)
{
	for(int req : b.needs)
	{
		bool met = false;
		for(const BuildingSpec & other : town.buildings)
		{
			if(other.id == req && other.built)
			{
				met = true;
				break;
			}
		}
		if(!met)
			return false;
	}
	return true;
}

double placeValue(const PlaceSpec & p)
{
	double val = static_cast<double>(goldValue(p.gift.once));
	val += static_cast<double>(goldValue(p.gift.daily)) * 12.0;
	for(const Units & u : p.gift.units)
		val += static_cast<double>(std::max(0, u.growth)) * static_cast<double>(std::max<int64_t>(1, u.unitStrength)) * 0.8;
	val += static_cast<double>(p.gift.experience) * 0.6;
	val += std::max(0.0, p.gift.might - 1.0) * 1800.0;
	if(p.renewal == Renewal::Owned)
		val *= 1.4;
	else if(p.renewal == Renewal::Weekly)
		val *= 1.15;
	if(!p.seen)
		val = std::max(val, 400.0);
	return std::max(50.0, val);
}

MacroKind classifyPlace(const PlaceSpec & p)
{
	if(p.guard > 0)
		return MacroKind::Open;
	if(!p.gift.units.empty() || p.kind == "dwelling")
		return MacroKind::Enlist;
	if(!p.seen || p.zone)
		return MacroKind::Explore;
	return MacroKind::Collect;
}

double estimateDays(const HeroSpec & h, const Atlas & atlas, Node from, Node to, const HeroRheaProfile & profile)
{
	const int cost = atlas.far(from, to);
	if(cost < 0 || cost >= std::numeric_limits<int>::max() / 4)
		return -1.0;
	const double daily = std::max(100.0, static_cast<double>(h.daily));
	double d = static_cast<double>(cost) / daily;
	if(profile.hasTownPortal)
		d *= std::max(0.55, 1.0 - 0.30 * profile.spellLeverage);
	return std::max(0.15, d / std::max(0.6, profile.mobilityFactor));
}

}

CandidateSet buildCandidateSet(
	const Start & start,
	const Atlas & atlas,
	const Meeting & odds,
	const RheaProfileWeights & baseWeights,
	int maxCandidatesPerHero,
	const std::set<ObjectId> & haltedHeroes,
	const std::set<Tile> & visitedToday,
	const std::set<std::pair<ObjectId, int>> & failedBuildsToday,
	const std::set<std::tuple<ObjectId, int, int, int, int, int, int>> & blockedLegs)
{
	CandidateSet set;
	set.byHero.resize(start.heroes.size());

	int64_t bestForce = -1;
	for(size_t i = 0; i < start.heroes.size(); ++i)
	{
		const int64_t f = heroForce(start.heroes[i]);
		if(f > bestForce)
		{
			bestForce = f;
			set.leadHero = static_cast<int>(i);
		}
	}

	for(size_t s = 0; s < start.towns.size(); ++s)
	{
		const TownSpec & town = start.towns[s];
		if(!town.held)
			continue;
		set.townSeats.push_back(static_cast<int>(s));
		std::vector<int> builds;
		if(!town.builtToday)
		{
			for(size_t bi = 0; bi < town.buildings.size(); ++bi)
			{
				const BuildingSpec & b = town.buildings[bi];
				if(!b.built && prerequisitesMet(town, b) && start.purse.covers(b.cost) && !failedBuildsToday.count({town.id, b.id}))
					builds.push_back(static_cast<int>(bi));
			}
		}
		set.feasibleBuildIndices.push_back(std::move(builds));
	}

	const int cap = std::max(1, maxCandidatesPerHero);
	for(size_t hIdx = 0; hIdx < start.heroes.size(); ++hIdx)
	{
		const HeroSpec & h = start.heroes[hIdx];
		HeroCandidateTable & table = set.byHero[hIdx];
		table.origin = atlas.campNode(static_cast<int>(hIdx));
		table.armyForce = heroForce(h);
		table.dailyMp = std::max(100.0, static_cast<double>(h.daily));
		table.profile = buildHeroRheaProfile(h, baseWeights);

		if(h.points <= 0 || haltedHeroes.count(h.id) || table.origin == NoNode)
			continue;

		std::vector<CandidateEntry> all;
		all.reserve(start.places.size() + start.towns.size() + 2);

		for(size_t pIdx = 0; pIdx < start.places.size(); ++pIdx)
		{
			const PlaceSpec & p = start.places[pIdx];
			if(p.owner == Owner::Us || p.spent || visitedToday.count(p.tile))
				continue;
			const auto legKey = std::make_tuple(h.id, h.tile.x, h.tile.y, h.tile.z, p.tile.x, p.tile.y, p.tile.z);
			const auto targetKey = std::make_tuple(h.id, -1, -1, -1, p.tile.x, p.tile.y, p.tile.z);
			if(blockedLegs.count(legKey) || blockedLegs.count(targetKey))
				continue;
			const Node target = atlas.placeNode(static_cast<int>(pIdx));
			if(target == NoNode || target == table.origin)
				continue;
			const double days = estimateDays(h, atlas, table.origin, target, table.profile);
			if(days < 0.0)
				continue;

			CandidateEntry e;
			e.kind = classifyPlace(p);
			e.placeIndex = static_cast<int>(pIdx);
			e.node = target;
			e.days = days;
			e.rawValue = placeValue(p);
			e.guardForce = static_cast<double>(std::max<int64_t>(0, p.guard));
			if(p.guard > 0)
			{
				e.winChance = std::clamp(odds.chance(std::max<int64_t>(1, table.armyForce), p.guard), 0.0, 1.0);
				e.winChance = std::clamp(e.winChance + table.profile.necroLift * (1.0 - e.winChance), 0.0, 1.0);
			}
			else
			{
				e.winChance = 1.0;
			}
			const double rate = e.rawValue / std::max(0.25, e.days);
			e.priorWeight = std::max(0.05, rate * (0.15 + 0.85 * e.winChance));
			all.push_back(e);
		}

		for(size_t s = 0; s < start.towns.size(); ++s)
		{
			const TownSpec & town = start.towns[s];
			if(!town.held || town.garrison.total() <= 0 || visitedToday.count(town.tile))
				continue;
			const auto legKey = std::make_tuple(h.id, h.tile.x, h.tile.y, h.tile.z, town.tile.x, town.tile.y, town.tile.z);
			const auto targetKey = std::make_tuple(h.id, -1, -1, -1, town.tile.x, town.tile.y, town.tile.z);
			if(blockedLegs.count(legKey) || blockedLegs.count(targetKey))
				continue;
			const Node tNode = atlas.seatNode(static_cast<int>(s));
			if(tNode == NoNode || tNode == table.origin)
				continue;
			const double days = estimateDays(h, atlas, table.origin, tNode, table.profile);
			if(days < 0.0)
				continue;
			CandidateEntry e;
			e.kind = MacroKind::Regroup;
			e.seatIndex = static_cast<int>(s);
			e.node = tNode;
			e.days = days;
			e.rawValue = static_cast<double>(town.garrison.total()) * 1.1;
			e.winChance = 1.0;
			e.priorWeight = std::max(0.1, (e.rawValue / std::max(0.25, e.days)) * (static_cast<int>(hIdx) == set.leadHero ? 1.3 : 0.7));
			all.push_back(e);
		}

		if(static_cast<int>(hIdx) != set.leadHero)
		{
			const int64_t transferable = static_cast<int64_t>(std::max(0.0, static_cast<double>(h.army.total() - h.army.weakest().strength) * std::max(0.1, h.might)));
			const Node leadNode = atlas.campNode(set.leadHero);
			if(transferable > 0 && leadNode != NoNode && leadNode != table.origin)
			{
				const double days = estimateDays(h, atlas, table.origin, leadNode, table.profile);
				if(days >= 0.0)
				{
					CandidateEntry e;
					e.kind = MacroKind::Carry;
					e.targetHero = set.leadHero;
					e.node = leadNode;
					e.days = days;
					e.rawValue = static_cast<double>(transferable) * 1.25;
					e.winChance = 1.0;
					e.priorWeight = std::max(0.2, e.rawValue / std::max(0.3, e.days));
					all.push_back(e);
				}
			}
		}

		std::sort(all.begin(), all.end(), [](const CandidateEntry & a, const CandidateEntry & b)
		{
			return a.priorWeight > b.priorWeight;
		});
		if(static_cast<int>(all.size()) > cap)
			all.resize(static_cast<size_t>(cap));

		for(CandidateEntry & e : all)
		{
			if(e.node == NoNode)
				continue;
			Node cur = table.origin;
			const int maxHops = std::min(atlas.size(), 48);
			for(int hop = 0; hop < maxHops && cur != e.node && cur != NoNode; ++hop)
			{
				const Node nxt = atlas.next(cur, e.node);
				if(nxt == NoNode || nxt == cur)
					break;
				if(const Way * way = atlas.way(cur, nxt))
				{
					for(const Stop & st : atlas.stops(*way))
					{
						if(const PlaceSpec * gp = atlas.place(st.guard); gp && gp->guard > 0 && !gp->spent && gp->owner != Owner::Us)
						{
							double legWin = std::clamp(odds.chance(std::max<int64_t>(1, table.armyForce), gp->guard), 0.0, 1.0);
							legWin = std::clamp(legWin + table.profile.necroLift * (1.0 - legWin), 0.0, 1.0);
							e.winChance *= legWin;
							e.guardForce += static_cast<double>(gp->guard);
						}
					}
				}
				cur = nxt;
			}
		}

		table.entries = std::move(all);
	}

	return set;
}

TerminalBreakdown evaluateGenome(
	const Start & start,
	const CandidateSet & candidates,
	const Genome & genome,
	const Meeting & odds,
	const RheaProfileWeights & weights,
	int horizon)
{
	TerminalBreakdown b;
	const int hSteps = std::max(1, horizon);

	double baseArmy = 0.0;
	for(const HeroSpec & h : start.heroes)
		baseArmy += static_cast<double>(heroForce(h));
	for(const TownSpec & t : start.towns)
		if(t.held)
			baseArmy += static_cast<double>(std::max<int64_t>(0, t.garrison.total()));

	double baseIncome = 0.0;
	double baseGrowth = 0.0;
	for(const TownSpec & t : start.towns)
	{
		if(!t.held)
			continue;
		for(const BuildingSpec & bld : t.buildings)
		{
			if(bld.built)
			{
				baseIncome += static_cast<double>(goldValue(bld.daily));
				if(bld.level >= 0 && bld.growth > 0)
					baseGrowth += static_cast<double>(bld.growth) * static_cast<double>(std::max<int64_t>(1, bld.unitStrength));
			}
		}
	}
	for(const PlaceSpec & p : start.places)
		if(p.owner == Owner::Us)
			baseIncome += static_cast<double>(goldValue(p.gift.daily));

	double deltaArmy = 0.0;
	double deltaIncome = 0.0;
	double deltaGrowth = 0.0;
	double mapScore = 0.0;
	double tempoScore = 0.0;
	double necroScore = 0.0;
	double lossPenalty = 0.0;
	double rivalPenalty = 0.0;

	std::vector<uint8_t> claimedPlace(start.places.size(), 0);
	std::vector<uint8_t> usedCarry(start.heroes.size(), 0);
	std::vector<double> simForce(start.heroes.size(), 0.0);
	for(size_t i = 0; i < start.heroes.size(); ++i)
		simForce[i] = static_cast<double>(heroForce(start.heroes[i]));

	for(size_t ti = 0; ti < candidates.townSeats.size() && ti < genome.towns.size(); ++ti)
	{
		const int seat = candidates.townSeats[ti];
		const auto & builds = candidates.feasibleBuildIndices[ti];
		if(builds.empty())
			continue;
		const int pick = genome.towns[ti].priority % static_cast<int>(builds.size());
		const BuildingSpec & bld = start.towns[seat].buildings[builds[static_cast<size_t>(pick)]];
		deltaIncome += static_cast<double>(goldValue(bld.daily)) * 10.0;
		if(bld.level >= 0 && bld.growth > 0)
			deltaGrowth += static_cast<double>(bld.growth) * static_cast<double>(std::max<int64_t>(1, bld.unitStrength));
		if(bld.fort > 0)
			deltaArmy += 600.0;
		if(bld.guild > 0)
			tempoScore += 500.0 * static_cast<double>(bld.guild);
	}

	const size_t nHeroes = std::min(candidates.byHero.size(), genome.heroes.size());
	for(size_t hIdx = 0; hIdx < nHeroes; ++hIdx)
	{
		const HeroCandidateTable & table = candidates.byHero[hIdx];
		if(table.entries.empty())
			continue;
		const auto & seq = genome.heroes[hIdx];
		double elapsedDays = 0.0;

		for(int t = 0; t < hSteps && t < static_cast<int>(seq.size()); ++t)
		{
			const int slot = seq[static_cast<size_t>(t)].slot;
			if(slot < 0 || slot >= static_cast<int>(table.entries.size()))
				continue;
			const CandidateEntry & e = table.entries[static_cast<size_t>(slot)];
			const double discount = std::pow(0.90, elapsedDays + e.days * 0.5);

			if(e.kind == MacroKind::Carry)
			{
				if(!usedCarry[hIdx] && e.targetHero >= 0 && e.targetHero < static_cast<int>(simForce.size()))
				{
					const double transferred = simForce[hIdx];
					simForce[static_cast<size_t>(e.targetHero)] += transferred;
					simForce[hIdx] = 0.0;
					tempoScore += transferred * 0.35 * discount;
					usedCarry[hIdx] = 1;
				}
				elapsedDays += std::max(0.25, e.days);
				continue;
			}

			if(e.kind == MacroKind::Regroup)
			{
				if(e.seatIndex >= 0 && e.seatIndex < static_cast<int>(start.towns.size()))
				{
					const double gForce = static_cast<double>(std::max<int64_t>(0, start.towns[e.seatIndex].garrison.total()));
					simForce[hIdx] += gForce;
					deltaArmy += gForce * 0.25 * discount;
				}
				elapsedDays += std::max(0.25, e.days);
				continue;
			}

			if(e.placeIndex >= 0 && e.placeIndex < static_cast<int>(start.places.size()))
			{
				if(claimedPlace[static_cast<size_t>(e.placeIndex)])
				{
					rivalPenalty += 120.0;
					continue;
				}
				claimedPlace[static_cast<size_t>(e.placeIndex)] = 1;

				const PlaceSpec & p = start.places[static_cast<size_t>(e.placeIndex)];
				double stepWin = e.winChance;
				if(e.guardForce > 0.0)
				{
					const double curWin = std::clamp(odds.chance(static_cast<int64_t>(std::max(1.0, simForce[hIdx])), static_cast<int64_t>(e.guardForce)), 0.0, 1.0);
					stepWin = std::min(e.winChance, curWin + table.profile.necroLift * (1.0 - curWin));
				}

				const double expectedGain = e.rawValue * stepWin * discount;
				deltaIncome += static_cast<double>(goldValue(p.gift.daily)) * 10.0 * stepWin * discount;
				if(!p.gift.units.empty())
					deltaGrowth += expectedGain * 0.5;
				if(e.kind == MacroKind::Explore)
					mapScore += 900.0 * discount * (1.0 + table.profile.scoutingBonus);
				else
					mapScore += 350.0 * stepWin * discount;

				tempoScore += (expectedGain * table.profile.spellLeverage * 0.15) / std::max(0.5, e.days);
				if(e.guardForce > 0.0)
				{
					necroScore += e.guardForce * table.profile.necroLift * stepWin * discount;
					const double lossFrac = std::clamp(1.0 - stepWin, 0.0, 1.0);
					const double expectedLoss = simForce[hIdx] * (lossFrac * 0.9 + 0.05) + e.guardForce * lossFrac * 0.5;
					lossPenalty += expectedLoss * (1.0 + 2.0 * lossFrac);
					simForce[hIdx] = std::max(0.0, simForce[hIdx] * stepWin + e.guardForce * table.profile.necroLift * stepWin);
				}
				elapsedDays += std::max(0.25, e.days);
			}
		}
	}

	b.army = weights.wArmy * (baseArmy + deltaArmy);
	b.income = weights.wIncome * (baseIncome * 10.0 + deltaIncome);
	b.growth = weights.wGrowth * (baseGrowth + deltaGrowth);
	b.mapControl = weights.wMap * mapScore;
	b.tempo = weights.wTempo * tempoScore;
	b.necro = weights.wNecro * necroScore;
	b.lossPenalty = weights.wLoss * lossPenalty;
	b.rivalPenalty = weights.wRival * rivalPenalty;
	b.total = b.army + b.income + b.growth + b.mapControl + b.tempo + b.necro - b.lossPenalty - b.rivalPenalty;
	return b;
}

}
