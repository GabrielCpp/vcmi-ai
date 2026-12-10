#include "guards.h"

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"

#include <algorithm>
#include <map>
#include <optional>

using vanguard::Owner;
using vanguard::Res;
using namespace vanguard::sim;

namespace
{

struct Prizes
{
	int places = 0;
	int64_t gold = 0;
	int64_t goods = 0;
	int64_t daily = 0;
	int64_t experience = 0;
	int64_t army = 0;
	int64_t units = 0;
	int mights = 0;
	std::map<std::string, int> kinds;

	void add(const PlaceSpec & place)
	{
		++places;
		++kinds[place.kind];
		gold += place.gift.once[Res::Gold];
		daily += place.gift.daily[Res::Gold];
		for(int i = 0; i < static_cast<int>(Res::Gold); ++i)
			goods += place.gift.once.amount[i] + 7 * place.gift.daily.amount[i];
		experience += place.gift.experience;
		army += place.gift.army.total();
		for(const Units & offered : place.gift.units)
			units += offered.available * offered.unitStrength;
		if(place.gift.might > 1.0)
			++mights;
	}

	void print(const char * label) const
	{
		std::printf(" | %s %d", label, places);
		if(places == 0)
			return;
		std::printf(" gold %lld goods %lld daily %lld exp %lld army %lld units %lld might %d:", static_cast<long long>(gold), static_cast<long long>(goods), static_cast<long long>(daily), static_cast<long long>(experience), static_cast<long long>(army), static_cast<long long>(units), mights);
		for(const auto & [kind, count] : kinds)
			std::printf(" %s*%d", kind.c_str(), count);
	}
};

struct Post
{
	int cost = 0;
	int before = 0;
	int lookouts = 0;
	Prizes alone;
	Prizes deeper;
};

struct Trail
{
	std::vector<Node> guards;
	int cost = 0;
	std::vector<int> costs;
	bool reached = false;
};

Trail trailTo(const Atlas & atlas, Node from, Node goal)
{
	Trail trail;
	auto post = [&](Node guard, int at)
	{
		if(std::find(trail.guards.begin(), trail.guards.end(), guard) != trail.guards.end())
			return;
		trail.guards.push_back(guard);
		trail.costs.push_back(at);
	};
	Node at = from;
	while(at != goal)
	{
		const Node hop = atlas.next(at, goal);
		const Way * way = hop == NoNode ? nullptr : atlas.way(at, hop);
		if(!way)
			return trail;
		for(const Stop & stop : atlas.stops(*way))
			post(stop.guard, trail.cost + stop.at);
		trail.cost += way->cost;
		const PlaceSpec * place = atlas.place(hop);
		if(place && place->guard > 0)
			post(hop, trail.cost);
		at = hop;
	}
	trail.reached = true;
	return trail;
}

int strongest(const Start & start)
{
	int best = 0;
	for(size_t i = 1; i < start.heroes.size(); ++i)
		if(start.heroes[i].army.total() > start.heroes[best].army.total())
			best = static_cast<int>(i);
	return best;
}

struct Pick
{
	Start start;
	int chosen = 0;
	int64_t ours = 0;
};

std::optional<Pick> pickHero(const Args & args)
{
	Pick pick{load(args.words[0])};
	if(pick.start.heroes.empty())
		return std::nullopt;
	pick.chosen = strongest(pick.start);
	for(size_t i = 0; i < pick.start.heroes.size(); ++i)
		if(pick.start.heroes[i].id == args.number("hero", -1))
			pick.chosen = static_cast<int>(i);
	const HeroSpec & hero = pick.start.heroes[pick.chosen];
	pick.ours = static_cast<int64_t>(static_cast<double>(hero.army.total()) * hero.might);
	return pick;
}

}

int guardsCommand(const Args & args)
{
	if(args.words.empty())
		return 2;
	std::optional<Pick> pick = pickHero(args);
	if(!pick)
		return 1;
	const Start & start = pick->start;
	const int chosen = pick->chosen;
	const int64_t ours = pick->ours;
	const HeroSpec & hero = start.heroes[chosen];
	const double within = args.real("days", 4.0);
	Atlas atlas(start);
	RatioOdds odds;

	std::map<Node, Post> posts;
	Prizes open;
	Prizes far;
	Prizes cut;
	for(size_t i = 0; i < start.places.size(); ++i)
	{
		const PlaceSpec & place = start.places[i];
		if(place.spent || place.owner == Owner::Us)
			continue;
		const Node goal = atlas.placeNode(static_cast<int>(i));
		const Trail trail = trailTo(atlas, atlas.campNode(chosen), goal);
		if(!trail.reached)
		{
			cut.add(place);
			continue;
		}
		for(size_t g = 0; g < trail.guards.size(); ++g)
		{
			Post & post = posts[trail.guards[g]];
			post.cost = trail.costs[g];
			post.before = static_cast<int>(g);
		}
		if(place.zone)
			continue;
		if(trail.guards.empty())
			(trail.cost <= within * hero.daily ? open : far).add(place);
		else if(trail.guards.size() == 1)
			posts[trail.guards.front()].alone.add(place);
		else
			posts[trail.guards.front()].deeper.add(place);
	}

	int freeLookouts = 0;
	int cutLookouts = 0;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		if(atlas.node(node).kind != NodeKind::Lookout)
			continue;
		const Trail trail = trailTo(atlas, atlas.campNode(chosen), node);
		if(!trail.reached)
			++cutLookouts;
		else if(trail.guards.empty())
			++freeLookouts;
		else
		{
			Post & post = posts[trail.guards.front()];
			post.cost = trail.costs.front();
			++post.lookouts;
		}
	}

	std::printf("day %d hero %d at %d,%d army %lld strength %lld walks %d a day\n", start.day, hero.id, hero.tile.x, hero.tile.y, static_cast<long long>(hero.army.total()), static_cast<long long>(ours), hero.daily);
	std::printf("free");
	open.print("near");
	far.print("far");
	cut.print("cut off");
	std::printf(" | lookouts free %d cut off %d\n", freeLookouts, cutLookouts);

	std::vector<std::pair<int, Node>> order;
	for(const auto & [node, post] : posts)
		order.emplace_back(post.cost, node);
	std::sort(order.begin(), order.end());
	for(const auto & [cost, node] : order)
	{
		const Post & post = posts[node];
		const PlaceSpec & place = *atlas.place(node);
		if(cost > within * hero.daily)
			continue;
		std::printf("%s %d at %d,%d days %.1f behind %d guard %lld chance %.2f loss %.2f", place.kind.c_str(), place.id, place.tile.x, place.tile.y, static_cast<double>(cost) / std::max(1, hero.daily), post.before, static_cast<long long>(place.guard), odds.chance(ours, place.guard), odds.loss(ours, place.guard));
		post.alone.print("alone");
		post.deeper.print("deeper");
		std::printf(" | lookouts %d\n", post.lookouts);
	}
	return 0;
}

int reachCommand(const Args & args)
{
	if(args.words.empty())
		return 2;
	std::optional<Pick> pick = pickHero(args);
	if(!pick)
		return 1;
	Atlas atlas(pick->start);
	RatioOdds odds;
	for(size_t i = 0; i < pick->start.places.size(); ++i)
	{
		const PlaceSpec & place = pick->start.places[i];
		if(place.owner == Owner::Us || (place.kind != "dwelling" && place.kind != "mine" && place.kind != "town"))
			continue;
		const Trail trail = trailTo(atlas, atlas.campNode(pick->chosen), atlas.placeNode(static_cast<int>(i)));
		double chance = 1.0;
		for(const Node guard : trail.guards)
			chance = std::min(chance, odds.chance(pick->ours, atlas.place(guard)->guard));
		std::printf("reach %d %s %s reached %d days %.1f chance %.2f\n", place.id, place.kind.c_str(), place.owner == Owner::Other ? "other" : "none", trail.reached ? 1 : 0, static_cast<double>(trail.cost) / std::max(1, pick->start.heroes[pick->chosen].daily), chance);
	}
	return 0;
}
