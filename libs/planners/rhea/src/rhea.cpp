#include "vanguard/rhea/rhea.h"

#include "vanguard/bridge/herald.h"

#include <algorithm>
#include <chrono>
#include <numeric>
#include <random>
#include <sstream>

namespace vanguard::sim
{
namespace
{

int sampleWeightedSlot(const std::vector<CandidateEntry> & entries, std::mt19937_64 & rng)
{
	if(entries.empty())
		return -1;
	double sum = 0.0;
	for(const CandidateEntry & e : entries)
		sum += std::max(0.01, e.priorWeight);
	std::uniform_real_distribution<double> dist(0.0, sum);
	double pick = dist(rng);
	for(size_t i = 0; i < entries.size(); ++i)
	{
		pick -= std::max(0.01, entries[i].priorWeight);
		if(pick <= 0.0)
			return static_cast<int>(i);
	}
	return static_cast<int>(entries.size() - 1);
}

Genome makeRandomGenome(const CandidateSet & cs, int horizon, std::mt19937_64 & rng)
{
	Genome g;
	g.heroes.resize(cs.byHero.size());
	for(size_t h = 0; h < cs.byHero.size(); ++h)
	{
		g.heroes[h].resize(static_cast<size_t>(horizon));
		const auto & entries = cs.byHero[h].entries;
		if(entries.empty())
			continue;
		for(int t = 0; t < horizon; ++t)
		{
			const int slot = sampleWeightedSlot(entries, rng);
			g.heroes[h][static_cast<size_t>(t)] = {entries[static_cast<size_t>(slot)].kind, slot};
		}
	}
	g.towns.resize(cs.townSeats.size());
	for(size_t ti = 0; ti < cs.townSeats.size(); ++ti)
	{
		const int n = static_cast<int>(cs.feasibleBuildIndices[ti].size());
		if(n > 0)
		{
			std::uniform_int_distribution<int> d(0, n - 1);
			g.towns[ti].priority = d(rng);
		}
	}
	return g;
}

Genome makeGreedyGenome(const CandidateSet & cs, int horizon)
{
	Genome g;
	g.heroes.resize(cs.byHero.size());
	for(size_t h = 0; h < cs.byHero.size(); ++h)
	{
		g.heroes[h].resize(static_cast<size_t>(horizon));
		const auto & entries = cs.byHero[h].entries;
		if(entries.empty())
			continue;
		for(int t = 0; t < horizon; ++t)
		{
			const int slot = t % static_cast<int>(entries.size());
			g.heroes[h][static_cast<size_t>(t)] = {entries[static_cast<size_t>(slot)].kind, slot};
		}
	}
	g.towns.resize(cs.townSeats.size());
	return g;
}

Genome shiftWarmStart(const Genome & prev, const CandidateSet & cs, int horizon, std::mt19937_64 & rng)
{
	Genome g = makeRandomGenome(cs, horizon, rng);
	const size_t nh = std::min(prev.heroes.size(), g.heroes.size());
	for(size_t h = 0; h < nh; ++h)
	{
		const auto & entries = cs.byHero[h].entries;
		if(entries.empty())
			continue;
		for(int t = 0; t + 1 < horizon && t + 1 < static_cast<int>(prev.heroes[h].size()); ++t)
		{
			const int s = prev.heroes[h][static_cast<size_t>(t + 1)].slot;
			if(s >= 0 && s < static_cast<int>(entries.size()))
				g.heroes[h][static_cast<size_t>(t)] = {entries[static_cast<size_t>(s)].kind, s};
		}
	}
	return g;
}

Genome crossover(const Genome & a, const Genome & b, double rate, std::mt19937_64 & rng)
{
	Genome child = a;
	std::uniform_real_distribution<double> u(0.0, 1.0);
	for(size_t h = 0; h < child.heroes.size() && h < b.heroes.size(); ++h)
	{
		if(u(rng) < rate)
			child.heroes[h] = b.heroes[h];
	}
	for(size_t t = 0; t < child.towns.size() && t < b.towns.size(); ++t)
	{
		if(u(rng) < rate)
			child.towns[t] = b.towns[t];
	}
	return child;
}

void mutate(Genome & g, const CandidateSet & cs, double rate, std::mt19937_64 & rng)
{
	std::uniform_real_distribution<double> u(0.0, 1.0);
	for(size_t h = 0; h < g.heroes.size() && h < cs.byHero.size(); ++h)
	{
		const auto & entries = cs.byHero[h].entries;
		if(entries.empty())
			continue;
		auto & seq = g.heroes[h];
		for(size_t t = 0; t < seq.size(); ++t)
		{
			if(u(rng) >= rate)
				continue;
			if(t + 1 < seq.size() && u(rng) < 0.35)
			{
				std::swap(seq[t], seq[t + 1]);
			}
			else
			{
				const int slot = sampleWeightedSlot(entries, rng);
				seq[t] = {entries[static_cast<size_t>(slot)].kind, slot};
			}
		}
	}
	for(size_t ti = 0; ti < g.towns.size() && ti < cs.feasibleBuildIndices.size(); ++ti)
	{
		const int n = static_cast<int>(cs.feasibleBuildIndices[ti].size());
		if(n > 1 && u(rng) < rate)
		{
			std::uniform_int_distribution<int> d(0, n - 1);
			g.towns[ti].priority = d(rng);
		}
	}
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
		cap = std::min(cap, static_cast<int>(purse.amount[i] / unitCost.amount[i]));
	}
	return std::max(0, cap);
}

}

std::string RheaDiagnostics::signature() const
{
	std::ostringstream os;
	for(size_t h = 0; h < bestGenome.heroes.size(); ++h)
	{
		os << "H" << h << "[";
		for(const HeroGene & gene : bestGenome.heroes[h])
			os << static_cast<int>(gene.kind) << ":" << gene.slot << ",";
		os << "]";
	}
	os << "|";
	for(size_t t = 0; t < bestGenome.towns.size(); ++t)
		os << "T" << t << ":" << bestGenome.towns[t].priority << ",";
	return os.str();
}

RheaPlanner::RheaPlanner(Scout scout, std::shared_ptr<Meeting> odds, RheaOptions options)
	: scout_(std::move(scout))
	, odds_(std::move(odds))
	, options_(options)
{
	if(!odds_)
		odds_ = std::make_shared<RatioOdds>();
}

std::vector<Order> RheaPlanner::planDayWithAtlas(const Start & start, const Atlas & atlas)
{
	const auto t0 = std::chrono::steady_clock::now();
	diagnostics_ = RheaDiagnostics{};

	if(start.day != lastDay_)
	{
		lastDay_ = start.day;
		haltedToday_.clear();
		visitedToday_.clear();
		failedBuildsToday_.clear();
	}

	const int horizon = std::max(1, options_.horizon);
	const int popSize = std::max(2, options_.population);
	const int maxGen = std::max(1, options_.maxGenerations);
	const int maxRollouts = std::max(popSize, options_.maxRollouts);
	const int elite = std::clamp(options_.eliteCount, 1, popSize);
	const int tourn = std::clamp(options_.tournamentSize, 2, popSize);

	const CandidateSet cs = buildCandidateSet(
		start,
		atlas,
		*odds_,
		options_.weights,
		options_.maxCandidatesPerHero,
		haltedToday_,
		visitedToday_,
		failedBuildsToday_,
		blockedLegs_);

	std::mt19937_64 rng(options_.seed ^ static_cast<uint64_t>(start.day * 2654435761u));

	struct Individual
	{
		Genome genome;
		TerminalBreakdown breakdown;
	};

	std::vector<Individual> pop;
	pop.reserve(static_cast<size_t>(popSize));

	int rollouts = 0;
	auto evalAndWrap = [&](Genome g)
	{
		++rollouts;
		Individual ind;
		ind.breakdown = evaluateGenome(start, cs, g, *odds_, options_.weights, horizon);
		ind.genome = std::move(g);
		return ind;
	};

	pop.push_back(evalAndWrap(makeGreedyGenome(cs, horizon)));
	if(hasPrevGenome_ && static_cast<int>(pop.size()) < popSize)
		pop.push_back(evalAndWrap(shiftWarmStart(prevBestGenome_, cs, horizon, rng)));
	while(static_cast<int>(pop.size()) < popSize)
		pop.push_back(evalAndWrap(makeRandomGenome(cs, horizon, rng)));

	auto sortPop = [](std::vector<Individual> & p)
	{
		std::sort(p.begin(), p.end(), [](const Individual & a, const Individual & b)
		{
			return a.breakdown.total > b.breakdown.total;
		});
	};

	auto selectTournament = [&](const std::vector<Individual> & p) -> const Individual &
	{
		std::uniform_int_distribution<size_t> d(0, p.size() - 1);
		size_t bestIdx = d(rng);
		for(int k = 1; k < tourn; ++k)
		{
			const size_t idx = d(rng);
			if(p[idx].breakdown.total > p[bestIdx].breakdown.total)
				bestIdx = idx;
		}
		return p[bestIdx];
	};

	sortPop(pop);
	diagnostics_.generationBestHistory.push_back(pop.front().breakdown.total);

	int gen = 0;
	for(; gen < maxGen && rollouts < maxRollouts; ++gen)
	{
		const auto now = std::chrono::steady_clock::now();
		const double elapsedMs = std::chrono::duration<double, std::milli>(now - t0).count();
		if(elapsedMs >= static_cast<double>(std::max(1, options_.turnDeadlineMs)))
		{
			diagnostics_.deadlineHit = true;
			break;
		}

		std::vector<Individual> next;
		next.reserve(static_cast<size_t>(popSize));
		for(int e = 0; e < elite; ++e)
			next.push_back(pop[static_cast<size_t>(e)]);

		while(static_cast<int>(next.size()) < popSize && rollouts < maxRollouts)
		{
			const Individual & p1 = selectTournament(pop);
			const Individual & p2 = selectTournament(pop);
			Genome child = crossover(p1.genome, p2.genome, options_.crossoverRate, rng);
			mutate(child, cs, options_.mutationRate, rng);
			next.push_back(evalAndWrap(std::move(child)));
		}
		while(static_cast<int>(next.size()) < popSize)
			next.push_back(pop[next.size() % pop.size()]);

		sortPop(next);
		pop = std::move(next);
		diagnostics_.generationBestHistory.push_back(pop.front().breakdown.total);
	}

	const Individual & best = pop.front();
	diagnostics_.generations = gen + 1;
	diagnostics_.rollouts = rollouts;
	diagnostics_.bestFitness = best.breakdown.total;
	diagnostics_.bestBreakdown = best.breakdown;
	diagnostics_.bestGenome = best.genome;
	prevBestGenome_ = best.genome;
	hasPrevGenome_ = true;

	std::vector<Order> orders;
	Resources purse = start.purse;

	for(size_t ti = 0; ti < cs.townSeats.size() && ti < best.genome.towns.size(); ++ti)
	{
		const int seat = cs.townSeats[ti];
		const TownSpec & town = start.towns[seat];
		const auto & builds = cs.feasibleBuildIndices[ti];
		if(!town.builtToday && !builds.empty())
		{
			const int pick = best.genome.towns[ti].priority % static_cast<int>(builds.size());
			const int bIdx = builds[static_cast<size_t>(pick)];
			if(bIdx >= 0 && bIdx < static_cast<int>(town.buildings.size()) && purse.covers(town.buildings[bIdx].cost))
			{
				orders.emplace_back(Raise{seat, bIdx});
				purse -= town.buildings[bIdx].cost;
			}
		}

		int64_t goldReserve = 0;
		for(const BuildingSpec & b : town.buildings)
		{
			if(b.built || failedBuildsToday_.count({town.id, b.id}))
				continue;
			bool prereqs = true;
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
				{
					prereqs = false;
					break;
				}
			}
			if(!prereqs)
				continue;
			const int64_t gDaily = goldValue(b.daily);
			if(gDaily > 0 && b.cost[Res::Gold] > purse[Res::Gold])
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
			Resources spendable = purse;
			spendable[Res::Gold] = std::max<int64_t>(0, spendable[Res::Gold] - goldReserve);
			const int canBuy = maxAffordable(spendable, unitCost, avail);
			if(canBuy <= 0)
				continue;
			Resources total;
			for(int i = 0; i < ResCount; ++i)
				total.amount[i] = unitCost.amount[i] * canBuy;
			orders.emplace_back(Levy{seat, static_cast<int>(lvl), canBuy});
			purse -= total;
		}

		if(!town.tavernEmpty && start.heroes.size() < 4 && purse.covers(start.rules.hireCost))
		{
			orders.emplace_back(Call{seat});
			purse -= start.rules.hireCost;
		}
	}

	std::set<Node> claimedNodes;
	for(size_t hIdx = 0; hIdx < cs.byHero.size() && hIdx < best.genome.heroes.size(); ++hIdx)
	{
		const auto & entries = cs.byHero[hIdx].entries;
		if(entries.empty() || best.genome.heroes[hIdx].empty())
			continue;
		const int slot = best.genome.heroes[hIdx].front().slot;
		if(slot < 0 || slot >= static_cast<int>(entries.size()))
			continue;
		const CandidateEntry & e = entries[static_cast<size_t>(slot)];
		if(e.kind == MacroKind::Carry && e.targetHero >= 0)
		{
			orders.emplace_back(Carry{static_cast<int>(hIdx), e.targetHero});
		}
		else if(e.kind == MacroKind::Regroup && e.seatIndex >= 0 && e.seatIndex < static_cast<int>(start.towns.size()))
		{
			if(start.heroes[hIdx].tile == start.towns[e.seatIndex].tile)
				orders.emplace_back(Station{static_cast<int>(hIdx), e.seatIndex});
			else if(e.node != NoNode && !claimedNodes.count(e.node))
			{
				claimedNodes.insert(e.node);
				orders.emplace_back(Leg{static_cast<int>(hIdx), e.node, false});
			}
		}
		else if(e.node != NoNode && !claimedNodes.count(e.node))
		{
			claimedNodes.insert(e.node);
			orders.emplace_back(Leg{static_cast<int>(hIdx), e.node, false});
		}
	}

	const auto t1 = std::chrono::steady_clock::now();
	diagnostics_.evalMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
	return orders;
}

TurnReport RheaPlanner::takeTurn(Game & game)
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
			const int64_t f = static_cast<int64_t>(std::max(0.0, static_cast<double>(st.heroes[i].army.total()) * std::max(0.1, st.heroes[i].might)));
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
				if(stp->result == MoveResult::Stuck)
				{
					const auto targetKey = std::make_tuple(stp->aim.hero, -1, -1, -1, stp->aim.tile.x, stp->aim.tile.y, stp->aim.tile.z);
					if(blockedLegs_.insert(targetKey).second)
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
