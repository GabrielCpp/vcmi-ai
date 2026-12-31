#include "vanguard/kingdom/kingdom.h"

#include <algorithm>
#include <cstdlib>

namespace vanguard
{

namespace
{

bool permitted(const Aim & aim, const Hero & hero, const Game & game, const std::vector<Guard> & guards, const Forecast & forecast)
{
	const ObjectId watcher = game.tile(aim.tile).guard;
	if(watcher == NoObject)
		return true;
	for(const Guard & guard : guards)
		if(guard.id == watcher)
			return forecast.meet(hero.strength, guard.strength).win;
	return true;
}

double enemyDanger(const Hero & hero, const Tile & tile, const std::vector<Prize> & prizes)
{
	double danger = 0.0;
	const double heroValue = static_cast<double>(hero.strength) * GoldPerStrength;
	if(heroValue <= 0.0)
		return 0.0;
	for(const Prize & prize : prizes)
	{
		if(prize.kind != PrizeKind::Hero || prize.owner != Owner::Other)
			continue;
		if(prize.tile.z != tile.z)
			continue;
		if(prize.ownGuard <= 0)
			continue;
		const double ratio = static_cast<double>(prize.ownGuard) / static_cast<double>(hero.strength);
		const double risk = std::min(1.0, ratio * ratio);
		const int dist = std::max(std::abs(tile.x - prize.tile.x), std::abs(tile.y - prize.tile.y));
		const double pace = hero.traits.pace > 0.0 ? hero.traits.pace : 1.0;
		const double distDays = static_cast<double>(dist) / pace;
		danger = std::max(danger, heroValue * risk / (1.0 + distDays));
	}
	return danger;
}

bool spend(Game & game, const std::vector<Purchase> & purchases, TurnReport & report)
{
	bool hired = false;
	for(const Purchase & purchase : purchases)
	{
		int done = 0;
		if(const Build * build = std::get_if<Build>(&purchase))
			done = game.build(build->town, build->building) ? 1 : 0;
		else if(const Hire * hire = std::get_if<Hire>(&purchase))
		{
			done = game.hire(hire->town) ? 1 : 0;
			hired = hired || done > 0;
		}
		else if(const Upgrade * upgrade = std::get_if<Upgrade>(&purchase))
			done = game.upgrade(upgrade->town, upgrade->holder, upgrade->slot);
		else
		{
			const Recruit & recruit = std::get<Recruit>(purchase);
			done = game.recruit(recruit.town, recruit.level, recruit.count);
		}
		report.events.push_back(Spent{purchase, done});
	}
	return hired;
}

bool touchesUnseen(const View & view, const Tile & tile)
{
	const Tile size = view.mapSize();
	for(int dy = -1; dy <= 1; ++dy)
		for(int dx = -1; dx <= 1; ++dx)
		{
			const Tile n{tile.x + dx, tile.y + dy, tile.z};
			if(n.x < 0 || n.y < 0 || n.x >= size.x || n.y >= size.y)
				continue;
			if(view.tile(n).ground == Ground::Unseen)
				return true;
		}
	return false;
}

bool targetStillValid(const Aim & aim, const View & view, const std::vector<Prize> & prizes, const std::vector<Guard> & guards, const std::vector<Town> & towns, const std::vector<Dwelling> & dwellings)
{
	switch(aim.kind)
	{
	case AimKind::Explore:
		return touchesUnseen(view, aim.tile);
	case AimKind::Collect:
		return std::any_of(prizes.begin(), prizes.end(), [&](const Prize & p) {
			return p.id == aim.target && p.owner != Owner::Us;
		});
	case AimKind::Open:
		return std::any_of(guards.begin(), guards.end(), [&](const Guard & g) {
			return g.id == aim.target;
		});
	case AimKind::Gather:
		return std::any_of(towns.begin(), towns.end(), [&](const Town & t) {
			return t.id == aim.target;
		});
	case AimKind::Enlist:
		return std::any_of(dwellings.begin(), dwellings.end(), [&](const Dwelling & d) {
			return d.id == aim.target;
		});
	case AimKind::Carry:
		return false;
	}
	return false;
}

std::vector<Aim> orderForCarry(std::vector<Aim> posted)
{
	std::vector<Aim> ordered;
	ordered.reserve(posted.size());
	std::vector<bool> used(posted.size(), false);
	while(ordered.size() < posted.size())
	{
		bool progressed = false;
		for(size_t i = 0; i < posted.size(); ++i)
		{
			if(used[i])
				continue;
			bool blocked = false;
			for(size_t j = 0; j < posted.size(); ++j)
			{
				if(!used[j] && posted[j].kind == AimKind::Carry && posted[j].target == posted[i].hero)
				{
					blocked = true;
					break;
				}
			}
			if(!blocked)
			{
				used[i] = true;
				ordered.push_back(posted[i]);
				progressed = true;
				break;
			}
		}
		if(!progressed)
		{
			for(size_t i = 0; i < posted.size(); ++i)
			{
				if(!used[i])
				{
					used[i] = true;
					ordered.push_back(posted[i]);
				}
			}
		}
	}
	return ordered;
}

}

Kingdom::Kingdom(std::unique_ptr<Forecast> forecast, Yield yield, std::vector<std::unique_ptr<AimSource>> sources)
	: forecast(std::move(forecast))
	, yield(yield)
	, sources(std::move(sources))
{
}

TurnReport Kingdom::takeTurn(Game & game)
{
	TurnReport report;
	trade(game, report);
	for(int pass = 0; pass < MaxPasses; ++pass)
	{
		Purse purse{game.purse(), {}};
		const bool hired = spend(game, Outlay::hires(game.towns(), static_cast<int>(game.heroes().size()), purse, game.prizes()), report);
		if(pass > 0 && !hired)
			break;
		march(game, report);
	}
	trade(game, report);
	Purse purse{game.purse(), {}};
	spend(game, Outlay::builds(game.towns(), purse, yield), report);
	spend(game, Outlay::garrisons(game.towns(), static_cast<int>(game.heroes().size()), purse, game.prizes()), report);
	return report;
}

void Kingdom::trade(Game & game, TurnReport & report) const
{
	for(const Sale & sale : Outlay::sales(game.towns(), game.dwellings(), game.purse(), game.salePrices()))
		report.events.push_back(Sold{sale, game.sell(sale.resource, sale.amount)});
}

void Kingdom::march(Game & game, TurnReport & report) const
{
	std::set<ObjectId> excluded;
	std::set<Ban> banned;
	std::set<std::tuple<int, ObjectId, Tile>> reserved;
	for(int round = 0; round < MaxRounds; ++round)
	{
		++report.rounds;
		const Land land = survey(game);
		const std::vector<Prize> prizes = game.prizes();
		const std::vector<Guard> guards = game.guards();
		const std::vector<Town> towns = game.towns();
		const std::vector<Dwelling> dwellings = game.dwellings();
		std::vector<Hero> heroes = game.heroes();
		std::sort(heroes.begin(), heroes.end(), [](const Hero & a, const Hero & b) {
			return a.id < b.id;
		});
		for(auto it = failedEnlist.begin(); it != failedEnlist.end();)
		{
			const auto hero = std::find_if(heroes.begin(), heroes.end(), [&](const Hero & h) {
				return h.id == it->first.first;
			});
			const auto dwelling = std::find_if(dwellings.begin(), dwellings.end(), [&](const Dwelling & d) {
				return d.id == it->first.second;
			});
			if(hero == heroes.end() || dwelling == dwellings.end() || hero->strength != it->second)
				it = failedEnlist.erase(it);
			else
			{
				banned.insert(Ban{hero->id, dwelling->id, dwelling->tile});
				++it;
			}
		}
		Purse liquid{game.purse(), {}};
		const Situation situation{game, land, prizes, guards, towns, dwellings, heroes, liquid.free, *forecast, yield, banned};

		std::vector<Aim> aims;
		std::vector<Aim> fallback;
		std::vector<Aim> continuing;
		std::set<ObjectId> continuingHeroes;
		for(auto it = committed.begin(); it != committed.end();)
		{
			const auto hero = std::find_if(heroes.begin(), heroes.end(), [&](const Hero & h) {
				return h.id == it->first;
			});
			if(hero == heroes.end())
			{
				it = committed.erase(it);
				continue;
			}
			if(hero->movePoints <= 0 || excluded.count(hero->id))
			{
				++it;
				continue;
			}
			Aim aim = it->second;
			if(aim.kind == AimKind::Collect)
			{
				const auto prize = std::find_if(prizes.begin(), prizes.end(), [&](const Prize & p) {
					return p.id == aim.target;
				});
				if(prize != prizes.end())
					aim.tile = prize->tile;
			}
			const auto days = game.daysTo(hero->id, aim.tile);
			const double here = enemyDanger(*hero, hero->tile, prizes);
			const double there = enemyDanger(*hero, aim.tile, prizes);
			if(!days || !targetStillValid(aim, game, prizes, guards, towns, dwellings) || !permitted(aim, *hero, game, guards, *forecast) || there > here)
			{
				it = committed.erase(it);
				continue;
			}
			aim.days = *days;
			it->second = aim;
			reserved.insert(std::make_tuple(static_cast<int>(aim.kind), aim.target, aim.tile));
			continuing.push_back(aim);
			continuingHeroes.insert(hero->id);
			++it;
		}
		for(const Hero & hero : heroes)
		{
			if(hero.movePoints <= 0 || excluded.count(hero.id) || continuingHeroes.count(hero.id))
				continue;
			const double here = enemyDanger(hero, hero.tile, prizes);
			for(const auto & source : sources)
			{
				std::vector<Aim> proposed = source->propose(hero, situation);
				for(Aim & aim : proposed)
				{
					const bool profitable = aim.rate() > 0.0;
					const double there = enemyDanger(hero, aim.tile, prizes);
					if(there > here)
						aim.losses += (there - here);
					if(profitable && aim.rate() <= 0.0)
						fallback.push_back(aim);
				}
				aims.insert(aims.end(), proposed.begin(), proposed.end());
			}
		}

		auto unreserved = [&](const Aim & a) {
			return a.kind == AimKind::Carry || reserved.count(std::make_tuple(static_cast<int>(a.kind), a.target, a.tile)) == 0;
		};
		aims.erase(std::remove_if(aims.begin(), aims.end(), [&](const Aim & a) {
			return !unreserved(a);
		}), aims.end());
		fallback.erase(std::remove_if(fallback.begin(), fallback.end(), [&](const Aim & a) {
			return !unreserved(a);
		}), fallback.end());

		std::vector<Aim> posted = post(rank(std::move(aims)));
		posted.insert(posted.end(), continuing.begin(), continuing.end());
		if(!fallback.empty())
		{
			std::set<ObjectId> busy;
			std::set<std::tuple<int, ObjectId, Tile>> claimed;
			for(const Aim & aim : posted)
			{
				busy.insert(aim.hero);
				claimed.insert(std::make_tuple(static_cast<int>(aim.kind), aim.target, aim.tile));
			}
			std::sort(fallback.begin(), fallback.end(), [](const Aim & a, const Aim & b) {
				if(a.rate() != b.rate())
					return a.rate() > b.rate();
				return std::tie(a.target, a.tile, a.hero, a.kind) < std::tie(b.target, b.tile, b.hero, b.kind);
			});
			for(const Aim & aim : fallback)
			{
				const auto key = std::make_tuple(static_cast<int>(aim.kind), aim.target, aim.tile);
				if(busy.count(aim.hero) || claimed.count(key))
					continue;
				busy.insert(aim.hero);
				claimed.insert(key);
				posted.push_back(aim);
			}
		}
		if(posted.empty())
			break;

		posted = orderForCarry(std::move(posted));
		std::set<ObjectId> fed;
		for(const Aim & aim : posted)
		{
			if(fed.count(aim.hero))
				continue;
			const auto hero = std::find_if(heroes.begin(), heroes.end(), [&](const Hero & h) {
				return h.id == aim.hero;
			});
			if(!permitted(aim, *hero, game, guards, *forecast))
			{
				banned.insert(Ban{aim.hero, aim.target, aim.tile});
				continue;
			}

			Step step;
			step.aim = aim;
			step.result = aim.kind == AimKind::Carry
				? game.carry(aim.hero, aim.target)
				: game.moveToward(aim.hero, aim.tile);
			switch(step.result)
			{
			case MoveResult::Arrived:
				committed.erase(aim.hero);
				if(aim.kind == AimKind::Gather)
				{
					const auto town = std::find_if(towns.begin(), towns.end(), [&](const Town & t) {
						return t.id == aim.target;
					});
					if(town != towns.end())
						spend(game, Outlay::muster(*town, aim.hero, liquid).purchases, report);
					step.garrisonTaken = game.takeGarrison(aim.hero, aim.target);
					if(!step.garrisonTaken)
						banned.insert(Ban{aim.hero, aim.target, aim.tile});
				}
				if(aim.kind == AimKind::Enlist)
				{
					const std::vector<Hero> afterHeroes = game.heroes();
					const auto after = std::find_if(afterHeroes.begin(), afterHeroes.end(), [&](const Hero & h) {
						return h.id == aim.hero;
					});
					if(after != afterHeroes.end() && after->strength <= hero->strength)
						failedEnlist[{aim.hero, aim.target}] = after->strength;
				}
				if(aim.kind == AimKind::Explore || aim.kind == AimKind::Enlist || aim.kind == AimKind::Carry)
					banned.insert(Ban{aim.hero, aim.target, aim.tile});
				if(aim.kind == AimKind::Carry)
					fed.insert(aim.target);
				break;
			case MoveResult::OnTheWay:
				if(aim.kind != AimKind::Carry)
				{
					reserved.insert(std::make_tuple(static_cast<int>(aim.kind), aim.target, aim.tile));
					committed[aim.hero] = aim;
				}
				excluded.insert(aim.hero);
				break;
			case MoveResult::HeroLost:
				committed.erase(aim.hero);
				excluded.insert(aim.hero);
				break;
			case MoveResult::Stuck:
			case MoveResult::Halted:
				committed.erase(aim.hero);
				banned.insert(Ban{aim.hero, aim.target, aim.tile});
				break;
			}
			report.events.push_back(step);
		}
		const bool everyoneExcluded = std::all_of(heroes.begin(), heroes.end(), [&](const Hero & h) {
			return excluded.count(h.id) > 0;
		});
		if(everyoneExcluded)
			break;
	}
}

Kingdom makeKingdom()
{
	std::vector<std::unique_ptr<AimSource>> sources;
	sources.push_back(std::make_unique<CollectSource>());
	sources.push_back(std::make_unique<OpenSource>());
	sources.push_back(std::make_unique<GatherSource>());
	sources.push_back(std::make_unique<EnlistSource>());
	sources.push_back(std::make_unique<ExploreSource>());
	sources.push_back(std::make_unique<CarrySource>());
	Yield yield;
	yield.horizonDays = 28;
	return Kingdom(std::make_unique<StrengthForecast>(1.5), yield, std::move(sources));
}

}
