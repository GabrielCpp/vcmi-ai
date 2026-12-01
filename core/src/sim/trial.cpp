#include "vanguard/sim/trial.h"

#include <deque>
#include <istream>
#include <set>
#include <sstream>

namespace vanguard::sim
{

namespace
{

struct Pending
{
	Node node = NoNode;
	int day = 1;
};

[[noreturn]] void reject(int line, const std::string & why)
{
	throw BadTrace("trace line " + std::to_string(line) + ": " + why);
}

class Replay
{
public:
	Replay(const Rulebook & rulebook, Position position, const Trace & trace)
		: rules(rulebook)
		, atlas(rulebook.atlas())
		, trace(trace)
	{
		result.end = std::move(position);
		const Start & start = atlas.start();
		for(size_t i = 0; i < start.places.size(); ++i)
		{
			objects[start.places[i].id] = atlas.placeNode(static_cast<int>(i));
			if(start.places[i].kind == "waypoint")
				waypoints[start.places[i].tile] = atlas.placeNode(static_cast<int>(i));
		}
		for(size_t i = 0; i < start.towns.size(); ++i)
		{
			objects[start.towns[i].id] = atlas.seatNode(static_cast<int>(i));
			seats[start.towns[i].id] = static_cast<int>(i);
		}
		for(size_t i = 0; i < trace.captains.size() && i < result.end.captains.size(); ++i)
			heroes[trace.captains[i]] = static_cast<int>(i);
		queues.resize(result.end.captains.size());
		for(Node n = 0; n < atlas.size(); ++n)
			result.end.marks[n] |= Known;
	}

	Trial run(int lastDay)
	{
		Position & position = result.end;
		size_t cursor = 0;
		for(int day = position.day; day <= lastDay; ++day)
		{
			pumpAll();
			while(cursor < trace.entries.size() && trace.entries[cursor].day <= day)
				apply(trace.entries[cursor++]);
			settle();
			pumpAll();
			settle();
			TrialDay today;
			today.row = dayRow(position);
			today.done = done;
			for(const std::deque<Pending> & queue : queues)
				for(const Pending & pending : queue)
					today.backlog += pending.day < day ? 1 : 0;
			result.days.push_back(today);
			if(day < lastDay)
				rules.dawn(position);
		}
		for(const Entry & order : orders)
			unmet(order);
		return std::move(result);
	}

private:
	const Rulebook & rules;
	const Atlas & atlas;
	const Trace & trace;
	Trial result;
	std::map<int, Node> objects;
	std::map<int, int> seats;
	std::map<int, int> heroes;
	std::map<Tile, Node> waypoints;
	std::vector<std::deque<Pending>> queues;
	std::deque<Entry> orders;
	int done = 0;

	void fail(const std::string & reason, int64_t count = 1)
	{
		result.failures[reason] += count;
	}

	void finish(int captain)
	{
		result.lag[result.end.day - queues[captain].front().day] += 1;
		queues[captain].pop_front();
		++done;
	}

	void miss(int captain, const std::string & reason)
	{
		fail(reason);
		result.misses.push_back({result.end.day, captain, result.end.captains[captain].at, queues[captain].front().node, reason});
		queues[captain].pop_front();
	}

	bool marched(int captain)
	{
		Position & position = result.end;
		int won = position.won;
		int lost = position.lost;
		const Captain & hero = position.captains[captain];
		TrialFight fight;
		fight.day = position.day;
		fight.captain = captain;
		fight.army = hero.army.total();
		fight.might = static_cast<int64_t>(static_cast<double>(hero.army.total()) * hero.might);
		fight.from = hero.at;
		fight.to = hero.to;
		bool moved = rules.march(position, captain);
		if(position.won != won || position.lost != lost)
		{
			fight.after = hero.army.total();
			fight.won = position.lost == lost;
			fight.guard = position.clash.at;
			fight.theirs = position.clash.theirs;
			result.fights.push_back(fight);
		}
		return moved;
	}

	void pump(int captain)
	{
		Position & position = result.end;
		std::deque<Pending> & queue = queues[captain];
		while(!queue.empty())
		{
			const Captain & hero = position.captains[captain];
			if(!hero.alive)
			{
				fail("dead", static_cast<int64_t>(queue.size()));
				queue.clear();
				return;
			}
			if(hero.points <= 0)
				return;
			Node node = queue.front().node;
			if(hero.to == NoNode)
			{
				if(hero.at == node)
				{
					rules.muster(position, captain);
					finish(captain);
					continue;
				}
				if(!rules.go(position, captain, node, false))
				{
					miss(captain, "no-way");
					continue;
				}
			}
			int points = hero.points;
			Node from = hero.at;
			while(marched(captain) && hero.to != NoNode)
			{
			}
			if(hero.alive && hero.at == node && hero.to == NoNode)
				finish(captain);
			else if(hero.alive && hero.to == NoNode && hero.at == from && hero.points == points)
			{
				miss(captain, "stuck");
			}
		}
	}

	void pumpAll()
	{
		for(size_t i = 0; i < queues.size(); ++i)
			pump(static_cast<int>(i));
	}

	void push(int realHero, Node node, int day)
	{
		auto found = heroes.find(realHero);
		if(found == heroes.end())
			return fail("unknown-hero");
		queues[found->second].push_back({node, day});
		pump(found->second);
	}

	void order(const Entry & entry)
	{
		auto town = seats.find(entry.a);
		if(town == seats.end())
			return fail("unknown-object");
		if(entry.step == Step::Build && atlas.buildingIndex(town->second, entry.b) < 0)
			return fail("build-other");
		orders.push_back(entry);
	}

	bool filled(Entry & entry)
	{
		Position & position = result.end;
		int seat = seats.find(entry.a)->second;
		if(entry.step == Step::Build)
			return rules.build(position, seat, atlas.buildingIndex(seat, entry.b));
		entry.c -= static_cast<int>(rules.enlist(position, seat, entry.b, entry.c));
		return entry.c <= 0;
	}

	void settle()
	{
		std::deque<Entry> waiting;
		for(Entry & entry : orders)
		{
			if(filled(entry))
				result.late[result.end.day - entry.day] += 1;
			else
				waiting.push_back(entry);
		}
		orders = std::move(waiting);
	}

	void unmet(const Entry & entry)
	{
		const Position & position = result.end;
		int seat = seats.find(entry.a)->second;
		if(entry.step == Step::Recruit)
		{
			fail("recruit-short");
			return fail("recruit-missing", entry.c);
		}
		int index = atlas.buildingIndex(seat, entry.b);
		if(!rules.needsMet(position, seat, index))
			fail("build-needs");
		else if(position.seats[seat].built[index] || position.seats[seat].builtToday)
			fail("build-other");
		else
			fail("build-purse");
	}

	void hire(const Entry & entry)
	{
		auto town = seats.find(entry.a);
		if(town == seats.end())
			return fail("unknown-object");
		if(!rules.hire(result.end, town->second))
			return fail("hire");
		heroes[entry.b] = static_cast<int>(result.end.captains.size()) - 1;
		queues.emplace_back();
	}

	void apply(const Entry & entry)
	{
		switch(entry.step)
		{
		case Step::Build:
		case Step::Recruit:
			return order(entry);
		case Step::Hire:
			return hire(entry);
		case Step::Visit:
		{
			auto found = objects.find(entry.b);
			if(found == objects.end())
				return fail("unknown-object");
			return push(entry.a, found->second, entry.day);
		}
		case Step::Reach:
		{
			auto found = waypoints.find(Tile{entry.b, entry.c, entry.d});
			if(found == waypoints.end())
				return fail("off-ground");
			return push(entry.a, found->second, entry.day);
		}
		}
	}
};

bool reachable(const Ground & ground, Tile tile)
{
	return ground.holds(tile) && ground.step[ground.index(tile)] != 0;
}

}

Trace readTrace(std::istream & in)
{
	Trace trace;
	std::string text;
	int day = 1;
	int number = 0;
	bool headed = false;
	while(std::getline(in, text))
	{
		++number;
		std::istringstream line(text);
		std::string word;
		if(!(line >> word))
			continue;
		if(!headed)
		{
			int version = 0;
			if(word != "vanguard-trace" || !(line >> version) || version != 1)
				reject(number, "expected the header vanguard-trace 1");
			headed = true;
			continue;
		}
		Entry entry;
		entry.day = day;
		bool good = true;
		if(word == "captain")
		{
			int id = 0;
			if(!(line >> id))
				reject(number, "bad captain");
			trace.captains.push_back(id);
			continue;
		}
		if(word == "day")
		{
			if(!(line >> day))
				reject(number, "bad day");
			continue;
		}
		if(word == "build")
		{
			entry.step = Step::Build;
			good = static_cast<bool>(line >> entry.a >> entry.b);
		}
		else if(word == "hire")
		{
			entry.step = Step::Hire;
			good = static_cast<bool>(line >> entry.a >> entry.b);
		}
		else if(word == "recruit")
		{
			entry.step = Step::Recruit;
			good = static_cast<bool>(line >> entry.a >> entry.b >> entry.c);
		}
		else if(word == "visit")
		{
			entry.step = Step::Visit;
			good = static_cast<bool>(line >> entry.a >> entry.b);
		}
		else if(word == "reach")
		{
			entry.step = Step::Reach;
			good = static_cast<bool>(line >> entry.a >> entry.b >> entry.c >> entry.d);
		}
		else
			reject(number, "unknown record " + word);
		if(!good)
			reject(number, "bad " + word);
		trace.entries.push_back(entry);
	}
	if(!headed)
		reject(number, "empty trace");
	return trace;
}

Start withWaypoints(Start start, const Trace & trace)
{
	int next = 1;
	for(const PlaceSpec & place : start.places)
		next = std::max(next, place.id + 1);
	for(const TownSpec & town : start.towns)
		next = std::max(next, town.id + 1);
	for(const HeroSpec & hero : start.heroes)
		next = std::max(next, hero.id + 1);
	std::set<Tile> added;
	for(const Entry & entry : trace.entries)
	{
		if(entry.step != Step::Reach)
			continue;
		Tile tile{entry.b, entry.c, entry.d};
		if(!reachable(start.ground, tile) || !added.insert(tile).second)
			continue;
		PlaceSpec place;
		place.id = next++;
		place.tile = tile;
		place.kind = "waypoint";
		place.seen = true;
		start.places.push_back(place);
	}
	return start;
}

Trial replay(const Rulebook & rulebook, Position position, const Trace & trace, int lastDay)
{
	return Replay(rulebook, std::move(position), trace).run(lastDay);
}

}
