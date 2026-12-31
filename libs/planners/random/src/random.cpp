#include "vanguard/random/random.h"

#include <algorithm>
#include <variant>
#include <vector>

namespace vanguard
{
namespace
{

int maxAffordableCount(const Resources & purse, const Resources & unitCost, int available)
{
	if(available <= 0)
		return 0;
	int limit = available;
	for(int i = 0; i < ResCount; ++i)
	{
		if(unitCost.amount[i] <= 0)
			continue;
		if(purse.amount[i] < unitCost.amount[i])
			return 0;
		const int64_t canBuy = purse.amount[i] / unitCost.amount[i];
		if(canBuy < limit)
			limit = static_cast<int>(canBuy);
	}
	return std::max(0, limit);
}

std::vector<Purchase> legalPurchases(const View & view)
{
	std::vector<Purchase> out;
	const Resources purse = view.purse();
	for(const Town & town : view.towns())
	{
		if(town.canBuildToday)
		{
			for(const BuildOption & b : town.builds)
			{
				if(purse.covers(b.cost))
					out.emplace_back(Build{town.id, b.id});
			}
		}
		if(town.canHire && purse.covers(town.hireCost))
			out.emplace_back(Hire{town.id});
		for(const RecruitOption & r : town.recruits)
		{
			if(maxAffordableCount(purse, r.unitCost, r.available) > 0)
				out.emplace_back(Recruit{town.id, r.level, r.available});
		}
		for(const UpgradeOption & u : town.upgrades)
		{
			if(purse.covers(u.cost))
				out.emplace_back(Upgrade{town.id, u.holder, u.slot});
		}
	}
	return out;
}

std::vector<Aim> legalTargets(const View & view, const Hero & hero)
{
	std::vector<Aim> out;
	for(const Prize & p : view.prizes())
	{
		if(p.owner == Owner::Us)
			continue;
		const auto days = view.daysTo(hero.id, p.tile);
		if(!days)
			continue;
		Aim aim;
		aim.kind = AimKind::Collect;
		aim.hero = hero.id;
		aim.target = p.id;
		aim.tile = p.tile;
		aim.days = *days;
		aim.worth = static_cast<double>(goldValue(p.once) + goldValue(p.daily));
		out.push_back(aim);
	}
	for(const Dwelling & d : view.dwellings())
	{
		if(d.owner == Owner::Us)
			continue;
		const auto days = view.daysTo(hero.id, d.tile);
		if(!days)
			continue;
		Aim aim;
		aim.kind = AimKind::Gather;
		aim.hero = hero.id;
		aim.target = d.id;
		aim.tile = d.tile;
		aim.days = *days;
		out.push_back(aim);
	}
	for(const Guard & g : view.guards())
	{
		const auto days = view.daysTo(hero.id, g.tile);
		if(!days)
			continue;
		Aim aim;
		aim.kind = AimKind::Open;
		aim.hero = hero.id;
		aim.target = g.id;
		aim.tile = g.tile;
		aim.days = *days;
		out.push_back(aim);
	}
	for(const Town & t : view.towns())
	{
		if(t.tile == hero.tile)
			continue;
		const auto days = view.daysTo(hero.id, t.tile);
		if(!days)
			continue;
		Aim aim;
		aim.kind = AimKind::Carry;
		aim.hero = hero.id;
		aim.target = t.id;
		aim.tile = t.tile;
		aim.days = *days;
		out.push_back(aim);
	}
	return out;
}

}

RandomPlanner::RandomPlanner(RandomOptions options)
	: options_(options)
	, rng_(options.seed)
{
}

TurnReport RandomPlanner::takeTurn(Game & game)
{
	TurnReport report;
	report.rounds = 1;

	for(int i = 0; i < options_.maxEconomyActions; ++i)
	{
		const auto actions = legalPurchases(game);
		if(actions.empty())
			break;
		std::uniform_int_distribution<size_t> pick(0, actions.size() - 1);
		const Purchase & chosen = actions[pick(rng_)];

		if(const auto * b = std::get_if<Build>(&chosen))
		{
			const bool ok = game.build(b->town, b->building);
			report.events.emplace_back(Spent{*b, ok ? 1 : 0});
			if(!ok)
				break;
		}
		else if(const auto * h = std::get_if<Hire>(&chosen))
		{
			const bool ok = game.hire(h->town);
			report.events.emplace_back(Spent{*h, ok ? 1 : 0});
			if(!ok)
				break;
		}
		else if(const auto * r = std::get_if<Recruit>(&chosen))
		{
			int avail = 0;
			Resources cost;
			for(const Town & town : game.towns())
			{
				if(town.id != r->town)
					continue;
				for(const RecruitOption & opt : town.recruits)
				{
					if(opt.level == r->level)
					{
						avail = opt.available;
						cost = opt.unitCost;
					}
				}
			}
			const int maxCount = maxAffordableCount(game.purse(), cost, avail);
			if(maxCount <= 0)
				break;
			std::uniform_int_distribution<int> countPick(1, maxCount);
			const int count = countPick(rng_);
			const int got = game.recruit(r->town, r->level, count);
			report.events.emplace_back(Spent{Recruit{r->town, r->level, count}, got});
			if(got <= 0)
				break;
		}
		else if(const auto * u = std::get_if<Upgrade>(&chosen))
		{
			const int done = game.upgrade(u->town, u->holder, u->slot);
			report.events.emplace_back(Spent{*u, done});
			if(done <= 0)
				break;
		}
	}

	const auto heroes = game.heroes();
	for(const Hero & initialHero : heroes)
	{
		for(int attempt = 0; attempt < options_.maxMoveAttemptsPerHero; ++attempt)
		{
			bool found = false;
			Hero current;
			for(const Hero & h : game.heroes())
			{
				if(h.id == initialHero.id)
				{
					current = h;
					found = true;
					break;
				}
			}
			if(!found || current.movePoints <= 0)
				break;

			const auto targets = legalTargets(game, current);
			if(targets.empty())
				break;
			std::uniform_int_distribution<size_t> pick(0, targets.size() - 1);
			const Aim aim = targets[pick(rng_)];
			const MoveResult res = game.moveToward(current.id, aim.tile);
			report.events.emplace_back(Step{aim, res, false});
			if(res == MoveResult::HeroLost || res == MoveResult::Stuck || res == MoveResult::Halted)
				break;
		}
	}

	report.roundEnds.push_back(report.events.size());
	return report;
}

}
