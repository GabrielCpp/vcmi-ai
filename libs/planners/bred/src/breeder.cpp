#include "vanguard/bred/breeder.h"

#include <algorithm>
#include <chrono>
#include <initializer_list>
#include <cmath>
#include <limits>
#include <numeric>

namespace vanguard::sim
{

Pool poolFrom(const Atlas & atlas, const std::vector<uint8_t> & marks)
{
	Pool pool;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		if(info.kind == NodeKind::Lookout && info.unseen > 0 && !(marks[node] & (Known | Taken)) && (info.fog ? info.frontier : true))
			pool.fog.push_back(node);
		if(!(marks[node] & Known) || info.kind == NodeKind::Camp)
			continue;
		pool.known.push_back(node);
		if(info.kind == NodeKind::Place && !(marks[node] & (Taken | Ours | Fallen)))
			pool.left.push_back(node);
	}
	return pool;
}

namespace
{

constexpr int MostHeroes = 5;

class Dice
{
public:
	explicit Dice(uint64_t seed)
		: state(seed)
	{
	}

	int below(int count)
	{
		return count <= 0 ? 0 : static_cast<int>(splitmix(state) % static_cast<uint64_t>(count));
	}

	double between(double low, double high)
	{
		return low + (high - low) * unit(splitmix(state));
	}

	bool coin()
	{
		return below(2) == 0;
	}

private:
	uint64_t state;
};

Pool poolOf(const Season & season, const Plan & plan)
{
	const uint64_t seed = season.seeds.front();
	return poolFrom(season.rulebook.atlas(), season.marks(season.end(plan, seed), seed));
}

template<typename Gene>
void reshape(std::vector<Gene> & genes, Dice & dice, const Gene * fresh)
{
	int size = static_cast<int>(genes.size());
	int action = genes.empty() ? 0 : dice.below(4);
	if(action <= 1)
	{
		if(fresh)
			genes.insert(genes.begin() + dice.below(size + 1), *fresh);
	}
	else if(action == 2)
		genes.erase(genes.begin() + dice.below(size));
	else
		std::swap(genes[dice.below(size)], genes[dice.below(size)]);
}

void nudgeHabits(Habits & habits, const Rules & rules, Dice & dice)
{
	switch(dice.below(10))
	{
	case 0:
		habits.caution = std::clamp(habits.caution + dice.between(-0.2, 0.2), CautionFloor, 0.999);
		break;
	case 1:
		habits.explore *= std::exp(dice.between(-1.0, 1.0));
		break;
	case 2:
		habits.armyGold *= std::exp(dice.between(-0.7, 0.7));
		break;
	case 3:
		habits.experienceGold *= std::exp(dice.between(-1.0, 1.0));
		break;
	case 4:
		habits.reserve = 500 * dice.below(9);
		break;
	case 5:
		habits.heroes = std::clamp(habits.heroes + (dice.coin() ? 1 : -1), 1, std::clamp(rules.heroCap, 1, MostHeroes));
		break;
	case 6:
		habits.dwell = !habits.dwell;
		break;
	case 7:
		habits.book = !habits.book;
		break;
	case 8:
		habits.forge = !habits.forge;
		break;
	default:
		habits.learn = !habits.learn;
		break;
	}
}

void changeBuilds(Plan & plan, const Start & start, Dice & dice)
{
	if(start.towns.empty())
		return;
	int seat = dice.below(static_cast<int>(start.towns.size()));
	if(static_cast<int>(plan.builds.size()) <= seat)
		plan.builds.resize(seat + 1);
	const std::vector<BuildingSpec> & buildings = start.towns[seat].buildings;
	int goal = dice.below(static_cast<int>(buildings.size()));
	bool open = !buildings.empty() && !buildings[goal].built;
	reshape(plan.builds[seat], dice, open ? &goal : nullptr);
}

void changeTargets(Plan & plan, const Pool & pool, Dice & dice)
{
	int captain = dice.below(std::max(1, plan.habits.heroes));
	if(static_cast<int>(plan.targets.size()) <= captain)
		plan.targets.resize(captain + 1);
	const std::vector<Node> * from = &pool.known;
	if(!pool.fog.empty() && dice.below(4) == 0)
		from = &pool.fog;
	else if(!pool.left.empty() && dice.coin())
		from = &pool.left;
	Target target;
	if(!from->empty())
		target.node = (*from)[dice.below(static_cast<int>(from->size()))];
	target.learn = dice.below(4) == 0;
	reshape(plan.targets[captain], dice, from->empty() ? nullptr : &target);
}

Plan mutate(Plan plan, const Start & start, const Pool & pool, Dice & dice)
{
	int changes = dice.below(3) == 0 ? 2 : 1;
	for(int i = 0; i < changes; ++i)
	{
		switch(dice.below(6))
		{
		case 0:
		case 1:
			nudgeHabits(plan.habits, start.rules, dice);
			break;
		case 2:
			changeBuilds(plan, start, dice);
			break;
		case 3:
			plan.lead = dice.below(static_cast<int>(start.heroes.size()) + 1) - 1;
			break;
		default:
			changeTargets(plan, pool, dice);
			break;
		}
	}
	return plan;
}

double sum(const std::vector<double> & values)
{
	return std::accumulate(values.begin(), values.end(), 0.0);
}

bool ahead(const Season & season, const Plan & child, const std::vector<double> & marks, std::vector<double> & scores, int & months)
{
	const int count = static_cast<int>(marks.size());
	const int probe = std::min(2, count);
	double lead = 0.0;
	for(int i = 0; i < count; ++i)
	{
		if(i >= static_cast<int>(scores.size()))
		{
			scores.push_back(season.month(child, season.seeds[i]));
			++months;
		}
		lead += scores[i] - marks[i];
		if(i + 1 == probe && lead <= 0.0)
			return false;
	}
	return lead > 0.0;
}

constexpr int HeroKinds = 3;
constexpr int SpendKinds = 3;

int kindOf(const Position & end)
{
	int heroes = 0;
	for(const Captain & captain : end.captains)
		heroes += captain.alive ? 1 : 0;
	double spent = static_cast<double>(end.tally.troopGold + end.tally.buildGold);
	double share = spent > 0.0 ? static_cast<double>(end.tally.troopGold) / spent : 0.0;
	int spend = share < 0.4 ? 0 : share < 0.6 ? 1 : 2;
	return (std::clamp(heroes, 1, HeroKinds) - 1) * SpendKinds + spend;
}

struct Elite
{
	Plan plan;
	std::vector<double> marks;
	Pool pool;
	double total = 0.0;
	bool filled = false;
};

Plan cross(Plan child, const Plan & other, Dice & dice)
{
	if(dice.coin())
		child.habits = other.habits;
	if(dice.coin())
		child.builds = other.builds;
	if(dice.coin())
		child.lead = other.lead;
	for(size_t captain = 0; captain < other.targets.size(); ++captain)
	{
		if(dice.coin())
			continue;
		if(child.targets.size() <= captain)
			child.targets.resize(captain + 1);
		child.targets[captain] = other.targets[captain];
	}
	return child;
}

}

const Land * Season::landOf(uint64_t seed) const
{
	return lands.empty() ? nullptr : lands[seed % lands.size()];
}

Month Season::played(const Plan & plan, uint64_t seed) const
{
	const Land * land = landOf(seed);
	Position position = land ? land->first : first;
	position.random = seed;
	std::vector<double> evenings;
	const Rulebook & rules = land ? land->rulebook : rulebook;
	const Evening note = [&](const Position & evening) { evenings.push_back(worth.of(rules, evening)); };
	Position end = play(rules, std::move(position), land ? land->named(plan) : plan, lastDay, note);
	if(evenings.empty())
		evenings.push_back(worth.of(rules, end));
	const double reckoned = reckoning.of(evenings);
	return {std::move(end), reckoned};
}

Position Season::end(const Plan & plan, uint64_t seed) const
{
	return played(plan, seed).end;
}

std::vector<uint8_t> Season::marks(const Position & end, uint64_t seed) const
{
	const Land * land = landOf(seed);
	return land ? land->marks(end, first) : end.marks;
}

double Season::month(const Plan & plan, uint64_t seed) const
{
	return played(plan, seed).worth;
}

double Season::score(const Plan & plan) const
{
	double total = 0.0;
	for(uint64_t seed : seeds)
		total += month(plan, seed);
	return seeds.empty() ? 0.0 : total / static_cast<double>(seeds.size());
}

Bred Evolution::breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const
{
	Bred best;
	best.plan = std::move(from);
	if(season.seeds.empty())
		return best;

	const Start & start = season.rulebook.atlas().start();
	const int count = static_cast<int>(season.seeds.size());
	Dice dice(seed);

	std::vector<double> marks;
	for(uint64_t each : season.seeds)
		marks.push_back(season.month(best.plan, each));
	best.months = count + 1;
	best.worth = sum(marks) / count;
	Pool pool = poolOf(season, best.plan);

	while(budget.covers(best.months + count + 1))
	{
		Plan child = mutate(best.plan, start, pool, dice);
		std::vector<double> scores;
		if(!ahead(season, child, marks, scores, best.months))
			continue;
		best.plan = std::move(child);
		marks = std::move(scores);
		best.worth = sum(marks) / count;
		++best.kept;
		++best.months;
		pool = poolOf(season, best.plan);
	}
	return best;
}

Bred Niches::breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const
{
	Bred best;
	best.plan = std::move(from);
	if(season.seeds.empty())
		return best;

	const Atlas & atlas = season.rulebook.atlas();
	const Start & start = atlas.start();
	const int count = static_cast<int>(season.seeds.size());
	Dice dice(seed);
	std::vector<Elite> elites(HeroKinds * SpendKinds);
	std::vector<int> filled;
	int top = -1;

	auto enter = [&](Plan child)
	{
		const Month month = season.played(child, season.seeds.front());
		const Position & end = month.end;
		++best.months;
		int kind = kindOf(end);
		Elite & elite = elites[kind];
		std::vector<double> scores{month.worth};
		if(elite.filled)
		{
			if(!ahead(season, child, elite.marks, scores, best.months))
				return;
		}
		else
		{
			for(int i = 1; i < count; ++i)
			{
				scores.push_back(season.month(child, season.seeds[i]));
				++best.months;
			}
			filled.push_back(kind);
		}
		double total = sum(scores);
		elite = Elite{std::move(child), std::move(scores), poolFrom(atlas, season.marks(end, season.seeds.front())), total, true};
		++best.kept;
		if(top < 0 || total > elites[top].total)
			top = kind;
	};

	if(season.lead >= 0)
		best.plan.lead = season.lead;
	enter(best.plan);
	best.kept = 0;
	while(budget.covers(best.months + count))
	{
		const int kinds = static_cast<int>(filled.size());
		const Elite & parent = elites[filled[dice.below(kinds)]];
		Plan child = parent.plan;
		if(kinds > 1 && dice.below(4) == 0)
			child = cross(std::move(child), elites[filled[dice.below(kinds)]].plan, dice);
		child = mutate(std::move(child), start, parent.pool, dice);
		if(season.lead >= 0)
			child.lead = season.lead;
		enter(std::move(child));
	}
	best.plan = elites[top].plan;
	best.worth = elites[top].total / count;
	best.kinds = static_cast<int>(filled.size());
	return best;
}

namespace
{

enum class Cut
{
	Few,
	Tail,
	Habit,
	Move,
	Share,
	Meeting
};

enum class Mend
{
	Any,
	Near,
	Build
};

constexpr int Cuts = 4;
constexpr int FlowCuts = 6;
constexpr int Mends = 3;

constexpr int Segment = 25;
constexpr double StartHeat = 0.02;
constexpr double EndHeat = 0.0002;
constexpr int StaleLimit = 1000;

struct Wheel
{
	std::vector<double> weights;
	std::vector<double> earned;
	std::vector<int> uses;

	explicit Wheel(int count)
		: weights(count, 1.0)
		, earned(count, 0.0)
		, uses(count, 0)
	{
	}

	int spin(Dice & dice) const
	{
		double total = sum(weights);
		double at = dice.between(0.0, total);
		for(size_t i = 0; i < weights.size(); ++i)
		{
			at -= weights[i];
			if(at <= 0.0)
				return static_cast<int>(i);
		}
		return static_cast<int>(weights.size()) - 1;
	}

	void reward(int index, double amount)
	{
		earned[index] += amount;
		++uses[index];
	}

	void turn()
	{
		for(size_t i = 0; i < weights.size(); ++i)
		{
			if(uses[i] > 0)
				weights[i] = std::max(0.1, 0.8 * weights[i] + 0.2 * earned[i] / uses[i]);
			earned[i] = 0.0;
			uses[i] = 0;
		}
	}
};

size_t goalCount(const Plan & plan)
{
	size_t total = 0;
	for(const std::vector<Target> & route : plan.targets)
		total += route.size();
	for(const std::vector<int> & queue : plan.builds)
		total += queue.size();
	return total;
}

struct Choice
{
	std::vector<Order> today;
	Rank rank;
};

struct Ladder
{
	std::vector<Choice> choices;

	void offer(std::vector<Order> today, const Plan & plan, double worth)
	{
		for(Choice & choice : choices)
		{
			if(choice.today != today)
				continue;
			if(worth > choice.rank.worth || (worth == choice.rank.worth && goalCount(plan) < goalCount(choice.rank.plan)))
				choice.rank = Rank{plan, worth};
			return;
		}
		choices.push_back(Choice{std::move(today), Rank{plan, worth}});
	}

	std::vector<Rank> top(int size) const
	{
		std::vector<Rank> ranks;
		for(const Choice & choice : choices)
			ranks.push_back(choice.rank);
		std::stable_sort(ranks.begin(), ranks.end(), [](const Rank & a, const Rank & b) { return a.worth > b.worth; });
		if(static_cast<int>(ranks.size()) > size)
			ranks.resize(size);
		return ranks;
	}
};

int captainsOf(const Plan & plan, const Start & start)
{
	return std::max({1, plan.habits.heroes, static_cast<int>(start.heroes.size())});
}

std::vector<Node> goalsOf(const Pool & pool)
{
	std::vector<Node> goals = pool.left;
	goals.insert(goals.end(), pool.fog.begin(), pool.fog.end());
	return goals;
}

Node anchorOf(const Season & season, const Plan & plan, int captain)
{
	if(captain < static_cast<int>(plan.targets.size()) && !plan.targets[captain].empty())
		return plan.targets[captain].back().node;
	if(captain < static_cast<int>(season.first.captains.size()))
		return season.first.captains[captain].at;
	return NoNode;
}

int distance(const Atlas & atlas, Node from, Node to)
{
	if(from == NoNode || to == NoNode)
		return std::numeric_limits<int>::max() / 2;
	const Way * way = atlas.way(from, to);
	return way ? way->cost : std::numeric_limits<int>::max() / 2;
}

void cut(Plan & plan, Cut kind, const Start & start, int firstDay, int lastDay, Dice & dice)
{
	std::vector<std::pair<int, int>> items;
	for(size_t c = 0; c < plan.targets.size(); ++c)
		for(size_t i = 0; i < plan.targets[c].size(); ++i)
			items.emplace_back(static_cast<int>(c), static_cast<int>(i));
	switch(kind)
	{
	case Cut::Few:
	{
		int builds = 0;
		for(const std::vector<int> & queue : plan.builds)
			builds += static_cast<int>(queue.size());
		const int removals = 1 + dice.below(3);
		for(int r = 0; r < removals; ++r)
		{
			const int total = static_cast<int>(items.size()) + builds;
			if(total == 0)
				return;
			int pick = dice.below(total);
			if(pick < static_cast<int>(items.size()))
			{
				auto [c, i] = items[pick];
				plan.targets[c].erase(plan.targets[c].begin() + i);
				items.clear();
				for(size_t cc = 0; cc < plan.targets.size(); ++cc)
					for(size_t ii = 0; ii < plan.targets[cc].size(); ++ii)
						items.emplace_back(static_cast<int>(cc), static_cast<int>(ii));
				continue;
			}
			pick -= static_cast<int>(items.size());
			for(std::vector<int> & queue : plan.builds)
			{
				if(pick < static_cast<int>(queue.size()))
				{
					queue.erase(queue.begin() + pick);
					--builds;
					break;
				}
				pick -= static_cast<int>(queue.size());
			}
		}
		return;
	}
	case Cut::Tail:
	{
		if(items.empty())
			return;
		auto [c, i] = items[dice.below(static_cast<int>(items.size()))];
		plan.targets[c].erase(plan.targets[c].begin() + i, plan.targets[c].end());
		return;
	}
	case Cut::Habit:
		if(dice.below(5) == 0)
			plan.lead = dice.below(static_cast<int>(start.heroes.size()) + 1) - 1;
		else
			nudgeHabits(plan.habits, start.rules, dice);
		return;
	case Cut::Move:
	{
		if(items.empty())
			return;
		auto [c, i] = items[dice.below(static_cast<int>(items.size()))];
		const Target moved = plan.targets[c][i];
		plan.targets[c].erase(plan.targets[c].begin() + i);
		const int to = dice.below(captainsOf(plan, start));
		if(static_cast<int>(plan.targets.size()) <= to)
			plan.targets.resize(to + 1);
		plan.targets[to].insert(plan.targets[to].begin() + dice.below(static_cast<int>(plan.targets[to].size()) + 1), moved);
		return;
	}
	case Cut::Share:
	{
		const int captains = captainsOf(plan, start);
		if(plan.shares.empty())
		{
			plan.shares.assign(captains, 0);
			plan.shares[std::clamp(plan.lead, 0, captains - 1)] = 1;
			plan.hold = 0;
		}
		else if(static_cast<int>(plan.shares.size()) < captains)
			plan.shares.resize(captains, 0);
		constexpr int Weights[] = {0, 1, 2, 4};
		const int pick = dice.below(captains + 1);
		int & weight = pick == captains ? plan.hold : plan.shares[pick];
		weight = Weights[dice.below(4)];
		return;
	}
	case Cut::Meeting:
	{
		const int captains = captainsOf(plan, start);
		if(!plan.meets.empty() && dice.below(2) == 0)
		{
			plan.meets.erase(plan.meets.begin() + dice.below(static_cast<int>(plan.meets.size())));
			return;
		}
		if(captains < 2)
			return;
		const int giver = dice.below(captains);
		const int taker = (giver + 1 + dice.below(captains - 1)) % captains;
		plan.meets.push_back(Meet{firstDay + dice.below(std::max(1, lastDay - firstDay + 1)), giver, taker});
		return;
	}
	}
}

class Search
{
public:
	Search(const Season & season, const Budget & budget, uint64_t seed, Bred & best, std::vector<Opening> watched, bool flow = false)
		: season(season)
		, atlas(season.rulebook.atlas())
		, start(atlas.start())
		, budget(budget)
		, count(static_cast<int>(season.seeds.size()))
		, began(Budget::Clock::now())
		, dice(seed)
		, cuts(flow ? FlowCuts : Cuts)
		, mends(Mends)
		, best(best)
		, watched(std::move(watched))
		, opens(this->watched.size(), Rank{Plan{}, -std::numeric_limits<double>::infinity()})
	{
	}

	double score(const Plan & plan)
	{
		double total = 0.0;
		for(uint64_t each : season.seeds)
			total += season.month(plan, each);
		best.months += count;
		const double worth = total / count;
		Position morning = season.first;
		morning.random = season.seeds.front();
		std::vector<Order> orders = today(season.rulebook, morning, plan, season.lastDay);
		for(size_t w = 0; w < watched.size(); ++w)
		{
			const int captain = watched[w].captain;
			const int seat = watched[w].seat;
			const bool calls = seat >= 0 && std::any_of(orders.begin(), orders.end(), [&](const Order & order) {
				const Call * call = std::get_if<Call>(&order);
				return call && call->seat == seat;
			});
			const bool heads = captain < static_cast<int>(plan.targets.size()) && !plan.targets[captain].empty() && plan.targets[captain].front().node == watched[w].goal;
			const bool walks = heads || std::any_of(orders.begin(), orders.end(), [&](const Order & order) {
				const Leg * leg = std::get_if<Leg>(&order);
				return leg && leg->captain == captain && leg->to == watched[w].goal;
			});
			if((seat >= 0 ? calls : walks) && worth > opens[w].worth)
				opens[w] = Rank{plan, worth};
		}
		ladder.offer(std::move(orders), plan, worth);
		if(worth > best.worth)
		{
			best.worth = worth;
			best.plan = plan;
			++best.kept;
		}
		return worth;
	}

	double fraction() const
	{
		double done = budget.months > 0 ? static_cast<double>(best.months) / budget.months : 1.0;
		if(budget.until)
		{
			const double whole = std::chrono::duration<double>(*budget.until - began).count();
			const double spent = std::chrono::duration<double>(Budget::Clock::now() - began).count();
			done = std::max(done, whole > 0.0 ? spent / whole : 1.0);
		}
		return std::clamp(done, 0.0, 1.0);
	}

	bool affords(int months) const
	{
		return budget.covers(best.months + months);
	}

	void run(Plan current, double currentWorth, const Opening & pinned, double until)
	{
		const double from = fraction();
		if(!affords(count + 4))
			return;
		std::vector<Node> goals = goalsOf(poolOf(season, current));
		++best.months;
		int iteration = 0;
		int stale = 0;
		while(affords(count + 3) && fraction() < until && stale < StaleLimit)
		{
			Plan child = current;
			const int cutKind = cuts.spin(dice);
			const int mendKind = mends.spin(dice);
			cut(child, static_cast<Cut>(cutKind), start, season.first.day, season.lastDay, dice);
			mend(child, static_cast<Mend>(mendKind), goals);
			pin(child, pinned);
			if(season.lead >= 0)
				child.lead = season.lead;
			if(child == current || !affords(count))
			{
				++stale;
				continue;
			}
			stale = 0;
			const double before = best.worth;
			const double worth = score(child);
			const double span = std::max(1e-9, until - from);
			const double heat = StartHeat * std::pow(EndHeat / StartHeat, std::clamp((fraction() - from) / span, 0.0, 1.0));
			const double change = (worth - currentWorth) / std::max(1.0, std::abs(currentWorth));
			double earned = 0.0;
			if(worth > before)
				earned = 6.0;
			else if(worth > currentWorth)
				earned = 3.0;
			else if(dice.between(0.0, 1.0) < std::exp(change / heat))
				earned = 1.0;
			if(earned > 0.0)
			{
				current = std::move(child);
				currentWorth = worth;
				goals = goalsOf(poolOf(season, current));
				++best.months;
			}
			cuts.reward(cutKind, earned);
			mends.reward(mendKind, earned);
			if(++iteration % Segment == 0)
			{
				cuts.turn();
				mends.turn();
			}
		}
	}

	std::vector<Opening> openings(const Plan & plan, int perHero)
	{
		if(!affords(count + 1))
			return {};
		const std::vector<Node> goals = goalsOf(poolOf(season, plan));
		++best.months;
		std::vector<Opening> found;
		for(int c = 0; c < static_cast<int>(start.heroes.size()) && c < static_cast<int>(season.first.captains.size()); ++c)
		{
			const Captain & hero = season.first.captains[c];
			if(!hero.alive)
				continue;
			const Node first = c < static_cast<int>(plan.targets.size()) && !plan.targets[c].empty() ? plan.targets[c].front().node : NoNode;
			std::vector<std::pair<int, Node>> near;
			for(Node goal : goals)
				if(goal != first)
					near.emplace_back(distance(atlas, hero.at, goal), goal);
			std::sort(near.begin(), near.end());
			for(int i = 0; i < perHero && i < static_cast<int>(near.size()); ++i)
				found.push_back(Opening{c, near[i].second});
		}
		if(!season.first.hiredToday && hiresLeft(season.first, plan.habits) && season.first.purse.covers(start.rules.hireCost))
			for(int s = 0; s < static_cast<int>(season.first.seats.size()); ++s)
				if(season.rulebook.holds(season.first, s))
					found.push_back(Opening{-1, NoNode, s});
		return found;
	}

	void pin(Plan & plan, const Opening & opening) const
	{
		if(opening.seat >= 0)
		{
			const Hiring today{start.day, opening.seat};
			if(std::find(plan.hires.begin(), plan.hires.end(), today) == plan.hires.end())
				plan.hires.push_back(today);
		}
		const int captain = opening.captain;
		const Node pinned = opening.goal;
		if(captain < 0 || pinned == NoNode)
			return;
		if(static_cast<int>(plan.targets.size()) <= captain)
			plan.targets.resize(captain + 1);
		std::vector<Target> & route = plan.targets[captain];
		if(!route.empty() && route.front().node == pinned)
			return;
		route.erase(std::remove_if(route.begin(), route.end(), [&](const Target & target) { return target.node == pinned; }), route.end());
		route.insert(route.begin(), Target{pinned, false});
	}

	void sweep(const Budget & whole)
	{
		const Plan winner = best.plan;
		std::vector<std::pair<int, int>> heads;
		for(int seat = 0; seat < static_cast<int>(start.towns.size()); ++seat)
			for(int b = 0; b < static_cast<int>(start.towns[seat].buildings.size()); ++b)
				if(!start.towns[seat].buildings[b].built && (seat >= static_cast<int>(winner.builds.size()) || winner.builds[seat].empty() || winner.builds[seat].front() != b))
					heads.emplace_back(seat, b);
		const size_t trials = static_cast<size_t>(std::max(1, (whole.months - budget.months) / std::max(1, count)));
		for(size_t i = 0; heads.size() > trials && i < trials; ++i)
			std::swap(heads[i], heads[i + static_cast<size_t>(dice.below(static_cast<int>(heads.size() - i)))]);
		if(heads.size() > trials)
			heads.resize(trials);
		for(const auto & [seat, building] : heads)
		{
			if(!whole.covers(best.months + count))
				break;
			Plan trial = winner;
			if(static_cast<int>(trial.builds.size()) <= seat)
				trial.builds.resize(seat + 1);
			trial.builds[seat].insert(trial.builds[seat].begin(), building);
			score(trial);
		}
	}

	Ladder ladder;

private:
	void mend(Plan & plan, Mend kind, const std::vector<Node> & goals)
	{
		const int captains = captainsOf(plan, start);
		if(kind == Mend::Build)
		{
			if(start.towns.empty())
				return;
			const int seat = dice.below(static_cast<int>(start.towns.size()));
			const std::vector<BuildingSpec> & buildings = start.towns[seat].buildings;
			std::vector<int> open;
			for(int b = 0; b < static_cast<int>(buildings.size()); ++b)
				if(!buildings[b].built)
					open.push_back(b);
			if(open.empty())
				return;
			if(static_cast<int>(plan.builds.size()) <= seat)
				plan.builds.resize(seat + 1);
			const int building = open[dice.below(static_cast<int>(open.size()))];
			const int slots = static_cast<int>(plan.builds[seat].size()) + 1;
			placeBest(plan, {0, dice.below(slots), slots - 1}, [&](Plan & trial, int at) { trial.builds[seat].insert(trial.builds[seat].begin() + std::min(at, static_cast<int>(trial.builds[seat].size())), building); });
			return;
		}
		if(goals.empty())
			return;
		const int captain = dice.below(captains);
		if(static_cast<int>(plan.targets.size()) <= captain)
			plan.targets.resize(captain + 1);
		auto holds = [&](const std::vector<Target> & route, Node goal) { return std::any_of(route.begin(), route.end(), [&](const Target & target) { return target.node == goal; }); };
		if(kind == Mend::Any)
		{
			const int adds = 1 + dice.below(2);
			for(int a = 0; a < adds; ++a)
			{
				std::vector<Target> & route = plan.targets[captain];
				const Node goal = goals[dice.below(static_cast<int>(goals.size()))];
				if(holds(route, goal))
					continue;
				route.insert(route.begin() + dice.below(static_cast<int>(route.size()) + 1), Target{goal, dice.below(4) == 0});
			}
			return;
		}
		const Node anchor = anchorOf(season, plan, captain);
		Node nearest = NoNode;
		int closest = std::numeric_limits<int>::max();
		for(int look = 0; look < 6; ++look)
		{
			const Node goal = goals[dice.below(static_cast<int>(goals.size()))];
			if(holds(plan.targets[captain], goal))
				continue;
			const int far = distance(atlas, anchor, goal);
			if(far < closest)
			{
				closest = far;
				nearest = goal;
			}
		}
		if(nearest == NoNode)
			return;
		const int slots = static_cast<int>(plan.targets[captain].size()) + 1;
		placeBest(plan, {slots - 1, dice.below(slots), 0}, [&](Plan & trial, int at) {
			std::vector<Target> & route = trial.targets[captain];
			route.insert(route.begin() + std::min(at, static_cast<int>(route.size())), Target{nearest, false});
		});
	}

	template<typename Place>
	void placeBest(Plan & plan, std::initializer_list<int> positions, Place place)
	{
		Plan chosen;
		double chosenWorth = 0.0;
		bool tried = false;
		for(int at : positions)
		{
			if(!affords(static_cast<int>(season.seeds.size()) + 2))
				break;
			Plan trial = plan;
			place(trial, at);
			const double worth = screen(trial);
			if(!tried || worth > chosenWorth)
			{
				chosen = std::move(trial);
				chosenWorth = worth;
				tried = true;
			}
		}
		if(tried)
			plan = std::move(chosen);
	}

	double screen(const Plan & plan)
	{
		++best.months;
		return season.month(plan, season.seeds.front());
	}

	const Season & season;
	const Atlas & atlas;
	const Start & start;
	const Budget & budget;
	int count;
	Budget::Clock::time_point began;
	Dice dice;
	Wheel cuts;
	Wheel mends;
	Bred & best;
	std::vector<Opening> watched;

public:
	std::vector<Rank> opens;
};

constexpr double MainShare = 0.4;
constexpr int OpeningsPerHero = 4;
constexpr int SweepShare = 5;

}

Neighbourhood::Neighbourhood(int ranks, std::vector<Opening> asked, bool flow, bool sweep)
	: ranks(std::max(1, ranks))
	, asked(std::move(asked))
	, flow(flow)
	, sweep(sweep)
{
}

Bred Neighbourhood::breed(const Season & season, Plan from, const Budget & budget, uint64_t seed) const
{
	if(season.seeds.empty())
		return Bred{std::move(from), 0.0, 0, 0, 1, {}, {}};
	Bred best;
	best.plan = std::move(from);
	if(season.lead >= 0)
		best.plan.lead = season.lead;
	Budget searched = budget;
	if(sweep)
	{
		searched.months -= std::max(2 * static_cast<int>(season.seeds.size()), budget.months / SweepShare);
		if(budget.until)
		{
			const Budget::Clock::time_point now = Budget::Clock::now();
			searched.until = now + (*budget.until - now) * (SweepShare - 1) / SweepShare;
		}
	}
	Search search(season, searched, seed, best, asked, flow);
	const Plan opening = best.plan;
	best.worth = -std::numeric_limits<double>::infinity();
	const double worth = search.score(opening);
	best.kept = 0;
	search.run(opening, worth, Opening{}, MainShare);
	std::vector<Opening> openings = asked;
	const std::vector<Opening> near = search.openings(best.plan, OpeningsPerHero);
	openings.insert(openings.end(), near.begin(), near.end());
	const double each = openings.empty() ? 0.0 : (1.0 - MainShare) / static_cast<double>(openings.size());
	const Plan main = best.plan;
	for(size_t i = 0; i < openings.size(); ++i)
	{
		Plan child = main;
		search.pin(child, openings[i]);
		if(search.affords(static_cast<int>(season.seeds.size()) + 3))
			search.run(child, search.score(child), openings[i], MainShare + each * static_cast<double>(i + 1));
	}
	if(sweep)
		search.sweep(budget);
	best.asked = search.opens;
	best.ranked = search.ladder.top(ranks);
	if(!best.ranked.empty())
	{
		best.plan = best.ranked.front().plan;
		best.worth = best.ranked.front().worth;
	}
	return best;
}

}
