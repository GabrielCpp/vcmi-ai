#include "vanguard/htn/htn.h"

#include "vanguard/bridge/herald.h"
#include "vanguard/sim/start.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <numeric>
#include <sstream>

namespace vanguard::sim
{
namespace
{

bool prerequisitesMet(const TownSpec & town, const BuildingSpec & b)
{
	for(int req : b.needs)
	{
		bool found = false;
		for(const BuildingSpec & other : town.buildings)
		{
			if(other.id == req && other.built)
			{
				found = true;
				break;
			}
		}
		if(!found)
			return false;
	}
	return true;
}

int maxAffordableCount(const Resources & purse, const Resources & unitCost, int avail)
{
	int count = std::max(0, avail);
	for(int i = 0; i < ResCount; ++i)
	{
		if(unitCost.amount[i] > 0)
			count = std::min(count, static_cast<int>(std::max<int64_t>(0, purse.amount[i]) / unitCost.amount[i]));
	}
	return count;
}

double heroForceOf(const HeroSpec & h)
{
	return static_cast<double>(std::max<int64_t>(0, h.army.total())) * std::max(0.1, h.might);
}

int findLeadHero(const Start & start)
{
	int lead = -1;
	double best = -1.0;
	for(size_t i = 0; i < start.heroes.size(); ++i)
	{
		const double f = heroForceOf(start.heroes[i]);
		if(f > best)
		{
			best = f;
			lead = static_cast<int>(i);
		}
	}
	return lead;
}

int64_t giftWaiting(const PlaceSpec & p)
{
	int64_t total = 0;
	for(const Units & u : p.gift.units)
		total += u.available + u.growth;
	return total;
}

double placeValue(const PlaceSpec & p, const HtnProfileWeights & w)
{
	const double onceVal = static_cast<double>(goldValue(p.gift.once)) * (0.65 * w.wEconomy + 0.35 * w.wMap);
	const double dailyVal = static_cast<double>(goldValue(p.gift.daily)) * 12.0 * w.wEconomy;
	const double growthVal = static_cast<double>(giftWaiting(p)) * 180.0 * w.wGrowth;
	const double armyVal = static_cast<double>(p.gift.army.total()) * 1.2 * w.wArmy;
	const double learnVal = (p.gift.experience > 0 ? 0.5 * static_cast<double>(p.gift.experience) : 0.0) * w.wSpell;
	const double sightVal = (!p.seen ? 500.0 : (p.zone ? 350.0 : 120.0)) * w.wExplore;
	const double ownBonus = (p.renewal == Renewal::Owned && p.owner != Owner::Us) ? 900.0 * w.wMap : 0.0;
	const double rivalBonus = (p.owner == Owner::Other) ? 1600.0 * w.wMap : 0.0;
	return onceVal + dailyVal + growthVal + armyVal + learnVal + sightVal + ownBonus + rivalBonus;
}

double buildingNpv(const TownSpec & town, const BuildingSpec & b, const HtnProfileWeights & w)
{
	const double cost = std::max(1.0, static_cast<double>(goldValue(b.cost)));
	const double daily = static_cast<double>(goldValue(b.daily)) * 20.0 * w.wEconomy;
	const double dwelling = (b.growth > 0 && b.level >= 0)
		? static_cast<double>(b.growth) * (120.0 + 90.0 * static_cast<double>(b.level)) * w.wGrowth
		: 0.0;
	const double fort = b.fort > 0 ? 3500.0 * static_cast<double>(b.fort) * (0.6 * w.wGrowth + 0.4 * w.wArmy) : 0.0;
	const double spell = b.guild > 0 ? 1800.0 * static_cast<double>(b.guild) * w.wSpell : 0.0;
	double unlockBonus = 0.0;
	for(const BuildingSpec & other : town.buildings)
	{
		if(other.built)
			continue;
		if(std::find(other.needs.begin(), other.needs.end(), b.id) != other.needs.end())
		{
			unlockBonus += static_cast<double>(goldValue(other.daily)) * 8.0 * w.wEconomy;
			if(other.growth > 0 && other.level >= 0)
				unlockBonus += static_cast<double>(other.growth) * 40.0 * w.wGrowth;
		}
	}
	return (daily + dwelling + fort + spell + unlockBonus) / cost;
}

struct TaskState
{
	const Start & start;
	const Atlas & atlas;
	const Meeting & odds;
	const HtnOptions & options;
	const std::set<ObjectId> & haltedToday;
	const std::set<Tile> & visitedToday;
	const std::set<std::pair<ObjectId, int>> & failedBuildsToday;
	const std::set<std::pair<ObjectId, Tile>> & blockedTargets;
	std::chrono::steady_clock::time_point deadline;
	HtnDiagnostics & diag;

	Resources purse;
	std::vector<Order> orders;
	std::vector<size_t> watermarks;
	std::set<size_t> heroAssigned;
	std::set<Node> claimedNodes;
	std::set<int> builtSeats;

	bool expired() const
	{
		return std::chrono::steady_clock::now() >= deadline
			|| diag.expandedNodes >= options.maxNodes;
	}

	bool isBlocked(ObjectId heroId, const Tile &, const Tile & targetTile) const
	{
		return blockedTargets.count({heroId, targetTile}) > 0;
	}

	void pushFrame()
	{
		watermarks.push_back(orders.size());
	}

	void popCommit()
	{
		if(!watermarks.empty())
			watermarks.pop_back();
	}

	void popRollback()
	{
		if(watermarks.empty())
			return;
		const size_t wm = watermarks.back();
		watermarks.pop_back();
		if(orders.size() > wm)
			orders.resize(wm);
		++diag.backtracks;
	}
};

struct ScoredTarget
{
	Node node = NoNode;
	Tile tile;
	double score = 0.0;
	bool isRival = false;
};

std::vector<ScoredTarget> scoreHeroTargets(TaskState & st, size_t heroIdx, const HeroHtnProfile & prof, bool rivalOnly, bool exploreOnly)
{
	std::vector<ScoredTarget> out;
	if(heroIdx >= st.start.heroes.size())
		return out;
	const HeroSpec & hero = st.start.heroes[heroIdx];
	if(st.haltedToday.count(hero.id) > 0)
		return out;

	const Node origin = st.atlas.campNode(static_cast<int>(heroIdx));
	if(origin == NoNode)
		return out;
	const double dailyMp = std::max(500.0, static_cast<double>(hero.daily));
	const int64_t heroPower = static_cast<int64_t>(heroForceOf(hero));

	for(size_t pi = 0; pi < st.start.places.size(); ++pi)
	{
		const PlaceSpec & p = st.start.places[pi];
		if(p.spent)
			continue;
		if(p.owner == Owner::Us && p.renewal == Renewal::Owned)
			continue;
		if(st.visitedToday.count(p.tile) > 0)
			continue;
		if(st.isBlocked(hero.id, hero.tile, p.tile))
			continue;
		const bool isRival = (p.owner == Owner::Other);
		if(rivalOnly && !isRival)
			continue;
		const bool isExplore = (!p.seen) || p.zone || (p.guard == 0 && goldValue(p.gift.once) == 0 && goldValue(p.gift.daily) == 0 && giftWaiting(p) == 0);
		if(exploreOnly && !isExplore)
			continue;

		const Node n = st.atlas.placeNode(static_cast<int>(pi));
		if(n == NoNode || n == origin || st.claimedNodes.count(n) > 0)
			continue;

		const Way * w = st.atlas.way(origin, n);
		const int distCost = w ? w->cost : st.atlas.far(origin, n);
		if(distCost < 0)
			continue;
		const Node hop = w ? n : st.atlas.next(origin, n);
		if(hop == NoNode || hop == origin)
			continue;

		double winChance = 1.0;
		if(p.guard > 0)
		{
			winChance = st.odds.chance(heroPower, p.guard);
			const double required = isRival ? st.options.strikeBar : st.options.caution;
			if(winChance < required)
				continue;
		}

		const double days = std::max(0.25, static_cast<double>(distCost) / dailyMp);
		double val = placeValue(p, prof.effective);
		if(p.guard > 0)
		{
			val *= winChance;
			val -= (1.0 - winChance) * static_cast<double>(heroPower) * 0.45 * prof.effective.wSafety;
		}
		else
		{
			val += 300.0 * prof.effective.wSafety;
		}

		const double timeDiscount = std::pow(1.0 + 0.18 * prof.effective.wTempo, days);
		const double score = val / timeDiscount;
		if(score > 0.0)
			out.push_back(ScoredTarget{hop, p.tile, score, isRival});
	}

	std::sort(out.begin(), out.end(), [](const ScoredTarget & a, const ScoredTarget & b)
	{
		return a.score > b.score;
	});
	return out;
}

bool decomposeStabilizeEconomy(TaskState & st)
{
	if(st.expired())
		return false;
	++st.diag.expandedNodes;
	st.pushFrame();

	bool acted = false;
	for(size_t seatIdx = 0; seatIdx < st.start.towns.size(); ++seatIdx)
	{
		const TownSpec & town = st.start.towns[seatIdx];
		if(!town.held)
			continue;
		const int seat = static_cast<int>(seatIdx);

		if(!town.builtToday && st.builtSeats.count(seat) == 0)
		{
			int bestVecIdx = -1;
			double bestScore = 0.0;
			for(size_t bi = 0; bi < town.buildings.size(); ++bi)
			{
				const BuildingSpec & b = town.buildings[bi];
				if(b.built)
					continue;
				if(st.failedBuildsToday.count({town.id, b.id}) > 0)
					continue;
				if(!prerequisitesMet(town, b))
					continue;
				if(!st.purse.covers(b.cost))
					continue;
				const double npv = buildingNpv(town, b, st.options.weights);
				if(npv > bestScore)
				{
					bestScore = npv;
					bestVecIdx = static_cast<int>(bi);
				}
			}
			if(bestVecIdx >= 0)
			{
				st.orders.emplace_back(Raise{seat, bestVecIdx});
				st.purse -= town.buildings[static_cast<size_t>(bestVecIdx)].cost;
				st.builtSeats.insert(seat);
				acted = true;
			}
		}

		int64_t goldReserve = 0;
		for(const BuildingSpec & b : town.buildings)
		{
			if(b.built || !prerequisitesMet(town, b))
				continue;
			const int64_t gDaily = goldValue(b.daily);
			if(gDaily > 0 && b.cost[Res::Gold] > st.purse[Res::Gold])
				goldReserve = std::max(goldReserve, b.cost[Res::Gold]);
		}

		for(size_t lvl = 0; lvl < town.waiting.size(); ++lvl)
		{
			const int avail = town.waiting[lvl];
			if(avail <= 0)
				continue;
			Resources unitCost;
			bool found = false;
			for(const BuildingSpec & b : town.buildings)
			{
				if(b.built && b.level == static_cast<int>(lvl))
				{
					unitCost = b.unitCost;
					found = true;
				}
			}
			if(!found)
				continue;
			Resources spendable = st.purse;
			spendable[Res::Gold] = std::max<int64_t>(0, spendable[Res::Gold] - goldReserve);
			const int canBuy = maxAffordableCount(spendable, unitCost, avail);
			if(canBuy <= 0)
				continue;
			Resources total;
			for(int i = 0; i < ResCount; ++i)
				total.amount[i] = unitCost.amount[i] * canBuy;
			st.orders.emplace_back(Levy{seat, static_cast<int>(lvl), canBuy});
			st.purse -= total;
			acted = true;
		}

		Resources hirePurse = st.purse;
		hirePurse[Res::Gold] = std::max<int64_t>(0, hirePurse[Res::Gold] - goldReserve);
		if(!town.tavernEmpty
			&& static_cast<int>(st.start.heroes.size()) < st.options.maxHeroes
			&& hirePurse.covers(st.start.rules.hireCost))
		{
			st.orders.emplace_back(Call{seat});
			st.purse -= st.start.rules.hireCost;
			acted = true;
		}
	}

	if(acted)
	{
		st.diag.chosenTasks.push_back(HtnTaskKind::StabilizeEconomy);
		st.popCommit();
		return true;
	}
	st.popRollback();
	return false;
}

bool decomposeEmpowerLeadHero(TaskState & st, int leadIdx)
{
	if(leadIdx < 0 || static_cast<size_t>(leadIdx) >= st.start.heroes.size() || st.expired())
		return false;
	++st.diag.expandedNodes;
	st.pushFrame();

	const HeroSpec & lead = st.start.heroes[static_cast<size_t>(leadIdx)];
	bool acted = false;
	if(!lead.book && st.start.rules.bookCost > 0 && st.purse[Res::Gold] >= st.start.rules.bookCost)
	{
		for(size_t seatIdx = 0; seatIdx < st.start.towns.size(); ++seatIdx)
		{
			const TownSpec & town = st.start.towns[seatIdx];
			if(!town.held)
				continue;
			bool hasMage = town.guild > 0;
			for(const BuildingSpec & b : town.buildings)
			{
				if(b.built && b.guild > 0)
					hasMage = true;
			}
			if(hasMage && lead.tile == town.tile)
			{
				st.orders.emplace_back(Study{leadIdx, static_cast<int>(seatIdx)});
				st.purse[Res::Gold] -= st.start.rules.bookCost;
				acted = true;
				break;
			}
		}
	}

	if(acted)
	{
		st.diag.chosenTasks.push_back(HtnTaskKind::EmpowerLeadHero);
		st.popCommit();
		return true;
	}
	st.popRollback();
	return false;
}

bool decomposeWinOrBreakRival(TaskState & st, int leadIdx)
{
	if(leadIdx < 0 || static_cast<size_t>(leadIdx) >= st.start.heroes.size() || st.expired())
		return false;
	if(st.heroAssigned.count(static_cast<size_t>(leadIdx)) > 0)
		return false;
	++st.diag.expandedNodes;
	st.pushFrame();

	const HeroHtnProfile prof = buildHeroHtnProfile(st.start.heroes[static_cast<size_t>(leadIdx)], st.options.weights);
	const auto targets = scoreHeroTargets(st, static_cast<size_t>(leadIdx), prof, true, false);
	if(!targets.empty())
	{
		st.orders.emplace_back(Leg{leadIdx, targets.front().node, false});
		st.claimedNodes.insert(targets.front().node);
		st.heroAssigned.insert(static_cast<size_t>(leadIdx));
		st.diag.chosenTasks.push_back(HtnTaskKind::WinOrBreakRival);
		st.popCommit();
		return true;
	}
	st.popRollback();
	return false;
}

bool decomposeExpandAndHarvest(TaskState & st, int leadIdx)
{
	if(st.expired())
		return false;
	++st.diag.expandedNodes;
	st.pushFrame();

	bool acted = false;
	const Node leadNode = leadIdx >= 0 ? st.atlas.campNode(leadIdx) : NoNode;
	for(size_t hIdx = 0; hIdx < st.start.heroes.size(); ++hIdx)
	{
		if(st.expired())
		{
			st.diag.deadlineHit = true;
			break;
		}
		if(st.heroAssigned.count(hIdx) > 0)
			continue;
		const HeroSpec & hero = st.start.heroes[hIdx];
		const HeroHtnProfile prof = buildHeroHtnProfile(hero, st.options.weights);
		const auto targets = scoreHeroTargets(st, hIdx, prof, false, false);
		if(static_cast<int>(hIdx) != leadIdx && leadIdx >= 0 && leadNode != NoNode)
		{
			const int64_t transferable = hero.army.total() - hero.army.weakest().strength;
			const Node origin = st.atlas.campNode(static_cast<int>(hIdx));
			if(transferable > 0 && origin != NoNode && !st.isBlocked(hero.id, hero.tile, st.start.heroes[static_cast<size_t>(leadIdx)].tile))
			{
				const int distToLead = st.atlas.far(origin, leadNode);
				if(distToLead >= 0)
				{
					const double dailyMp = std::max(500.0, static_cast<double>(hero.daily));
					const double carryDays = std::max(0.25, static_cast<double>(distToLead) / dailyMp);
					const double carryScore = (static_cast<double>(transferable) * 1.2 * prof.effective.wArmy)
						/ std::pow(1.0 + 0.18 * prof.effective.wTempo, carryDays);
					const double harvestScore = targets.empty() ? 0.0 : targets.front().score;
					if(carryScore > harvestScore)
						continue;
				}
			}
		}
		if(!targets.empty())
		{
			st.orders.emplace_back(Leg{static_cast<int>(hIdx), targets.front().node, false});
			st.claimedNodes.insert(targets.front().node);
			st.heroAssigned.insert(hIdx);
			acted = true;
		}
	}

	if(acted)
	{
		st.diag.chosenTasks.push_back(HtnTaskKind::ExpandAndHarvest);
		st.popCommit();
		return true;
	}
	st.popRollback();
	return false;
}

bool decomposeConsolidateFleet(TaskState & st, int leadIdx)
{
	if(leadIdx < 0 || static_cast<size_t>(leadIdx) >= st.start.heroes.size() || st.expired())
		return false;
	++st.diag.expandedNodes;
	st.pushFrame();

	bool acted = false;
	const HeroSpec & lead = st.start.heroes[static_cast<size_t>(leadIdx)];
	for(size_t hIdx = 0; hIdx < st.start.heroes.size(); ++hIdx)
	{
		if(static_cast<int>(hIdx) == leadIdx || st.heroAssigned.count(hIdx) > 0)
			continue;
		const HeroSpec & h = st.start.heroes[hIdx];
		if(st.haltedToday.count(h.id) > 0)
			continue;
		const int64_t transferable = h.army.total() - h.army.weakest().strength;
		if(transferable > 0 && !st.isBlocked(h.id, h.tile, lead.tile))
		{
			st.orders.emplace_back(Carry{static_cast<int>(hIdx), leadIdx});
			st.heroAssigned.insert(hIdx);
			acted = true;
			continue;
		}

		for(size_t seatIdx = 0; seatIdx < st.start.towns.size(); ++seatIdx)
		{
			const TownSpec & town = st.start.towns[seatIdx];
			if(!town.held || town.waiting.empty())
				continue;
			int waitingSum = 0;
			for(int c : town.waiting)
				waitingSum += c;
			if(waitingSum <= 0)
				continue;
			if(h.tile == town.tile)
			{
				st.orders.emplace_back(Station{static_cast<int>(hIdx), static_cast<int>(seatIdx), true});
				st.heroAssigned.insert(hIdx);
				acted = true;
				break;
			}
			const Node tn = st.atlas.seatNode(static_cast<int>(seatIdx));
			if(tn != NoNode && st.visitedToday.count(town.tile) == 0 && !st.isBlocked(h.id, h.tile, town.tile) && st.claimedNodes.count(tn) == 0)
			{
				st.orders.emplace_back(Leg{static_cast<int>(hIdx), tn, false});
				st.claimedNodes.insert(tn);
				st.heroAssigned.insert(hIdx);
				acted = true;
				break;
			}
		}
	}

	if(acted)
	{
		st.diag.chosenTasks.push_back(HtnTaskKind::ConsolidateFleet);
		st.popCommit();
		return true;
	}
	st.popRollback();
	return false;
}

bool decomposeScoutFrontier(TaskState & st)
{
	if(st.expired())
		return false;
	++st.diag.expandedNodes;
	st.pushFrame();

	bool acted = false;
	for(size_t hIdx = 0; hIdx < st.start.heroes.size(); ++hIdx)
	{
		if(st.expired())
		{
			st.diag.deadlineHit = true;
			break;
		}
		if(st.heroAssigned.count(hIdx) > 0)
			continue;
		const HeroHtnProfile prof = buildHeroHtnProfile(st.start.heroes[hIdx], st.options.weights);
		const auto targets = scoreHeroTargets(st, hIdx, prof, false, true);
		if(!targets.empty())
		{
			st.orders.emplace_back(Leg{static_cast<int>(hIdx), targets.front().node, false});
			st.claimedNodes.insert(targets.front().node);
			st.heroAssigned.insert(hIdx);
			acted = true;
			continue;
		}
		const HeroSpec & hero = st.start.heroes[hIdx];
		if(st.haltedToday.count(hero.id) > 0)
			continue;
		const Node origin = st.atlas.campNode(static_cast<int>(hIdx));
		if(origin == NoNode)
			continue;
		const double dailyMp = std::max(500.0, static_cast<double>(hero.daily));
		Node bestLookout = NoNode;
		double bestScore = 0.0;
		for(Node n = 0; n < st.atlas.size(); ++n)
		{
			if(n == origin || st.claimedNodes.count(n) > 0)
				continue;
			const NodeInfo & info = st.atlas.node(n);
			if(info.kind != NodeKind::Lookout && !info.frontier && info.unseen <= 0)
				continue;
			if(st.visitedToday.count(info.tile) > 0 || st.isBlocked(hero.id, hero.tile, info.tile))
				continue;
			const Way * w = st.atlas.way(origin, n);
			const int distCost = w ? w->cost : st.atlas.far(origin, n);
			if(distCost < 0)
				continue;
			const Node hop = w ? n : st.atlas.next(origin, n);
			if(hop == NoNode || hop == origin || st.claimedNodes.count(hop) > 0)
				continue;
			const double days = std::max(0.25, static_cast<double>(distCost) / dailyMp);
			const double val = (static_cast<double>(std::max(1, info.unseen)) * 120.0 + (info.frontier ? 250.0 : 0.0)) * prof.effective.wExplore;
			const double score = val / std::pow(1.0 + 0.18 * prof.effective.wTempo, days);
			if(score > bestScore)
			{
				bestScore = score;
				bestLookout = hop;
			}
		}
		if(bestLookout != NoNode)
		{
			st.orders.emplace_back(Leg{static_cast<int>(hIdx), bestLookout, false});
			st.claimedNodes.insert(bestLookout);
			st.heroAssigned.insert(hIdx);
			acted = true;
		}
	}

	if(acted)
	{
		st.diag.chosenTasks.push_back(HtnTaskKind::ScoutFrontier);
		st.popCommit();
		return true;
	}
	st.popRollback();
	return false;
}

bool decomposeTask(TaskState & st, HtnTaskKind task, int leadIdx, int depth)
{
	if(depth > st.options.maxDepth || st.expired())
	{
		if(st.expired())
			st.diag.deadlineHit = true;
		return false;
	}

	switch(task)
	{
	case HtnTaskKind::StabilizeEconomy:
		return decomposeStabilizeEconomy(st);
	case HtnTaskKind::EmpowerLeadHero:
		return decomposeEmpowerLeadHero(st, leadIdx);
	case HtnTaskKind::WinOrBreakRival:
		return decomposeWinOrBreakRival(st, leadIdx);
	case HtnTaskKind::ExpandAndHarvest:
		return decomposeExpandAndHarvest(st, leadIdx);
	case HtnTaskKind::ConsolidateFleet:
		return decomposeConsolidateFleet(st, leadIdx);
	case HtnTaskKind::ScoutFrontier:
		return decomposeScoutFrontier(st);
	}
	return false;
}

}

std::string HtnDiagnostics::signature() const
{
	std::ostringstream oss;
	for(HtnTaskKind t : chosenTasks)
		oss << static_cast<int>(t) << ",";
	oss << "|";
	for(const Order & o : lastOrders)
	{
		if(const auto * leg = std::get_if<Leg>(&o))
			oss << "L" << leg->captain << ":" << leg->to << ";";
		else if(const auto * raise = std::get_if<Raise>(&o))
			oss << "R" << raise->seat << ":" << raise->building << ";";
		else if(const auto * levy = std::get_if<Levy>(&o))
			oss << "V" << levy->seat << ":" << levy->level << ":" << levy->count << ";";
		else if(const auto * carry = std::get_if<Carry>(&o))
			oss << "C" << carry->captain << ":" << carry->with << ";";
		else if(const auto * call = std::get_if<Call>(&o))
			oss << "K" << call->seat << ";";
		else if(const auto * stn = std::get_if<Station>(&o))
			oss << "S" << stn->captain << ":" << stn->seat << ";";
		else if(const auto * stdy = std::get_if<Study>(&o))
			oss << "T" << stdy->captain << ":" << stdy->seat << ";";
	}
	return oss.str();
}

HtnPlanner::HtnPlanner(Scout scout, std::shared_ptr<Meeting> odds, HtnOptions options)
	: scout_(std::move(scout))
	, odds_(std::move(odds))
	, options_(std::move(options))
{
}

std::vector<Order> HtnPlanner::planDayWithAtlas(const Start & start, const Atlas & atlas)
{
	const auto t0 = std::chrono::steady_clock::now();
	diagnostics_ = {};

	if(start.day != lastDay_)
	{
		haltedToday_.clear();
		visitedToday_.clear();
		failedBuildsToday_.clear();
		lastDay_ = start.day;
	}

	for(const HeroSpec & h : start.heroes)
	{
		const int64_t armyNow = h.army.total();
		auto it = lastHeroArmy_.find(h.id);
		if(it != lastHeroArmy_.end() && armyNow > it->second)
		{
			for(auto bt = blockedTargets_.begin(); bt != blockedTargets_.end(); )
			{
				if(bt->first == h.id)
					bt = blockedTargets_.erase(bt);
				else
					++bt;
			}
		}
		lastHeroArmy_[h.id] = armyNow;
	}

	const int leadIdx = findLeadHero(start);
	const auto deadline = t0 + std::chrono::milliseconds(std::max(10, options_.turnBudgetMs));

	TaskState st{
		start,
		atlas,
		*odds_,
		options_,
		haltedToday_,
		visitedToday_,
		failedBuildsToday_,
		blockedTargets_,
		deadline,
		diagnostics_,
		start.purse,
		{},
		{},
		{},
		{},
		{}
	};

	const std::vector<HtnTaskKind> rootPlan = {
		HtnTaskKind::StabilizeEconomy,
		HtnTaskKind::EmpowerLeadHero,
		HtnTaskKind::WinOrBreakRival,
		HtnTaskKind::ExpandAndHarvest,
		HtnTaskKind::ConsolidateFleet,
		HtnTaskKind::ScoutFrontier
	};

	for(HtnTaskKind task : rootPlan)
	{
		if(st.expired())
		{
			diagnostics_.deadlineHit = true;
			break;
		}
		(void)decomposeTask(st, task, leadIdx, 1);
	}

	diagnostics_.lastOrders = st.orders;
	const auto t1 = std::chrono::steady_clock::now();
	diagnostics_.evalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
	return st.orders;
}

TurnReport HtnPlanner::takeTurn(Game & game)
{
	TurnReport total;
	for(int round = 0; round < std::max(1, options_.rounds); ++round)
	{
		const Start st = scout_();
		const Atlas atlas(st);
		const auto orders = planDayWithAtlas(st, atlas);
		if(orders.empty())
			break;

		const int leadIdx = std::max(0, findLeadHero(st));
		Herald herald(atlas, game, *odds_, options_.caution, options_.strikeBar, leadIdx, false, leadIdx, true);
		const TurnReport stepReport = herald.carryOut(orders);
		total.events.insert(total.events.end(), stepReport.events.begin(), stepReport.events.end());
		total.rounds += 1;
		total.roundEnds.push_back(total.events.size());

		int arrivedCount = 0;
		int blockedCount = 0;
		for(const Event & ev : stepReport.events)
		{
			if(const auto * stp = std::get_if<Step>(&ev))
			{
				if(stp->result == MoveResult::Stuck)
				{
					if(blockedTargets_.insert({stp->aim.hero, stp->aim.tile}).second)
						++blockedCount;
				}
				else if(stp->result == MoveResult::Halted)
				{
					if(haltedToday_.insert(stp->aim.hero).second)
						++blockedCount;
				}
				else if(stp->result == MoveResult::Arrived)
				{
					visitedToday_.insert(stp->aim.tile);
					++arrivedCount;
				}
			}
			else if(const auto * sp = std::get_if<Spent>(&ev))
			{
				if(const auto * b = std::get_if<Build>(&sp->purchase); b && sp->done == 0)
				{
					if(failedBuildsToday_.insert({b->town, b->building}).second)
						++blockedCount;
				}
			}
		}

		if(!herald.sawMore() && arrivedCount == 0 && blockedCount == 0)
			break;
	}
	return total;
}

}
