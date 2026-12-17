#include "setup.h"

#include "vanguard/bred/breeder.h"
#include "vanguard/bred/campaigner.h"
#include "vanguard/bridge/stage.h"
#include "vanguard/chooser/chooser.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/beyond.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/land.h"
#include "vanguard/sim/legs.h"
#include "vanguard/sim/morning.h"
#include "vanguard/sim/sightings.h"
#include "vanguard/sim/start.h"
#include "vanguard/sim/worth.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

using vanguard::Owner;
using vanguard::Res;
using vanguard::Tile;
using namespace vanguard::sim;
#include "mornings.h"

namespace
{

void tally(const Start & start, int general)
{
	for(const HeroSpec & hero : start.heroes)
		std::printf(" %s%d:%lld", hero.id == general ? "*" : "", hero.id, static_cast<long long>(hero.army.total()));
	for(const TownSpec & town : start.towns)
		std::printf(" town:%lld", static_cast<long long>(town.garrison.total()));
	std::printf("\n");
}

void leads(const Season & season, Plan plan, const Start & start)
{
	std::printf("  by general:");
	for(int lead = -1; lead < static_cast<int>(start.heroes.size()); ++lead)
	{
		plan.lead = lead;
		std::printf(" %d=%.0f", lead < 0 ? vanguard::NoObject : start.heroes[lead].id, season.score(plan));
	}
	std::printf("\n");
}

std::vector<Opening> openingsAsked(const Atlas & atlas, const std::string & text)
{
	std::vector<Opening> asked;
	std::stringstream list(text);
	std::string item;
	while(std::getline(list, item, ';'))
	{
		int hero = 0;
		int x = 0;
		int y = 0;
		if(std::sscanf(item.c_str(), "%d:%d,%d", &hero, &x, &y) != 3)
			throw std::runtime_error("weigh wants hero:x,y, got " + item);
		const std::vector<HeroSpec> & heroes = atlas.start().heroes;
		const auto found = std::find_if(heroes.begin(), heroes.end(), [&](const HeroSpec & each) { return each.id == hero; });
		if(found == heroes.end())
			throw std::runtime_error("no hero " + std::to_string(hero));
		Node goal = NoNode;
		for(Node node = 0; node < atlas.size() && goal == NoNode; ++node)
			if(atlas.node(node).tile.x == x && atlas.node(node).tile.y == y)
				goal = node;
		if(goal == NoNode)
			throw std::runtime_error("no place at " + item);
		asked.push_back(Opening{static_cast<int>(found - heroes.begin()), goal});
	}
	return asked;
}

void heroLines(const char * label, const Atlas & atlas, const Plan & plan, const std::vector<Order> & given, const Position & evening)
{
	const Start & start = atlas.start();
	for(size_t i = 0; i < start.heroes.size(); ++i)
	{
		std::printf("  %shero %d at %d,%d targets %zu legs:", label, start.heroes[i].id, start.heroes[i].tile.x, start.heroes[i].tile.y, i < plan.targets.size() ? plan.targets[i].size() : size_t{0});
		for(const Order & order : given)
		{
			if(const Leg * leg = std::get_if<Leg>(&order); leg && leg->captain == static_cast<int>(i))
				spot(atlas, leg->to);
			if(const Venture * venture = std::get_if<Venture>(&order); venture && venture->captain == static_cast<int>(i))
				std::printf(" edge@%d,%d", venture->to.x, venture->to.y);
			if(const Carry * carry = std::get_if<Carry>(&order); carry && carry->captain == static_cast<int>(i))
				std::printf(" carry");
		}
		std::printf(" | evening at");
		spot(atlas, evening.captains[i].at);
		std::printf(" aim");
		spot(atlas, evening.captains[i].aim);
		std::printf(" host %lld\n", static_cast<long long>(evening.captains[i].army.total()));
	}
}

void aheadLine(const char * label, const Rulebook & rules, const Position & position, const Plan & plan, int lastDay, bool trace)
{
	const Start & start = rules.atlas().start();
	std::printf("  %sahead:", label);
	std::vector<uint8_t> marks = position.marks;
	std::vector<int64_t> learned;
	for(const Captain & hero : position.captains)
		learned.push_back(hero.experience);
	const Position end = vanguard::sim::play(rules, position, plan, lastDay, [&](const Position & at)
	{
		for(size_t i = 0; i < at.marks.size() && i < start.places.size(); ++i)
			if((at.marks[i] & Fallen) && !(marks[i] & Fallen))
			{
				std::string by;
				for(size_t c = 0; c < at.captains.size() && c < learned.size(); ++c)
					if(at.captains[c].experience > learned[c])
						by += (by.empty() ? "#" : "+") + std::to_string(c);
				std::printf(" d%d:%s@%d,%d%s", at.day, start.places[i].kind.c_str(), start.places[i].tile.x, start.places[i].tile.y, by.c_str());
			}
		for(size_t i = 0; i < at.marks.size() && i < start.places.size(); ++i)
			if((at.marks[i] & Ours) && !(marks[i] & Ours) && start.places[i].kind == "town")
				std::printf(" d%d:TOWN@%d,%d", at.day, start.places[i].tile.x, start.places[i].tile.y);
		for(size_t i = 0; i < at.marks.size() && i < start.places.size(); ++i)
		{
			const std::string & kind = start.places[i].kind;
			if(((at.marks[i] & Ours) && !(marks[i] & Ours)) || ((at.marks[i] & Taken) && !(marks[i] & Taken)))
				if(kind == "mine" || kind == "dwelling")
					std::printf(" d%d:%s@%d,%d", at.day, kind == "mine" ? "MINE" : "DWELLING", start.places[i].tile.x, start.places[i].tile.y);
		}
		marks = at.marks;
		learned.clear();
		for(const Captain & hero : at.captains)
			learned.push_back(hero.experience);
		if(!trace)
			return;
		std::printf("\n    d%d gold %lld income %lld lead %.0f hosts", at.day, static_cast<long long>(at.purse[Res::Gold]), static_cast<long long>(at.income[Res::Gold]), LeadWorth().of(at));
		for(const Captain & hero : at.captains)
			std::printf(" %lld*%.2f", static_cast<long long>(hero.alive ? hero.army.total() : -1), hero.might);
		std::printf(" towns");
		for(const Seat & seat : at.seats)
			std::printf(" %lld", static_cast<long long>(seat.garrison.total()));
		std::printf(" |");
	});
	std::printf(" | day %d won %d lost %d lead %.0f revealed %d\n", end.day, end.won, end.lost, LeadWorth().of(end), revealed(rules.atlas(), end));
}

void orders(const Rulebook & rules, const Season & season, const Plan & plan, bool trace)
{
	const Atlas & atlas = rules.atlas();
	const Start & start = atlas.start();
	Position position = season.first;
	position.random = season.seeds.front();
	const std::vector<Order> given = today(rules, position, plan, season.lastDay);
	const Position evening = oneDay(rules, position, plan, season.lastDay);
	const Habits & habits = plan.habits;
	std::printf("  habits caution %.2f explore %.1f army %.2f experience %.2f heroes %d learn %d dwell %d\n", habits.caution, habits.explore, habits.armyGold, habits.experienceGold, habits.heroes, habits.learn ? 1 : 0, habits.dwell ? 1 : 0);
	std::printf("  flow hold %d shares", plan.hold);
	for(int share : plan.shares)
		std::printf(" %d", share);
	std::printf(" meets");
	for(const Meet & meeting : plan.meets)
		std::printf(" d%d:%d>%d", meeting.day, meeting.giver, meeting.taker);
	std::printf("\n");
	heroLines("", atlas, plan, given, evening);
	std::printf("  evening revealed %d\n", revealed(atlas, evening));
	for(size_t i = 0; i < start.heroes.size() && i < evening.captains.size(); ++i)
		std::printf("  hero %d evening exposed %d\n", start.heroes[i].id, rules.exposed(evening, evening.captains[i]) ? 1 : 0);
	for(size_t seat = 0; seat < start.towns.size(); ++seat)
	{
		const TownSpec & town = start.towns[seat];
		std::printf("  town %d reserve %lld goals:", town.id, static_cast<long long>(plan.habits.reserve));
		for(size_t i = 0; seat < plan.builds.size() && i < plan.builds[seat].size(); ++i)
			if(const int goal = plan.builds[seat][i]; goal >= 0 && goal < static_cast<int>(town.buildings.size()) && !position.seats[seat].built[goal])
				std::printf(" %d", town.buildings[goal].id);
		std::printf(" | raises:");
		for(const Order & order : given)
			if(const Raise * raise = std::get_if<Raise>(&order); raise && raise->seat == static_cast<int>(seat))
				std::printf(" %d", town.buildings[raise->building].id);
		std::printf(" | levies:");
		for(const Order & order : given)
			if(const Levy * levy = std::get_if<Levy>(&order); levy && levy->seat == static_cast<int>(seat))
				std::printf(" %d*%d", levy->level, levy->count);
		std::printf(" | refits:");
		for(const Order & order : given)
			if(const Refit * refit = std::get_if<Refit>(&order); refit && refit->seat == static_cast<int>(seat))
				std::printf(" %d", refit->kind);
		std::printf(" | gold %lld to %lld | garrison %lld to %lld\n", static_cast<long long>(position.purse[Res::Gold]), static_cast<long long>(evening.purse[Res::Gold]), static_cast<long long>(position.seats[seat].garrison.total()), static_cast<long long>(evening.seats[seat].garrison.total()));
	}
	aheadLine("", rules, position, plan, season.lastDay, trace);
	if(season.lands.empty())
		return;
	const Land & land = *season.lands.front();
	Position there = land.first;
	there.random = season.seeds.front();
	const Plan named = land.named(plan);
	const Position landEvening = oneDay(land.rulebook, there, named, season.lastDay);
	heroLines("in the land ", land.atlas, named, today(land.rulebook, there, named, season.lastDay), landEvening);
	std::printf("  in the land evening revealed %d\n", revealed(land.atlas, landEvening));
	aheadLine("in the land ", land.rulebook, there, named, season.lastDay, trace);
}

std::vector<std::string> goalWords(const Atlas & atlas, const Plan & plan)
{
	const Start & start = atlas.start();
	std::vector<std::string> words;
	char text[96];
	for(size_t c = 0; c < plan.targets.size(); ++c)
		for(const Target & target : plan.targets[c])
		{
			const NodeInfo & info = atlas.node(target.node);
			const PlaceSpec * place = atlas.place(target.node);
			const char * kind = place ? place->kind.c_str() : info.kind == NodeKind::Seat ? "seat" : info.kind == NodeKind::Lookout ? "lookout" : "camp";
			std::snprintf(text, sizeof(text), "h%zu:%s@%d,%d", c, kind, info.tile.x, info.tile.y);
			words.emplace_back(text);
		}
	for(size_t seat = 0; seat < plan.builds.size() && seat < start.towns.size(); ++seat)
		for(int building : plan.builds[seat])
			if(building >= 0 && building < static_cast<int>(start.towns[seat].buildings.size()))
				words.push_back("t" + std::to_string(seat) + ":" + start.towns[seat].buildings[building].name);
	return words;
}

void ranks(const Season & season, const Bred & bred, size_t shown)
{
	const Atlas & atlas = season.rulebook.atlas();
	const Start & start = atlas.start();
	std::vector<std::string> above;
	for(size_t r = 0; r < bred.ranked.size() && r < shown; ++r)
	{
		const Rank & rank = bred.ranked[r];
		const Plan & plan = rank.plan;
		const Position end = season.end(plan, season.seeds.front());
		const DayRow row = dayRow(end);
		std::printf("rank %zu worth %.0f", r + 1, rank.worth);
		if(r > 0)
			std::printf(" (%.0f below #%zu)", bred.ranked[r - 1].worth - rank.worth, r);
		std::printf(" | heroes %d lead %d reserve %lld book %d forge %d dwell %d troopsFirst %d\n", plan.habits.heroes, plan.lead, static_cast<long long>(plan.habits.reserve), plan.habits.book ? 1 : 0, plan.habits.forge ? 1 : 0, plan.habits.dwell ? 1 : 0, plan.habits.troopsFirst ? 1 : 0);
		std::printf("  day %d army %lld garrison %lld income %lld gold %lld level %d heroes %d taken %d won %d lost %d troopGold %lld buildGold %lld hireGold %lld soldGold %lld\n", row.day, static_cast<long long>(row.army), static_cast<long long>(row.garrison), static_cast<long long>(row.income), static_cast<long long>(row.gold), row.level, row.heroes, row.taken, row.won, row.lost, static_cast<long long>(row.tally.troopGold), static_cast<long long>(row.tally.buildGold), static_cast<long long>(row.tally.hireGold), static_cast<long long>(row.tally.soldGold));
		for(size_t c = 0; c < plan.targets.size(); ++c)
		{
			if(plan.targets[c].empty())
				continue;
			if(c < start.heroes.size())
				std::printf("  hero %d:", start.heroes[c].id);
			else
				std::printf("  hired %zu:", c);
			for(const Target & target : plan.targets[c])
				spot(atlas, target.node);
			std::printf("\n");
		}
		for(size_t seat = 0; seat < plan.builds.size() && seat < start.towns.size(); ++seat)
		{
			if(plan.builds[seat].empty())
				continue;
			std::printf("  town %d builds:", start.towns[seat].id);
			for(int building : plan.builds[seat])
				if(building >= 0 && building < static_cast<int>(start.towns[seat].buildings.size()))
					std::printf(" %s", start.towns[seat].buildings[building].name.c_str());
			std::printf("\n");
		}
		Position morning = season.first;
		morning.random = season.seeds.front();
		std::printf("  today:");
		for(const Order & order : today(season.rulebook, morning, plan, season.lastDay))
		{
			if(const Leg * leg = std::get_if<Leg>(&order))
			{
				if(leg->captain < static_cast<int>(start.heroes.size()))
					std::printf(" %d->", start.heroes[leg->captain].id);
				else
					std::printf(" hired%d->", leg->captain);
				spot(atlas, leg->to);
			}
			else if(const Raise * raise = std::get_if<Raise>(&order))
				std::printf(" build:%s", start.towns[raise->seat].buildings[raise->building].name.c_str());
			else if(const Call * call = std::get_if<Call>(&order))
				std::printf(" hire@town%d", start.towns[call->seat].id);
			else if(const Levy * levy = std::get_if<Levy>(&order))
				std::printf(" recruit:L%d*%d", levy->level, levy->count);
			else if(const Sell * sell = std::get_if<Sell>(&order))
				std::printf(" sell:%d*%lld", static_cast<int>(sell->resource), static_cast<long long>(sell->amount));
			else if(const Buy * buy = std::get_if<Buy>(&order))
				std::printf(" buy:%d*%lld", static_cast<int>(buy->resource), static_cast<long long>(buy->amount));
			else if(std::holds_alternative<Study>(order))
				std::printf(" spellbook");
			else if(std::holds_alternative<Forge>(order))
				std::printf(" machine");
			else if(std::holds_alternative<Shop>(order))
				std::printf(" artifact");
			else if(std::holds_alternative<Carry>(order))
				std::printf(" carry");
			else if(const Refit * refit = std::get_if<Refit>(&order))
				std::printf(" upgrade@town%d", start.towns[refit->seat].id);
			else if(const Venture * venture = std::get_if<Venture>(&order))
				std::printf(" h%d->edge@%d,%d", venture->captain, venture->to.x, venture->to.y);
			else if(const Cast * cast = std::get_if<Cast>(&order))
				std::printf(" h%d:cast:%s", cast->captain, cast->spell.c_str());
		}
		std::printf("\n");
		const std::vector<std::string> words = goalWords(atlas, plan);
		if(r > 0)
		{
			std::printf("  against #%zu:", r);
			for(const std::string & word : words)
				if(std::find(above.begin(), above.end(), word) == above.end())
					std::printf(" +%s", word.c_str());
			for(const std::string & word : above)
				if(std::find(words.begin(), words.end(), word) == words.end())
					std::printf(" -%s", word.c_str());
			std::printf("\n");
		}
		above = words;
	}
}

Plan forced(const Args & args, const Atlas & atlas, Plan plan)
{
	const Start & start = atlas.start();
	std::vector<int> goals;
	std::istringstream raised(args.text("raise", ""));
	for(std::string word; std::getline(raised, word, ',');)
		for(size_t i = 0; !start.towns.empty() && i < start.towns.front().buildings.size(); ++i)
			if(start.towns.front().buildings[i].id == std::stoi(word))
				goals.push_back(static_cast<int>(i));
	if(!goals.empty())
	{
		if(plan.builds.empty())
			plan.builds.resize(1);
		plan.builds.front().insert(plan.builds.front().begin(), goals.begin(), goals.end());
	}
	if(!args.has("force"))
		return plan;
	int captain = plan.lead;
	for(size_t i = 0; captain < 0 && i < start.heroes.size(); ++i)
		if(start.heroes[i].id == args.number("hero", start.heroes.front().id))
			captain = static_cast<int>(i);
	if(captain < 0)
		return plan;
	if(static_cast<int>(plan.targets.size()) <= captain)
		plan.targets.resize(captain + 1);
	std::vector<Target> front;
	std::istringstream list(args.text("force", ""));
	for(std::string word; std::getline(list, word, ',');)
		for(size_t i = 0; i < start.places.size(); ++i)
			if(start.places[i].id == std::stoi(word))
				front.push_back(Target{atlas.placeNode(static_cast<int>(i)), false});
	plan.targets[captain].insert(plan.targets[captain].begin(), front.begin(), front.end());
	return plan;
}

const char * missedBecause(const Rulebook & rules, const Position & end, size_t captain, int place)
{
	if(captain >= end.captains.size())
		return "unhired";
	const Captain & hero = end.captains[captain];
	if(!hero.alive)
		return "dead";
	if(hero.army.total() <= 100)
		return "stripped";
	if(rules.atlas().far(hero.at, rules.atlas().placeNode(place)) < 0)
		return "nopath";
	return "refused";
}

void fidelityLine(const Rulebook & rules, const Season & season, const Plan & plan, int day)
{
	const Start & start = rules.atlas().start();
	Position position = season.first;
	position.random = season.seeds.front();
	const Position at = vanguard::sim::play(rules, position, plan, day, [](const Position &) {});
	const DayRow row = dayRow(at);
	int towns = 0;
	int dwellings = 0;
	for(int seat = 0; seat < static_cast<int>(start.towns.size()); ++seat)
		if(rules.holds(at, seat))
			++towns;
	for(size_t place = 0; place < start.places.size(); ++place)
		if(place < at.marks.size() && (at.marks[place] & Ours))
		{
			if(start.places[place].kind == "town")
				++towns;
			if(start.places[place].kind == "dwelling")
				++dwellings;
		}
	int level = 0;
	for(const Captain & hero : at.captains)
		level = std::max(level, hero.level);
	std::printf("  legs fidelity day %d income %lld towns %d dwellings %d won %d level %d heroes %lld garrison %lld gold %lld\n", row.day, static_cast<long long>(row.income), towns, dwellings, row.won, level, static_cast<long long>(row.host), static_cast<long long>(row.garrison), static_cast<long long>(row.gold));
}

void refusedLines(const Rulebook & rules, const Season & season, const Legs & legs, const Position & end)
{
	const Start & start = rules.atlas().start();
	std::vector<std::pair<size_t, size_t>> missed;
	for(size_t captain = 0; captain < legs.places.size(); ++captain)
		for(size_t i = 0; i < legs.places[captain].size(); ++i)
		{
			const int place = legs.places[captain][i];
			if(start.places[place].guard > 0 && !(static_cast<size_t>(place) < end.marks.size() && (end.marks[place] & (Taken | Fallen | Ours))))
				missed.emplace_back(captain, i);
		}
	Position position = season.first;
	position.random = season.seeds.front();
	vanguard::sim::play(rules, position, legs.plan, season.lastDay, [&](const Position & evening) {
		int64_t heroes = 0;
		for(const Captain & hero : evening.captains)
			if(hero.alive)
				heroes += hero.army.total();
		for(const auto & [captain, i] : missed)
		{
			if(legs.days[captain][i] != evening.day)
				continue;
			const int place = legs.places[captain][i];
			const Node node = rules.atlas().placeNode(place);
			const int64_t theirs = rules.guardAt(evening, node);
			const int64_t ours = captain < evening.captains.size() && evening.captains[captain].alive ? static_cast<int64_t>(evening.captains[captain].force()) : 0;
			std::printf("  legs refused day %d hero %zu %s@%d,%d ours %lld heroes %lld guard %lld chance %.2f loss %.2f\n", evening.day, captain, start.places[place].kind.c_str(), start.places[place].tile.x, start.places[place].tile.y, static_cast<long long>(ours), static_cast<long long>(heroes), static_cast<long long>(theirs), rules.meeting().chance(ours, theirs), rules.meeting().loss(ours, theirs));
		}
	});
}

void dayLines(const Rulebook & rules, const Season & season, const Plan & plan, int lastDay)
{
	const Start & start = rules.atlas().start();
	Position position = season.first;
	position.random = season.seeds.front();
	vanguard::sim::play(rules, position, plan, std::min(lastDay, season.lastDay), [&](const Position & evening) {
		int64_t experience = 0;
		std::string walked;
		for(const Captain & hero : evening.captains)
		{
			experience += hero.experience;
			const Tile & tile = rules.atlas().node(hero.at).tile;
			walked += " " + std::to_string(hero.alive ? hero.daily - hero.points : 0) + "@" + std::to_string(tile.x) + "," + std::to_string(tile.y) + "/" + std::to_string(hero.army.total());
		}
		int hall = 0;
		if(!start.towns.empty() && !evening.seats.empty())
			for(size_t i = 0; i < start.towns.front().buildings.size() && i < evening.seats.front().built.size(); ++i)
				if(evening.seats.front().built[i] && start.towns.front().buildings[i].id >= 10 && start.towns.front().buildings[i].id <= 13)
					hall = std::max(hall, start.towns.front().buildings[i].id - 9);
		if(!start.towns.empty() && !evening.seats.empty())
			for(size_t i = 0; i < start.towns.front().buildings.size() && i < evening.seats.front().built.size(); ++i)
				if(evening.seats.front().built[i])
					walked = " " + std::to_string(start.towns.front().buildings[i].id) + walked;
		int towns = 0;
		for(int seat = 0; seat < static_cast<int>(evening.seats.size()); ++seat)
			towns += rules.holds(evening, seat) ? 1 : 0;
		for(size_t place = 0; place < start.places.size() && place < evening.marks.size(); ++place)
			towns += start.places[place].kind == "town" && (evening.marks[place] & Ours) ? 1 : 0;
		std::printf("  legs day %d income %lld gold %lld found %lld sold %lld built %lld troops %lld hired %lld experience %lld hall %d towns %d walked%s\n", evening.day, static_cast<long long>(evening.income[Res::Gold]), static_cast<long long>(evening.purse[Res::Gold]), static_cast<long long>(evening.tally.foundGold), static_cast<long long>(evening.tally.soldGold), static_cast<long long>(evening.tally.buildGold), static_cast<long long>(evening.tally.troopGold), static_cast<long long>(evening.tally.hireGold), static_cast<long long>(experience), hall, towns, walked.c_str());
	});
}

void followed(const Args & args, const Rulebook & rules, const Season & season, const Plan & bred)
{
	const Atlas & atlas = rules.atlas();
	const Start & start = atlas.start();
	std::ifstream file(args.text("legs", ""));
	const Legs legs = routed(atlas, file);
	std::printf("  legs unmatched %zu:", legs.unmatched.size());
	for(const std::string & stop : legs.unmatched)
		std::printf(" %s", stop.c_str());
	std::printf("\n");
	Season sighted = season;
	for(const std::vector<int> & places : legs.places)
		for(int place : places)
			sighted.first.marks[atlas.placeNode(place)] |= Known;
	Position position = sighted.first;
	position.random = sighted.seeds.front();
	const Position end = vanguard::sim::play(rules, position, legs.plan, sighted.lastDay, [](const Position &) {});
	int listed = 0;
	int reached = 0;
	for(size_t captain = 0; captain < legs.places.size(); ++captain)
	{
		std::printf("  legs hero %zu missed:", captain);
		for(int place : legs.places[captain])
		{
			++listed;
			if(static_cast<size_t>(place) < end.marks.size() && (end.marks[place] & (Taken | Fallen | Ours)))
				++reached;
			else if(start.places[place].guard > 0)
				std::printf(" %s@%d,%d:%s", start.places[place].kind.c_str(), start.places[place].tile.x, start.places[place].tile.y, missedBecause(rules, end, captain, place));
			else
				std::printf(" %s@%d,%d", start.places[place].kind.c_str(), start.places[place].tile.x, start.places[place].tile.y);
		}
		std::printf("\n");
	}
	std::printf("  legs reached %d of %d listed, %zu unmatched\n", reached, listed, legs.unmatched.size());
	refusedLines(rules, sighted, legs, end);
	dayLines(rules, sighted, legs.plan, 28);
	std::printf("  legs %.0f against bred %.0f\n", sighted.score(legs.plan), season.score(bred));
	fidelityLine(rules, sighted, legs.plan, static_cast<int>(args.number("fidelity", 14)));
	fidelityLine(rules, season, bred, static_cast<int>(args.number("fidelity", 14)));
	orders(rules, sighted, legs.plan, args.has("trace"));
}

void landsLine(const Season & season, const Plan & plan)
{
	double won = 0.0;
	double lost = 0.0;
	double killed = 0.0;
	for(uint64_t seed : season.seeds)
	{
		const Land * land = season.landOf(seed);
		Position position = land ? land->first : season.first;
		position.random = seed;
		const Rulebook & rules = land ? land->rulebook : season.rulebook;
		const size_t places = rules.atlas().start().places.size();
		const int won0 = position.won;
		const int lost0 = position.lost;
		std::vector<uint8_t> marks = position.marks;
		double fell = 0.0;
		const Evening note = [&](const Position & evening)
		{
			for(size_t i = 0; i < places; ++i)
			{
				const Node node = rules.atlas().placeNode(static_cast<int>(i));
				const std::string & kind = rules.atlas().start().places[i].kind;
				if((evening.marks[node] & Fallen) && !(marks[node] & Fallen) && kind != "rival" && kind != "town")
					fell += static_cast<double>(rules.guardAt(evening, node));
			}
			marks = evening.marks;
		};
		const Position end = vanguard::sim::play(rules, std::move(position), land ? land->named(plan) : plan, season.lastDay, note);
		won += end.won - won0;
		lost += end.lost - lost0;
		killed += fell;
	}
	const double count = std::max<size_t>(1, season.seeds.size());
	std::printf("  lands won %.2f lost %.2f killed %.0f\n", won / count, lost / count, killed / count);
}

void chosen(const Args & args, const RatioOdds & odds)
{
	for(const std::string & file : args.words)
	{
		Atlas atlas(load(file, args));
		Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
		const Start & start = atlas.start();
		Position position = first(atlas, 0);
		position.random = static_cast<uint64_t>(start.day) * 1000;
		Bearing bearing;
		bearing.horizon = static_cast<int>(args.number("horizon", 0));
		bearing.dayFloor = args.real("dayFloor", bearing.dayFloor);
		bearing.couriers = args.has("couriers");
		bearing.collectorShare = args.real("collectorShare", bearing.collectorShare);
		if(args.has("scorer"))
		{
			std::ifstream in(args.text("scorer", ""));
			bearing.scorer = parseScorer(std::string(std::istreambuf_iterator<char>(in), {}));
		}
		const Plan plan = choose(rules, position, -1, bearing);
		const int lastDay = start.day + static_cast<int>(args.number("ahead", 14));
		const std::vector<Order> given = today(rules, position, plan, lastDay);
		const Position evening = oneDay(rules, position, plan, lastDay);
		std::printf("%s day %d\n", file.c_str(), start.day);
		heroLines("", atlas, plan, given, evening);
		std::printf("trade");
		for(const Order & order : given)
		{
			if(const Sell * sale = std::get_if<Sell>(&order))
				std::printf(" sell %d x%lld", static_cast<int>(sale->resource), static_cast<long long>(sale->amount));
			else if(const Raise * raise = std::get_if<Raise>(&order))
				std::printf(" raise %d:%s", raise->seat, atlas.start().towns[raise->seat].buildings[raise->building].name.c_str());
		}
		std::printf("\n");
		int roaming = 0;
		int couriers = 0;
		int lookouts = 0;
		int holdings = 0;
		for(size_t i = 0; i < position.captains.size(); ++i)
		{
			bool walks = false;
			bool carries = false;
			for(const Order & order : given)
			{
				if(const Carry * carry = std::get_if<Carry>(&order); carry && carry->captain == static_cast<int>(i))
				{
					++couriers;
					carries = true;
				}
				const Leg * leg = std::get_if<Leg>(&order);
				if(!leg || leg->captain != static_cast<int>(i))
					continue;
				walks = true;
				if(atlas.node(leg->to).kind == NodeKind::Lookout)
					++lookouts;
				const PlaceSpec * place = atlas.place(leg->to);
				const int seat = atlas.seatAt(leg->to);
				if((place && place->renewal == Renewal::Owned)
					|| (place && place->kind == "dwelling" && !(position.marks[leg->to] & Ours))
					|| (seat >= 0 && !rules.holds(position, seat)))
					++holdings;
			}
			roaming += walks && !carries ? 1 : 0;
		}
		std::printf("heroes %d couriers %d lookouts %d holdings %d\n", roaming, couriers, lookouts, holdings);
	}
}

void rivalScores(const Season & season, const Plan & plan, int lastDay)
{
	Season far = season;
	far.lastDay = lastDay;
	std::printf(" | to %d", lastDay);
	for(uint64_t seed : far.seeds)
		std::printf(" %.0f", far.month(plan, seed));
}

void rivals(const Args & args, Season & season, const Breeder & breeder, const Plan & before, int months)
{
	const Start & start = season.rulebook.atlas().start();
	const int day = season.first.day;
	std::istringstream list(args.text("rivals", ""));
	for(std::string word; std::getline(list, word, ',');)
	{
		const Bred bred = breedMorning(breeder, season, before, months, std::stoull(word), args.text("general", "bred") == "strongest");
		Position position = season.first;
		position.random = season.seeds.front();
		std::vector<bool> had(position.seats.empty() ? 0 : position.seats.front().built.size());
		for(size_t b = 0; b < had.size(); ++b)
			had[b] = position.seats.front().built[b];
		std::vector<int> today;
		int capitol = 0;
		const Position end = vanguard::sim::play(season.rulebook, position, bred.plan, 28, [&](const Position & evening) {
			if(evening.seats.empty() || start.towns.empty())
				return;
			for(size_t b = 0; b < had.size() && b < evening.seats.front().built.size(); ++b)
				if(evening.seats.front().built[b] && !had[b])
				{
					had[b] = true;
					const int id = start.towns.front().buildings[b].id;
					if(evening.day == day)
						today.push_back(id);
					if(id == 13 && capitol == 0)
						capitol = evening.day;
				}
		});
		const DayRow row = dayRow(end);
		std::printf("rival %s day %d worth %.0f today", word.c_str(), day, bred.worth);
		for(int id : today)
			std::printf(" %d", id);
		std::printf(" capitol %d income28 %lld host28 %lld", capitol, static_cast<long long>(row.income), static_cast<long long>(row.host));
		for(int span : {0, 21, 28})
			rivalScores(season, bred.plan, span == 0 ? season.lastDay : day + span);
		std::printf("\n");
		if(capitol != 0 || !args.has("raise"))
			continue;
		const Plan raised = forced(args, season.rulebook.atlas(), bred.plan);
		const std::vector<std::pair<const char *, std::function<void(Habits &)>>> nudges = {
			{"none", [](Habits &) {}},
			{"armyGold0.5", [](Habits & h) { h.armyGold = 0.5; }},
			{"armyGold0.3", [](Habits & h) { h.armyGold = 0.3; }},
			{"armyGold0", [](Habits & h) { h.armyGold = 0.0; }},
			{"reserve0", [](Habits & h) { h.reserve = 0; }},
			{"nodwell", [](Habits & h) { h.dwell = false; }},
			{"troopsLast", [](Habits & h) { h.troopsFirst = false; }},
		};
		for(const auto & [name, nudge] : nudges)
		{
			Plan edited = raised;
			nudge(edited.habits);
			if(std::string(name) != "none" && edited.habits == raised.habits)
				continue;
			std::printf("raised %s nudge %s", word.c_str(), name);
			rivalScores(season, edited, season.lastDay);
			std::printf("\n");
		}
	}
}

void hireSplit(const Args & args, Season & season, const std::vector<std::unique_ptr<Land>> & lands, const Plan & before, const Bred & bred, int months)
{
	const int day = season.first.day;
	const auto heroesTonight = [&](const Plan & plan) { return ahead(season.rulebook, season.first, plan, day, {1}).front().heroes; };
	const int now = dayRow(season.first).heroes;
	const bool hires = heroesTonight(bred.plan) > now;
	Plan with = bred.plan;
	for(int s = 0; !hires && s < static_cast<int>(season.first.seats.size()); ++s)
		if(season.rulebook.holds(season.first, s))
		{
			with.hires.push_back(Hiring{day, s});
			break;
		}
	const double withWorth = season.score(with);
	season.first.hiredToday = true;
	for(const std::unique_ptr<Land> & land : lands)
		land->first.hiredToday = true;
	const Bred without = breedMorning(*breederNamed(args.text("breeder", "niches")), season, before, months, static_cast<uint64_t>(args.number("seed", day)), args.text("general", "bred") == "strongest");
	const double withoutWorth = season.score(without.plan);
	const int withoutHires = heroesTonight(without.plan) - now;
	season.first.hiredToday = false;
	for(const std::unique_ptr<Land> & land : lands)
		land->first.hiredToday = false;
	std::printf("hiresplit day %d bred %.0f bred-hires %d with-hires %d without-hires %d with %.0f without %.0f gap %.0f\n", day, bred.worth, hires ? 1 : 0, heroesTonight(with) - now, withoutHires, withWorth, withoutWorth, withWorth - withoutWorth);
}

struct Playout
{
	int64_t lead15 = 0;
	int64_t lead21 = 0;
	int capitol = 0;
	int won = 0;
	int64_t income = 0;
};

Playout playout(const Season & season, const Position & from, const Plan & plan)
{
	const Start & start = season.rulebook.atlas().start();
	Position position = from;
	position.random = season.seeds.front();
	Playout out;
	const Position end = vanguard::sim::play(season.rulebook, position, plan, 21, [&](const Position & evening) {
		const DayRow row = dayRow(evening);
		if(evening.day == 15)
			out.lead15 = row.lead;
		if(out.capitol == 0 && !start.towns.empty() && !evening.seats.empty())
			for(size_t b = 0; b < evening.seats.front().built.size(); ++b)
				if(evening.seats.front().built[b] && start.towns.front().buildings[b].id == 13)
					out.capitol = evening.day;
	});
	const DayRow row = dayRow(end);
	out.lead21 = row.lead;
	out.won = row.won;
	out.income = row.income;
	return out;
}

void buyAll(Season & season, const std::vector<std::unique_ptr<Land>> & lands, const Bred & bred)
{
	const auto bought = [&](Position & position, const Rulebook & rules) {
		int64_t spent = 0;
		for(int s = 0; s < static_cast<int>(position.seats.size()); ++s)
			spent += rules.recruit(position, s, 0);
		return spent;
	};
	const auto terms = [&](const Plan & plan) {
		double worth = 0, army = 0, income = 0, gold = 0, fallen = 0;
		for(uint64_t seed : season.seeds)
		{
			const Month month = season.played(plan, seed);
			const Land * land = season.landOf(seed);
			const DayRow row = dayRow(month.end);
			worth += month.worth;
			army += static_cast<double>(row.army + row.garrison);
			income += static_cast<double>(row.income);
			gold += static_cast<double>(row.gold);
			fallen += MusterWorth::fallen(land ? land->rulebook : season.rulebook, month.end);
		}
		const double n = static_cast<double>(std::max<size_t>(1, season.seeds.size()));
		std::printf(" worth %.0f army %.0f income %.0f gold %.0f fallen %.0f", worth / n, army / n, income / n, gold / n, fallen / n);
	};
	const Position kept = season.first;
	std::vector<Position> keptLands;
	for(const std::unique_ptr<Land> & land : lands)
		keptLands.push_back(land->first);
	const int64_t before = dayRow(season.first).gold;
	std::printf("buyall day %d bred", season.first.day);
	terms(bred.plan);
	const Playout a = playout(season, season.first, bred.plan);
	std::printf(" lead15 %lld lead21 %lld capitol %d won %d income21 %lld\n", static_cast<long long>(a.lead15), static_cast<long long>(a.lead21), a.capitol, a.won, static_cast<long long>(a.income));
	const DayRow pre = dayRow(season.first);
	bought(season.first, season.rulebook);
	for(const std::unique_ptr<Land> & land : lands)
		bought(land->first, land->rulebook);
	const DayRow post = dayRow(season.first);
	std::printf("buyall day %d forced spent %lld garrison +%lld", season.first.day, static_cast<long long>(before - post.gold), static_cast<long long>(post.garrison + post.army - pre.garrison - pre.army));
	terms(bred.plan);
	const Playout b = playout(season, season.first, bred.plan);
	std::printf(" lead15 %lld lead21 %lld capitol %d won %d income21 %lld\n", static_cast<long long>(b.lead15), static_cast<long long>(b.lead21), b.capitol, b.won, static_cast<long long>(b.income));
	season.first = kept;
	for(size_t i = 0; i < lands.size(); ++i)
		lands[i]->first = keptLands[i];
}

void carryScore(const Season & season, const Bred & bred, int span, bool carryTrace)
{
	const Atlas & atlas = season.rulebook.atlas();
	const Plan raw = itinerary(season.rulebook, season.first, bred.plan, season.lastDay, span);
	const Plan carried = settle(lift(raw, atlas), atlas);
	const Plan lifted = settle(lift(bred.plan, atlas), atlas);
	std::printf("carryscore morning %d", season.first.day);
	for(const Plan * plan : {&bred.plan, &carried, &lifted, &raw})
	{
		std::printf(plan == &bred.plan ? " winner" : (plan == &carried ? " itinerary" : (plan == &lifted ? " lifted" : " raw")));
		for(uint64_t seed : season.seeds)
			std::printf(" %.0f", season.month(*plan, seed));
		std::printf(" mean %.0f", season.score(*plan));
	}
	std::printf("\n");
	if(carryTrace)
		for(const Plan * plan : {&bred.plan, &raw})
		{
			Position position = season.first;
			position.random = season.seeds.front();
			const auto name = [&](Node node) { return node < 0 ? -1 : (atlas.node(node).kind == NodeKind::Place ? atlas.place(node)->id : -static_cast<int>(atlas.node(node).kind) - 1 - 10 * node); };
			while(position.day <= season.lastDay)
			{
				const std::vector<Order> given = today(season.rulebook, position, *plan, season.lastDay);
				const Position evening = oneDay(season.rulebook, position, *plan, season.lastDay);
				for(size_t c = 0; c < evening.captains.size(); ++c)
				{
					std::printf("carrytrace morning %d %s day %d captain %zu from %d to %d aim %d army %lld moves %d legs", season.first.day, plan == &bred.plan ? "winner" : "raw", position.day, c, name(position.captains[c].at), name(evening.captains[c].at), name(evening.captains[c].aim), static_cast<long long>(evening.captains[c].army.total()), evening.captains[c].points);
					for(const Order & order : given)
						if(const auto * leg = std::get_if<Leg>(&order); leg && leg->captain == static_cast<int>(c))
							std::printf(" %d", name(leg->to));
					std::printf("\n");
				}
				position = evening;
				if(position.day >= season.lastDay)
					break;
				season.rulebook.dawn(position);
			}
		}
	const char * words[] = {"fell", "ours", "taken", "build", "levy"};
	for(const Plan * plan : {&bred.plan, &raw})
	{
		const char * name = plan == &bred.plan ? "winner" : "raw";
		for(size_t c = 0; c < plan->targets.size(); ++c)
		{
			std::printf("carrylegs morning %d %s captain %zu", season.first.day, name, c);
			for(const Target & target : plan->targets[c])
				std::printf(" %d", atlas.node(target.node).kind == NodeKind::Place ? atlas.place(target.node)->id : -static_cast<int>(atlas.node(target.node).kind) - 1);
			std::printf("\n");
		}
		Position position = season.first;
		position.random = season.seeds.front();
		std::printf("carrypromises morning %d %s", season.first.day, name);
		for(const Promise & promise : promises(season.rulebook, position, *plan, season.lastDay, season.lastDay - season.first.day + 1))
			if(promise.kind != Pledge::Levy)
				std::printf(" d%d:%s:%d:%d", promise.day, words[static_cast<int>(promise.kind)], promise.id, promise.by);
		std::printf("\n");
	}
}

void promises(const Season & season, const Bred & bred, int span)
{
	const Start & start = season.rulebook.atlas().start();
	const int morning = season.first.day;
	Position position = season.first;
	position.random = season.seeds.front();
	const char * words[] = {"fell", "ours", "taken", "build", "levy"};
	for(const Promise & promise : vanguard::sim::promises(season.rulebook, position, bred.plan, morning + span - 1, span))
	{
		if(promise.kind == Pledge::Levy)
			std::printf("promise morning %d day %d levy %lld\n", morning, promise.day, static_cast<long long>(promise.gold));
		else if(promise.kind == Pledge::Built)
			std::printf("promise morning %d day %d build %d\n", morning, promise.day, promise.id);
		else
		{
			const auto place = std::find_if(start.places.begin(), start.places.end(), [&](const PlaceSpec & p) { return p.id == promise.id; });
			const Node node = static_cast<Node>(place - start.places.begin());
			bool named = false;
			for(const std::vector<Target> & targets : bred.plan.targets)
				for(const Target & target : targets)
					named = named || target.node == node;
			std::printf("promise morning %d day %d place %d %s %s hero %d %s\n", morning, promise.day, promise.id, place == start.places.end() ? "?" : place->kind.c_str(), words[static_cast<int>(promise.kind)], promise.by, named ? "named" : "filled");
		}
	}
}

void capture(Season & season, const Bred & bred, int reach)
{
	const Atlas & atlas = season.rulebook.atlas();
	const Start & start = atlas.start();
	const double n = static_cast<double>(std::max<size_t>(1, season.seeds.size()));
	const auto worthTo = [&](const Plan & plan, int lastDay) {
		Season far = season;
		far.lastDay = lastDay;
		double total = 0.0;
		for(uint64_t seed : far.seeds)
			total += far.month(plan, seed);
		return total / n;
	};
	const auto report = [&](const char * label, const Plan & plan, Node node) {
		Position position = season.first;
		position.random = season.seeds.front();
		int held = 0;
		const Position end = vanguard::sim::play(season.rulebook, position, plan, 21, [&](const Position & evening) {
			if(held == 0 && (evening.marks[node] & Ours))
				held = evening.day;
		});
		const DayRow row = dayRow(end);
		std::printf(" | %s worth %.0f w21 %.0f w28 %.0f army21 %lld lead21 %lld troops21 %lld income21 %lld won21 %d held %d", label, worthTo(plan, season.lastDay), worthTo(plan, season.first.day + 21), worthTo(plan, season.first.day + 28),
			static_cast<long long>(row.army + row.garrison), static_cast<long long>(row.lead), static_cast<long long>(row.tally.troopGold), static_cast<long long>(row.income), row.won, held);
	};
	for(size_t i = 0; i < start.places.size(); ++i)
	{
		const PlaceSpec & place = start.places[i];
		if((place.kind != "dwelling" && place.kind != "mine") || !place.seen || place.owner == Owner::Us)
			continue;
		const Node node = atlas.placeNode(static_cast<int>(i));
		int captain = -1;
		int best = 0;
		for(size_t c = 0; c < season.first.captains.size(); ++c)
		{
			const Captain & hero = season.first.captains[c];
			if(!hero.alive || hero.daily <= 0)
				continue;
			const int cost = atlas.far(hero.at, node);
			if(cost >= 0 && (captain < 0 || cost < best))
			{
				captain = static_cast<int>(c);
				best = cost;
			}
		}
		if(captain < 0)
			continue;
		const Captain & hero = season.first.captains[captain];
		const double days = static_cast<double>(best) / static_cast<double>(hero.daily);
		if(days > reach)
			continue;
		Plan forcedPlan = bred.plan;
		if(static_cast<int>(forcedPlan.targets.size()) <= captain)
			forcedPlan.targets.resize(captain + 1);
		forcedPlan.targets[captain].insert(forcedPlan.targets[captain].begin(), Target{node, false});
		std::printf("capture day %d place %d %s owner %d guard %lld hero %d lead %d days %.1f army %.0f", season.first.day, place.id, place.kind.c_str(), static_cast<int>(place.owner), static_cast<long long>(place.guard), captain, bred.plan.lead == captain ? 1 : 0, days, static_cast<double>(hero.army.total()));
		report("bred", bred.plan, node);
		report("forced", forcedPlan, node);
		std::printf("\n");
	}
}

struct Briefed
{
	Brief brief;
	int months = 0;
};

Briefed briefed(const std::string & belief)
{
	const size_t at = belief.rfind("belief-");
	if(at == std::string::npos)
		throw std::runtime_error("--briefed needs belief files, not " + belief);
	const std::string path = std::string(belief).replace(at, 6, "brief");
	std::ifstream in(path);
	if(!in)
		throw std::runtime_error("no brief at " + path);
	Briefed given;
	std::string key;
	in >> key >> given.months;
	if(key != "months" || given.months <= 0)
		throw std::runtime_error("no months in " + path);
	in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
	given.brief = readBrief(in);
	return given;
}

}

int morningsCommand(const Args & args)
{
	int months = static_cast<int>(args.number("months", 12000));
	int seeds = static_cast<int>(args.number("seeds", 8));
	Drill drill;
	drill.ahead = static_cast<int>(args.number("ahead", drill.ahead));
	if(!args.has("rolling"))
		drill.judged = static_cast<int>(args.number("judged", 28));
	const std::unique_ptr<Worth> worth = priced(worthNamed(args.text("worth", "army"), static_cast<int>(args.number("prospect", drill.ahead)), static_cast<int>(args.number("alone", args.number("prospect", drill.ahead))), args.real("stretch", 5.0), args.real("home", 1.0), args.has("alone-dwellings")), args.real("reveal", 0.0));
	const std::unique_ptr<Reckoning> reckoning = reckoningNamed(args.text("reckon", "last"));
	const std::unique_ptr<Breeder> breeder = breederNamed(args.text("breeder", "niches"));
	RatioOdds odds(args.real("sharpness", MeasuredSharpness), args.real("toll", MeasuredToll));
	if(args.has("chooser"))
	{
		chosen(args, odds);
		return 0;
	}
	Brief carried;
	for(const std::string & file : args.words)
	{
		Atlas atlas(load(file, args));
		const Start & start = atlas.start();
		Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
		int day = start.day;
		Season season{rules, *worth, *reckoning, first(atlas, 0), horizon(drill, day), seedsFrom(static_cast<uint64_t>(day) * 1000, seeds), {}};
		if(args.has("dawn"))
			rules.dawn(season.first);
		const std::vector<std::unique_ptr<Land>> lands = landsOf(args, atlas, odds);
		for(const std::unique_ptr<Land> & land : lands)
			season.lands.push_back(land.get());
		std::unique_ptr<Land> whole;
		if(args.text("beyond", "bare") == "truth" && args.text("whole", "").empty())
			for(size_t place = 0; place < start.places.size(); ++place)
				season.first.marks[atlas.placeNode(static_cast<int>(place))] |= Known;
		else if(args.text("beyond", "bare") == "truth")
		{
			whole = std::make_unique<Land>(joined(start, load(args.text("whole", ""))), atlas, odds, args.real("boldness", MeasuredBoldness));
			season.lands = {whole.get()};
		}
		int budget = months;
		if(args.has("briefed"))
		{
			const Briefed given = briefed(file);
			carried = given.brief;
			if(!args.has("months"))
				budget = given.months;
		}
		Plan before = settle(args.has("fresh") ? Brief{} : carried, atlas);
		before.habits.buyAll = args.has("buy-all");
		const std::vector<Opening> asked = openingsAsked(atlas, args.text("weigh", ""));
		const std::unique_ptr<Breeder> weighing = asked.empty() ? nullptr : std::make_unique<Neighbourhood>(static_cast<int>(args.number("ranked", 10)), asked);
		Bred bred = breedMorning(weighing ? *weighing : *breeder, season, before, budget, static_cast<uint64_t>(args.number("seed", day)), args.text("general", "bred") == "strongest");
		int was = carried.lead;
		carried = lift(args.has("itinerary") ? itinerary(rules, season.first, bred.plan, season.lastDay, 5) : bred.plan, atlas);
		std::printf("day %d general %d was %d settled %d carried %.0f bred %.0f kept %d:", day, carried.lead, was, before.lead, season.score(before), bred.worth, bred.kept);
		tally(start, carried.lead);
		if(args.has("landfights"))
			landsLine(season, bred.plan);
		if(args.has("leads"))
			leads(season, bred.plan, start);
		if(args.has("orders"))
			orders(rules, season, bred.plan, args.has("trace"));
		if(args.has("ranked"))
			ranks(season, bred, static_cast<size_t>(args.number("ranked", 10)));
		for(size_t a = 0; a < bred.asked.size(); ++a)
		{
			std::printf("weighed %d->", start.heroes[asked[a].captain].id);
			spot(atlas, asked[a].goal);
			std::printf(" worth %.0f (%.0f below #1)\n", bred.asked[a].worth, bred.worth - bred.asked[a].worth);
		}
		if(args.has("hiresplit") && &file == &args.words.back())
			hireSplit(args, season, lands, before, bred, months);
		if(args.has("buyall") && &file == &args.words.back())
			buyAll(season, lands, bred);
		if(args.has("promises"))
			promises(season, bred, static_cast<int>(args.number("promises", 6)));
		if(args.has("carryscore"))
			carryScore(season, bred, static_cast<int>(args.number("carryscore", 5)), args.has("carrytrace"));
		if(args.has("capture") && &file == &args.words.back())
			capture(season, bred, static_cast<int>(args.number("capture", 3)));
		if(args.has("rivals") && &file == &args.words.back())
			rivals(args, season, weighing ? *weighing : *breeder, before, months);
		if(args.has("legs"))
			followed(args, rules, season, bred.plan);
		if(args.has("force") || args.has("raise"))
		{
			const Plan told = forced(args, atlas, bred.plan);
			std::printf("  forced %.0f against bred %.0f\n", season.score(told), season.score(bred.plan));
			orders(rules, season, told, args.has("trace"));
		}
	}
	return 0;
}

int missesCommand(const Args & args)
{
	const int months = static_cast<int>(args.number("months", 12000));
	const int seeds = static_cast<int>(args.number("seeds", 8));
	const std::string colour = args.text("colour", "red");
	Drill drill;
	drill.ahead = static_cast<int>(args.number("ahead", drill.ahead));
	const std::unique_ptr<Worth> worth = priced(worthNamed(args.text("worth", "army"), static_cast<int>(args.number("prospect", drill.ahead)), static_cast<int>(args.number("alone", args.number("prospect", drill.ahead))), args.real("stretch", 5.0), args.real("home", 1.0), args.has("alone-dwellings")), args.real("reveal", 0.0));
	const std::unique_ptr<Reckoning> reckoning = reckoningNamed(args.text("reckon", "every"));
	const std::unique_ptr<Breeder> breeder = breederNamed(args.text("breeder", "niches"));
	RatioOdds odds(args.real("sharpness", MeasuredSharpness), args.real("toll", MeasuredToll));
	std::vector<Start> beliefs;
	for(const std::string & file : args.words)
		beliefs.push_back(load(file, args));
	std::stable_sort(beliefs.begin(), beliefs.end(), [](const Start & a, const Start & b) { return a.day < b.day; });
	Sightings sightings;
	Brief carried;
	for(Start & belief : beliefs)
	{
		std::erase_if(belief.places, [](const PlaceSpec & place) { return place.kind == "rival" && !place.seen; });
		sightings.recall(belief);
		Atlas atlas(std::move(belief));
		const Start & start = atlas.start();
		Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
		const int day = start.day;
		const int lastDay = horizon(drill, day);
		Season season{rules, *worth, *reckoning, first(atlas, 0), lastDay, seedsFrom(static_cast<uint64_t>(day) * 1000, seeds), {}};
		const std::vector<std::unique_ptr<Land>> lands = landsOf(args, atlas, odds);
		for(const std::unique_ptr<Land> & land : lands)
			season.lands.push_back(land.get());
		const Plan before = settle(carried, atlas);
		Bred bred = breedMorning(*breeder, season, before, months, static_cast<uint64_t>(day), args.text("general", "strongest") == "strongest");
		carried = lift(bred.plan, atlas);
		const Land * land = season.seeds.empty() ? nullptr : season.landOf(season.seeds.front());
		const Rulebook & played = land ? land->rulebook : rules;
		const Plan plan = land ? land->named(bred.plan) : bred.plan;
		Position position = land ? land->first : season.first;
		if(!season.seeds.empty())
			position.random = season.seeds.front();
		const DayRow holds = dayRow(position);
		std::printf("Vanguard %s day %d: holds army %d garrison %d gold %d heroes %d taken %d\n", colour.c_str(), day, static_cast<int>(holds.army), static_cast<int>(holds.garrison), static_cast<int>(holds.gold), holds.heroes, holds.taken);
		for(const DayRow & row : ahead(played, position, plan, lastDay, {1, 7, 14}))
			std::printf("Vanguard %s day %d: ahead %d day %d army %d garrison %d gold %d heroes %d taken %d won %d lost %d\n", colour.c_str(), day, row.day - day, row.day, static_cast<int>(row.army), static_cast<int>(row.garrison), static_cast<int>(row.gold), row.heroes, row.taken, row.won, row.lost);
	}
	return 0;
}
