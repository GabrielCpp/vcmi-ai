#include "vanguard/bred/campaigner.h"

#include "vanguard/bridge/herald.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <istream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>

namespace vanguard::sim
{

namespace
{

struct Index
{
	std::map<int, Node> places;
	std::map<int, Node> seats;
	std::map<Cell, Node> lookouts;
	int gap = 1;

	explicit Index(const Atlas & atlas)
		: gap(std::max(1, atlas.options().lookoutGap))
	{
		const Start & start = atlas.start();
		for(Node node = 0; node < atlas.size(); ++node)
		{
			const NodeInfo & info = atlas.node(node);
			switch(info.kind)
			{
			case NodeKind::Place:
				places[atlas.place(node)->id] = node;
				break;
			case NodeKind::Seat:
				seats[start.towns[info.spec].id] = node;
				break;
			case NodeKind::Lookout:
				lookouts[cellOf(info.tile, gap)] = node;
				break;
			case NodeKind::Camp:
				break;
			}
		}
	}

	Node of(const Spot & spot) const
	{
		switch(spot.kind)
		{
		case NodeKind::Place:
			return found(places, spot.id);
		case NodeKind::Seat:
			return found(seats, spot.id);
		case NodeKind::Lookout:
			return found(lookouts, cellOf(spot.tile, gap));
		case NodeKind::Camp:
			break;
		}
		return NoNode;
	}
};

}

constexpr int ItinerarySpan = 5;

Brief lift(const Plan & plan, const Atlas & atlas)
{
	const Start & start = atlas.start();
	Brief brief;
	brief.habits = plan.habits;
	if(plan.lead >= 0 && plan.lead < static_cast<int>(start.heroes.size()))
		brief.lead = start.heroes[plan.lead].id;
	for(size_t seat = 0; seat < plan.builds.size() && seat < start.towns.size(); ++seat)
	{
		const TownSpec & town = start.towns[seat];
		Works works;
		works.town = town.id;
		for(int index : plan.builds[seat])
			if(index >= 0 && index < static_cast<int>(town.buildings.size()))
				works.buildings.push_back(town.buildings[index].id);
		brief.works.push_back(std::move(works));
	}
	for(size_t captain = 0; captain < plan.targets.size(); ++captain)
	{
		Route route;
		route.hero = captain < start.heroes.size() ? start.heroes[captain].id : NoObject;
		for(const Target & target : plan.targets[captain])
		{
			if(target.node < 0 || target.node >= atlas.size())
				continue;
			const NodeInfo & info = atlas.node(target.node);
			Spot spot{info.kind, NoObject, info.tile, target.learn};
			if(info.kind == NodeKind::Camp)
				continue;
			if(info.kind == NodeKind::Place)
				spot.id = atlas.place(target.node)->id;
			if(info.kind == NodeKind::Seat)
				spot.id = start.towns[info.spec].id;
			route.spots.push_back(spot);
		}
		brief.routes.push_back(std::move(route));
	}
	return brief;
}

void write(const Brief & brief, std::ostream & out)
{
	const Habits & h = brief.habits;
	out << std::setprecision(17);
	out << "lead " << brief.lead << "\n";
	out << "habits " << h.caution << ' ' << h.explore << ' ' << h.armyGold << ' ' << h.experienceGold << ' ' << h.reserve << ' ' << h.horizon << ' ' << h.heroes << ' ' << h.learn << ' ' << h.dwell << ' ' << h.book << ' ' << h.forge << ' ' << h.troopsFirst << ' ' << h.buyAll << ' ' << h.courierShare << ' ' << h.couriers << "\n";
	for(const Works & works : brief.works)
	{
		out << "works " << works.town;
		for(int building : works.buildings)
			out << ' ' << building;
		out << "\n";
	}
	for(const Route & route : brief.routes)
	{
		out << "route " << route.hero;
		for(const Spot & spot : route.spots)
			out << ' ' << static_cast<int>(spot.kind) << ' ' << spot.id << ' ' << spot.tile.x << ' ' << spot.tile.y << ' ' << spot.tile.z << ' ' << spot.learn;
		out << "\n";
	}
}

Brief readBrief(std::istream & in)
{
	Brief brief;
	for(std::string text; std::getline(in, text);)
	{
		std::istringstream line(text);
		std::string key;
		line >> key;
		if(key == "lead")
			line >> brief.lead;
		else if(key == "habits")
		{
			Habits & h = brief.habits;
			line >> h.caution >> h.explore >> h.armyGold >> h.experienceGold >> h.reserve >> h.horizon >> h.heroes >> h.learn >> h.dwell >> h.book >> h.forge >> h.troopsFirst >> h.buyAll >> h.courierShare >> h.couriers;
		}
		else if(key == "works")
		{
			Works works;
			line >> works.town;
			for(int building; line >> building;)
				works.buildings.push_back(building);
			brief.works.push_back(std::move(works));
		}
		else if(key == "route")
		{
			Route route;
			line >> route.hero;
			for(int kind; line >> kind;)
			{
				Spot spot;
				spot.kind = static_cast<NodeKind>(kind);
				line >> spot.id >> spot.tile.x >> spot.tile.y >> spot.tile.z >> spot.learn;
				route.spots.push_back(spot);
			}
			brief.routes.push_back(std::move(route));
		}
	}
	return brief;
}

Plan settle(const Brief & brief, const Atlas & atlas)
{
	const Start & start = atlas.start();
	Plan plan;
	plan.habits = brief.habits;
	for(size_t captain = 0; captain < start.heroes.size(); ++captain)
		if(brief.lead != NoObject && start.heroes[captain].id == brief.lead)
			plan.lead = static_cast<int>(captain);

	for(const Works & works : brief.works)
		for(size_t seat = 0; seat < start.towns.size(); ++seat)
		{
			if(start.towns[seat].id != works.town)
				continue;
			if(plan.builds.size() <= seat)
				plan.builds.resize(seat + 1);
			for(int id : works.buildings)
			{
				int index = atlas.buildingIndex(static_cast<int>(seat), id);
				if(index >= 0)
					plan.builds[seat].push_back(index);
			}
		}

	std::vector<const Route *> byCaptain(start.heroes.size(), nullptr);
	std::vector<const Route *> spare;
	for(const Route & route : brief.routes)
	{
		if(route.hero == NoObject)
		{
			spare.push_back(&route);
			continue;
		}
		for(size_t captain = 0; captain < start.heroes.size(); ++captain)
			if(start.heroes[captain].id == route.hero)
				byCaptain[captain] = &route;
	}
	size_t next = 0;
	for(const Route *& route : byCaptain)
		if(!route && next < spare.size())
			route = spare[next++];
	for(; next < spare.size(); ++next)
		byCaptain.push_back(spare[next]);

	Index index(atlas);
	for(size_t captain = 0; captain < byCaptain.size(); ++captain)
	{
		if(!byCaptain[captain])
			continue;
		if(plan.targets.size() <= captain)
			plan.targets.resize(captain + 1);
		for(const Spot & spot : byCaptain[captain]->spots)
		{
			Node node = index.of(spot);
			if(node != NoNode)
				plan.targets[captain].push_back(Target{node, spot.learn});
		}
	}
	return plan;
}

int horizon(const Drill & drill, int day)
{
	return drill.judged && day <= *drill.judged ? *drill.judged : std::max(drill.lastDay, day + drill.ahead);
}

Campaigner::Campaigner(Scout scout, std::shared_ptr<const Breeder> breeder, std::shared_ptr<const Meeting> meeting, Drill drill, std::shared_ptr<const Beyond> beyond, std::shared_ptr<const Worth> worth, std::shared_ptr<const Reckoning> reckoning)
	: scout(std::move(scout))
	, breeder(std::move(breeder))
	, meeting(std::move(meeting))
	, drill(drill)
	, beyond(std::move(beyond))
	, worth(std::move(worth))
	, reckoning(std::move(reckoning))
{
}

TurnReport Campaigner::takeTurn(Game & game)
{
	TurnReport report;
	const int rounds = std::max(1, drill.rounds);
	for(int round = 0; round < rounds; ++round)
		if(!playRound(game, round, report))
			break;
	return report;
}

bool Campaigner::playRound(Game & game, int round, TurnReport & report)
{
	const int rounds = std::max(1, drill.rounds);
	const int share = round == 0 ? 1 : rounds;
	const int months = std::max(1, drill.months / share);
	const Budget budget = drill.time ? Budget(months, *drill.time / share) : Budget(months);
	const auto began = std::chrono::steady_clock::now();
	Start seen = scout();
	std::vector<PlaceSpec> rivals;
	if(round == 0)
		std::copy_if(seen.places.begin(), seen.places.end(), std::back_inserter(rivals), [](const PlaceSpec & place) { return place.kind == "rival"; });
	Atlas atlas(std::move(seen));
	Rulebook rulebook(atlas, *meeting, drill.boldness);
	const int day = atlas.start().day;
	const int lastDay = horizon(drill, day);

	std::vector<std::unique_ptr<Land>> lands;
	for(Start & land : beyond->lands(atlas.start(), drill.lands))
		lands.push_back(std::make_unique<Land>(std::move(land), atlas, *meeting, drill.boldness));

	const bool hiredToday = std::any_of(report.events.begin(), report.events.end(), [](const Event & event)
	{
		const auto * spent = std::get_if<Spent>(&event);
		return spent && spent->done && std::holds_alternative<Hire>(spent->purchase);
	});
	Season season{rulebook, *worth, *reckoning, first(atlas, 0), lastDay, {}, {}};
	season.first.hiredToday = hiredToday;
	for(const std::unique_ptr<Land> & land : lands)
	{
		land->first.hiredToday = hiredToday;
		season.lands.push_back(land.get());
	}
	for(int i = 0; i < drill.seeds; ++i)
		season.seeds.push_back(static_cast<uint64_t>(day) * 1000 + i);
	const Brief morning = carried;
	Plan carriedPlan = settle(carried, atlas);
	carriedPlan.habits.buyAll = drill.buyAll;
	if(drill.couriers)
	{
		carriedPlan.habits.couriers = true;
		carriedPlan.habits.courierShare = drill.courierShare;
		carriedPlan.habits.courierFloor = drill.courierFloor;
	}
	if(drill.itinerary)
		keepOpen(carriedPlan, season.first, atlas);
	if(!drill.loan.empty())
		seedLoan(carriedPlan, rulebook, season.first, drill.loan);
	if(drill.strongestLeads)
		season.lead = leader(season.first, carriedPlan.lead, LeaderKeep);
	std::vector<Ruling> rulings;
	if(drill.objective)
	{
		Plan led = carriedPlan;
		if(season.lead >= 0)
			led.lead = season.lead;
		season.first.lead = led.lead;
		carriedPlan.quest = purpose.review(season, led, rulings);
	}
	const auto scouted = std::chrono::steady_clock::now();
	last = breeder->breed(season, carriedPlan, budget, static_cast<uint64_t>(day) + (static_cast<uint64_t>(round) << 32));
	last.plan.quest = carriedPlan.quest;
	if(drill.strongestLeads)
		last.plan.lead = season.lead;
	else if(carriedPlan.lead >= 0 && last.plan.lead != carriedPlan.lead && !season.seeds.empty())
	{
		Plan held = last.plan;
		held.lead = carriedPlan.lead;
		const double heldScore = season.score(held);
		if(season.score(last.plan) <= heldScore + drill.leadMargin * std::abs(heldScore))
			last.plan = std::move(held);
	}
	carried = lift(drill.itinerary ? itinerary(rulebook, season.first, last.plan, lastDay, ItinerarySpan) : last.plan, atlas);
	const auto bredAt = std::chrono::steady_clock::now();

	const Land * land = season.seeds.empty() ? nullptr : season.landOf(season.seeds.front());
	const Rulebook & played = land ? land->rulebook : rulebook;
	const Plan plan = land ? land->named(last.plan) : last.plan;
	Position position = land ? land->first : season.first;
	if(!season.seeds.empty())
		position.random = season.seeds.front();
	if(round == 0)
		view = Outlook{dayRow(position), dayRow(oneDay(played, position, plan, lastDay)), ahead(played, position, plan, lastDay, {1, 7, 14}), std::move(rivals), plan.lead >= 0 && plan.lead < static_cast<int>(atlas.start().heroes.size()) ? atlas.start().heroes[plan.lead].id : -1};
	view.rulings.insert(view.rulings.end(), rulings.begin(), rulings.end());
	if(round == 0)
	{
		view.carried = morning;
		view.months = last.months;
		view.promised = promises(played, position, plan, lastDay, 5);
		const Start & known = played.atlas().start();
		for(const Promise & promise : view.promised)
		{
			const auto spec = std::find_if(known.places.begin(), known.places.end(), [&](const PlaceSpec & place) { return place.id == promise.id; });
			const bool place = promise.kind != Pledge::Built && promise.kind != Pledge::Levy && spec != known.places.end();
			PlaceSpec named = place ? *spec : PlaceSpec{};
			named.id = promise.id;
			view.promisedPlaces.push_back(std::move(named));
		}
		for(size_t c = 0; c < plan.targets.size() && c < known.heroes.size(); ++c)
		{
			std::vector<int> ids;
			for(const Target & target : plan.targets[c])
				if(target.node >= 0 && static_cast<size_t>(target.node) < known.places.size())
					ids.push_back(known.places[target.node].id);
			view.legs.emplace_back(known.heroes[c].id, std::move(ids));
		}
	}
	Herald herald(played.atlas(), game, played.meeting(), plan.habits.caution, std::clamp(plan.habits.caution, drill.strikeFloor, StrikeCeiling), plan.lead, round + 1 < rounds, plan.quest.captain);
	TurnReport done = herald.carryOut(today(played, std::move(position), plan, lastDay));
	report.events.insert(report.events.end(), done.events.begin(), done.events.end());
	report.rounds += done.rounds;
	report.roundEnds.push_back(report.events.size());
	const auto finished = std::chrono::steady_clock::now();
	if(round == 0)
		view.scout = view.breed = view.herald = std::chrono::milliseconds(0);
	view.scout += std::chrono::duration_cast<std::chrono::milliseconds>(scouted - began);
	view.breed += std::chrono::duration_cast<std::chrono::milliseconds>(bredAt - scouted);
	view.herald += std::chrono::duration_cast<std::chrono::milliseconds>(finished - bredAt);
	return herald.sawMore();
}

const Bred & Campaigner::bred() const
{
	return last;
}

const Brief & Campaigner::brief() const
{
	return carried;
}

const Outlook & Campaigner::outlook() const
{
	return view;
}

}
