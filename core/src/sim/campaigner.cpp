#include "vanguard/sim/campaigner.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>

namespace vanguard::sim
{

namespace
{

constexpr double StrikeCeiling = 0.995;
constexpr double StrikeFloor = 0.985;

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

Aim aimAt(const Atlas & atlas, Node node, ObjectId hero)
{
	const NodeInfo & info = atlas.node(node);
	Aim aim;
	aim.hero = hero;
	aim.tile = info.tile;
	switch(info.kind)
	{
	case NodeKind::Place:
		aim.kind = atlas.place(node)->zone ? AimKind::Open : AimKind::Collect;
		aim.target = atlas.place(node)->id;
		break;
	case NodeKind::Seat:
		aim.kind = AimKind::Gather;
		aim.target = atlas.start().towns[info.spec].id;
		break;
	case NodeKind::Lookout:
	case NodeKind::Camp:
		aim.kind = AimKind::Explore;
		break;
	}
	return aim;
}

class Herald
{
public:
	Herald(const Atlas & atlas, Game & game, const Meeting & meeting, double caution, int lead, bool looksAgain)
		: atlas(atlas)
		, start(atlas.start())
		, game(game)
		, meeting(meeting)
		, caution(caution)
		, lead(lead)
		, looksAgain(looksAgain)
	{
		for(size_t captain = 0; captain < start.heroes.size(); ++captain)
		{
			heroes.push_back(start.heroes[captain].id);
			at.push_back(atlas.campNode(static_cast<int>(captain)));
		}
	}

	TurnReport carryOut(const std::vector<Order> & orders)
	{
		bool struck = false;
		for(const Order & order : orders)
		{
			if(!struck && (std::holds_alternative<Leg>(order) || std::holds_alternative<Venture>(order) || std::holds_alternative<Carry>(order)))
			{
				strike();
				struck = true;
			}
			std::visit([this](const auto & each) { give(each); }, order);
		}
		if(!struck)
			strike();
		answer(true);
		muster();
		report.rounds = 1;
		return report;
	}

	bool sawMore() const
	{
		for(const Hero & hero : game.heroes())
			if(looked.count(hero.id) && hero.movePoints > 0)
				return true;
		return false;
	}

private:
	const Atlas & atlas;
	const Start & start;
	Game & game;
	const Meeting & meeting;
	double caution;
	int lead;
	bool looksAgain;
	bool stale = true;
	TurnReport report;
	struct Summons
	{
		int captain = 0;
		int seat = 0;
	};

	std::vector<ObjectId> heroes;
	std::vector<Node> at;
	std::vector<Summons> summoned;
	std::set<int> halted;
	std::set<int> levied;
	std::set<ObjectId> looked;

	void give(const Sell & sell)
	{
		report.events.push_back(Sold{Sale{sell.resource, sell.amount}, game.sell(sell.resource, sell.amount)});
	}

	void give(const Buy & buy)
	{
		report.events.push_back(Bought{Sale{buy.resource, buy.amount}, game.buy(buy.resource, buy.amount)});
	}

	void give(const Raise & raise)
	{
		const TownSpec & town = start.towns[raise.seat];
		Build build{town.id, town.buildings[raise.building].id};
		report.events.push_back(Spent{build, game.build(build.town, build.building) ? 1 : 0});
	}

	void give(const Call & call)
	{
		heroes.push_back(NoObject);
		summoned.push_back({static_cast<int>(heroes.size()) - 1, call.seat});
		answer(false);
	}

	void answer(bool last)
	{
		std::erase_if(summoned, [&](const Summons & summons)
		{
			const ObjectId town = start.towns[summons.seat].id;
			std::set<ObjectId> before;
			for(const Hero & hero : game.heroes())
				before.insert(hero.id);
			const bool done = game.hire(town);
			if(done)
			{
				for(const Hero & hero : game.heroes())
					if(!before.count(hero.id))
						heroes[summons.captain] = hero.id;
				levied.insert(summons.seat);
				stale = true;
			}
			if(done || last)
			{
				Spent hired;
				hired.purchase = Hire{town};
				hired.done = done ? 1 : 0;
				report.events.push_back(std::move(hired));
			}
			return done;
		});
	}

	void give(const Levy & levy)
	{
		Recruit recruit{start.towns[levy.seat].id, levy.level, levy.count};
		report.events.push_back(Spent{recruit, game.recruit(recruit.town, recruit.level, recruit.count)});
		levied.insert(levy.seat);
		stale = true;
		const ObjectId chief = general();
		const ObjectId town = recruit.town;
		if(chief != NoObject)
			game.takeGarrison(chief, town);
		else
			for(const Hero & hero : game.heroes())
				game.takeGarrison(hero.id, town);
	}

	void give(const Study & study)
	{
		if(!marches(study.captain))
			return;
		const ObjectId hero = heroes[study.captain];
		report.events.push_back(Spent{vanguard::Study{hero}, game.buySpellbook(hero) ? 1 : 0});
		stale = true;
	}

	void give(const Forge & forge)
	{
		if(!marches(forge.captain))
			return;
		const ObjectId hero = heroes[forge.captain];
		report.events.push_back(Spent{vanguard::Forge{hero, forge.machine}, game.buyWarMachine(hero, forge.machine) ? 1 : 0});
		stale = true;
	}

	void give(const Shop & shop)
	{
		if(!marches(shop.captain))
			return;
		const ObjectId hero = heroes[shop.captain];
		const ObjectId market = start.places[shop.place].id;
		report.events.push_back(Spent{vanguard::Shop{hero, market, shop.artifact}, game.buyArtifact(hero, market, shop.artifact) ? 1 : 0});
		stale = true;
	}

	void give(const Cast & cast)
	{
		if(!marches(cast.captain))
			return;
		const ObjectId hero = heroes[cast.captain];
		const bool placed = cast.node != NoNode;
		const Tile target = placed ? atlas.node(cast.node).tile : Tile{-1, -1, -1};
		const bool done = game.cast(hero, cast.spell, target);
		report.events.push_back(Spent{vanguard::Cast{hero, cast.spell, target}, done ? 1 : 0});
		if(!placed)
			return;
		if(done && cast.captain < static_cast<int>(at.size()))
		{
			at[cast.captain] = cast.node;
			stale = true;
		}
		else if(!done)
			halted.insert(cast.captain);
	}

	void give(const Refit & refit)
	{
		const ObjectId town = start.towns[refit.seat].id;
		const std::vector<Hero> band = game.heroes();
		const auto stands = [&](ObjectId holder, Tile at)
		{
			return holder == NoObject || std::any_of(band.begin(), band.end(), [&](const Hero & hero) { return hero.id == holder && hero.tile == at; });
		};
		for(const Town & estate : game.towns())
			for(const UpgradeOption & option : estate.upgrades)
				if(estate.id == town && option.kind == refit.kind && stands(option.holder, estate.tile))
					report.events.push_back(Spent{Upgrade{town, option.holder, option.slot}, game.upgrade(town, option.holder, option.slot)});
	}

	bool marches(int captain)
	{
		answer(false);
		muster();
		return captain < static_cast<int>(heroes.size()) && heroes[captain] != NoObject && !halted.count(captain);
	}

	void give(const Venture & venture)
	{
		if(!marches(venture.captain))
			return;
		Step step;
		step.aim.kind = AimKind::Explore;
		step.aim.hero = heroes[venture.captain];
		step.aim.tile = venture.to;
		step.result = game.moveToward(step.aim.hero, step.aim.tile);
		halted.insert(venture.captain);
		if((step.result == MoveResult::Arrived || step.result == MoveResult::Halted) && looksAgain)
			looked.insert(step.aim.hero);
		report.events.push_back(step);
	}

	void strike()
	{
		if(!looksAgain)
			return;
		const std::vector<Hero> band = game.heroes();
		const ObjectId named = general();
		auto hero = std::find_if(band.begin(), band.end(), [named](const Hero & each) { return each.id == named; });
		if(named == NoObject)
			hero = std::max_element(band.begin(), band.end(), [](const Hero & one, const Hero & other) { return one.strength < other.strength; });
		if(hero == band.end() || hero->movePoints <= 0)
			return;
		const ObjectId chief = hero->id;
		const auto captain = std::find(heroes.begin(), heroes.end(), chief);
		if(captain == heroes.end())
			return;
		const double bar = std::clamp(caution, StrikeFloor, StrikeCeiling);
		const std::vector<Guard> standing = game.guards();
		const Guard * best = nullptr;
		for(const Guard & guard : standing)
		{
			if(meeting.chance(hero->strength, guard.strength) < bar)
				continue;
			if(sheltered(guard, hero->strength * (1.0 - meeting.loss(hero->strength, guard.strength))))
				continue;
			const std::optional<double> days = game.daysTo(chief, guard.tile);
			if(!days || *days >= 1.0)
				continue;
			if(!best || guard.strength > best->strength)
				best = &guard;
		}
		if(!best)
			return;
		Step step;
		step.aim.kind = AimKind::Open;
		step.aim.hero = chief;
		step.aim.target = best->id;
		step.aim.tile = best->tile;
		step.result = game.moveToward(chief, best->tile);
		report.events.push_back(step);
		halted.insert(static_cast<int>(captain - heroes.begin()));
		looked.insert(chief);
	}

	bool sheltered(const Guard & guard, double after) const
	{
		const auto place = std::find_if(start.places.begin(), start.places.end(), [&](const PlaceSpec & each) { return each.id == guard.id; });
		if(place == start.places.end())
			return false;
		const Node node = atlas.placeNode(static_cast<int>(place - start.places.begin()));
		for(Node rival : atlas.rivals())
		{
			const PlaceSpec & enemy = *atlas.place(rival);
			const int reach = enemy.reach * (1 + enemy.age);
			const int walk = atlas.stalk(rival, node);
			if(walk >= 0 && walk <= reach && meeting.chance(static_cast<int64_t>(after), enemy.guard) < 0.5)
				return true;
		}
		return false;
	}

	bool dares(const Leg & leg) const
	{
		const ObjectId id = heroes[leg.captain];
		const std::vector<Hero> band = game.heroes();
		const auto hero = std::find_if(band.begin(), band.end(), [id](const Hero & each) { return each.id == id; });
		if(hero == band.end())
			return true;
		const std::vector<Guard> standing = game.guards();
		const auto faces = [&](Node node)
		{
			const PlaceSpec * place = atlas.place(node);
			if(!place || !place->zone)
				return true;
			const auto guard = std::find_if(standing.begin(), standing.end(), [&](const Guard & each) { return each.id == place->id; });
			return guard == standing.end() || meeting.chance(hero->strength, guard->strength) >= caution;
		};
		const Node from = leg.captain < static_cast<int>(at.size()) ? at[leg.captain] : NoNode;
		if(const Way * way = from == NoNode ? nullptr : atlas.way(from, leg.to))
			for(const Stop & stop : atlas.stops(*way))
				if(!faces(stop.guard))
					return false;
		return faces(leg.to);
	}

	void give(const Leg & leg)
	{
		if(!marches(leg.captain))
			return;
		if(!dares(leg))
		{
			halted.insert(leg.captain);
			return;
		}
		Step step;
		step.aim = aimAt(atlas, leg.to, heroes[leg.captain]);
		step.result = game.moveToward(step.aim.hero, step.aim.tile);
		if(step.result != MoveResult::Arrived)
			halted.insert(leg.captain);
		else if(leg.captain < static_cast<int>(at.size()))
			at[leg.captain] = leg.to;
		if(step.result == MoveResult::Arrived && step.aim.kind == AimKind::Gather)
			step.garrisonTaken = arrive(step.aim);
		if(step.result == MoveResult::Halted && looksAgain)
			looked.insert(step.aim.hero);
		if(step.result == MoveResult::Arrived && looksAgain && start.ground.unseenWithin(step.aim.tile, start.rules.sight) > 0)
		{
			halted.insert(leg.captain);
			looked.insert(step.aim.hero);
		}
		report.events.push_back(step);
	}

	void give(const Carry & order)
	{
		const ObjectId chief = general();
		if(chief == NoObject || !marches(order.captain))
			return;
		Step step;
		step.aim.kind = AimKind::Carry;
		step.aim.hero = heroes[order.captain];
		step.aim.target = chief;
		step.result = game.carry(step.aim.hero, chief);
		if(step.result != MoveResult::Arrived)
			halted.insert(order.captain);
		report.events.push_back(step);
	}

	ObjectId general() const
	{
		return lead >= 0 && lead < static_cast<int>(heroes.size()) ? heroes[lead] : NoObject;
	}

	bool arrive(const Aim & aim)
	{
		const ObjectId chief = general();
		if(chief == NoObject || chief == aim.hero)
			return game.takeGarrison(aim.hero, aim.target);
		game.leaveGarrison(aim.hero, aim.target);
		stale = true;
		return false;
	}

	void muster()
	{
		const ObjectId chief = general();
		if(chief != NoObject)
			rally(chief);
		else
			for(int seat : levied)
				for(const Hero & hero : game.heroes())
					game.takeGarrison(hero.id, start.towns[seat].id);
		levied.clear();
	}

	void rally(ObjectId chief)
	{
		if(!stale)
			return;
		stale = false;
		for(const TownSpec & town : start.towns)
		{
			if(!town.held)
				continue;
			for(const Hero & hero : game.heroes())
				if(hero.id != chief)
					game.leaveGarrison(hero.id, town.id);
			game.takeGarrison(chief, town.id);
		}
	}
};

}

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
	Atlas atlas(scout());
	Rulebook rulebook(atlas, *meeting);
	const int day = atlas.start().day;
	const int lastDay = horizon(drill, day);

	std::vector<std::unique_ptr<Land>> lands;
	for(Start & land : beyond->lands(atlas.start(), drill.lands))
		lands.push_back(std::make_unique<Land>(std::move(land), atlas, *meeting));

	Season season{rulebook, *worth, *reckoning, first(atlas, 0), lastDay, {}, {}};
	for(const std::unique_ptr<Land> & land : lands)
		season.lands.push_back(land.get());
	for(int i = 0; i < drill.seeds; ++i)
		season.seeds.push_back(static_cast<uint64_t>(day) * 1000 + i);
	const Plan carriedPlan = settle(carried, atlas);
	const auto scouted = std::chrono::steady_clock::now();
	if(drill.strongestLeads)
		season.lead = leader(season.first, carriedPlan.lead, LeaderKeep);
	last = breeder->breed(season, carriedPlan, budget, static_cast<uint64_t>(day) + (static_cast<uint64_t>(round) << 32));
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
	carried = lift(last.plan, atlas);
	const auto bredAt = std::chrono::steady_clock::now();

	const Land * land = season.seeds.empty() ? nullptr : season.landOf(season.seeds.front());
	const Rulebook & played = land ? land->rulebook : rulebook;
	const Plan plan = land ? land->named(last.plan) : last.plan;
	Position position = land ? land->first : season.first;
	if(!season.seeds.empty())
		position.random = season.seeds.front();
	if(round == 0)
		view = Outlook{dayRow(position), dayRow(oneDay(played, position, plan, lastDay)), plan.lead >= 0 && plan.lead < static_cast<int>(atlas.start().heroes.size()) ? atlas.start().heroes[plan.lead].id : -1};
	Herald herald(played.atlas(), game, played.meeting(), plan.habits.caution, plan.lead, round + 1 < rounds);
	TurnReport done = herald.carryOut(today(played, std::move(position), plan, lastDay));
	report.events.insert(report.events.end(), done.events.begin(), done.events.end());
	report.rounds += done.rounds;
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
