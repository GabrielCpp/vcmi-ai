#include "vanguard/bridge/herald.h"

#include <algorithm>
#include <optional>

namespace vanguard::sim
{

namespace
{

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

}

Herald::Herald(const Atlas & atlas, Game & game, const Meeting & meeting, double caution, double strikeBar, int lead, bool looksAgain, int quester, bool autoRally)
	: atlas(atlas)
	, start(atlas.start())
	, game(game)
	, meeting(meeting)
	, caution(caution)
	, strikeBar(strikeBar)
	, lead(lead)
	, looksAgain(looksAgain)
	, quester(quester)
	, autoRally(autoRally)
{
	for(size_t captain = 0; captain < start.heroes.size(); ++captain)
	{
		heroes.push_back(start.heroes[captain].id);
		at.push_back(atlas.campNode(static_cast<int>(captain)));
	}
}

TurnReport Herald::carryOut(const std::vector<Order> & orders)
{
	carriers.clear();
	failedStations.clear();
	for(const Order & order : orders)
		if(const auto * carry = std::get_if<Carry>(&order))
			carriers.insert(carry->captain);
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

bool Herald::sawMore() const
{
	if(scouted)
		return true;
	for(const Hero & hero : game.heroes())
		if(looked.count(hero.id) && hero.movePoints > 0)
			return true;
	return false;
}

void Herald::give(const Sell & sell)
{
	report.events.push_back(Sold{Sale{sell.resource, sell.amount}, game.sell(sell.resource, sell.amount)});
}

void Herald::give(const Buy & buy)
{
	report.events.push_back(Bought{Sale{buy.resource, buy.amount}, game.buy(buy.resource, buy.amount)});
}

void Herald::give(const Raise & raise)
{
	const TownSpec & town = start.towns[raise.seat];
	Build build{town.id, town.buildings[raise.building].id};
	report.events.push_back(Spent{build, game.build(build.town, build.building) ? 1 : 0});
}

void Herald::give(const Call & call)
{
	heroes.push_back(NoObject);
	at.push_back(call.seat >= 0 && call.seat < static_cast<int>(start.towns.size()) ? atlas.seatNode(call.seat) : NoNode);
	summoned.push_back({static_cast<int>(heroes.size()) - 1, call.seat});
	answer(false);
}

void Herald::answer(bool last)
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

void Herald::give(const Levy & levy)
{
	Recruit recruit{start.towns[levy.seat].id, levy.level, levy.count};
	report.events.push_back(Spent{recruit, game.recruit(recruit.town, recruit.level, recruit.count)});
	levied.insert(levy.seat);
	stale = true;
	if(!autoRally)
		return;
	const ObjectId chief = general();
	const ObjectId town = recruit.town;
	if(chief != NoObject)
		game.takeGarrison(chief, town);
	else
		for(const Hero & hero : game.heroes())
			game.takeGarrison(hero.id, town);
}

void Herald::give(const Study & study)
{
	if(!marches(study.captain))
		return;
	const ObjectId hero = heroes[study.captain];
	report.events.push_back(Spent{vanguard::Study{hero}, game.buySpellbook(hero) ? 1 : 0});
	stale = true;
}

void Herald::give(const Forge & forge)
{
	if(!marches(forge.captain))
		return;
	const ObjectId hero = heroes[forge.captain];
	report.events.push_back(Spent{vanguard::Forge{hero, forge.machine}, game.buyWarMachine(hero, forge.machine) ? 1 : 0});
	stale = true;
}

void Herald::give(const Shop & shop)
{
	if(!marches(shop.captain))
		return;
	const ObjectId hero = heroes[shop.captain];
	const ObjectId market = start.places[shop.place].id;
	report.events.push_back(Spent{vanguard::Shop{hero, market, shop.artifact}, game.buyArtifact(hero, market, shop.artifact) ? 1 : 0});
	stale = true;
}

void Herald::give(const Cast & cast)
{
	if(!marches(cast.captain))
		return;
	const ObjectId hero = heroes[cast.captain];
	const bool placed = cast.node != NoNode;
	const Tile target = placed ? atlas.node(cast.node).tile : Tile{-1, -1, -1};
	const bool done = game.cast(hero, cast.spell, target);
	report.events.push_back(Spent{vanguard::Cast{hero, cast.spell, target}, done ? 1 : 0});
	if(!placed)
	{
		if(done && (cast.spell == "viewAir" || cast.spell == "viewEarth" || cast.spell == "visions"))
		{
			scouted = true;
			looked.insert(hero);
		}
		return;
	}
	if(done && cast.captain < static_cast<int>(at.size()))
	{
		at[cast.captain] = cast.node;
		stale = true;
	}
	else if(!done)
		halted.insert(cast.captain);
}

void Herald::give(const Refit & refit)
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

void Herald::give(const Station & station)
{
	answer(false);
	if(station.captain < 0 || station.captain >= static_cast<int>(heroes.size()) || heroes[station.captain] == NoObject)
		return;
	if(station.seat < 0 || station.seat >= static_cast<int>(start.towns.size()))
		return;
	const ObjectId hero = heroes[station.captain];
	const ObjectId town = start.towns[station.seat].id;
	const bool ok = game.setGarrisoned(hero, town, station.inside);
	if(ok)
		failedStations.erase(station.captain);
	else
		failedStations.insert(station.captain);
	Step step;
	step.aim.kind = AimKind::Enlist;
	step.aim.hero = hero;
	step.aim.target = town;
	step.aim.tile = start.towns[station.seat].tile;
	step.aim.worth = 0.0;
	step.result = ok ? MoveResult::Arrived : MoveResult::Stuck;
	step.garrisonTaken = station.inside;
	report.events.push_back(step);
}

void Herald::give(const Kit & kit)
{
	answer(false);
	if(kit.captain < 0 || kit.captain >= static_cast<int>(heroes.size()) || heroes[kit.captain] == NoObject)
		return;
	if(kit.seat < 0 || kit.seat >= static_cast<int>(start.towns.size()))
		return;
	const ObjectId hero = heroes[kit.captain];
	const ObjectId town = start.towns[kit.seat].id;
	const bool blocked = kit.fullMobilize && failedStations.count(kit.captain) != 0;
	const bool ok = !blocked && game.fitExpedition(hero, town, kit.minSpeed, kit.primaryFaction, kit.fullMobilize);
	Step step;
	step.aim.kind = AimKind::Enlist;
	step.aim.hero = hero;
	step.aim.target = town;
	step.aim.tile = start.towns[kit.seat].tile;
	step.aim.worth = 1.0;
	step.result = ok ? MoveResult::Arrived : MoveResult::Stuck;
	step.garrisonTaken = false;
	report.events.push_back(step);
}

bool Herald::marches(int captain)
{
	answer(false);
	muster();
	return captain < static_cast<int>(heroes.size()) && heroes[captain] != NoObject && !halted.count(captain);
}

void Herald::give(const Venture & venture)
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

void Herald::strike()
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
	if(captain == heroes.end() || captain - heroes.begin() == quester)
		return;
	const std::vector<Guard> standing = game.guards();
	const Guard * best = nullptr;
	for(const Guard & guard : standing)
	{
		if(meeting.chance(hero->strength, guard.strength) < strikeBar)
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
	if(step.result == MoveResult::Arrived)
		clearedTiles.insert(best->tile);
}

bool Herald::sheltered(const Guard & guard, double after) const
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
		if(walk >= 0 && walk <= reach && meeting.chance(static_cast<int64_t>(after), rivalForce(enemy, start.rules.rivalry, enemy.age)) < 0.5)
			return true;
	}
	return false;
}

bool Herald::dares(const Leg & leg) const
{
	const ObjectId id = heroes[leg.captain];
	const std::vector<Hero> band = game.heroes();
	const auto hero = std::find_if(band.begin(), band.end(), [id](const Hero & each) { return each.id == id; });
	if(hero == band.end())
		return true;
	const std::vector<Guard> standing = game.guards();
	const double bar = leg.captain == quester ? std::min(caution, QuestCaution) : caution;
	const bool isMain = lead < 0 || leg.captain == lead;
	const auto faces = [&](Node node, bool allowDirectCombat)
	{
		const auto check = [&](Node candidate, bool directCombat)
		{
			const PlaceSpec * place = atlas.place(candidate);
			if(!place)
				return true;
			if(place->zone)
			{
				const auto guard = std::find_if(standing.begin(), standing.end(), [&](const Guard & each) { return each.id == place->id; });
				return guard == standing.end() || meeting.chance(hero->strength, guard->strength) >= bar;
			}
			if(place->seen && place->reach > 0 && place->guard > 0 && !clearedTiles.count(place->tile))
			{
				const double need = directCombat ? 0.25 : bar;
				return meeting.chance(hero->strength, rivalForce(*place, start.rules.rivalry, place->age)) >= need;
			}
			return true;
		};
		const PlaceSpec * primary = atlas.place(node);
		const bool combatTarget = isMain && allowDirectCombat && primary && (primary->kind == "rival" || primary->kind == "town");
		if(!check(node, combatTarget))
			return false;
		for(Node other : atlas.colocated(node))
			if(!check(other, combatTarget))
				return false;
		return true;
	};
	const Node from = leg.captain < static_cast<int>(at.size()) ? at[leg.captain] : NoNode;
	if(const Way * way = from == NoNode ? nullptr : atlas.way(from, leg.to))
		for(const Stop & stop : atlas.stops(*way))
			if(!faces(stop.guard, false))
				return false;
	return faces(leg.to, true);
}

void Herald::give(const Leg & leg)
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
	if(step.result == MoveResult::Arrived && (step.aim.kind == AimKind::Open || step.aim.kind == AimKind::Collect))
		clearedTiles.insert(step.aim.tile);
	if(step.result == MoveResult::Halted && looksAgain)
		looked.insert(step.aim.hero);
	const PlaceSpec * targetPlace = atlas.place(leg.to);
	const bool probedPortal = targetPlace && (targetPlace->kind == "portal" || targetPlace->kind == "oneway");
	if(step.result == MoveResult::Arrived && looksAgain && (probedPortal || start.ground.unseenWithin(step.aim.tile, start.rules.sight) > 0))
	{
		halted.insert(leg.captain);
		looked.insert(step.aim.hero);
	}
	report.events.push_back(step);
}

void Herald::give(const Carry & order)
{
	if(failedStations.count(order.captain) != 0)
		return;
	const ObjectId target = order.with >= 0 && order.with < static_cast<int>(heroes.size()) && heroes[order.with] != NoObject
		? heroes[order.with]
		: general();
	if(target == NoObject || !marches(order.captain))
		return;
	Step step;
	step.aim.kind = AimKind::Carry;
	step.aim.hero = heroes[order.captain];
	step.aim.target = target;
	step.result = game.carry(step.aim.hero, target);
	if(step.result != MoveResult::Arrived)
		halted.insert(order.captain);
	report.events.push_back(step);
}

bool Herald::isCarrier(ObjectId hero) const
{
	for(int captain : carriers)
		if(captain >= 0 && captain < static_cast<int>(heroes.size()) && heroes[captain] == hero)
			return true;
	return false;
}

ObjectId Herald::general() const
{
	return lead >= 0 && lead < static_cast<int>(heroes.size()) ? heroes[lead] : NoObject;
}

bool Herald::arrive(const Aim & aim)
{
	if(!autoRally)
		return false;
	const ObjectId chief = general();
	if(chief == NoObject || chief == aim.hero || isCarrier(aim.hero))
		return game.takeGarrison(aim.hero, aim.target);
	game.leaveGarrison(aim.hero, aim.target);
	stale = true;
	return false;
}

void Herald::muster()
{
	if(!autoRally)
	{
		levied.clear();
		return;
	}
	const ObjectId chief = general();
	if(chief != NoObject)
		rally(chief);
	else
		for(int seat : levied)
			for(const Hero & hero : game.heroes())
				game.takeGarrison(hero.id, start.towns[seat].id);
	levied.clear();
}

void Herald::rally(ObjectId chief)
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

}
