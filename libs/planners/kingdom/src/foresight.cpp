#include "vanguard/kingdom/foresight.h"

#include "vanguard/books.h"

#include <algorithm>
#include <cmath>

namespace vanguard
{

namespace
{

constexpr int SightRadius = 5;

bool atLeast(const Boon & a, const Boon & b)
{
	return a.pace >= b.pace && a.might >= b.might && a.dailyGold >= b.dailyGold;
}

class Sketch : public Game
{
public:
	Sketch(const View & now, ObjectId heroId, const Boon & boon, const Forecast & fights);

	Tile mapSize() const override;
	TileView tile(Tile at) const override;
	int day() const override;
	Resources purse() const override;
	Resources salePrices() const override;
	std::vector<Hero> heroes() const override;
	std::vector<Town> towns() const override;
	std::vector<Prize> prizes() const override;
	std::vector<Guard> guards() const override;
	std::vector<Dwelling> dwellings() const override;
	std::optional<double> daysTo(ObjectId hero, Tile to) const override;
	std::optional<Tile> turnEndTile(ObjectId hero, Tile to) const override;

	MoveResult moveToward(ObjectId hero, Tile to) override;
	bool build(ObjectId town, int building) override;
	int recruit(ObjectId town, int level, int count) override;
	int upgrade(ObjectId town, ObjectId holder, int slot) override;
	bool hire(ObjectId town) override;
	bool sell(Res resource, int64_t amount) override;
	bool buy(Res resource, int64_t amount) override;
	bool takeGarrison(ObjectId hero, ObjectId town) override;
	bool leaveGarrison(ObjectId hero, ObjectId town) override;
	bool setGarrisoned(ObjectId hero, ObjectId town, bool inside) override;
	bool fitExpedition(ObjectId hero, ObjectId town, int minSpeed, int primaryFaction, bool fullMobilize) override;
	MoveResult carry(ObjectId hero, ObjectId to) override;
	bool buySpellbook(ObjectId hero) override;
	bool buyWarMachine(ObjectId hero, const std::string & machine) override;
	bool buyArtifact(ObjectId hero, ObjectId market, const std::string & artifact) override;
	bool cast(ObjectId hero, const std::string & spell, Tile target) override;

	void endDay();
	int64_t strength() const;
	int revealed() const;
	const Resources & income() const;

private:
	bool inside(Tile at) const;
	size_t index(Tile at) const;
	Tile at(size_t index) const;
	void chart() const;
	std::optional<size_t> reach(Tile to) const;
	void reveal(Tile center);
	bool fight(int64_t theirs, int fortLevel = 0);
	void fell(ObjectId guard);
	bool visit();
	bool enter();

	const Forecast & fights;
	Tile size;
	std::vector<Ground> ground;
	std::vector<ObjectId> watch;
	std::vector<Guard> guardList;
	std::vector<Prize> prizeList;
	std::vector<Dwelling> dwellingList;
	std::vector<Town> townList;
	Resources purseNow;
	Resources prices;
	Resources incomeNow;
	int64_t stipend = 0;
	Hero hero;
	bool alive = false;
	double stepsLeft = 0.0;
	int today = 0;
	int lifted = 0;
	mutable std::vector<int> dist;
	mutable std::vector<int> parent;
	mutable bool stale = true;
};

Sketch::Sketch(const View & now, ObjectId heroId, const Boon & boon, const Forecast & fights)
	: fights(fights)
	, size(now.mapSize())
	, guardList(now.guards())
	, prizeList(now.prizes())
	, dwellingList(now.dwellings())
	, townList(now.towns())
	, purseNow(now.purse())
	, prices(now.salePrices())
	, stipend(boon.dailyGold)
	, today(now.day())
{
	const size_t tiles = static_cast<size_t>(size.x) * size.y * size.z;
	ground.resize(tiles, Ground::Unseen);
	watch.resize(tiles, NoObject);
	for(size_t i = 0; i < tiles; ++i)
	{
		const TileView seen = now.tile(at(i));
		ground[i] = seen.ground;
		watch[i] = seen.guard;
	}
	for(Town & town : townList)
	{
		town.canBuildToday = false;
		town.canHire = false;
	}
	for(const Hero & h : now.heroes())
		if(h.id == heroId)
		{
			hero = h;
			alive = true;
		}
	hero.traits.pace *= boon.pace;
	hero.traits.might *= boon.might;
	hero.strength = static_cast<int64_t>(static_cast<double>(hero.strength) * boon.might);
	stepsLeft = hero.traits.pace;
}

bool Sketch::inside(Tile t) const
{
	return t.x >= 0 && t.y >= 0 && t.z >= 0 && t.x < size.x && t.y < size.y && t.z < size.z;
}

size_t Sketch::index(Tile t) const
{
	return (static_cast<size_t>(t.z) * size.y + t.y) * size.x + t.x;
}

Tile Sketch::at(size_t i) const
{
	const size_t row = i / size.x;
	return Tile{static_cast<int>(i % size.x), static_cast<int>(row % size.y), static_cast<int>(row / size.y)};
}

Tile Sketch::mapSize() const
{
	return size;
}

TileView Sketch::tile(Tile t) const
{
	if(!inside(t))
		return TileView{};
	return TileView{ground[index(t)], watch[index(t)]};
}

int Sketch::day() const
{
	return today;
}

Resources Sketch::purse() const
{
	return purseNow;
}

Resources Sketch::salePrices() const
{
	return prices;
}

std::vector<Hero> Sketch::heroes() const
{
	if(!alive)
		return {};
	Hero reported = hero;
	reported.movePoints = static_cast<int>(std::floor(stepsLeft));
	return {reported};
}

std::vector<Town> Sketch::towns() const
{
	return townList;
}

std::vector<Prize> Sketch::prizes() const
{
	return prizeList;
}

std::vector<Guard> Sketch::guards() const
{
	return guardList;
}

std::vector<Dwelling> Sketch::dwellings() const
{
	return dwellingList;
}

void Sketch::chart() const
{
	if(!stale)
		return;
	stale = false;
	dist.assign(ground.size(), -1);
	parent.assign(ground.size(), -1);
	if(!alive)
		return;
	const size_t start = index(hero.tile);
	std::vector<size_t> pending{start};
	dist[start] = 0;
	for(size_t head = 0; head < pending.size(); ++head)
	{
		const size_t current = pending[head];
		if(current != start && watch[current] != NoObject)
			continue;
		const Tile from = at(current);
		for(int dy = -1; dy <= 1; ++dy)
			for(int dx = -1; dx <= 1; ++dx)
			{
				const Tile next{from.x + dx, from.y + dy, from.z};
				if(!inside(next))
					continue;
				const size_t n = index(next);
				if(ground[n] != Ground::Open || dist[n] >= 0)
					continue;
				dist[n] = dist[current] + 1;
				parent[n] = static_cast<int>(current);
				pending.push_back(n);
			}
	}
}

std::optional<size_t> Sketch::reach(Tile to) const
{
	if(!alive || !inside(to) || to.z != hero.tile.z || ground[index(to)] == Ground::Unseen)
		return std::nullopt;
	chart();
	const size_t target = index(to);
	const ObjectId watcher = watch[target];
	if(watcher == NoObject || to == hero.tile)
		return dist[target] < 0 ? std::nullopt : std::optional<size_t>(target);
	const bool ownTile = books::standsOn(guardList, watcher, to);
	if(!ownTile)
		return std::nullopt;
	std::optional<size_t> nearest;
	for(int dy = -1; dy <= 1; ++dy)
		for(int dx = -1; dx <= 1; ++dx)
		{
			const Tile near{to.x + dx, to.y + dy, to.z};
			if(!inside(near))
				continue;
			const size_t n = index(near);
			if(watch[n] != watcher || dist[n] < 0)
				continue;
			if(!nearest || dist[n] < dist[*nearest])
				nearest = n;
		}
	return nearest;
}

std::optional<double> Sketch::daysTo(ObjectId id, Tile to) const
{
	if(id != hero.id || hero.traits.pace <= 0.0)
		return std::nullopt;
	const std::optional<size_t> end = reach(to);
	if(!end)
		return std::nullopt;
	return static_cast<double>(dist[*end]) / hero.traits.pace;
}

std::optional<Tile> Sketch::turnEndTile(ObjectId id, Tile to) const
{
	if(id != hero.id || !alive)
		return std::nullopt;
	const std::optional<size_t> end = reach(to);
	if(!end)
		return std::nullopt;
	const int budget = static_cast<int>(std::floor(stepsLeft));
	const size_t start = index(hero.tile);
	size_t cur = *end;
	while(cur != start && dist[cur] > budget)
		cur = static_cast<size_t>(parent[cur]);
	return at(cur);
}

void Sketch::reveal(Tile center)
{
	for(int dy = -SightRadius; dy <= SightRadius; ++dy)
		for(int dx = -SightRadius; dx <= SightRadius; ++dx)
		{
			const Tile t{center.x + dx, center.y + dy, center.z};
			if(!inside(t) || ground[index(t)] != Ground::Unseen)
				continue;
			ground[index(t)] = Ground::Open;
			++lifted;
		}
}

bool Sketch::fight(int64_t theirs, int fortLevel)
{
	const Outcome outcome = fights.meet(siegeStrength(hero, fortLevel), theirs);
	if(!outcome.win)
	{
		alive = false;
		stale = true;
		return false;
	}
	hero.strength = static_cast<int64_t>(static_cast<double>(hero.strength) * (1.0 - outcome.lossShare));
	return true;
}

void Sketch::fell(ObjectId id)
{
	guardList.erase(std::remove_if(guardList.begin(), guardList.end(), [&](const Guard & g) {
		return g.id == id;
	}), guardList.end());
	std::vector<size_t> freed;
	for(size_t i = 0; i < watch.size(); ++i)
		if(watch[i] == id)
		{
			watch[i] = NoObject;
			freed.push_back(i);
		}
	for(size_t i : freed)
	{
		const Tile t = at(i);
		for(const Guard & g : guardList)
			if(g.tile.z == t.z && std::max(std::abs(g.tile.x - t.x), std::abs(g.tile.y - t.y)) <= 1)
				watch[i] = g.id;
	}
	stale = true;
}

bool Sketch::visit()
{
	const auto prize = std::find_if(prizeList.begin(), prizeList.end(), [&](const Prize & p) {
		return p.tile == hero.tile && p.owner != Owner::Us;
	});
	if(prize == prizeList.end())
		return true;
	if(!fight(prize->ownGuard, prize->fortLevel))
		return false;
	purseNow += prize->once;
	if(prize->kind != PrizeKind::Mine && prize->kind != PrizeKind::Town)
	{
		prizeList.erase(prize);
		return true;
	}
	incomeNow += prize->daily;
	prize->owner = Owner::Us;
	prize->once = Resources{};
	prize->ownGuard = 0;
	return true;
}

bool Sketch::enter()
{
	for(Dwelling & dwelling : dwellingList)
	{
		if(!(dwelling.tile == hero.tile))
			continue;
		if(dwelling.owner != Owner::Us)
		{
			if(!fight(dwelling.ownGuard))
				return false;
			dwelling.ownGuard = 0;
			dwelling.owner = Owner::Us;
		}
		const int64_t bought = books::enlist(dwelling, purseNow);
		hero.strength += static_cast<int64_t>(static_cast<double>(bought) * hero.traits.might);
	}
	return true;
}

MoveResult Sketch::moveToward(ObjectId id, Tile to)
{
	if(!alive || id != hero.id)
		return MoveResult::HeroLost;
	const std::optional<size_t> end = reach(to);
	if(!end)
		return MoveResult::Stuck;
	std::vector<size_t> path;
	for(size_t i = *end; i != index(hero.tile); i = static_cast<size_t>(parent[i]))
		path.push_back(i);
	std::reverse(path.begin(), path.end());
	for(size_t step : path)
	{
		if(stepsLeft < 1.0)
			return MoveResult::OnTheWay;
		stepsLeft -= 1.0;
		hero.tile = at(step);
		stale = true;
		reveal(hero.tile);
	}
	const ObjectId watcher = watch[index(hero.tile)];
	if(watcher != NoObject)
	{
		const auto guard = std::find_if(guardList.begin(), guardList.end(), [&](const Guard & g) {
			return g.id == watcher;
		});
		if(guard != guardList.end())
		{
			if(!fight(guard->strength))
				return MoveResult::HeroLost;
			hero.tile = guard->tile;
			reveal(hero.tile);
		}
		fell(watcher);
		return MoveResult::Arrived;
	}
	return visit() && enter() ? MoveResult::Arrived : MoveResult::HeroLost;
}

bool Sketch::build(ObjectId, int)
{
	return false;
}

int Sketch::recruit(ObjectId id, int level, int count)
{
	for(Town & town : townList)
		if(town.id == id)
			return books::recruit(town, level, count, purseNow);
	return 0;
}

int Sketch::upgrade(ObjectId townId, ObjectId holder, int slot)
{
	if(holder != NoObject && (!alive || holder != hero.id))
		return 0;
	for(Town & town : townList)
	{
		if(town.id != townId || (holder != NoObject && !(town.tile == hero.tile)))
			continue;
		const std::optional<UpgradeOption> taken = books::upgrade(town, holder, slot, purseNow);
		if(!taken)
			return 0;
		if(holder != NoObject)
			hero.strength += static_cast<int64_t>(static_cast<double>(taken->gain) * hero.traits.might);
		return taken->count;
	}
	return 0;
}

bool Sketch::hire(ObjectId)
{
	return false;
}

bool Sketch::buySpellbook(ObjectId)
{
	return false;
}

bool Sketch::buyWarMachine(ObjectId, const std::string &)
{
	return false;
}

bool Sketch::buyArtifact(ObjectId, ObjectId, const std::string &)
{
	return false;
}

bool Sketch::cast(ObjectId, const std::string &, Tile)
{
	return false;
}

bool Sketch::sell(Res resource, int64_t amount)
{
	return books::sell(purseNow, prices, resource, amount);
}

bool Sketch::buy(Res, int64_t)
{
	return false;
}

bool Sketch::takeGarrison(ObjectId id, ObjectId townId)
{
	if(!alive || id != hero.id)
		return false;
	for(Town & town : townList)
		if(town.id == townId && town.tile == hero.tile && town.garrisonStrength > 0)
		{
			hero.strength += static_cast<int64_t>(static_cast<double>(town.garrisonStrength) * hero.traits.might);
			town.garrisonStrength = 0;
			return true;
		}
	return false;
}

bool Sketch::leaveGarrison(ObjectId, ObjectId)
{
	return false;
}

bool Sketch::setGarrisoned(ObjectId, ObjectId, bool)
{
	return false;
}

bool Sketch::fitExpedition(ObjectId id, ObjectId townId, int, int, bool)
{
	return takeGarrison(id, townId);
}

MoveResult Sketch::carry(ObjectId, ObjectId)
{
	return MoveResult::Stuck;
}

void Sketch::endDay()
{
	purseNow += incomeNow;
	if(alive)
		purseNow[Res::Gold] += stipend;
	stepsLeft = hero.traits.pace + std::fmod(stepsLeft, 1.0);
	++today;
}

int64_t Sketch::strength() const
{
	return alive ? hero.strength : 0;
}

int Sketch::revealed() const
{
	return lifted;
}

const Resources & Sketch::income() const
{
	return incomeNow;
}

}

Foresight::Foresight(Kingdom policy, std::unique_ptr<Forecast> fights, Yield yield, int days)
	: policy(std::move(policy))
	, fights(std::move(fights))
	, yield(yield)
	, days(days)
{
}

double Foresight::worth(const View & now, ObjectId hero, const Boon & boon)
{
	const double perTile = yield.density(survey(now), now.prizes());
	Sketch sketch(now, hero, boon, *fights);
	for(int d = 0; d < days; ++d)
	{
		policy.takeTurn(sketch);
		sketch.endDay();
	}
	const int daysLeft = std::max(0, yield.horizonDays - days);
	double total = static_cast<double>(goldValue(sketch.purse()));
	total += static_cast<double>(goldValue(sketch.income())) * daysLeft;
	total += static_cast<double>(sketch.strength()) * GoldPerStrength;
	for(const Town & town : sketch.towns())
		total += static_cast<double>(town.garrisonStrength) * GoldPerStrength;
	total += sketch.revealed() * perTile;
	return total;
}

Choice Foresight::choose(const View & now, ObjectId hero, const std::vector<Boon> & offers)
{
	Choice choice;
	const Boon none;
	const double plain = worth(now, hero, none);
	for(const Boon & offer : offers)
	{
		double value = offer == none ? plain : worth(now, hero, offer);
		if(atLeast(offer, none))
			value = std::max(value, plain + static_cast<double>(offer.dailyGold) * days);
		choice.worth.push_back(value);
		const Boon & kept = offers[choice.pick];
		const double best = choice.worth[choice.pick];
		if(value > best || (value == best && atLeast(offer, kept) && !(offer == kept)))
			choice.pick = choice.worth.size() - 1;
	}
	return choice;
}

Foresight makeForesight()
{
	Yield yield;
	yield.horizonDays = 28;
	return Foresight(makeKingdom(), std::make_unique<StrengthForecast>(), yield, 7);
}

}
