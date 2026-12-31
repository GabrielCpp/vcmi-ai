#include "vanguard/mcts/mcts.h"

#include "vanguard/bridge/herald.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <sstream>

namespace vanguard::sim
{
namespace
{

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

double effectiveHeroMp(const HeroSpec & h, const MctsProfileWeights & w)
{
	double mult = 1.0 + 0.04 * (w.logisticsWeight - 1.0) * (h.daily > 1500 ? 1.0 : 0.2);
	if(h.artifacts > 0)
		mult += 0.03 * w.artifactWeight * static_cast<double>(std::min(h.artifacts, 8));
	return std::max(500.0, static_cast<double>(h.daily) * std::max(0.5, mult));
}

double buildingNpv(const TownSpec & town, const BuildingSpec & b, const MctsOptions & opts)
{
	const double r = std::max(0.01, opts.discountRate);
	const double horizon = static_cast<double>(std::max(1, opts.rolloutDepth) * 4);
	const double annuity = (1.0 - std::pow(1.0 + r, -horizon)) / r;
	const double daily = static_cast<double>(goldValue(b.daily)) * annuity * opts.weights.economyWeight;
	const double dwelling = (b.growth > 0 && b.level >= 0)
		? static_cast<double>(b.growth) * (140.0 + 100.0 * static_cast<double>(b.level)) * opts.weights.warWeight
		: 0.0;
	const double fort = b.fort > 0 ? 1800.0 * static_cast<double>(b.fort) * opts.weights.warWeight : 0.0;
	const double guild = b.guild > 0 ? 1500.0 * static_cast<double>(b.guild) * (0.5 + 0.5 * opts.weights.earthMagicWeight) : 0.0;
	double unlock = 0.0;
	for(const BuildingSpec & other : town.buildings)
	{
		if(other.built)
			continue;
		if(std::find(other.needs.begin(), other.needs.end(), b.id) != other.needs.end())
		{
			unlock += static_cast<double>(goldValue(other.daily)) * 0.55 * annuity * opts.weights.economyWeight;
			if(other.growth > 0 && other.level >= 0)
				unlock += static_cast<double>(other.growth) * 45.0 * opts.weights.warWeight;
		}
	}
	return daily + dwelling + fort + guild + unlock;
}

double placeValue(const PlaceSpec & p, const MctsOptions & opts)
{
	const double r = std::max(0.01, opts.discountRate);
	const double annuity = std::min(1.0 / r, static_cast<double>(std::max(1, opts.rolloutDepth) * 3));
	const double once = static_cast<double>(goldValue(p.gift.once)) * opts.weights.economyWeight;
	const double daily = static_cast<double>(goldValue(p.gift.daily)) * annuity * opts.weights.economyWeight;
	const double growth = static_cast<double>(giftWaiting(p)) * 180.0 * opts.weights.warWeight;
	const double army = static_cast<double>(p.gift.army.total()) * 1.2 * opts.weights.warWeight;
	const double learn = static_cast<double>(std::max<int64_t>(0, p.gift.experience)) * 0.45 * (0.7 + 0.3 * opts.weights.earthMagicWeight);
	const double art = p.gift.might > 1.0 ? 1200.0 * (p.gift.might - 1.0) * opts.weights.artifactWeight : 0.0;
	const double own = (p.renewal == Renewal::Owned && p.owner != Owner::Us) ? 950.0 * opts.weights.economyWeight : 0.0;
	const double rival = (p.owner == Owner::Other) ? 2200.0 * opts.weights.warWeight : 0.0;
	const double fog = (!p.seen ? 550.0 : (p.zone ? 350.0 : 120.0)) * opts.weights.revealWeight;
	const double necro = (p.guard > 0) ? 0.05 * static_cast<double>(p.guard) * opts.weights.necromancyWeight : 0.0;
	return once + daily + growth + army + learn + art + own + rival + fog + necro;
}

enum class MacroKind
{
	Build,
	Levy,
	Call,
	Study,
	MovePlace,
	MoveLookout,
	Station,
	Carry
};

struct MacroAction
{
	MacroKind kind = MacroKind::MovePlace;
	int heroIdx = -1;
	int targetHero = -1;
	int seatIdx = -1;
	int arg = -1;
	int count = 0;
	Node node = NoNode;
	Node hop = NoNode;
	Tile tile;
	int64_t guard = 0;
	bool isRival = false;
	double days = 0.0;
	double winChance = 1.0;
	double immediateValue = 0.0;
	double prior = 0.0;
	Resources cost;
	int visits = 0;
	int avail = 0;
	double valueSum = 0.0;
};

struct SimState
{
	Resources purse;
	int64_t dailyIncome = 0;
	int64_t armyPower = 0;
	double exploredBonus = 0.0;
	int dayOffset = 0;
	std::vector<int> builtTownMask;
	std::vector<double> heroDaysLeft;
	std::vector<Tile> heroTiles;
	std::set<int> usedActions;
};

struct TreeNode
{
	int parent = -1;
	int parentAction = -1;
	int visits = 0;
	std::vector<MacroAction> actions;
	std::vector<int> children;
};

double evalState(const SimState & st, const MctsOptions & opts)
{
	const double r = std::max(0.01, opts.discountRate);
	const double disc = std::pow(1.0 + r, -static_cast<double>(st.dayOffset));
	const double goldPart = static_cast<double>(goldValue(st.purse)) * 0.65 * opts.weights.economyWeight;
	const double incPart = static_cast<double>(st.dailyIncome) * 14.0 * opts.weights.economyWeight;
	const double armyPart = static_cast<double>(st.armyPower) * 1.15 * opts.weights.warWeight;
	const double revPart = st.exploredBonus * opts.weights.revealWeight;
	return disc * (goldPart + incPart + armyPart + revPart);
}

void applyMacro(SimState & st, const MacroAction & a, const MctsOptions & opts)
{
	for(int r = 0; r < ResCount; ++r)
		st.purse.amount[r] = std::max<int64_t>(0, st.purse.amount[r] - a.cost.amount[r]);

	switch(a.kind)
	{
	case MacroKind::Build:
		if(a.seatIdx >= 0 && a.seatIdx < static_cast<int>(st.builtTownMask.size()))
			st.builtTownMask[static_cast<size_t>(a.seatIdx)] = 1;
		st.dailyIncome += static_cast<int64_t>(a.immediateValue / 25.0);
		st.armyPower += static_cast<int64_t>(a.immediateValue * 0.25);
		break;
	case MacroKind::Levy:
		st.armyPower += static_cast<int64_t>(a.immediateValue * 0.9);
		break;
	case MacroKind::Call:
		st.exploredBonus += 1400.0;
		break;
	case MacroKind::Study:
		st.armyPower += static_cast<int64_t>(a.immediateValue * 0.4);
		break;
	case MacroKind::MovePlace:
		if(a.heroIdx >= 0 && a.heroIdx < static_cast<int>(st.heroDaysLeft.size()))
		{
			st.heroDaysLeft[static_cast<size_t>(a.heroIdx)] -= a.days;
			st.heroTiles[static_cast<size_t>(a.heroIdx)] = a.tile;
		}
		if(a.guard > 0)
		{
			const double surv = std::clamp(a.winChance, 0.0, 1.0);
			st.armyPower = static_cast<int64_t>(static_cast<double>(st.armyPower) * (0.85 + 0.15 * surv));
			st.purse[Res::Gold] += static_cast<int64_t>(a.immediateValue * surv * 0.35);
			st.exploredBonus += 350.0 * opts.weights.revealWeight;
		}
		else
		{
			st.purse[Res::Gold] += static_cast<int64_t>(a.immediateValue * 0.55);
			st.exploredBonus += 250.0 * opts.weights.revealWeight;
		}
		break;
	case MacroKind::MoveLookout:
		if(a.heroIdx >= 0 && a.heroIdx < static_cast<int>(st.heroDaysLeft.size()))
		{
			st.heroDaysLeft[static_cast<size_t>(a.heroIdx)] -= a.days;
			st.heroTiles[static_cast<size_t>(a.heroIdx)] = a.tile;
		}
		st.exploredBonus += a.immediateValue;
		break;
	case MacroKind::Station:
		st.armyPower += static_cast<int64_t>(a.immediateValue * 0.65);
		break;
	case MacroKind::Carry:
		st.armyPower += static_cast<int64_t>(a.immediateValue * 0.3);
		break;
	}
}

bool actionLegalInState(const SimState & st, const MacroAction & a, int idx)
{
	if(st.usedActions.count(idx) > 0)
		return false;
	if(!st.purse.covers(a.cost))
		return false;
	if(a.kind == MacroKind::Build && a.seatIdx >= 0 && a.seatIdx < static_cast<int>(st.builtTownMask.size()))
	{
		if(st.builtTownMask[static_cast<size_t>(a.seatIdx)] != 0)
			return false;
	}
	return true;
}

}

std::string MctsDiagnostics::signature() const
{
	std::ostringstream oss;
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

MctsPlanner::MctsPlanner(Scout scout, std::shared_ptr<Meeting> odds, MctsOptions options)
	: scout_(std::move(scout))
	, odds_(std::move(odds))
	, options_(std::move(options))
{
}

std::vector<Order> MctsPlanner::planDayWithAtlas(const Start & start, const Atlas & atlas)
{
	const auto t0 = std::chrono::steady_clock::now();
	const auto deadline = t0 + std::chrono::milliseconds(std::max(10, options_.turnBudgetMs));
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
	std::vector<MacroAction> candidates;

	for(size_t seatIdx = 0; seatIdx < start.towns.size(); ++seatIdx)
	{
		const TownSpec & town = start.towns[seatIdx];
		if(!town.held)
			continue;
		const int seat = static_cast<int>(seatIdx);

		int64_t reserveIncomeGold = 0;
		if(!town.builtToday)
		{
			double bestSaveNpv = 0.0;
			for(size_t bi = 0; bi < town.buildings.size(); ++bi)
			{
				const BuildingSpec & b = town.buildings[bi];
				if(b.built || !prerequisitesMet(town, b))
					continue;
				if(failedBuildsToday_.count({town.id, b.id}) > 0)
					continue;
				const double val = buildingNpv(town, b, options_);
				if(val <= 0.0)
					continue;
				if(!start.purse.covers(b.cost))
				{
					if(goldValue(b.daily) > 0 && val > bestSaveNpv)
					{
						bestSaveNpv = val;
						reserveIncomeGold = std::max(reserveIncomeGold, b.cost[Res::Gold]);
					}
					continue;
				}
				MacroAction act;
				act.kind = MacroKind::Build;
				act.seatIdx = seat;
				act.arg = static_cast<int>(bi);
				act.cost = b.cost;
				act.immediateValue = val;
				act.prior = val / std::max(500.0, static_cast<double>(goldValue(b.cost)));
				candidates.push_back(act);
			}
		}

		const int64_t garrisonWaiting = town.garrison.total();
		bool heroAtTown = false;
		for(const HeroSpec & h : start.heroes)
		{
			if(h.tile == town.tile)
			{
				heroAtTown = true;
				break;
			}
		}
		const int64_t levyGoldCap = std::max<int64_t>(0, start.purse[Res::Gold] - reserveIncomeGold);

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
			int maxBuy = avail;
			for(int r = 0; r < ResCount; ++r)
			{
				const int64_t availRes = (r == static_cast<int>(Res::Gold)) ? levyGoldCap : start.purse.amount[r];
				if(unitCost.amount[r] > 0)
					maxBuy = std::min(maxBuy, static_cast<int>(std::max<int64_t>(0, availRes) / unitCost.amount[r]));
			}
			if(maxBuy <= 0)
				continue;
			Resources totalCost;
			for(int r = 0; r < ResCount; ++r)
				totalCost.amount[r] = unitCost.amount[r] * maxBuy;
			const double goldC = std::max(1.0, static_cast<double>(goldValue(totalCost)));
			const double garrisonPenalty = (heroAtTown || garrisonWaiting <= 0)
				? 1.0
				: 1.0 / (1.0 + static_cast<double>(garrisonWaiting) / 2500.0);
			MacroAction act;
			act.kind = MacroKind::Levy;
			act.seatIdx = seat;
			act.arg = static_cast<int>(lvl);
			act.count = maxBuy;
			act.cost = totalCost;
			act.immediateValue = goldC * 1.15 * options_.weights.warWeight * garrisonPenalty;
			act.prior = 1.15 * garrisonPenalty * options_.weights.warWeight;
			candidates.push_back(act);
		}

		if(!town.tavernEmpty && static_cast<int>(start.heroes.size()) < options_.maxHeroes && start.purse.covers(start.rules.hireCost))
		{
			MacroAction act;
			act.kind = MacroKind::Call;
			act.seatIdx = seat;
			act.cost = start.rules.hireCost;
			act.immediateValue = 3200.0 * (0.6 + 0.4 * options_.weights.logisticsWeight);
			act.prior = 2.0 * options_.weights.logisticsWeight;
			candidates.push_back(act);
		}

		if(leadIdx >= 0 && !start.heroes[static_cast<size_t>(leadIdx)].book
			&& start.heroes[static_cast<size_t>(leadIdx)].tile == town.tile
			&& start.rules.bookCost > 0 && start.purse[Res::Gold] >= start.rules.bookCost)
		{
			bool hasGuild = town.guild > 0;
			for(const BuildingSpec & b : town.buildings)
			{
				if(b.built && b.guild > 0)
					hasGuild = true;
			}
			if(hasGuild)
			{
				MacroAction act;
				act.kind = MacroKind::Study;
				act.seatIdx = seat;
				act.heroIdx = leadIdx;
				act.cost[Res::Gold] = start.rules.bookCost;
				act.immediateValue = 1800.0 * (0.5 + 0.5 * options_.weights.earthMagicWeight);
				act.prior = 1.8 * options_.weights.earthMagicWeight;
				candidates.push_back(act);
			}
		}
	}

	struct RankedPlace
	{
		int specIdx = -1;
		Node node = NoNode;
		double reward = 0.0;
		bool isRival = false;
	};
	std::vector<RankedPlace> places;
	for(size_t pi = 0; pi < start.places.size(); ++pi)
	{
		const PlaceSpec & p = start.places[pi];
		if(p.spent)
			continue;
		if(p.owner == Owner::Us && p.renewal == Renewal::Owned)
			continue;
		if(visitedToday_.count(p.tile) > 0)
			continue;
		const Node n = atlas.placeNode(static_cast<int>(pi));
		if(n == NoNode)
			continue;
		const double reward = placeValue(p, options_);
		if(reward <= 0.0)
			continue;
		places.push_back(RankedPlace{static_cast<int>(pi), n, reward, p.owner == Owner::Other});
	}
	std::sort(places.begin(), places.end(), [](const RankedPlace & a, const RankedPlace & b)
	{
		if(a.isRival != b.isRival)
			return a.isRival;
		return a.reward > b.reward;
	});
	const size_t maxP = static_cast<size_t>(std::max(4, options_.maxTargets));
	if(places.size() > maxP)
		places.resize(maxP);

	struct RankedLookout
	{
		Node node = NoNode;
		Tile tile;
		double reward = 0.0;
	};
	std::vector<RankedLookout> lookouts;
	for(Node n = 0; n < atlas.size(); ++n)
	{
		const NodeInfo & info = atlas.node(n);
		if(info.kind != NodeKind::Lookout && !info.frontier && info.unseen <= 0)
			continue;
		if(visitedToday_.count(info.tile) > 0)
			continue;
		bool blockedAll = !start.heroes.empty();
		for(const HeroSpec & h : start.heroes)
		{
			if(haltedToday_.count(h.id) == 0 && blockedTargets_.count({h.id, info.tile}) == 0)
			{
				blockedAll = false;
				break;
			}
		}
		if(blockedAll)
			continue;
		const double reward = (static_cast<double>(std::max(1, info.unseen)) * 130.0 + (info.frontier ? 300.0 : 0.0))
			* (0.7 + 0.3 * options_.weights.logisticsWeight) * options_.weights.revealWeight;
		lookouts.push_back(RankedLookout{n, info.tile, reward});
	}
	std::sort(lookouts.begin(), lookouts.end(), [](const RankedLookout & a, const RankedLookout & b)
	{
		return a.reward > b.reward;
	});
	const size_t maxL = static_cast<size_t>(std::max(4, options_.maxLookouts));
	if(lookouts.size() > maxL)
		lookouts.resize(maxL);

	for(size_t hIdx = 0; hIdx < start.heroes.size(); ++hIdx)
	{
		const HeroSpec & hero = start.heroes[hIdx];
		if(haltedToday_.count(hero.id) > 0)
			continue;
		const Node origin = atlas.campNode(static_cast<int>(hIdx));
		if(origin == NoNode)
			continue;
		const double mp = effectiveHeroMp(hero, options_.weights);
		const int64_t heroPower = static_cast<int64_t>(heroForceOf(hero));

		for(const RankedPlace & rp : places)
		{
			const PlaceSpec & p = start.places[static_cast<size_t>(rp.specIdx)];
			if(rp.node == origin || blockedTargets_.count({hero.id, p.tile}) > 0)
				continue;
			const Way * direct = atlas.way(origin, rp.node);
			const int distCost = direct ? direct->cost : atlas.far(origin, rp.node);
			if(distCost < 0)
				continue;
			const double days = static_cast<double>(distCost) / mp;
			double winChance = 1.0;
			if(p.guard > 0)
			{
				winChance = odds_->chance(heroPower, p.guard);
				const double minProb = rp.isRival ? options_.strikeBar : options_.caution;
				if(winChance < minProb)
					continue;
			}
			const Node hop = direct ? rp.node : atlas.next(origin, rp.node);
			if(hop == NoNode || hop == origin)
				continue;
			MacroAction act;
			act.kind = MacroKind::MovePlace;
			act.heroIdx = static_cast<int>(hIdx);
			act.arg = rp.specIdx;
			act.node = rp.node;
			act.hop = hop;
			act.tile = p.tile;
			act.guard = p.guard;
			act.isRival = rp.isRival;
			act.days = days;
			act.winChance = winChance;
			act.immediateValue = rp.reward * winChance;
			act.prior = act.immediateValue / (1.0 + days);
			candidates.push_back(act);
		}

		for(const RankedLookout & rl : lookouts)
		{
			if(rl.node == origin || blockedTargets_.count({hero.id, rl.tile}) > 0)
				continue;
			const Way * direct = atlas.way(origin, rl.node);
			const int distCost = direct ? direct->cost : atlas.far(origin, rl.node);
			if(distCost < 0)
				continue;
			const double days = static_cast<double>(distCost) / mp;
			const Node hop = direct ? rl.node : atlas.next(origin, rl.node);
			if(hop == NoNode || hop == origin)
				continue;
			MacroAction act;
			act.kind = MacroKind::MoveLookout;
			act.heroIdx = static_cast<int>(hIdx);
			act.node = rl.node;
			act.hop = hop;
			act.tile = rl.tile;
			act.days = days;
			act.immediateValue = rl.reward;
			act.prior = rl.reward / (1.0 + days);
			candidates.push_back(act);
		}

		for(size_t seatIdx = 0; seatIdx < start.towns.size(); ++seatIdx)
		{
			const TownSpec & town = start.towns[seatIdx];
			if(!town.held)
				continue;
			const int64_t gar = town.garrison.total();
			if(gar <= 0)
				continue;
			const Node seatNode = atlas.seatNode(static_cast<int>(seatIdx));
			if(seatNode == NoNode)
				continue;
			const Way * direct = (origin == seatNode) ? nullptr : atlas.way(origin, seatNode);
			const int distCost = (origin == seatNode) ? 0 : (direct ? direct->cost : atlas.far(origin, seatNode));
			if(distCost < 0)
				continue;
			const double days = static_cast<double>(distCost) / mp;
			const Node hop = (origin == seatNode) ? seatNode : (direct ? seatNode : atlas.next(origin, seatNode));
			MacroAction act;
			act.kind = MacroKind::Station;
			act.heroIdx = static_cast<int>(hIdx);
			act.seatIdx = static_cast<int>(seatIdx);
			act.node = seatNode;
			act.hop = hop;
			act.tile = town.tile;
			act.days = days;
			act.immediateValue = static_cast<double>(gar) * 1.15;
			act.prior = act.immediateValue / (1.0 + days);
			candidates.push_back(act);
		}

		if(leadIdx >= 0 && static_cast<int>(hIdx) != leadIdx)
		{
			const int64_t transferable = hero.army.total() - hero.army.weakest().strength;
			const Node leadNode = atlas.campNode(leadIdx);
			if(transferable > 0 && leadNode != NoNode && leadNode != origin)
			{
				const Way * direct = atlas.way(origin, leadNode);
				const int distCost = direct ? direct->cost : atlas.far(origin, leadNode);
				if(distCost >= 0)
				{
					const double days = static_cast<double>(distCost) / mp;
					const Node hop = direct ? leadNode : atlas.next(origin, leadNode);
					MacroAction act;
					act.kind = MacroKind::Carry;
					act.heroIdx = static_cast<int>(hIdx);
					act.targetHero = leadIdx;
					act.node = leadNode;
					act.hop = hop;
					act.tile = start.heroes[static_cast<size_t>(leadIdx)].tile;
					act.days = days;
					act.immediateValue = static_cast<double>(transferable) * 1.15;
					act.prior = act.immediateValue / (1.0 + days);
					candidates.push_back(act);
				}
			}
		}
	}

	if(candidates.empty())
	{
		if(!blockedTargets_.empty())
			blockedTargets_.clear();
		const auto t1 = std::chrono::steady_clock::now();
		diagnostics_.evalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
		return {};
	}

	std::sort(candidates.begin(), candidates.end(), [](const MacroAction & a, const MacroAction & b)
	{
		return a.prior > b.prior;
	});
	double maxPrior = 1e-6;
	for(const MacroAction & c : candidates)
		maxPrior = std::max(maxPrior, c.prior);
	for(MacroAction & c : candidates)
		c.prior = std::max(0.01, c.prior / maxPrior);

	diagnostics_.candidateActions = static_cast<int>(candidates.size());

	SimState rootState;
	rootState.purse = start.purse;
	for(const TownSpec & t : start.towns)
	{
		if(!t.held)
			continue;
		for(const BuildingSpec & b : t.buildings)
		{
			if(b.built)
				rootState.dailyIncome += goldValue(b.daily);
		}
	}
	rootState.builtTownMask.assign(start.towns.size(), 0);
	for(size_t i = 0; i < start.towns.size(); ++i)
		rootState.builtTownMask[i] = start.towns[i].builtToday ? 1 : 0;
	for(const HeroSpec & h : start.heroes)
	{
		rootState.armyPower += h.army.total();
		rootState.heroDaysLeft.push_back(1.0);
		rootState.heroTiles.push_back(h.tile);
	}

	TreeNode root;
	root.actions = candidates;
	root.children.assign(candidates.size(), -1);
	std::vector<TreeNode> tree;
	tree.push_back(std::move(root));

	std::mt19937_64 rng(options_.seed ^ static_cast<uint64_t>(start.day * 2654435761ULL));
	const int maxIters = std::max(1, options_.maxIterations);
	const int dets = std::max(1, options_.determinizations);
	std::normal_distribution<double> beliefNoise(1.0, 0.08);

	for(int iter = 0; iter < maxIters; ++iter)
	{
		if((iter & 15) == 0 && std::chrono::steady_clock::now() >= deadline)
		{
			diagnostics_.deadlineHit = true;
			break;
		}
		++diagnostics_.iterations;

		SimState sim = rootState;
		const double worldFactor = (dets > 1) ? std::clamp(beliefNoise(rng), 0.75, 1.25) : 1.0;

		int cur = 0;
		std::vector<std::pair<int, int>> path;
		for(int depth = 0; depth < std::max(1, options_.rolloutDepth); ++depth)
		{
			TreeNode & node = tree[static_cast<size_t>(cur)];
			node.visits += 1;

			int bestAct = -1;
			double bestUcb = -1e18;
			const int maxAllowed = std::max(1, static_cast<int>(std::ceil(options_.pwCoeff * std::pow(static_cast<double>(std::max(1, node.visits)), options_.pwAlpha))));
			const int limit = std::min(static_cast<int>(node.actions.size()), maxAllowed);

			for(int ai = 0; ai < limit; ++ai)
			{
				MacroAction & act = node.actions[static_cast<size_t>(ai)];
				if(!actionLegalInState(sim, act, ai))
					continue;
				act.avail += 1;
				const double q = (act.visits > 0) ? (act.valueSum / static_cast<double>(act.visits)) : (act.immediateValue * worldFactor);
				const double u = options_.explorationC * act.prior * 1000.0 * std::sqrt(static_cast<double>(std::max(1, act.avail))) / static_cast<double>(1 + act.visits);
				const double score = q + u;
				if(score > bestUcb)
				{
					bestUcb = score;
					bestAct = ai;
				}
			}

			if(bestAct < 0)
				break;

			path.push_back({cur, bestAct});
			const MacroAction chosen = node.actions[static_cast<size_t>(bestAct)];
			applyMacro(sim, chosen, options_);
			sim.usedActions.insert(bestAct);
			sim.dayOffset += 1;

			if(node.children[static_cast<size_t>(bestAct)] == -1)
			{
				TreeNode child;
				child.parent = cur;
				child.parentAction = bestAct;
				child.actions = node.actions;
				child.children.assign(child.actions.size(), -1);
				const int childIdx = static_cast<int>(tree.size());
				tree[static_cast<size_t>(cur)].children[static_cast<size_t>(bestAct)] = childIdx;
				tree.push_back(std::move(child));
				cur = childIdx;
				break;
			}
			cur = node.children[static_cast<size_t>(bestAct)];
		}

		const double leafVal = evalState(sim, options_) * worldFactor;
		for(const auto & [nIdx, aIdx] : path)
		{
			MacroAction & act = tree[static_cast<size_t>(nIdx)].actions[static_cast<size_t>(aIdx)];
			act.visits += 1;
			act.valueSum += leafVal;
		}
	}

	const TreeNode & rt = tree[0];
	std::vector<int> rankedIdx(rt.actions.size());
	for(size_t i = 0; i < rt.actions.size(); ++i)
		rankedIdx[i] = static_cast<int>(i);
	std::sort(rankedIdx.begin(), rankedIdx.end(), [&](int a, int b)
	{
		const MacroAction & ma = rt.actions[static_cast<size_t>(a)];
		const MacroAction & mb = rt.actions[static_cast<size_t>(b)];
		if(ma.visits != mb.visits)
			return ma.visits > mb.visits;
		const double qa = ma.visits > 0 ? ma.valueSum / static_cast<double>(ma.visits) : ma.prior;
		const double qb = mb.visits > 0 ? mb.valueSum / static_cast<double>(mb.visits) : mb.prior;
		return qa > qb;
	});

	for(const MacroAction & act : rt.actions)
	{
		if(act.visits > 0)
			++diagnostics_.rootExpanded;
	}

	std::vector<Order> orders;
	Resources remainingPurse = start.purse;
	std::set<int> builtTowns;
	std::set<int> assignedHeroes;
	std::set<Tile> claimedTiles;
	bool calledHero = false;

	for(int idx : rankedIdx)
	{
		const MacroAction & act = rt.actions[static_cast<size_t>(idx)];
		if(!remainingPurse.covers(act.cost))
			continue;

		switch(act.kind)
		{
		case MacroKind::Build:
			if(builtTowns.count(act.seatIdx) == 0)
			{
				builtTowns.insert(act.seatIdx);
				for(int r = 0; r < ResCount; ++r)
					remainingPurse.amount[r] -= act.cost.amount[r];
				orders.emplace_back(Raise{act.seatIdx, act.arg});
			}
			break;
		case MacroKind::Levy:
			for(int r = 0; r < ResCount; ++r)
				remainingPurse.amount[r] -= act.cost.amount[r];
			orders.emplace_back(Levy{act.seatIdx, act.arg, act.count});
			break;
		case MacroKind::Call:
			if(!calledHero)
			{
				calledHero = true;
				for(int r = 0; r < ResCount; ++r)
					remainingPurse.amount[r] -= act.cost.amount[r];
				orders.emplace_back(Call{act.seatIdx});
			}
			break;
		case MacroKind::Study:
			for(int r = 0; r < ResCount; ++r)
				remainingPurse.amount[r] -= act.cost.amount[r];
			orders.emplace_back(Study{act.heroIdx, act.seatIdx});
			break;
		case MacroKind::MovePlace:
		case MacroKind::MoveLookout:
			if(assignedHeroes.count(act.heroIdx) == 0 && claimedTiles.count(act.tile) == 0)
			{
				assignedHeroes.insert(act.heroIdx);
				claimedTiles.insert(act.tile);
				orders.emplace_back(Leg{act.heroIdx, act.hop, false});
			}
			break;
		case MacroKind::Station:
			if(assignedHeroes.count(act.heroIdx) == 0)
			{
				assignedHeroes.insert(act.heroIdx);
				const Node origin = atlas.campNode(act.heroIdx);
				if(origin == act.node)
					orders.emplace_back(Station{act.heroIdx, act.seatIdx});
				else if(act.hop != NoNode && act.hop != origin)
					orders.emplace_back(Leg{act.heroIdx, act.hop, false});
			}
			break;
		case MacroKind::Carry:
			if(assignedHeroes.count(act.heroIdx) == 0)
			{
				assignedHeroes.insert(act.heroIdx);
				const Node origin = atlas.campNode(act.heroIdx);
				const Way * direct = (origin != NoNode) ? atlas.way(origin, act.node) : nullptr;
				const HeroSpec & hero = start.heroes[static_cast<size_t>(act.heroIdx)];
				if(origin == act.node || (direct && direct->cost <= hero.daily))
					orders.emplace_back(Carry{act.heroIdx, act.targetHero});
				else if(act.hop != NoNode && act.hop != origin)
					orders.emplace_back(Leg{act.heroIdx, act.hop, false});
			}
			break;
		}
	}

	if(!rankedIdx.empty())
	{
		const MacroAction & best = rt.actions[static_cast<size_t>(rankedIdx[0])];
		diagnostics_.bestValue = best.visits > 0 ? best.valueSum / static_cast<double>(best.visits) : best.immediateValue;
	}
	diagnostics_.lastOrders = orders;
	const auto t1 = std::chrono::steady_clock::now();
	diagnostics_.evalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
	return orders;
}

TurnReport MctsPlanner::takeTurn(Game & game)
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
