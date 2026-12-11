#include "vanguard/sim/breeder.h"

#include <algorithm>
#include <cmath>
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
		if(info.kind == NodeKind::Place && !(marks[node] & (Taken | Ours)))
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

}
