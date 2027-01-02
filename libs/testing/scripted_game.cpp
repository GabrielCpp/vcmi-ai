#include "scripted_game.h"

#include "vanguard/books.h"
#include "vanguard/kingdom/judgement.h"

#include <algorithm>
#include <queue>

namespace vanguard
{

ScriptedGame::ScriptedGame(const std::vector<std::string> & rows, const ScriptedOptions & opts)
	: terrain(rows)
	, options(opts)
	, purseNow(opts.purse)
{
	for(int y = 0; y < static_cast<int>(rows.size()); ++y)
		for(int x = 0; x < static_cast<int>(rows[y].size()); ++x)
		{
			const char c = rows[y][x];
			const Tile at{x, y, 0};
			if(c == '#' || c == '.')
			{
				terrain[y][x] = c;
				continue;
			}
			terrain[y][x] = '.';
			const ObjectId id = ++nextId;
			placed[at] = id;
			Prize prize;
			prize.id = id;
			prize.tile = at;
			switch(c)
			{
			case 'H':
			{
				Hero hero;
				hero.id = id;
				hero.tile = at;
				hero.strength = options.heroStrength;
				hero.movePoints = options.tilesPerDay;
				hero.traits.pace = options.tilesPerDay;
				heroList.push_back(hero);
				break;
			}
			case 'T':
			{
				Town town;
				town.id = id;
				town.tile = at;
				town.garrisonStrength = options.garrison;
				town.canBuildToday = true;
				town.stillToBuild = options.stillToBuild;
				town.builds = options.builds;
				town.recruits = options.recruits;
				townList.push_back(town);
				break;
			}
			case 'w':
				prize.kind = PrizeKind::Pile;
				prize.once[Res::Wood] = 5;
				prizeList.push_back(prize);
				break;
			case 'g':
				prize.kind = PrizeKind::Pile;
				prize.once[Res::Gold] = 1000;
				prizeList.push_back(prize);
				break;
			case 'c':
				prize.kind = PrizeKind::Treasure;
				prize.once[Res::Gold] = 1500;
				prizeList.push_back(prize);
				break;
			case 'D':
			{
				Dwelling dwelling;
				dwelling.id = id;
				dwelling.tile = at;
				dwelling.ownGuard = options.dwellingGuard;
				dwelling.recruits = options.dwellingRecruits;
				dwellingList.push_back(dwelling);
				break;
			}
			case 'M':
				prize.kind = PrizeKind::Mine;
				prize.daily[Res::Ore] = 1;
				prizeList.push_back(prize);
				break;
			default:
				if(c >= '1' && c <= '9')
					guardList.push_back(Guard{id, at, static_cast<int64_t>(c - '0') * 1000});
				break;
			}
		}
	seen.assign(static_cast<size_t>(mapSize().x) * mapSize().y, false);
	for(const Hero & h : heroList)
		reveal(h.tile);
	for(const Town & t : townList)
		reveal(t.tile);
}

Tile ScriptedGame::mapSize() const
{
	int width = 0;
	for(const std::string & row : terrain)
		width = std::max(width, static_cast<int>(row.size()));
	return Tile{width, static_cast<int>(terrain.size()), 1};
}

bool ScriptedGame::inside(Tile at) const
{
	return at.z == 0 && at.y >= 0 && at.y < static_cast<int>(terrain.size()) && at.x >= 0 && at.x < static_cast<int>(terrain[at.y].size());
}

bool ScriptedGame::blocked(Tile at) const
{
	return !inside(at) || terrain[at.y][at.x] == '#';
}

bool ScriptedGame::seenAt(Tile at) const
{
	return inside(at) && seen[static_cast<size_t>(at.y) * mapSize().x + at.x];
}

ObjectId ScriptedGame::guardWatching(Tile at) const
{
	for(const Guard & g : guardList)
		if(std::max(std::abs(g.tile.x - at.x), std::abs(g.tile.y - at.y)) <= 1)
			return g.id;
	return NoObject;
}

void ScriptedGame::reveal(Tile center)
{
	for(int dy = -options.sight; dy <= options.sight; ++dy)
		for(int dx = -options.sight; dx <= options.sight; ++dx)
		{
			const Tile t{center.x + dx, center.y + dy, 0};
			if(inside(t))
				seen[static_cast<size_t>(t.y) * mapSize().x + t.x] = true;
		}
}

TileView ScriptedGame::tile(Tile at) const
{
	TileView view;
	if(!seenAt(at))
		return view;
	if(blocked(at))
	{
		view.ground = Ground::Blocked;
		return view;
	}
	view.ground = Ground::Open;
	const ObjectId watcher = guardWatching(at);
	if(watcher != NoObject)
	{
		for(const Guard & g : guardList)
			if(g.id == watcher && seenAt(g.tile))
				view.guard = watcher;
	}
	return view;
}

int ScriptedGame::day() const
{
	return today;
}

Resources ScriptedGame::purse() const
{
	return purseNow;
}

Resources ScriptedGame::salePrices() const
{
	return options.salePrices;
}

std::vector<Hero> ScriptedGame::heroes() const
{
	return heroList;
}

bool ScriptedGame::canHireAt(const Town & town) const
{
	if(!options.canHire)
		return false;
	return std::none_of(heroList.begin(), heroList.end(), [&](const Hero & h) {
		return h.tile == town.tile;
	});
}

std::vector<Town> ScriptedGame::towns() const
{
	std::vector<Town> reported = townList;
	for(Town & town : reported)
	{
		town.canHire = canHireAt(town);
		town.hireCost = options.hireCost;
	}
	return reported;
}

std::vector<Prize> ScriptedGame::prizes() const
{
	std::vector<Prize> visible;
	for(const Prize & p : prizeList)
		if(seenAt(p.tile))
			visible.push_back(p);
	return visible;
}

std::vector<Guard> ScriptedGame::guards() const
{
	std::vector<Guard> visible;
	for(const Guard & g : guardList)
		if(seenAt(g.tile))
			visible.push_back(g);
	return visible;
}

std::vector<Dwelling> ScriptedGame::dwellings() const
{
	std::vector<Dwelling> visible;
	for(const Dwelling & d : dwellingList)
		if(seenAt(d.tile))
			visible.push_back(d);
	return visible;
}

bool ScriptedGame::enter(Hero & hero)
{
	for(Dwelling & dwelling : dwellingList)
	{
		if(!(dwelling.tile == hero.tile))
			continue;
		if(dwelling.owner != Owner::Us)
		{
			const Outcome outcome = StrengthForecast(1.0).meet(hero.strength, dwelling.ownGuard);
			if(!outcome.win)
				return false;
			hero.strength = static_cast<int64_t>(static_cast<double>(hero.strength) * (1.0 - outcome.lossShare));
			dwelling.ownGuard = 0;
			dwelling.owner = Owner::Us;
		}
		hero.strength += books::enlist(dwelling, purseNow);
	}
	return true;
}

void ScriptedGame::refill(ObjectId id, int level, int available)
{
	for(Dwelling & dwelling : dwellingList)
		if(dwelling.id == id)
			for(RecruitOption & option : dwelling.recruits)
				if(option.level == level)
					option.available = available;
}

std::optional<ScriptedGame::Route> ScriptedGame::route(const Hero & hero, Tile to) const
{
	if(!seenAt(to))
		return std::nullopt;
	const Tile size = mapSize();
	const auto index = [&](Tile t) {
		return static_cast<size_t>(t.y) * size.x + t.x;
	};
	std::vector<int> dist(static_cast<size_t>(size.x) * size.y, -1);
	std::vector<Tile> parent(dist.size());
	std::queue<Tile> pending;
	dist[index(hero.tile)] = 0;
	pending.push(hero.tile);
	while(!pending.empty())
	{
		const Tile current = pending.front();
		pending.pop();
		if(tile(current).guard != NoObject)
			continue;
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				const Tile n{current.x + dx, current.y + dy, 0};
				if((dx == 0 && dy == 0) || !seenAt(n) || blocked(n) || dist[index(n)] >= 0)
					continue;
				dist[index(n)] = dist[index(current)] + 1;
				parent[index(n)] = current;
				pending.push(n);
			}
	}

	Tile end = to;
	const ObjectId watcher = tile(to).guard;
	if(watcher != NoObject)
	{
		const bool ownTile = books::standsOn(guardList, watcher, to);
		if(!ownTile)
			return std::nullopt;
		bool found = false;
		for(int y = 0; y < size.y; ++y)
			for(int x = 0; x < size.x; ++x)
			{
				const Tile t{x, y, 0};
				if(dist[index(t)] < 0 || tile(t).guard != watcher)
					continue;
				if(!found || dist[index(t)] < dist[index(end)])
				{
					found = true;
					end = t;
				}
			}
		if(!found)
			return std::nullopt;
	}
	else if(dist[index(to)] < 0)
		return std::nullopt;

	Route result;
	result.steps = dist[index(end)];
	for(Tile t = end; !(t == hero.tile); t = parent[index(t)])
		result.path.push_back(t);
	std::reverse(result.path.begin(), result.path.end());
	return result;
}

std::optional<double> ScriptedGame::daysTo(ObjectId id, Tile to) const
{
	const auto hero = std::find_if(heroList.begin(), heroList.end(), [&](const Hero & h) {
		return h.id == id;
	});
	if(hero == heroList.end())
		return std::nullopt;
	const auto found = route(*hero, to);
	if(!found)
		return std::nullopt;
	if(found->steps <= hero->movePoints)
		return 0;
	return (found->steps - hero->movePoints + options.tilesPerDay - 1) / options.tilesPerDay;
}

std::optional<Tile> ScriptedGame::turnEndTile(ObjectId id, Tile to) const
{
	const auto hero = std::find_if(heroList.begin(), heroList.end(), [&](const Hero & h) {
		return h.id == id;
	});
	if(hero == heroList.end())
		return std::nullopt;
	const auto found = route(*hero, to);
	if(!found)
		return std::nullopt;
	if(found->path.empty() || hero->movePoints <= 0)
		return hero->tile;
	const size_t steps = std::min(static_cast<size_t>(hero->movePoints), found->path.size());
	return found->path[steps - 1];
}

void ScriptedGame::visit(Tile at)
{
	for(auto it = prizeList.begin(); it != prizeList.end(); ++it)
		if(it->tile == at)
		{
			purseNow += it->once;
			if(it->kind == PrizeKind::Mine)
				income += it->daily;
			prizeList.erase(it);
			return;
		}
}

MoveResult ScriptedGame::moveToward(ObjectId id, Tile to)
{
	commandLog.push_back(Command{Command::Kind::Move, id, to, 0, 0});
	const auto hero = std::find_if(heroList.begin(), heroList.end(), [&](const Hero & h) {
		return h.id == id;
	});
	if(hero == heroList.end())
		return MoveResult::HeroLost;
	const auto found = route(*hero, to);
	if(!found)
		return MoveResult::Stuck;
	for(const Tile & step : found->path)
	{
		if(hero->movePoints <= 0)
			return MoveResult::OnTheWay;
		hero->tile = step;
		--hero->movePoints;
		reveal(step);
		const ObjectId watcher = guardWatching(step);
		if(watcher == NoObject)
			continue;
		const auto guard = std::find_if(guardList.begin(), guardList.end(), [&](const Guard & g) {
			return g.id == watcher;
		});
		const Outcome outcome = StrengthForecast(1.0).meet(hero->strength, guard->strength);
		if(!outcome.win)
		{
			heroList.erase(hero);
			return MoveResult::HeroLost;
		}
		hero->strength = static_cast<int64_t>(static_cast<double>(hero->strength) * (1.0 - outcome.lossShare));
		hero->tile = guard->tile;
		guardList.erase(guard);
		reveal(hero->tile);
		return MoveResult::Arrived;
	}
	visit(hero->tile);
	if(!enter(*hero))
	{
		heroList.erase(hero);
		return MoveResult::HeroLost;
	}
	return MoveResult::Arrived;
}

bool ScriptedGame::build(ObjectId id, int building)
{
	commandLog.push_back(Command{Command::Kind::Build, id, Tile{}, building, 0});
	for(Town & town : townList)
	{
		if(town.id != id || !town.canBuildToday)
			continue;
		const auto option = std::find_if(town.builds.begin(), town.builds.end(), [&](const BuildOption & b) {
			return b.id == building;
		});
		if(option == town.builds.end() || !purseNow.covers(option->cost))
			return false;
		purseNow -= option->cost;
		income[Res::Gold] += option->dailyGold;
		town.canBuildToday = false;
		town.builds.erase(option);
		return true;
	}
	return false;
}

int ScriptedGame::recruit(ObjectId id, int level, int count)
{
	commandLog.push_back(Command{Command::Kind::Recruit, id, Tile{}, level, count});
	for(Town & town : townList)
		if(town.id == id)
			return books::recruit(town, level, count, purseNow);
	return 0;
}

int ScriptedGame::upgrade(ObjectId id, ObjectId holder, int slot)
{
	commandLog.push_back(Command{Command::Kind::Upgrade, id, Tile{}, holder, slot});
	const auto hero = std::find_if(heroList.begin(), heroList.end(), [&](const Hero & h) {
		return h.id == holder;
	});
	if(holder != NoObject && hero == heroList.end())
		return 0;
	for(Town & town : townList)
	{
		if(town.id != id || (holder != NoObject && !(town.tile == hero->tile)))
			continue;
		const std::optional<UpgradeOption> taken = books::upgrade(town, holder, slot, purseNow);
		if(!taken)
			return 0;
		if(holder != NoObject)
			hero->strength += taken->gain;
		return taken->count;
	}
	return 0;
}

void ScriptedGame::offerUpgrade(ObjectId id, const UpgradeOption & option)
{
	for(Town & town : townList)
		if(town.id == id)
			town.upgrades.push_back(option);
}

bool ScriptedGame::hire(ObjectId id)
{
	commandLog.push_back(Command{Command::Kind::Hire, id, Tile{}, 0, 0});
	for(const Town & town : townList)
	{
		if(town.id != id)
			continue;
		if(!canHireAt(town) || !purseNow.covers(options.hireCost))
			return false;
		purseNow -= options.hireCost;
		Hero hero;
		hero.id = ++nextId;
		hero.tile = town.tile;
		hero.strength = options.hiredStrength;
		hero.movePoints = options.tilesPerDay;
		hero.traits.pace = options.tilesPerDay;
		heroList.push_back(hero);
		reveal(hero.tile);
		return true;
	}
	return false;
}

bool ScriptedGame::buySpellbook(ObjectId id)
{
	commandLog.push_back(Command{Command::Kind::Study, id, Tile{}, 0, 0});
	return true;
}

bool ScriptedGame::buyWarMachine(ObjectId id, const std::string &)
{
	commandLog.push_back(Command{Command::Kind::Forge, id, Tile{}, 0, 0});
	return true;
}

bool ScriptedGame::buyArtifact(ObjectId id, ObjectId market, const std::string &)
{
	commandLog.push_back(Command{Command::Kind::Shop, id, Tile{}, static_cast<int>(market), 0});
	return true;
}

bool ScriptedGame::cast(ObjectId id, const std::string &, Tile target)
{
	commandLog.push_back(Command{Command::Kind::Cast, id, target, 0, 0});
	return true;
}

bool ScriptedGame::sell(Res resource, int64_t amount)
{
	commandLog.push_back(Command{Command::Kind::Sell, NoObject, Tile{}, static_cast<int>(resource), static_cast<int>(amount)});
	return books::sell(purseNow, options.salePrices, resource, amount);
}

bool ScriptedGame::buy(Res resource, int64_t amount)
{
	commandLog.push_back(Command{Command::Kind::Buy, NoObject, Tile{}, static_cast<int>(resource), static_cast<int>(amount)});
	return books::buy(purseNow, options.buyPrices, resource, amount);
}

bool ScriptedGame::takeGarrison(ObjectId id, ObjectId townId)
{
	commandLog.push_back(Command{Command::Kind::Garrison, id, Tile{}, townId, 0});
	const auto hero = std::find_if(heroList.begin(), heroList.end(), [&](const Hero & h) {
		return h.id == id;
	});
	if(hero == heroList.end())
		return false;
	for(Town & town : townList)
		if(town.id == townId && town.tile == hero->tile && town.garrisonStrength > 0)
		{
			hero->strength += town.garrisonStrength;
			town.garrisonStrength = 0;
			return true;
		}
	return false;
}

bool ScriptedGame::leaveGarrison(ObjectId id, ObjectId townId)
{
	commandLog.push_back(Command{Command::Kind::Leave, id, Tile{}, townId, 0});
	for(Hero & hero : heroList)
		for(Town & town : townList)
			if(hero.id == id && town.id == townId && town.tile == hero.tile && hero.strength > 1)
			{
				town.garrisonStrength += hero.strength - 1;
				hero.strength = 1;
				return true;
			}
	return false;
}

bool ScriptedGame::setGarrisoned(ObjectId, ObjectId, bool)
{
	return false;
}

bool ScriptedGame::fitExpedition(ObjectId id, ObjectId townId, int, int, bool)
{
	return takeGarrison(id, townId);
}

MoveResult ScriptedGame::carry(ObjectId, ObjectId)
{
	return MoveResult::Stuck;
}

void ScriptedGame::endDay()
{
	for(Hero & h : heroList)
		h.movePoints = options.tilesPerDay;
	for(Town & t : townList)
		t.canBuildToday = true;
	purseNow += income;
	++today;
}

ObjectId ScriptedGame::idAt(Tile at) const
{
	const auto found = placed.find(at);
	return found == placed.end() ? NoObject : found->second;
}

int ScriptedGame::seenCount() const
{
	return static_cast<int>(std::count(seen.begin(), seen.end(), true));
}

const std::vector<Command> & ScriptedGame::commands() const
{
	return commandLog;
}

bool ScriptedGame::guardAlive(ObjectId id) const
{
	return std::any_of(guardList.begin(), guardList.end(), [&](const Guard & g) {
		return g.id == id;
	});
}

int64_t ScriptedGame::strengthOf(ObjectId id) const
{
	for(const Hero & h : heroList)
		if(h.id == id)
			return h.strength;
	return 0;
}

int64_t ScriptedGame::garrisonOf(ObjectId id) const
{
	for(const Town & t : townList)
		if(t.id == id)
			return t.garrisonStrength;
	return 0;
}

bool ScriptedGame::heroAlive(ObjectId id) const
{
	return std::any_of(heroList.begin(), heroList.end(), [&](const Hero & h) {
		return h.id == id;
	});
}

}
