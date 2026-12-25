#include "setup.h"

#include "vanguard/bred/breeder.h"
#include "vanguard/bred/campaigner.h"
#include "vanguard/bridge/stage.h"
#include "vanguard/chooser/chooser.h"
#include "vanguard/marshal/marshal.h"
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
#include "roll.h"

namespace
{

std::string placeValue(const PlaceSpec & place)
{
	int64_t troops = place.gift.army.total();
	for(const Units & units : place.gift.units)
		troops += static_cast<int64_t>(units.available) * units.unitStrength;
	return place.kind + ":" + std::to_string(goldValue(place.gift.once)) + ":" + std::to_string(goldValue(place.gift.daily)) + ":" + std::to_string(troops) + ":" + std::to_string(place.guard);
}

void printPlans(const Outlook & outlook, const Start & start, const Atlas & atlas, const Position & position, const std::vector<uint8_t> & before, const std::vector<std::vector<bool>> & built, const std::vector<int> & firstKnown, int day)
{
	std::printf("Vanguard roll day %d: values holds %lld %lld\n", day, static_cast<long long>(outlook.morning.army), static_cast<long long>(outlook.morning.garrison));
	for(const DayRow & row : outlook.ahead)
		std::printf("Vanguard roll day %d: values ahead %d %lld %lld\n", day, row.day, static_cast<long long>(row.army), static_cast<long long>(row.garrison));
	for(size_t i = 0; i < outlook.promised.size() && i < outlook.promisedPlaces.size(); ++i)
		if(outlook.promised[i].kind != Pledge::Built && outlook.promised[i].kind != Pledge::Levy)
			std::printf("Vanguard roll day %d: values promise %d:%d:%s\n", day, outlook.promised[i].day, outlook.promised[i].id, placeValue(outlook.promisedPlaces[i]).c_str());
	for(const auto & [hero, ids] : outlook.legs)
	{
		std::printf("Vanguard roll day %d: plans legs %d:", day, hero);
		for(int id : ids)
			std::printf(" %d", id);
		std::printf("\n");
	}
	const std::pair<Pledge, const char *> pledges[] = {{Pledge::Fell, "fights"}, {Pledge::Owned, "owns"}, {Pledge::Taken, "takes"}, {Pledge::Built, "builds"}};
	for(const auto & [kind, word] : pledges)
	{
		std::printf("Vanguard roll day %d: plans %s", day, word);
		for(const Promise & promise : outlook.promised)
			if(promise.kind == kind)
				std::printf(" %d:%d:%d", promise.day, promise.id, promise.by);
		std::printf("\n");
	}
	for(size_t place = 0; place < start.places.size(); ++place)
	{
		const Node node = atlas.placeNode(static_cast<int>(place));
		const uint8_t fresh = position.marks[node] & ~before[node] & (Fallen | Ours | Taken);
		if(fresh)
		{
			std::printf("Vanguard roll day %d: hero -1 take %d at 0 arrived\n", day, start.places[place].id);
			std::printf("Vanguard roll day %d: values realised %d:%d:%d:%s\n", day, day, start.places[place].id, firstKnown[node], placeValue(start.places[place]).c_str());
		}
	}
	for(size_t seat = 0; seat < start.towns.size() && seat < position.seats.size() && seat < built.size(); ++seat)
		for(size_t b = 0; b < start.towns[seat].buildings.size() && b < position.seats[seat].built.size() && b < built[seat].size(); ++b)
			if(position.seats[seat].built[b] && !built[seat][b])
				std::printf("Vanguard roll day %d: town %d builds %d: 1\n", day, start.towns[seat].id, start.towns[seat].buildings[b].id);
}

}

int rollCommand(const Args & args)
{
	Setup setup(args);
	uint64_t seed = setup.seed;
	int months = static_cast<int>(args.number("months", 3000));
	int seeds = static_cast<int>(args.number("seeds", 8));
	int every = std::max(1, static_cast<int>(args.number("every", 1)));
	int ahead = static_cast<int>(args.number("ahead", 0));
	if(!args.text("whole", "").empty())
		setup.start = joined(setup.start, load(args.text("whole", "")), !args.has("lifted"));
	Atlas atlas(setup.start);
	RatioOdds odds;
	Rulebook rules(atlas, odds, args.real("boldness", MeasuredBoldness));
	const std::shared_ptr<const Worth> chosen = priced(worthNamed(args.text("worth", "army"), static_cast<int>(args.number("prospect", Drill{}.ahead)), Drill{}.ahead, 5.0, args.real("home", 1.0), args.has("alone-dwellings")), args.real("reveal", 0.0));
	const Worth & worth = *chosen;
	const std::shared_ptr<const Reckoning> reckoning = reckoningNamed(args.text("reckon", "last"));
	const std::shared_ptr<const Breeder> breeder = breederNamed(args.text("breeder", "niches"));
	Position position = first(atlas, seed);
	Stage stage(rules, position);
	Drill drill;
	drill.months = months;
	drill.seeds = seeds;
	drill.lands = static_cast<int>(args.number("lands", 3));
	drill.boldness = args.real("boldness", MeasuredBoldness);
	drill.strongestLeads = args.text("general", "strongest") == "strongest";
	drill.buyAll = args.has("buy-all");
	drill.itinerary = args.has("itinerary");
	drill.objective = args.has("objective");
	if(args.has("turn-ms"))
		drill.time = std::chrono::milliseconds(static_cast<int64_t>(args.number("turn-ms", 6000)));
	if(args.has("rolling"))
		drill.ahead = ahead > 0 ? ahead : drill.ahead;
	else
	{
		drill.ahead = ahead;
		drill.judged = setup.lastDay;
	}
	std::shared_ptr<const Beyond> beyond = std::make_shared<Bare>();
	if(args.text("beyond", "bare") == "likeness")
		beyond = std::make_shared<Likeness>(static_cast<int>(args.number("reach", Likeness::WholeFog)), args.real("winding", 1.0));
	Campaigner planner([&] { return morning(rules, position, true); }, breeder, std::make_shared<RatioOdds>(), drill, beyond, chosen, reckoning);
	Marshal marshal([&] { return morning(rules, position, true); }, std::make_shared<RatioOdds>());
	const bool playsMarshal = args.text("planner", "bred") == "marshal";
	if(args.text("beyond", "bare") == "truth")
		for(size_t place = 0; place < setup.start.places.size(); ++place)
			position.marks[atlas.placeNode(static_cast<int>(place))] |= Known;
	const bool fogged = args.text("beyond", "bare") != "truth";
	Plan plan;
	std::vector<DayRow> log;
	std::vector<double> forecasts;
	std::vector<int> towns;
	std::vector<int> firstKnown(static_cast<size_t>(atlas.size()), -1);
	while(true)
	{
		int day = position.day;
		const int horizon = ahead > 0 ? day + ahead : setup.lastDay;
		const std::vector<uint8_t> before = position.marks;
		std::vector<std::vector<bool>> built;
		for(const Seat & seat : position.seats)
			built.push_back(std::vector<bool>(seat.built.begin(), seat.built.end()));
		if(fogged)
		{
			const std::vector<Captain> dawn = position.captains;
			const vanguard::TurnReport turn = playsMarshal ? marshal.takeTurn(stage) : planner.takeTurn(stage);
			for(size_t hero = 0; hero < position.captains.size(); ++hero)
			{
				const bool lived = hero >= dawn.size() || dawn[hero].alive;
				if(!lived || position.captains[hero].alive)
					continue;
				std::printf("Vanguard roll day %d: lost hero %d, army %lld this morning\n", day, heroIds(setup.start, position)[hero], static_cast<long long>(hero < dawn.size() ? dawn[hero].army.total() : 0));
				for(const auto & event : turn.events)
					if(const auto * step = std::get_if<vanguard::Step>(&event); step && step->aim.hero == heroIds(setup.start, position)[hero])
						std::printf("Vanguard roll day %d: hero %d ordered to %d,%d,%d: %s\n", day, step->aim.hero, step->aim.tile.x, step->aim.tile.y, step->aim.tile.z, step->result == vanguard::MoveResult::HeroLost ? "died" : "ok");
			}
			stage.endDay();
			for(const Ruling & ruling : planner.outlook().rulings)
				std::printf("Vanguard roll day %d: objective %s %s %d at %d,%d,%d by hero %d opened day %d due day %d\n", day, name(ruling.verdict), name(ruling.objective.kind), ruling.objective.id, ruling.objective.tile.x, ruling.objective.tile.y, ruling.objective.tile.z, ruling.objective.hero, ruling.objective.opened, ruling.objective.due);
			forecasts.push_back(playsMarshal ? 0.0 : planner.bred().worth);
			if(args.has("plans"))
			{
				for(Node node = 0; node < atlas.size(); ++node)
					if(firstKnown[node] < 0 && (before[node] & Known))
					{
						firstKnown[node] = day;
						if(const PlaceSpec * place = atlas.place(node))
							std::printf("Vanguard roll day %d: values seen %d:%s\n", day, place->id, placeValue(*place).c_str());
					}
				printPlans(planner.outlook(), setup.start, atlas, position, before, built, firstKnown, day);
			}
			if(args.has("takes"))
			{
				int fell = 0;
				for(Node node = 0; node < atlas.size(); ++node)
					fell += (position.marks[node] & Fallen) && !(before[node] & Fallen) ? 1 : 0;
				int64_t waiting = 0;
				int64_t townIncome = 0;
				for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
				{
					if(!rules.holds(position, seat))
						continue;
					for(int count : position.seats[seat].waiting)
						waiting += count;
					for(size_t b = 0; b < setup.start.towns[seat].buildings.size(); ++b)
						if(position.seats[seat].built[b])
							townIncome += setup.start.towns[seat].buildings[b].daily[Res::Gold];
				}
				int mines = 0;
				for(size_t place = 0; place < setup.start.places.size(); ++place)
					mines += setup.start.places[place].kind == "mine" && (position.marks[atlas.placeNode(static_cast<int>(place))] & Ours) ? 1 : 0;
				std::printf("day %d rounds %zu fell %d unseen %d waiting %lld mines %d towninc %lld\n", day, turn.roundEnds.size(), fell, stage.unseenFights(), static_cast<long long>(waiting), mines, static_cast<long long>(townIncome));
			}
		}
		else if((day - setup.start.day) % every == 0)
		{
			Season season{rules, worth, *reckoning, position, horizon, seedsFrom(static_cast<uint64_t>(day) * 1000, seeds), {}};
			Bred bred = breeder->breed(season, plan, months, seed + static_cast<uint64_t>(day));
			plan = bred.plan;
			forecasts.push_back(bred.worth);
		}
		else
			forecasts.push_back(forecasts.back());
		if(!fogged)
			position = oneDay(rules, std::move(position), plan, horizon);
		log.push_back(dayRow(position));
		int held = 0;
		for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
			held += rules.holds(position, seat) ? 1 : 0;
		for(size_t place = 0; place < setup.start.places.size(); ++place)
			held += setup.start.places[place].kind == "town" && (position.marks[atlas.placeNode(static_cast<int>(place))] & Ours) ? 1 : 0;
		towns.push_back(held);
		std::printf("day %d built", position.day);
		for(size_t seat = 0; seat < setup.start.towns.size() && seat < position.seats.size(); ++seat)
			for(size_t b = 0; b < setup.start.towns[seat].buildings.size() && b < position.seats[seat].built.size(); ++b)
				if(position.seats[seat].built[b] && (seat >= built.size() || b >= built[seat].size() || !built[seat][b]))
					std::printf(" %d", setup.start.towns[seat].buildings[b].id);
		std::printf(" | purse");
		for(int64_t amount : position.purse.amount)
			std::printf(" %lld", static_cast<long long>(amount));
		std::printf("\n");
		if(args.has("takes"))
		{
			int lookouts = 0;
			std::printf("day %d takes", position.day);
			for(Node node = 0; node < atlas.size(); ++node)
			{
				if((position.marks[node] & Taken) == 0 || (before[node] & Taken) != 0)
					continue;
				if(!atlas.place(node))
				{
					++lookouts;
					continue;
				}
				spot(atlas, node);
				if((before[node] & Known) == 0)
					std::printf("*");
			}
			if(args.has("reveals"))
			{
				std::printf(" | reveals");
				for(Node node = 0; node < atlas.size(); ++node)
					if((position.marks[node] & Known) != 0 && (before[node] & Known) == 0)
						spot(atlas, node);
			}
			std::printf(" | fell");
			for(Node node = 0; node < atlas.size(); ++node)
				if((position.marks[node] & Fallen) && !(before[node] & Fallen))
				{
					spot(atlas, node);
					std::printf("=%lld", static_cast<long long>(rules.guardAt(position, node)));
				}
			std::printf(" | lookouts %d | heroes at", lookouts);
			for(const Captain & hero : position.captains)
				if(hero.alive)
					spot(atlas, hero.at);
			std::printf("\n");
		}
		if(position.day >= setup.lastDay)
			break;
		rules.dawn(position);
	}
	table(log);
	std::printf("forecast by day:");
	for(double forecast : forecasts)
		std::printf(" %.0f", forecast);
	std::printf("\ntowns by day:");
	for(int held : towns)
		std::printf(" %d", held);
	std::printf("\nrolled worth %.0f\n", worth.of(rules, position));
	return 0;
}
