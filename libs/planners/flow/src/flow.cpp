#include "vanguard/flow/flow.h"

#include "vanguard/bridge/herald.h"
#include "vanguard/flow/knapsack.h"
#include "vanguard/flow/network_flow.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>

namespace vanguard::sim
{
namespace
{

double heroForceOf(const HeroSpec & h)
{
	return static_cast<double>(std::max<int64_t>(0, h.army.total())) * std::max(0.1, h.might);
}

double heroLeadScore(const HeroSpec & h)
{
	const int extraLevels = std::max(0, h.level - 1);
	return heroForceOf(h) * (1.0 + 0.15 * static_cast<double>(extraLevels))
		+ 18000.0 * static_cast<double>(extraLevels);
}

int findLeadHero(const Start & start)
{
	int lead = -1;
	double best = -1.0;
	for(size_t i = 0; i < start.heroes.size(); ++i)
	{
		const double f = heroLeadScore(start.heroes[i]);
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
		total += (p.owner == Owner::Us) ? u.available : (u.available + u.growth);
	return total;
}

bool placeHasAvailableGift(const PlaceSpec & p)
{
	if(p.owner != Owner::Us)
	{
		if(p.renewal == Renewal::Owned || p.owner == Owner::Other || p.zone || !p.seen)
			return true;
		if(giftWaiting(p) > 0 || p.gift.army.total() > 0)
			return true;
		if(goldValue(p.gift.once) > 0 || goldValue(p.gift.daily) > 0)
			return true;
		if(p.gift.experience > 0 || p.gift.might > 1.0)
			return true;
		return false;
	}
	if(p.renewal == Renewal::Owned)
		return false;
	if(giftWaiting(p) > 0)
		return true;
	if(p.gift.army.total() > 0)
		return true;
	if(goldValue(p.gift.once) > 0)
		return true;
	if(p.gift.experience > 0 || p.gift.might > 1.0)
		return true;
	return false;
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

double effectiveHeroMp(const HeroSpec & h, const FlowHeroProfileWeights & w)
{
	double mult = 1.0 + 0.04 * (w.logisticsWeight - 1.0) * (h.daily > 1500 ? 1.0 : 0.2);
	if(h.artifacts > 0)
		mult += 0.03 * w.artifactWeight * static_cast<double>(std::min(h.artifacts, 8));
	return std::max(500.0, static_cast<double>(h.daily) * std::max(0.5, mult));
}

double rawPlaceReward(const PlaceSpec & p, const FlowOptions & opts)
{
	const double horizonFactor = 1.0 / std::max(0.01, opts.discountRate);
	const double horizonDays = std::min(horizonFactor, static_cast<double>(opts.flowHorizon) * 2.5);
	const double weeks = std::max(1.0, horizonDays / 7.0);
	const double once = static_cast<double>(goldValue(p.gift.once));
	const double daily = static_cast<double>(goldValue(p.gift.daily)) * horizonDays;
	double growth = 0.0;
	for(const Units & u : p.gift.units)
	{
		const double unitWorth = (u.unitStrength > 0)
			? static_cast<double>(u.unitStrength) * 0.25
			: 180.0;
		const int64_t nowUnits = std::max<int64_t>(0, u.available);
		const int64_t futureUnits = (p.owner != Owner::Us) ? std::max<int64_t>(0, u.growth) : 0;
		growth += static_cast<double>(nowUnits) * unitWorth
			+ static_cast<double>(futureUnits) * unitWorth * weeks;
	}
	const double army = static_cast<double>(p.gift.army.total()) * 1.2;
	const double learn = static_cast<double>(std::max<int64_t>(0, p.gift.experience)) * 0.45 * (0.7 + 0.3 * opts.weights.earthMagicWeight);
	const double art = p.gift.might > 1.0 ? 1200.0 * (p.gift.might - 1.0) * opts.weights.artifactWeight : 0.0;
	const double own = (p.renewal == Renewal::Owned && p.owner != Owner::Us) ? 950.0 : 0.0;
	const double rival = (p.owner == Owner::Other) ? 2000.0 : 0.0;
	const double fog = !p.seen
		? 550.0
		: (p.zone ? (550.0 + 0.45 * static_cast<double>(std::max<int64_t>(0, p.guard))) * (0.7 + 0.3 * opts.weights.logisticsWeight) : 0.0);
	const double necro = (p.guard > 0) ? 0.05 * static_cast<double>(p.guard) * opts.weights.necromancyWeight : 0.0;
	return once + daily + growth + army + learn + art + own + rival + fog + necro;
}

enum class TargetKind
{
	Place,
	Lookout,
	Carry,
	Station
};

struct FlowTarget
{
	TargetKind kind = TargetKind::Place;
	Node node = NoNode;
	Tile tile;
	int specIdx = -1;
	int targetHero = -1;
	int seatIdx = -1;
	int64_t guard = 0;
	int64_t guardExperience = 0;
	bool isRival = false;
	double baseReward = 0.0;
};

struct EconomyOrderRef
{
	enum class Kind
	{
		Build,
		Levy,
		Call,
		Study
	} kind = Kind::Build;
	int seat = -1;
	int arg = -1;
	int count = 0;
};

double buildingDiscountedNpv(const TownSpec & town, const BuildingSpec & b, const FlowOptions & opts)
{
	const double r = std::max(0.01, opts.discountRate);
	const double annuity = (1.0 - std::pow(1.0 + r, -std::max(1, opts.flowHorizon) * 3.0)) / r;
	const double stratAnnuity = std::max(annuity, 28.0);
	int maxFort = 0;
	for(const BuildingSpec & other : town.buildings)
	{
		if(other.built && other.fort > maxFort)
			maxFort = other.fort;
	}
	const double fortMult = 1.0 + static_cast<double>(std::clamp(maxFort, 0, 100)) / 100.0;
	const auto directValue = [&](const BuildingSpec & spec)
	{
		const double daily = static_cast<double>(goldValue(spec.daily)) * stratAnnuity;
		const double unitGold = std::max(0.0, static_cast<double>(goldValue(spec.unitCost)));
		const double weeks = std::max(1.0, stratAnnuity / 7.0);
		const double dwelling = (spec.growth > 0 && spec.level >= 0)
			? static_cast<double>(spec.growth) * fortMult * std::max(140.0 + 100.0 * static_cast<double>(spec.level), unitGold * 0.65) * weeks
			: 0.0;
		const double fort = spec.fort > maxFort
			? 1800.0 * (static_cast<double>(std::clamp(spec.fort, 0, 100) - std::clamp(maxFort, 0, 100)) / 50.0) * weeks
			: 0.0;
		const double guild = spec.guild > 0 ? 350.0 * (0.5 + 0.5 * opts.weights.townPortalValue + 0.5 * opts.weights.earthMagicWeight) : 0.0;
		const double cost = static_cast<double>(goldValue(spec.cost));
		return daily + dwelling + fort + guild - cost;
	};
	double unlock = 0.0;
	std::vector<int> frontier = {b.id};
	std::set<int> seen = {b.id};
	double decay = std::pow(1.0 - std::clamp(opts.discountRate, 0.0, 0.5), 1.5);
	for(int depth = 0; depth < 3 && !frontier.empty(); ++depth)
	{
		std::vector<int> next;
		for(const BuildingSpec & other : town.buildings)
		{
			if(other.built || seen.count(other.id) > 0)
				continue;
			bool unlockedByFrontier = false;
			for(int fid : frontier)
			{
				if(std::find(other.needs.begin(), other.needs.end(), fid) != other.needs.end())
				{
					unlockedByFrontier = true;
					break;
				}
			}
			if(unlockedByFrontier)
			{
				seen.insert(other.id);
				unlock += std::max(0.0, directValue(other)) * 0.5 * decay;
				next.push_back(other.id);
			}
		}
		frontier = std::move(next);
		decay *= std::pow(1.0 - std::clamp(opts.discountRate, 0.0, 0.5), 1.5);
	}
	return directValue(b) + unlock;
}

bool isPlaceSafe(const PlaceSpec * place, const Meeting & odds, int64_t heroPower, double minProb, bool directCombat, const Start & start)
{
	if(!place)
		return true;
	if(place->zone && place->guard > 0)
		return odds.chance(heroPower, place->guard) >= minProb;
	if(place->seen && place->reach > 0 && place->guard > 0)
	{
		const double need = directCombat ? std::min(minProb, 0.25) : minProb;
		return odds.chance(heroPower, rivalForce(*place, start.rules.rivalry, place->age)) >= need;
	}
	return true;
}

bool isWaySafe(const Atlas & atlas, const Start & start, const Meeting & odds, int64_t heroPower, Node origin, Node dest, double caution, double strikeBar, bool isLead)
{
	const auto checkNode = [&](Node node, bool allowDirectCombat)
	{
		const PlaceSpec * primary = atlas.place(node);
		const bool combatTarget = isLead && allowDirectCombat && primary && (primary->kind == "rival" || primary->kind == "town");
		const double minProb = combatTarget ? strikeBar : caution;
		if(!isPlaceSafe(primary, odds, heroPower, minProb, combatTarget, start))
			return false;
		for(Node other : atlas.colocated(node))
		{
			if(!isPlaceSafe(atlas.place(other), odds, heroPower, minProb, combatTarget, start))
				return false;
		}
		return true;
	};
	if(const Way * way = atlas.way(origin, dest))
	{
		for(const Stop & stop : atlas.stops(*way))
		{
			if(!checkNode(stop.guard, false))
				return false;
		}
	}
	return checkNode(dest, true);
}

}

std::string FlowDiagnostics::signature() const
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
		else if(const auto * kit = std::get_if<Kit>(&o))
			oss << "E" << kit->captain << ":" << kit->seat << ":" << (kit->fullMobilize ? 1 : 0) << ";";
		else if(const auto * stdy = std::get_if<Study>(&o))
			oss << "T" << stdy->captain << ":" << stdy->seat << ";";
		else if(const auto * sell = std::get_if<Sell>(&o))
			oss << "X" << static_cast<int>(sell->resource) << ":" << sell->amount << ";";
	}
	return oss.str();
}

FlowPlanner::FlowPlanner(Scout scout, std::shared_ptr<Meeting> odds, FlowOptions options)
	: scout_(std::move(scout))
	, odds_(std::move(odds))
	, options_(std::move(options))
{
}

std::vector<Order> FlowPlanner::planDayWithAtlas(const Start & start, const Atlas & atlas)
{
	const auto t0 = std::chrono::steady_clock::now();
	const auto deadline = t0 + std::chrono::milliseconds(std::max(10, options_.turnBudgetMs));
	diagnostics_ = {};

	if(start.day != lastDay_)
	{
		haltedToday_.clear();
		visitedToday_.clear();
		failedBuildsToday_.clear();
		enlistedToday_.clear();
		activeTarget_.clear();
		lastDay_ = start.day;
	}
	const int week = std::max(0, (start.day - 1) / 7);
	if(week != lastWeek_)
	{
		visitedThisWeek_.clear();
		stuckTiles_.clear();
		blockedTargets_.clear();
		blockedCarries_.clear();
		lastWeek_ = week;
	}

	const int leadIdx = findLeadHero(start);

	std::vector<KnapsackItem> econItems;
	std::vector<EconomyOrderRef> econRefs;
	int mutexId = 0;
	bool hasMarket = false;
	Resources maxUnbuiltCost;
	const int heldTowns = std::max(1, static_cast<int>(std::count_if(start.towns.begin(), start.towns.end(), [](const TownSpec & t) { return t.held; })));
	const int heroCount = static_cast<int>(start.heroes.size());
	const int effectiveHeroCap = (start.rules.heroCap > 0) ? std::min(options_.maxHeroes, start.rules.heroCap) : options_.maxHeroes;
	const int callGroup = mutexId++;
	int64_t dailyGoldIncome = 0;
	for(const TownSpec & t : start.towns)
	{
		if(!t.held)
			continue;
		for(const BuildingSpec & b : t.buildings)
		{
			if(b.built)
				dailyGoldIncome += std::max<int64_t>(0, b.daily[Res::Gold]);
		}
	}
	for(const PlaceSpec & p : start.places)
	{
		if(p.owner == Owner::Us)
			dailyGoldIncome += std::max<int64_t>(0, p.gift.daily[Res::Gold]);
	}
	const double hireTownScale = std::sqrt(static_cast<double>(heldTowns));
	const double hireCrowdDecay = std::pow(0.82, std::max(0, heroCount - heldTowns));
	const double hireCostGold = static_cast<double>(std::max<int64_t>(0, start.rules.hireCost[Res::Gold]));
	const double hireIncomeScale = (hireCostGold > 0.0 && dailyGoldIncome > 0)
		? std::clamp(std::sqrt((static_cast<double>(dailyGoldIncome) / hireCostGold) / 0.8), 1.0, 1.5)
		: 1.0;
	const double hireValue = 3200.0 * hireTownScale * hireCrowdDecay * hireIncomeScale * (0.6 + 0.4 * options_.weights.logisticsWeight);
	double bestGoldBlockedNpv = 0.0;
	int64_t bestGoldBlockedGold = 0;
	double bestResBlockedNpv = 0.0;
	int bestResBlockedSeat = -1;
	int bestResBlockedIdx = -1;
	Resources bestResBlockedDeficit;
	int64_t bestResBlockedGoldCost = 0;
	int64_t bestResBlockedBuyGold = 0;

	for(size_t seatIdx = 0; seatIdx < start.towns.size(); ++seatIdx)
	{
		const TownSpec & town = start.towns[seatIdx];
		if(!town.held)
			continue;
		const int seat = static_cast<int>(seatIdx);

		for(const BuildingSpec & b : town.buildings)
		{
			if(b.built)
			{
				if(b.market)
					hasMarket = true;
			}
			else
			{
				for(int r = 0; r < ResCount; ++r)
					maxUnbuiltCost.amount[r] = std::max(maxUnbuiltCost.amount[r], b.cost.amount[r]);
			}
		}

		int64_t reserveIncomeGold = 0;
		if(!town.builtToday)
		{
			const int buildGroup = mutexId++;
			double bestSaveNpv = 0.0;
			int64_t bestSaveGold = 0;
			std::vector<std::pair<size_t, double>> affordableBuilds;
			for(size_t bi = 0; bi < town.buildings.size(); ++bi)
			{
				const BuildingSpec & b = town.buildings[bi];
				if(b.built || !prerequisitesMet(town, b))
					continue;
				if(failedBuildsToday_.count({town.id, b.id}) > 0)
					continue;
				const double val = buildingDiscountedNpv(town, b, options_);
				if(val <= 0.0)
					continue;
				if(!start.purse.covers(b.cost))
				{
					bool onlyGoldMissing = true;
					bool canBuyAllMissing = true;
					Resources deficit;
					int64_t buyGold = 0;
					for(int r = 0; r < ResCount; ++r)
					{
						if(r != static_cast<int>(Res::Gold) && b.cost.amount[r] > start.purse.amount[r])
						{
							onlyGoldMissing = false;
							const int64_t need = b.cost.amount[r] - start.purse.amount[r];
							const int64_t unitPrice = start.rules.price.amount[r];
							if(unitPrice <= 0)
								canBuyAllMissing = false;
							else
							{
								deficit.amount[r] = need;
								buyGold += need * unitPrice;
							}
						}
					}
					if(onlyGoldMissing && val > bestGoldBlockedNpv)
					{
						bestGoldBlockedNpv = val;
						bestGoldBlockedGold = b.cost[Res::Gold];
					}
					if(!onlyGoldMissing && canBuyAllMissing && buyGold > 0 && val > bestResBlockedNpv)
					{
						bestResBlockedNpv = val;
						bestResBlockedSeat = seat;
						bestResBlockedIdx = static_cast<int>(bi);
						bestResBlockedDeficit = deficit;
						bestResBlockedGoldCost = b.cost[Res::Gold];
						bestResBlockedBuyGold = buyGold;
					}
					if(goldValue(b.daily) > 0 && onlyGoldMissing && val > bestSaveNpv)
					{
						bestSaveNpv = val;
						bestSaveGold = b.cost[Res::Gold];
					}
					continue;
				}
				affordableBuilds.emplace_back(bi, val);
			}
			reserveIncomeGold = std::max(reserveIncomeGold, bestSaveGold);
			const double saveFloor = bestSaveNpv * (1.0 - std::clamp(options_.discountRate, 0.0, 0.5));
			for(const auto & [bi, val] : affordableBuilds)
			{
				if(bestSaveNpv > 0.0 && val < saveFloor)
					continue;
				const BuildingSpec & b = town.buildings[bi];
				KnapsackItem item;
				item.id = static_cast<int>(econItems.size());
				item.mutexGroup = buildGroup;
				item.cost = b.cost;
				item.value = val;
				item.armyPowerDelta = static_cast<double>(std::max(0, b.growth) * (100 + 50 * std::max(0, b.level)));
				econItems.push_back(item);
				econRefs.push_back(EconomyOrderRef{EconomyOrderRef::Kind::Build, seat, static_cast<int>(bi), 0});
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
		const int64_t levyReserve = blockedOutLastTurn_ ? 0 : reserveIncomeGold;
		const int64_t levyGoldCap = std::max<int64_t>(0, start.purse[Res::Gold] - levyReserve);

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
			const double armyVal = goldC * 1.15 * garrisonPenalty;
			KnapsackItem item;
			item.id = static_cast<int>(econItems.size());
			item.cost = totalCost;
			item.value = armyVal;
			item.armyPowerDelta = goldC * 0.5;
			econItems.push_back(item);
			econRefs.push_back(EconomyOrderRef{EconomyOrderRef::Kind::Levy, seat, static_cast<int>(lvl), maxBuy});
		}

		if(!town.tavernEmpty && heroCount < effectiveHeroCap && hireValue > hireCostGold && start.purse.covers(start.rules.hireCost))
		{
			KnapsackItem item;
			item.id = static_cast<int>(econItems.size());
			item.mutexGroup = callGroup;
			item.cost = start.rules.hireCost;
			item.value = hireValue;
			econItems.push_back(item);
			econRefs.push_back(EconomyOrderRef{EconomyOrderRef::Kind::Call, seat, 0, 0});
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
				Resources cost;
				cost[Res::Gold] = start.rules.bookCost;
				KnapsackItem item;
				item.id = static_cast<int>(econItems.size());
				item.cost = cost;
				item.value = 1800.0 * (0.5 + 0.5 * options_.weights.earthMagicWeight);
				econItems.push_back(item);
				econRefs.push_back(EconomyOrderRef{EconomyOrderRef::Kind::Study, seat, leadIdx, 0});
			}
		}
	}

	int64_t maxActiveHeroPower = 0;
	for(const HeroSpec & hero : start.heroes)
	{
		if(haltedToday_.count(hero.id) > 0)
			continue;
		maxActiveHeroPower = std::max(maxActiveHeroPower, static_cast<int64_t>(heroForceOf(hero)));
	}

	std::vector<FlowTarget> targets;
	for(size_t pi = 0; pi < start.places.size(); ++pi)
	{
		const PlaceSpec & p = start.places[pi];
		if(p.spent)
			continue;
		if(!placeHasAvailableGift(p))
			continue;
		if(visitedToday_.count(p.tile) > 0)
			continue;
		if(visitedThisWeek_.count(p.tile) > 0)
			continue;
		if(stuckTiles_.count(p.tile) > 0)
			continue;
		if(p.guard > 0 && maxActiveHeroPower > 0)
		{
			const double minProb = (p.owner == Owner::Other) ? options_.strikeBar : options_.caution;
			if(odds_->chance(maxActiveHeroPower, p.guard) < minProb)
				continue;
		}
		const Node n = atlas.placeNode(static_cast<int>(pi));
		if(n == NoNode)
			continue;
		const double reward = rawPlaceReward(p, options_);
		if(reward <= 0.0)
			continue;
		targets.push_back(FlowTarget{TargetKind::Place, n, p.tile, static_cast<int>(pi), -1, -1, p.guard, p.guardExperience, p.owner == Owner::Other, reward});
	}

	std::sort(targets.begin(), targets.end(), [](const FlowTarget & a, const FlowTarget & b)
	{
		if(a.isRival != b.isRival)
			return a.isRival;
		return a.baseReward > b.baseReward;
	});
	const size_t maxPlaceTargets = static_cast<size_t>(std::max(4, options_.maxTargets));
	if(targets.size() > maxPlaceTargets)
		targets.resize(maxPlaceTargets);

	std::vector<FlowTarget> allLookouts;
	for(Node n = 0; n < atlas.size(); ++n)
	{
		const NodeInfo & info = atlas.node(n);
		if(!info.frontier && info.unseen <= 0)
			continue;
		if(visitedToday_.count(info.tile) > 0)
			continue;
		if(stuckTiles_.count(info.tile) > 0)
			continue;
		bool blockedForAll = !start.heroes.empty();
		for(const HeroSpec & h : start.heroes)
		{
			if(haltedToday_.count(h.id) == 0 && blockedTargets_.count({h.id, info.tile}) == 0)
			{
				blockedForAll = false;
				break;
			}
		}
		if(blockedForAll)
			continue;
		const double fogScale = info.fog ? 1.25 : (info.frontier ? 1.0 : 0.75);
		const double reward = (std::sqrt(static_cast<double>(std::max(0, info.unseen))) * 180.0 + (info.frontier ? 300.0 : 0.0))
			* fogScale * (0.7 + 0.3 * options_.weights.logisticsWeight);
		allLookouts.push_back(FlowTarget{TargetKind::Lookout, n, info.tile, -1, -1, -1, 0, 0, false, reward});
	}
	std::sort(allLookouts.begin(), allLookouts.end(), [](const FlowTarget & a, const FlowTarget & b)
	{
		return a.baseReward > b.baseReward;
	});
	std::set<Node> chosenLookoutNodes;
	const size_t globalLookoutCap = std::min<size_t>(36u, allLookouts.size());
	size_t globalAdded = 0;
	for(size_t i = 0; i < allLookouts.size() && globalAdded < globalLookoutCap; ++i)
	{
		const FlowTarget & lt = allLookouts[i];
		bool reachableByWay = false;
		for(size_t hIdx = 0; hIdx < start.heroes.size(); ++hIdx)
		{
			if(haltedToday_.count(start.heroes[hIdx].id) > 0)
				continue;
			const Node origin = atlas.campNode(static_cast<int>(hIdx));
			if(origin == NoNode || origin == lt.node)
				continue;
			if(atlas.way(origin, lt.node) != nullptr)
			{
				reachableByWay = true;
				break;
			}
		}
		if(!reachableByWay)
			continue;
		targets.push_back(lt);
		chosenLookoutNodes.insert(lt.node);
		++globalAdded;
	}
	size_t farProbes = 0;
	const size_t maxFarProbes = 48u;
	for(size_t i = 0; i < allLookouts.size() && globalAdded < globalLookoutCap && farProbes < maxFarProbes; ++i)
	{
		if(std::chrono::steady_clock::now() >= deadline)
			break;
		const FlowTarget & lt = allLookouts[i];
		if(chosenLookoutNodes.count(lt.node) > 0)
			continue;
		bool reachableByAny = false;
		for(size_t hIdx = 0; hIdx < start.heroes.size() && farProbes < maxFarProbes; ++hIdx)
		{
			if(haltedToday_.count(start.heroes[hIdx].id) > 0)
				continue;
			const Node origin = atlas.campNode(static_cast<int>(hIdx));
			if(origin == NoNode || origin == lt.node)
				continue;
			++farProbes;
			if(atlas.far(origin, lt.node) >= 0)
			{
				reachableByAny = true;
				break;
			}
		}
		if(!reachableByAny)
			continue;
		targets.push_back(lt);
		chosenLookoutNodes.insert(lt.node);
		++globalAdded;
	}
	for(size_t hIdx = 0; hIdx < start.heroes.size(); ++hIdx)
	{
		const HeroSpec & hero = start.heroes[hIdx];
		if(haltedToday_.count(hero.id) > 0)
			continue;
		const Node origin = atlas.campNode(static_cast<int>(hIdx));
		if(origin == NoNode)
			continue;
		const int64_t heroPower = static_cast<int64_t>(heroForceOf(hero));
		const bool isLead = (static_cast<int>(hIdx) == leadIdx);
		const double daily = std::max(500.0, static_cast<double>(hero.daily));
		std::vector<std::pair<double, size_t>> localScored;
		localScored.reserve(allLookouts.size());
		for(size_t i = 0; i < allLookouts.size(); ++i)
		{
			const FlowTarget & lt = allLookouts[i];
			if(chosenLookoutNodes.count(lt.node) > 0 || lt.node == origin)
				continue;
			if(blockedTargets_.count({hero.id, lt.tile}) > 0)
				continue;
			const Way * w = atlas.way(origin, lt.node);
			if(!w)
				continue;
			const double score = lt.baseReward / (1.0 + static_cast<double>(w->cost) / daily);
			localScored.emplace_back(score, i);
		}
		if(localScored.size() < 8u && std::chrono::steady_clock::now() < deadline)
		{
			std::vector<std::pair<double, size_t>> approx;
			for(size_t i = 0; i < allLookouts.size(); ++i)
			{
				const FlowTarget & lt = allLookouts[i];
				if(chosenLookoutNodes.count(lt.node) > 0 || lt.node == origin)
					continue;
				if(blockedTargets_.count({hero.id, lt.tile}) > 0)
					continue;
				if(atlas.way(origin, lt.node) != nullptr)
					continue;
				const int manhattan = (std::abs(hero.tile.x - lt.tile.x) + std::abs(hero.tile.y - lt.tile.y)) * 100;
				approx.emplace_back(lt.baseReward / (1.0 + static_cast<double>(manhattan) / daily), i);
			}
			std::sort(approx.begin(), approx.end(), [](const auto & a, const auto & b)
			{
				return a.first > b.first;
			});
			const size_t approxLimit = std::min<size_t>(16u, approx.size());
			for(size_t i = 0; i < approxLimit; ++i)
			{
				if(std::chrono::steady_clock::now() >= deadline)
					break;
				const FlowTarget & lt = allLookouts[approx[i].second];
				const int distCost = atlas.far(origin, lt.node);
				if(distCost < 0)
					continue;
				const double score = lt.baseReward / (1.0 + static_cast<double>(distCost) / daily);
				localScored.emplace_back(score, approx[i].second);
			}
		}
		std::sort(localScored.begin(), localScored.end(), [](const auto & a, const auto & b)
		{
			return a.first > b.first;
		});
		size_t added = 0;
		const size_t maxCheck = std::min<size_t>(24u, localScored.size());
		for(size_t i = 0; i < maxCheck && added < 8u; ++i)
		{
			const FlowTarget & lt = allLookouts[localScored[i].second];
			if(!isWaySafe(atlas, start, *odds_, heroPower, origin, lt.node, options_.caution, options_.strikeBar, isLead))
				continue;
			if(chosenLookoutNodes.insert(lt.node).second)
			{
				targets.push_back(lt);
				++added;
			}
		}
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
		const double reward = static_cast<double>(gar) * 1.15;
		targets.push_back(FlowTarget{TargetKind::Station, seatNode, town.tile, -1, -1, static_cast<int>(seatIdx), 0, 0, false, reward});
	}

	if(leadIdx >= 0)
	{
		const HeroSpec & lead = start.heroes[static_cast<size_t>(leadIdx)];
		const Node leadNode = atlas.campNode(leadIdx);
		if(leadNode != NoNode)
		{
			int heldTowns = 0;
			for(const TownSpec & town : start.towns)
				if(town.held)
					++heldTowns;
			const int carrySlots = std::clamp(heldTowns, 1, 3);
			for(int c = 0; c < carrySlots; ++c)
				targets.push_back(FlowTarget{TargetKind::Carry, leadNode, lead.tile, -1, leadIdx, -1, 0, 0, false, 0.0});
		}
	}

	diagnostics_.candidateTargets = static_cast<int>(targets.size());

	double goldShadow = 0.0;
	KnapsackSolution bestKnap;
	NetworkFlowSolution bestFlow;
	double bestObj = -1e18;

	const int iters = std::max(1, options_.maxLagrangianIters);
	for(int iter = 0; iter < iters; ++iter)
	{
		if(std::chrono::steady_clock::now() >= deadline)
		{
			diagnostics_.deadlineHit = true;
			break;
		}
		++diagnostics_.lagrangianIters;

		const KnapsackSolution knap = solveEconomyKnapsack(econItems, start.purse, options_.maxKnapsackNodes, deadline, goldShadow);
		diagnostics_.knapsackNodes += knap.nodesVisited;
		if(knap.deadlineHit)
			diagnostics_.deadlineHit = true;

		std::vector<FlowEdgeSpec> edges;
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

			for(size_t ti = 0; ti < targets.size(); ++ti)
			{
				const FlowTarget & tgt = targets[ti];
				if(blockedTargets_.count({hero.id, tgt.tile}) > 0)
					continue;
				if(tgt.kind == TargetKind::Station && enlistedToday_.count({hero.id, tgt.tile}) > 0)
					continue;
				if(visitedPerHero_.count({hero.id, tgt.tile}) > 0)
					continue;
				if(tgt.node == origin && tgt.kind != TargetKind::Station)
					continue;

				const int distCost = (tgt.node == origin)
					? 0
					: (atlas.way(origin, tgt.node) ? atlas.way(origin, tgt.node)->cost : atlas.far(origin, tgt.node));
				if(distCost < 0)
					continue;

				const bool isLead = (static_cast<int>(hIdx) == leadIdx);
				const Node hopNode = (tgt.node == origin)
					? origin
					: (atlas.way(origin, tgt.node) ? tgt.node : atlas.next(origin, tgt.node));
				if(hopNode != NoNode && hopNode != origin)
				{
					const NodeInfo & hopInfo = atlas.node(hopNode);
					if(blockedTargets_.count({hero.id, hopInfo.tile}) > 0 || stuckTiles_.count(hopInfo.tile) > 0)
						continue;
					if(visitedToday_.count(hopInfo.tile) > 0 && hopInfo.kind == NodeKind::Place && atlas.place(hopNode)->owner == Owner::Other)
						continue;
					if(!isWaySafe(atlas, start, *odds_, heroPower, origin, hopNode, options_.caution, options_.strikeBar, isLead))
						continue;
				}

				const double days = static_cast<double>(distCost) / mp;
				if(days > static_cast<double>(std::max(1, options_.flowHorizon)) * 2.0)
					continue;
				const int dayBucket = std::max(0, static_cast<int>(std::ceil(days)));

				double reward = tgt.baseReward;
				if(tgt.kind == TargetKind::Carry)
				{
					if(static_cast<int>(hIdx) == tgt.targetHero)
						continue;
					if(blockedCarries_.count({hero.id, start.heroes[static_cast<size_t>(tgt.targetHero)].id}) > 0)
						continue;
					const int64_t transferable = hero.army.total() - hero.army.weakest().strength;
					if(transferable <= 0)
						continue;
					const double t = static_cast<double>(transferable);
					const double leadMight = std::max(0.5, start.heroes[static_cast<size_t>(tgt.targetHero)].might);
					const double heroMight = std::max(0.5, hero.might);
					const double concentrationGain = std::clamp(leadMight / heroMight, 1.0, 2.0) * 0.55;
					reward = t * concentrationGain;
				}
				else if(tgt.kind == TargetKind::Station)
				{
					if(tgt.seatIdx < 0 || tgt.seatIdx >= static_cast<int>(start.towns.size()))
						continue;
					reward = static_cast<double>(start.towns[static_cast<size_t>(tgt.seatIdx)].garrison.total()) * 1.15;
				}
				else if(tgt.guard > 0)
				{
					const double winChance = odds_->chance(heroPower, tgt.guard);
					const double minProb = tgt.isRival ? options_.strikeBar : options_.caution;
					if(winChance < minProb)
						continue;
					const double lossShare = odds_->loss(heroPower, tgt.guard);
					const double totalHeroPower = [&]()
					{
						double sum = 0.0;
						for(const HeroSpec & other : start.heroes)
							sum += std::max(0.0, heroForceOf(other));
						return std::max(1.0, sum);
					}();
					const double powerRatio = std::clamp(static_cast<double>(heroPower) / totalHeroPower, 0.0, 1.0);
					const bool hasTown = !start.towns.empty();
					if(!tgt.isRival && hasTown && options_.maxArmyLossRatio < 1.0 && lossShare > options_.maxArmyLossRatio * powerRatio)
						continue;
					const double leadForce = (leadIdx >= 0)
						? std::max(1.0, heroForceOf(start.heroes[static_cast<size_t>(leadIdx)]))
						: std::max(1.0, static_cast<double>(heroPower));
					const double forceShare = std::clamp(static_cast<double>(heroPower) / leadForce, 0.0, 1.0);
					const double xpBase = std::max(
						static_cast<double>(tgt.guard) * 0.15,
						static_cast<double>(std::max<int64_t>(0, tgt.guardExperience)) * 1.2);
					const double combatXp = xpBase * forceShare * (0.7 + 0.3 * options_.weights.earthMagicWeight);
					const double casualtyCost = lossShare * static_cast<double>(heroPower);
					reward = (reward + combatXp) * winChance - options_.riskAversion * casualtyCost;
				}

				if(auto it = activeTarget_.find(hero.id); it != activeTarget_.end() && it->second == tgt.tile)
					reward *= 1.35;

				const double discounted = reward * std::pow(1.0 - std::clamp(options_.discountRate, 0.0, 0.5), days);
				const double travelCost = options_.travelCostPerDay * std::max(0.25, days);
				double netCost = travelCost - discounted;
				if(tgt.kind == TargetKind::Lookout && discounted > 0.0 && netCost >= 0.0)
					netCost = -discounted / (1.0 + days);
				if(netCost < 0.0)
					edges.push_back(FlowEdgeSpec{static_cast<int>(hIdx), static_cast<int>(ti), dayBucket, netCost});
			}
		}

		const NetworkFlowSolution flow = solveLogisticsMinCostFlow(
			static_cast<int>(start.heroes.size()),
			static_cast<int>(targets.size()),
			edges,
			deadline);
		if(flow.deadlineHit)
			diagnostics_.deadlineHit = true;

		const double totalObj = knap.totalValue - flow.totalCost;
		if(totalObj > bestObj)
		{
			bestObj = totalObj;
			bestKnap = knap;
			bestFlow = flow;
		}

		const double goldUsedFrac = start.purse[Res::Gold] > 0
			? static_cast<double>(knap.spent[Res::Gold]) / static_cast<double>(start.purse[Res::Gold])
			: 0.0;
		const double step = 0.08 / std::sqrt(static_cast<double>(iter + 1));
		goldShadow = std::clamp(goldShadow + step * (goldUsedFrac - 0.75), 0.0, 0.6);
	}

	std::vector<Order> orders;
	bool builtSomething = false;
	std::set<std::pair<int, int>> boughtLevyKeys;
	for(int idx : bestKnap.chosenIndices)
	{
		if(idx < 0 || idx >= static_cast<int>(econRefs.size()))
			continue;
		const EconomyOrderRef & ref = econRefs[static_cast<size_t>(idx)];
		switch(ref.kind)
		{
		case EconomyOrderRef::Kind::Build:
			orders.emplace_back(Raise{ref.seat, ref.arg});
			builtSomething = true;
			break;
		case EconomyOrderRef::Kind::Levy:
			orders.emplace_back(Levy{ref.seat, ref.arg, ref.count});
			boughtLevyKeys.insert({ref.seat, ref.arg});
			break;
		case EconomyOrderRef::Kind::Call:
			orders.emplace_back(Call{ref.seat});
			break;
		case EconomyOrderRef::Kind::Study:
			orders.emplace_back(Study{ref.arg, ref.seat});
			break;
		}
	}

	if(hasMarket)
	{
		int64_t unboughtLevyGold = 0;
		for(size_t seatIdx = 0; seatIdx < start.towns.size(); ++seatIdx)
		{
			const TownSpec & town = start.towns[seatIdx];
			if(!town.held)
				continue;
			for(size_t lvl = 0; lvl < town.waiting.size(); ++lvl)
			{
				const int avail = town.waiting[lvl];
				if(avail <= 0 || boughtLevyKeys.count({static_cast<int>(seatIdx), static_cast<int>(lvl)}) > 0)
					continue;
				for(const BuildingSpec & b : town.buildings)
				{
					if(b.built && b.level == static_cast<int>(lvl) && b.unitCost[Res::Gold] > 0)
					{
						unboughtLevyGold += b.unitCost[Res::Gold] * avail;
						break;
					}
				}
			}
		}
		int64_t postKnapGold = std::max<int64_t>(0, start.purse[Res::Gold] - bestKnap.spent[Res::Gold]);
		if(!builtSomething && bestResBlockedIdx >= 0 && bestResBlockedBuyGold > 0)
		{
			const int64_t totalNeed = bestResBlockedGoldCost + bestResBlockedBuyGold;
			if(postKnapGold >= totalNeed)
			{
				for(int r = 0; r < ResCount; ++r)
				{
					if(r != static_cast<int>(Res::Gold) && bestResBlockedDeficit.amount[r] > 0)
						orders.emplace_back(Buy{static_cast<Res>(r), bestResBlockedDeficit.amount[r]});
				}
				orders.emplace_back(Raise{bestResBlockedSeat, bestResBlockedIdx});
				postKnapGold -= totalNeed;
				builtSomething = true;
			}
		}
		const int64_t buildGoldNeed = builtSomething ? 0 : bestGoldBlockedGold;
		int64_t goldNeed = std::max<int64_t>(0, buildGoldNeed + unboughtLevyGold - postKnapGold);
		if(goldNeed > 0)
		{
			struct Surplus
			{
				int r;
				int64_t avail;
				int64_t price;
			};
			std::vector<Surplus> pool;
			for(int r = 0; r < ResCount; ++r)
			{
				if(r == static_cast<int>(Res::Gold))
					continue;
				const int64_t price = start.rules.sale.amount[r];
				if(price <= 0)
					continue;
				const int64_t reserve = bestKnap.spent.amount[r] + maxUnbuiltCost.amount[r];
				const int64_t avail = start.purse.amount[r] - reserve;
				if(avail > 0)
					pool.push_back(Surplus{r, avail, price});
			}
			std::sort(pool.begin(), pool.end(), [](const Surplus & a, const Surplus & b)
			{
				return a.avail > b.avail;
			});
			for(const Surplus & s : pool)
			{
				if(goldNeed <= 0)
					break;
				const int64_t needUnits = (goldNeed + s.price - 1) / s.price;
				const int64_t sellAmt = std::min(s.avail, needUnits);
				if(sellAmt > 0)
				{
					orders.emplace_back(Sell{static_cast<Res>(s.r), sellAmt});
					goldNeed -= sellAmt * s.price;
				}
			}
		}
	}

	for(const FlowAssignment & a : bestFlow.assignments)
	{
		if(a.heroIdx < 0 || a.heroIdx >= static_cast<int>(start.heroes.size()))
			continue;
		if(a.targetIdx < 0 || a.targetIdx >= static_cast<int>(targets.size()))
			continue;
		const FlowTarget & tgt = targets[static_cast<size_t>(a.targetIdx)];
		const Node origin = atlas.campNode(a.heroIdx);
		if(tgt.kind == TargetKind::Carry && tgt.targetHero >= 0)
		{
			const Way * direct = (origin != NoNode) ? atlas.way(origin, tgt.node) : nullptr;
			const HeroSpec & hero = start.heroes[static_cast<size_t>(a.heroIdx)];
			if(origin == tgt.node || (direct && direct->cost <= hero.daily))
			{
				orders.emplace_back(Carry{a.heroIdx, tgt.targetHero});
			}
			else if(origin != NoNode)
			{
				const Node hop = direct ? tgt.node : atlas.next(origin, tgt.node);
				if(hop != NoNode && hop != origin)
					orders.emplace_back(Leg{a.heroIdx, hop, false});
			}
		}
		else if(tgt.kind == TargetKind::Station && tgt.seatIdx >= 0)
		{
			if(origin == tgt.node)
			{
				orders.emplace_back(Kit{a.heroIdx, tgt.seatIdx, 0, -1, true});
			}
			else if(origin != NoNode)
			{
				const Way * direct = atlas.way(origin, tgt.node);
				const Node hop = direct ? tgt.node : atlas.next(origin, tgt.node);
				if(hop != NoNode && hop != origin)
					orders.emplace_back(Leg{a.heroIdx, hop, false});
			}
		}
		else
		{
			const Way * direct = (origin != NoNode) ? atlas.way(origin, tgt.node) : nullptr;
			const Node hop = direct ? tgt.node : (origin != NoNode ? atlas.next(origin, tgt.node) : NoNode);
			if(hop != NoNode && hop != origin)
				orders.emplace_back(Leg{a.heroIdx, hop, false});
		}
	}

	blockedOutLastTurn_ = (bestFlow.assignments.empty() && !start.heroes.empty());

	diagnostics_.totalObjective = bestObj;
	diagnostics_.lastOrders = orders;
	const auto t1 = std::chrono::steady_clock::now();
	diagnostics_.evalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
	return orders;
}

TurnReport FlowPlanner::takeTurn(Game & game)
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
		int soldCount = 0;
		for(const Event & ev : stepReport.events)
		{
			if(const auto * stp = std::get_if<Step>(&ev))
			{
				if(stp->result == MoveResult::Stuck)
				{
					activeTarget_.erase(stp->aim.hero);
					if(stp->aim.kind == AimKind::Carry)
					{
						if(blockedCarries_.insert({stp->aim.hero, stp->aim.target}).second)
							++blockedCount;
					}
					else if(stp->aim.kind == AimKind::Enlist)
					{
						if(enlistedToday_.insert({stp->aim.hero, stp->aim.tile}).second)
							++blockedCount;
					}
					else
					{
						const bool addedTile = stuckTiles_.insert(stp->aim.tile).second;
						const bool addedHero = blockedTargets_.insert({stp->aim.hero, stp->aim.tile}).second;
						if(addedTile || addedHero)
							++blockedCount;
					}
				}
				else if(stp->result == MoveResult::Halted)
				{
					activeTarget_.erase(stp->aim.hero);
					const bool addedHero = haltedToday_.insert(stp->aim.hero).second;
					const bool addedTarget = (stp->aim.kind == AimKind::Carry)
						? blockedCarries_.insert({stp->aim.hero, stp->aim.target}).second
						: blockedTargets_.insert({stp->aim.hero, stp->aim.tile}).second;
					if(addedHero || addedTarget)
						++blockedCount;
				}
				else if(stp->result == MoveResult::OnTheWay)
				{
					activeTarget_[stp->aim.hero] = stp->aim.tile;
				}
				else if(stp->result == MoveResult::HeroLost)
				{
					activeTarget_.erase(stp->aim.hero);
				}
				else if(stp->result == MoveResult::Arrived)
				{
					activeTarget_.erase(stp->aim.hero);
					visitedToday_.insert(stp->aim.tile);
					if(stp->aim.kind == AimKind::Enlist)
						enlistedToday_.insert({stp->aim.hero, stp->aim.tile});
					for(const PlaceSpec & p : st.places)
					{
						if(p.tile == stp->aim.tile)
						{
							if(p.renewal == Renewal::PerHero)
								visitedPerHero_.insert({stp->aim.hero, stp->aim.tile});
							else if(p.renewal == Renewal::Weekly)
								visitedThisWeek_.insert(stp->aim.tile);
							if(p.guard > 0)
							{
								stuckTiles_.clear();
								blockedTargets_.clear();
								blockedCarries_.clear();
							}
							break;
						}
					}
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
			else if(const auto * sold = std::get_if<Sold>(&ev))
			{
				if(sold->done)
					++soldCount;
			}
		}

		if(!herald.sawMore() && arrivedCount == 0 && blockedCount == 0 && soldCount == 0)
			break;
	}
	return total;
}

}
