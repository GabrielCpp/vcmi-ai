#include "vanguard/utility/utility.h"

#include "vanguard/bridge/herald.h"
#include "vanguard/utility/curves.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>

namespace vanguard::sim
{
namespace
{

double resourceGoldEquiv(const Resources & res)
{
	return static_cast<double>(goldValue(res));
}

double placeRawValue(const PlaceSpec & p, double urgencyWeight)
{
	double once = resourceGoldEquiv(p.gift.once);
	double daily = resourceGoldEquiv(p.gift.daily);
	double units = 0.0;
	for(const Units & u : p.gift.units)
		units += static_cast<double>(std::max(0, u.growth)) * static_cast<double>(std::max<int64_t>(1, u.unitStrength)) * 0.6;
	double expVal = static_cast<double>(p.gift.experience) * 0.5;
	double mightVal = std::max(0.0, p.gift.might - 1.0) * 1500.0;
	double renewalFactor = 1.0;
	if(p.renewal == Renewal::Owned)
		renewalFactor = 1.0 + 1.5 * std::max(0.1, urgencyWeight);
	else if(p.renewal == Renewal::Weekly)
		renewalFactor = 1.0 + 0.8 * std::max(0.1, urgencyWeight);
	return std::max(0.0, once + daily * 10.0 * renewalFactor + units + expVal + mightVal);
}

int64_t heroRawForce(const HeroSpec & h)
{
	return static_cast<int64_t>(std::max(0.0, static_cast<double>(h.army.total()) * std::max(0.1, h.might)));
}

int64_t townGarrisonForce(const TownSpec & t)
{
	return std::max<int64_t>(0, t.garrison.total());
}

HeroProfileWeights weightsFromOptions(const UtilityOptions & opts)
{
	return opts.profileWeights;
}

double computeLambdaGold(const Start & start, const UtilityOptions & opts)
{
	double queuedCost = 0.0;
	for(const TownSpec & t : start.towns)
	{
		if(!t.held || t.builtToday)
			continue;
		for(const BuildingSpec & b : t.buildings)
		{
			if(b.built)
				continue;
			if(b.daily[Res::Gold] > 0 || b.level >= 0 || b.fort > 0)
			{
				queuedCost += resourceGoldEquiv(b.cost);
				break;
			}
		}
	}
	Resources income;
	for(const TownSpec & t : start.towns)
	{
		if(!t.held)
			continue;
		for(const BuildingSpec & b : t.buildings)
			if(b.built)
				income += b.daily;
	}
	for(const PlaceSpec & p : start.places)
		if(p.owner == Owner::Us)
			income += p.gift.daily;
	const double dailyIncome = std::max(500.0, resourceGoldEquiv(income));
	const double liquid = std::max(0.0, static_cast<double>(start.purse[Res::Gold])) + dailyIncome;
	const double ratio = queuedCost / std::max(1.0, liquid);
	return ResponseCurve::logistic(std::max(0.2, opts.curveSlope), 1.0).evaluate(ratio);
}

double computeLambdaTempo(const Start & start, const UtilityOptions & opts)
{
	int64_t leadForce = 1;
	for(const HeroSpec & h : start.heroes)
		leadForce = std::max(leadForce, heroRawForce(h));
	int64_t guardSum = 0;
	int guardCount = 0;
	for(const PlaceSpec & p : start.places)
	{
		if(p.owner == Owner::Us || p.spent || p.guard <= 0)
			continue;
		guardSum += p.guard;
		++guardCount;
	}
	const double avgGuard = guardCount > 0 ? static_cast<double>(guardSum) / static_cast<double>(guardCount) : 0.0;
	const double pressure = (avgGuard / static_cast<double>(std::max<int64_t>(1, leadForce))) * std::max(0.1, opts.urgencyWeight);
	return ResponseCurve::logistic(std::max(0.2, opts.curveSlope), 1.0).evaluate(pressure);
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

UtilityActionKind actionKindForPlace(const PlaceSpec & p)
{
	if(p.guard > 0)
		return UtilityActionKind::StrikeGuard;
	if(p.gift.daily[Res::Gold] > 0 || p.renewal == Renewal::Owned)
		return UtilityActionKind::MineCapture;
	if(!p.gift.units.empty())
		return UtilityActionKind::FlagDwelling;
	if(p.gift.might > 1.0 || p.gift.experience > 0)
		return UtilityActionKind::VisitBoost;
	return UtilityActionKind::Collect;
}

double travelDaysForHero(const HeroSpec & hero, const Atlas & atlas, Node from, Node to, const HeroProfile & profile)
{
	const int cost = atlas.far(from, to);
	if(cost < 0 || cost >= std::numeric_limits<int>::max() / 4)
		return -1.0;
	const double daily = std::max(100.0, static_cast<double>(hero.daily));
	double rawDays = static_cast<double>(cost) / daily;
	if(profile.hasTownPortal)
		rawDays = std::max(0.1, rawDays * (1.0 - 0.35 * profile.spellLeverage));
	return std::max(0.1, rawDays / std::max(0.5, profile.travelDecayScale));
}

int maxAffordable(const Resources & purse, const Resources & unitCost, int available)
{
	if(available <= 0)
		return 0;
	int cap = available;
	for(int i = 0; i < ResCount; ++i)
	{
		if(unitCost.amount[i] <= 0)
			continue;
		if(purse.amount[i] < unitCost.amount[i])
			return 0;
		const int64_t fit = purse.amount[i] / unitCost.amount[i];
		cap = std::min(cap, static_cast<int>(fit));
	}
	return std::max(0, cap);
}

}

std::string UtilityDiagnostics::signature() const
{
	std::ostringstream os;
	for(const UtilityCandidate & c : chosenHeroCandidates)
		os << "H" << c.actor << ":" << static_cast<int>(c.kind) << ":" << c.node << ",";
	os << "|";
	for(const UtilityCandidate & c : chosenEconomyCandidates)
		os << "E" << c.seat << ":" << static_cast<int>(c.kind) << ":" << c.building << ":" << c.level << ",";
	return os.str();
}

UtilityPlanner::UtilityPlanner(Scout scout, std::shared_ptr<Meeting> odds, UtilityOptions options)
	: scout_(std::move(scout))
	, odds_(std::move(odds))
	, options_(options)
{
	if(!odds_)
		odds_ = std::make_shared<RatioOdds>();
}

std::vector<Order> UtilityPlanner::planDayWithAtlas(const Start & start, const Atlas & atlas)
{
	const auto t0 = std::chrono::steady_clock::now();
	diagnostics_ = UtilityDiagnostics{};
	diagnostics_.lambdaGold = computeLambdaGold(start, options_);
	diagnostics_.lambdaTempo = computeLambdaTempo(start, options_);
	claimedNodesToday_.clear();

	std::vector<Order> orders;
	Resources purse = start.purse;

	int leadIdx = 0;
	int64_t bestForce = -1;
	for(size_t i = 0; i < start.heroes.size(); ++i)
	{
		const int64_t f = heroRawForce(start.heroes[i]);
		if(f > bestForce)
		{
			bestForce = f;
			leadIdx = static_cast<int>(i);
		}
	}

	if(start.day != lastDay_)
	{
		lastDay_ = start.day;
		haltedToday_.clear();
		visitedToday_.clear();
		failedBuildsToday_.clear();
	}

	std::vector<UtilityCandidate> econCandidates;
	const double slope = std::max(0.2, options_.curveSlope);
	for(size_t s = 0; s < start.towns.size(); ++s)
	{
		const TownSpec & town = start.towns[s];
		if(!town.held)
			continue;
		const FactionProfile fp = buildFactionProfile(town, options_.urgencyWeight);

		if(!town.builtToday)
		{
			for(const BuildingSpec & b : town.buildings)
			{
				if(b.built || !prerequisitesMet(town, b) || !purse.covers(b.cost) || failedBuildsToday_.count({town.id, b.id}))
					continue;
				double npv = 0.0;
				if(b.daily[Res::Gold] > 0)
					npv += static_cast<double>(b.daily[Res::Gold]) * 14.0 * (0.5 + 0.5 * diagnostics_.lambdaGold);
				if(b.level >= 0 && b.growth > 0)
					npv += static_cast<double>(b.growth) * static_cast<double>(std::max<int64_t>(1, b.unitStrength)) * fp.dwellingUrgency;
				if(b.fort > 0)
					npv += 2200.0 * fp.fortUrgency * (0.4 + 0.6 * diagnostics_.lambdaTempo);
				if(b.guild > 0)
					npv += 1200.0 * static_cast<double>(b.guild) * (0.3 + 0.7 * options_.profileWeights.earthMagicWeight);
				if(b.market)
					npv += 600.0 * diagnostics_.lambdaGold;
				const double cost = std::max(1.0, resourceGoldEquiv(b.cost));
				const double value = ResponseCurve::logistic(slope, 0.8).evaluate(npv / cost);
				const double coverage = ResponseCurve::linear(1.0, 0.0, 0.0).evaluate(static_cast<double>(purse[Res::Gold]) / cost);
				UtilityCandidate c;
				c.kind = UtilityActionKind::BuildStructure;
				c.seat = static_cast<int>(s);
				c.building = b.id;
				c.rawValue = npv;
				c.reasonScore = 1.0;
				c.valueScore = compensatedGeometricMean({value, std::max(0.15, coverage)});
				c.utility = dualUtility(c.reasonScore, c.valueScore);
				econCandidates.push_back(c);
			}
		}

		for(size_t lvl = 0; lvl < town.waiting.size(); ++lvl)
		{
			const int avail = town.waiting[lvl];
			if(avail <= 0)
				continue;
			Resources unitCost;
			int64_t unitStr = 10;
			bool foundSpec = false;
			for(const BuildingSpec & b : town.buildings)
			{
				if(b.built && b.level == static_cast<int>(lvl))
				{
					unitCost = b.unitCost;
					unitStr = std::max<int64_t>(1, b.unitStrength);
					foundSpec = true;
				}
			}
			if(!foundSpec)
				continue;
			const int canBuy = maxAffordable(purse, unitCost, avail);
			if(canBuy <= 0)
				continue;
			const double totalCost = std::max(1.0, resourceGoldEquiv(unitCost) * static_cast<double>(canBuy));
			const double strGain = static_cast<double>(unitStr) * static_cast<double>(canBuy);
			const double tempoScore = ResponseCurve::logistic(slope, 0.6).evaluate((strGain / totalCost) * (0.5 + diagnostics_.lambdaTempo));
			UtilityCandidate c;
			c.kind = UtilityActionKind::RecruitUnits;
			c.seat = static_cast<int>(s);
			c.level = static_cast<int>(lvl);
			c.count = canBuy;
			c.rawValue = strGain;
			c.reasonScore = 1.0;
			c.valueScore = tempoScore;
			c.utility = dualUtility(c.reasonScore, c.valueScore);
			econCandidates.push_back(c);
		}

		if(!town.tavernEmpty && purse.covers(start.rules.hireCost))
		{
			const double heroRatio = 1.0 / static_cast<double>(std::max<size_t>(1, start.heroes.size()));
			const double hireVal = ResponseCurve::logistic(slope, 0.35).evaluate(heroRatio * options_.urgencyWeight);
			UtilityCandidate c;
			c.kind = UtilityActionKind::HireHero;
			c.seat = static_cast<int>(s);
			c.rawValue = 1500.0 * heroRatio;
			c.reasonScore = 1.0;
			c.valueScore = hireVal;
			c.utility = dualUtility(c.reasonScore, c.valueScore);
			econCandidates.push_back(c);
		}

		if(town.guild > 0 && static_cast<int>(start.heroes.size()) > leadIdx && !start.heroes[leadIdx].book)
		{
			UtilityCandidate c;
			c.kind = UtilityActionKind::BuySpellbook;
			c.actor = leadIdx;
			c.seat = static_cast<int>(s);
			c.rawValue = 1800.0 * std::max(0.2, options_.profileWeights.earthMagicWeight);
			c.reasonScore = 1.0;
			c.valueScore = ResponseCurve::logistic(slope, 0.5).evaluate(0.8 * options_.profileWeights.earthMagicWeight);
			c.utility = dualUtility(c.reasonScore, c.valueScore);
			econCandidates.push_back(c);
		}
	}

	std::sort(econCandidates.begin(), econCandidates.end(), [](const UtilityCandidate & a, const UtilityCandidate & b)
	{
		return a.utility > b.utility;
	});

	std::set<int> builtSeats;
	std::set<int> studiedActors;
	for(const UtilityCandidate & c : econCandidates)
	{
		if(c.kind == UtilityActionKind::BuildStructure)
		{
			if(builtSeats.count(c.seat))
				continue;
			const TownSpec & town = start.towns[c.seat];
			for(size_t bIdx = 0; bIdx < town.buildings.size(); ++bIdx)
			{
				const BuildingSpec & b = town.buildings[bIdx];
				if(b.id == c.building && purse.covers(b.cost))
				{
					orders.emplace_back(Raise{c.seat, static_cast<int>(bIdx)});
					purse -= b.cost;
					builtSeats.insert(c.seat);
					diagnostics_.chosenEconomyCandidates.push_back(c);
					diagnostics_.chosenUtilitySum += c.utility;
					break;
				}
			}
		}
		else if(c.kind == UtilityActionKind::RecruitUnits)
		{
			const TownSpec & town = start.towns[c.seat];
			Resources unitCost;
			bool foundSpec = false;
			for(const BuildingSpec & b : town.buildings)
			{
				if(b.built && b.level == c.level)
				{
					unitCost = b.unitCost;
					foundSpec = true;
				}
			}
			if(!foundSpec)
				continue;
			const int canBuy = maxAffordable(purse, unitCost, c.count);
			if(canBuy <= 0)
				continue;
			Resources totalCost;
			for(int i = 0; i < ResCount; ++i)
				totalCost.amount[i] = unitCost.amount[i] * canBuy;
			orders.emplace_back(Levy{c.seat, c.level, canBuy});
			purse -= totalCost;
			UtilityCandidate actual = c;
			actual.count = canBuy;
			diagnostics_.chosenEconomyCandidates.push_back(actual);
			diagnostics_.chosenUtilitySum += c.utility;
		}
		else if(c.kind == UtilityActionKind::HireHero && start.heroes.size() < 4 && purse.covers(start.rules.hireCost))
		{
			orders.emplace_back(Call{c.seat});
			purse -= start.rules.hireCost;
			diagnostics_.chosenEconomyCandidates.push_back(c);
			diagnostics_.chosenUtilitySum += c.utility;
		}
		else if(c.kind == UtilityActionKind::BuySpellbook && !studiedActors.count(c.actor))
		{
			if(purse[Res::Gold] < start.rules.bookCost)
				continue;
			orders.emplace_back(Study{c.actor, c.seat});
			purse[Res::Gold] -= start.rules.bookCost;
			studiedActors.insert(c.actor);
			diagnostics_.chosenEconomyCandidates.push_back(c);
			diagnostics_.chosenUtilitySum += c.utility;
		}
	}

	const HeroProfileWeights hWeights = weightsFromOptions(options_);
	for(size_t hIdx = 0; hIdx < start.heroes.size(); ++hIdx)
	{
		const HeroSpec & hero = start.heroes[hIdx];
		if(hero.points <= 0 || haltedToday_.count(hero.id))
			continue;
		const HeroProfile profile = buildHeroProfile(hero, hWeights);
		const Node origin = atlas.campNode(static_cast<int>(hIdx));
		if(origin == NoNode)
			continue;

		const int64_t heroForce = std::max<int64_t>(1, heroRawForce(hero));
		std::vector<UtilityCandidate> heroCandidates;
		heroCandidates.reserve(static_cast<size_t>(std::max(1, options_.maxTargetsPerHero)));

		double maxRate = 1.0;
		struct RawEntry
		{
			UtilityCandidate c;
			double winChance = 1.0;
			double targetWinChance = 1.0;
			double rawDays = 1.0;
			double synergy = 0.5;
		};
		std::vector<RawEntry> raw;
		raw.reserve(start.places.size());

		for(size_t pIdx = 0; pIdx < start.places.size(); ++pIdx)
		{
			const PlaceSpec & p = start.places[pIdx];
			if(p.owner == Owner::Us || p.spent || visitedToday_.count(p.tile))
				continue;
			if(blockedLegs_.count({hero.id, hero.tile, p.tile}))
				continue;
			const Node target = atlas.placeNode(static_cast<int>(pIdx));
			if(target == NoNode || target == origin || claimedNodesToday_.count(target))
				continue;

			const double days = travelDaysForHero(hero, atlas, origin, target, profile);
			if(days < 0.0)
				continue;

			double winChance = 1.0;
			bool hasGuard = p.guard > 0;
			if(p.guard > 0)
			{
				winChance = odds_->chance(heroForce, p.guard);
				winChance = std::clamp(winChance + profile.necromancyLift * (1.0 - winChance), 0.0, 1.0);
			}

			const double rawVal = placeRawValue(p, options_.urgencyWeight);
			const double rate = rawVal / std::max(0.25, days);
			maxRate = std::max(maxRate, rate);

			RawEntry entry;
			entry.c.kind = hasGuard ? UtilityActionKind::StrikeGuard : actionKindForPlace(p);
			entry.c.actor = static_cast<int>(hIdx);
			entry.c.node = target;
			entry.c.rawValue = rawVal;
			entry.c.days = days;
			entry.c.payoffPerDay = rate;
			entry.winChance = winChance;
			entry.targetWinChance = winChance;
			entry.rawDays = days;
			entry.synergy = std::clamp(0.45 + profile.spellLeverage * 0.25 + profile.scoutingBonus * 0.2 + profile.artifactSynergy * 0.25, 0.05, 1.0);
			raw.push_back(entry);
		}

		std::sort(raw.begin(), raw.end(), [](const RawEntry & a, const RawEntry & b)
		{
			return a.c.payoffPerDay > b.c.payoffPerDay;
		});
		if(static_cast<int>(raw.size()) > options_.maxTargetsPerHero)
			raw.resize(static_cast<size_t>(std::max(1, options_.maxTargetsPerHero)));

		for(RawEntry & e : raw)
		{
			Node cur = origin;
			const int maxHops = std::min(atlas.size(), 64);
			for(int hop = 0; hop < maxHops && cur != e.c.node && cur != NoNode; ++hop)
			{
				const Node nxt = atlas.next(cur, e.c.node);
				if(nxt == NoNode || nxt == cur)
					break;
				if(const Way * way = atlas.way(cur, nxt))
				{
					for(const Stop & st : atlas.stops(*way))
					{
						if(const PlaceSpec * gp = atlas.place(st.guard); gp && gp->guard > 0 && !gp->spent && gp->owner != Owner::Us)
						{
							e.c.kind = UtilityActionKind::StrikeGuard;
							double legChance = odds_->chance(heroForce, gp->guard);
							legChance = std::clamp(legChance + profile.necromancyLift * (1.0 - legChance), 0.0, 1.0);
							e.winChance *= legChance;
						}
					}
				}
				cur = nxt;
			}
		}

		const auto survivalCurve = ResponseCurve::logistic(slope * 4.0, std::clamp(options_.caution, 0.1, 0.99));
		const auto strikeCurve = ResponseCurve::logistic(slope * 2.5, std::clamp(options_.strikeBar, 0.1, 0.99));
		const double survivalCeil = std::max(1e-6, survivalCurve.evaluate(1.0));
		const double strikeCeil = std::max(1e-6, strikeCurve.evaluate(1.0));
		const auto proximityCurve = ResponseCurve::inverse(10.0 * profile.travelDecayScale, 1.0);
		const auto tempoCurve = ResponseCurve::logistic(slope, 0.5);

		auto prevIt = prevHeroTarget_.find(static_cast<int>(hIdx));
		const Node prevTarget = (prevIt == prevHeroTarget_.end()) ? NoNode : prevIt->second;

		for(RawEntry & e : raw)
		{
			const double normPayoff = std::clamp(e.c.payoffPerDay / std::max(1.0, maxRate), 0.01, 1.0);
			const double survival = std::clamp(survivalCurve.evaluate(e.winChance) / survivalCeil, 0.02, 1.0);
			const double prox = std::max(0.05, proximityCurve.evaluate(e.rawDays));
			const double tempo = tempoCurve.evaluate(normPayoff * (0.6 + 0.4 * options_.urgencyWeight));
			const double strikeReadiness = (e.c.kind == UtilityActionKind::StrikeGuard)
				? std::clamp(strikeCurve.evaluate(e.targetWinChance) / strikeCeil, 0.05, 1.0)
				: 1.0;

			e.c.reasonScore = survival;
			e.c.valueScore = compensatedGeometricMean({normPayoff, prox, tempo, e.synergy}) * strikeReadiness;
			const double baseUtil = dualUtility(e.c.reasonScore, e.c.valueScore);
			e.c.utility = applyInertia(baseUtil, e.c.node == prevTarget, options_.inertiaWeight);
			heroCandidates.push_back(e.c);
			diagnostics_.feasibleHeroCandidates.push_back(e.c);
		}

		if(heroCandidates.empty())
			continue;

		std::sort(heroCandidates.begin(), heroCandidates.end(), [](const UtilityCandidate & a, const UtilityCandidate & b)
		{
			if(a.utility != b.utility)
				return a.utility > b.utility;
			return a.payoffPerDay > b.payoffPerDay;
		});

		const UtilityCandidate & best = heroCandidates.front();
		claimedNodesToday_.insert(best.node);
		prevHeroTarget_[static_cast<int>(hIdx)] = best.node;
		diagnostics_.chosenHeroCandidates.push_back(best);
		diagnostics_.chosenUtilitySum += best.utility;

		if(best.kind == UtilityActionKind::Carry)
			orders.emplace_back(Carry{static_cast<int>(hIdx), leadIdx});
		else
			orders.emplace_back(Leg{static_cast<int>(hIdx), best.node, false});
	}

	if(orders.empty() && !start.heroes.empty() && !start.towns.empty())
	{
		const int64_t g = townGarrisonForce(start.towns.front());
		if(g > 0 && heroRawForce(start.heroes.front()) > 0)
			orders.emplace_back(Station{0, 0});
	}

	const auto t1 = std::chrono::steady_clock::now();
	diagnostics_.evalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
	return orders;
}

TurnReport UtilityPlanner::takeTurn(Game & game)
{
	TurnReport total;
	for(int round = 0; round < std::max(1, options_.rounds); ++round)
	{
		const Start st = scout_();
		const Atlas atlas(st);
		const auto orders = planDayWithAtlas(st, atlas);
		if(orders.empty())
			break;

		int leadIdx = 0;
		int64_t bestForce = -1;
		for(size_t i = 0; i < st.heroes.size(); ++i)
		{
			const int64_t f = heroRawForce(st.heroes[i]);
			if(f > bestForce)
			{
				bestForce = f;
				leadIdx = static_cast<int>(i);
			}
		}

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
				Tile heroOrigin = stp->aim.tile;
				for(const HeroSpec & h : st.heroes)
				{
					if(h.id == stp->aim.hero)
					{
						heroOrigin = h.tile;
						break;
					}
				}
				if(stp->result == MoveResult::Stuck)
				{
					if(blockedLegs_.insert({stp->aim.hero, heroOrigin, stp->aim.tile}).second)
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
