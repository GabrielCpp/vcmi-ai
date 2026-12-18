#include "vanguard/sim/campaign.h"

#include "vanguard/sim/worth.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>

namespace vanguard::sim
{

bool waits(const Position & position, int captain, int seat)
{
	const Army & army = position.captains[captain].army;
	Army held = army;
	Army garrison = position.seats[seat].garrison;
	pass(garrison, held);
	return static_cast<double>(held.total() - army.total()) >= DeliveryShare * static_cast<double>(army.total());
}

double giftGold(const Gift & gift, const Habits & habits, double wearer)
{
	double gold = 0.0;
	if(gift.either && habits.learn)
		gold += static_cast<double>(gift.experience) * habits.experienceGold;
	else
	{
		gold += static_cast<double>(goldValue(gift.once));
		if(!gift.either)
			gold += static_cast<double>(gift.experience) * habits.experienceGold;
	}
	gold += static_cast<double>(gift.army.total()) * habits.armyGold;
	gold += (gift.might - 1.0) * wearer * habits.armyGold;
	return gold;
}

namespace
{

constexpr int OrdersPerDay = 16;
constexpr double BoughtShare = 0.5;

struct Reading
{
	bool allowed = false;
	double gain = 0.0;
	double lossShare = 0.0;
};

struct Context
{
	const Rulebook & rulebook;
	const Atlas & atlas;
	const Plan & plan;
	int lastDay;
	std::vector<Order> * orders = nullptr;
	std::vector<int64_t> keep;
};

int64_t kept(const Context & context, int seat)
{
	return seat < static_cast<int>(context.keep.size()) ? context.keep[seat] : context.plan.habits.reserve;
}

int64_t handover(const Context & context, const Position & position, int captain, int seat)
{
	const Army & army = position.captains[captain].army;
	Army garrison = position.seats[seat].garrison;
	Army held = army;
	int lead = general(position);
	if(lead >= 0 && captain != lead)
	{
		pass(held, garrison);
		return army.total() - held.total() - (held.empty() ? context.rulebook.keeps(army).strength : 0);
	}
	pass(garrison, held);
	return held.total() - army.total();
}

int64_t homecoming(const Context & context, const Position & position, int captain, int seat)
{
	return handover(context, position, captain, seat) + context.rulebook.refits(position, seat, position.captains[captain].army, kept(context, seat));
}

int heldSeat(const Context & context, const Position & position, Node node)
{
	const int seat = context.atlas.seatAt(node);
	return seat >= 0 && context.rulebook.holds(position, seat) ? seat : -1;
}

int64_t buyable(const Context & context, const Position & position, Node node, size_t slot)
{
	const Units & units = context.atlas.place(node)->gift.units[slot];
	int64_t stock = position.stock[context.atlas.unitsBase(node) + slot];
	int64_t cost = goldValue(units.unitCost);
	return cost > 0 ? std::min<int64_t>(stock, position.purse[Res::Gold] / cost) : stock;
}

int bestOffer(const Context & context, const Position & position, int captain, Node node, double * net = nullptr)
{
	const PlaceSpec & place = *context.atlas.place(node);
	const Captain & hero = position.captains[captain];
	const Habits & habits = context.plan.habits;
	const int base = context.atlas.unitsBase(node) + static_cast<int>(place.gift.units.size());
	int best = -1;
	double top = 0.0;
	for(int i = 0; i < static_cast<int>(place.offers.size()); ++i)
	{
		const Offer & offer = place.offers[i];
		if(position.stock[base + i] <= 0 || position.purse[Res::Gold] - habits.reserve < offer.cost)
			continue;
		const double worth = (offer.might - 1.0) * static_cast<double>(hero.army.total()) * habits.armyGold - static_cast<double>(offer.cost);
		if(worth > top)
		{
			top = worth;
			best = i;
		}
	}
	if(net)
		*net = top;
	return best;
}

bool barren(const Context & context, const Position & position, Node node)
{
	const PlaceSpec & place = *context.atlas.place(node);
	if(place.kind == "well")
		return false;
	if(place.guard > 0 && !(position.marks[node] & Fallen))
		return false;
	const Gift & gift = place.gift;
	if(goldValue(gift.once) > 0 || goldValue(gift.daily) > 0 || gift.experience > 0 || !gift.army.empty() || gift.might > 1.0)
		return false;
	for(size_t slot = 0; slot < gift.units.size(); ++slot)
		if(buyable(context, position, node, slot) > 0)
			return false;
	return true;
}

bool studies(const Context & context, const Position & position, int captain, int seat)
{
	const Captain & hero = position.captains[captain];
	return hero.book && !hero.casts && context.rulebook.holds(position, seat) && context.rulebook.teachesAt(position, captain, seat);
}

double manaRefillGain(const Captain & hero, const Habits & habits)
{
	if(hero.manaCap <= 0 || hero.mana * 2 >= hero.manaCap || hero.army.total() <= 0)
		return 0.0;
	const double missing = 1.0 - static_cast<double>(hero.mana) / static_cast<double>(hero.manaCap);
	const double spellFactor = std::max(0.08, hero.castMight - 1.0);
	return static_cast<double>(hero.army.total()) * spellFactor * missing * habits.armyGold;
}

double townMagicGain(const Context & context, const Position & position, int captain, int seat)
{
	if(seat < 0 || !context.rulebook.holds(position, seat) || context.rulebook.guildOf(position, seat) <= 0)
		return 0.0;
	const Captain & hero = position.captains[captain];
	const Habits & habits = context.plan.habits;
	double gain = manaRefillGain(hero, habits);
	const int reach = std::min(context.rulebook.guildOf(position, seat), hero.guildCap);
	if(hero.book && hero.spellTier >= 1 && reach > hero.spellTier)
		gain += static_cast<double>(hero.army.total()) * 0.06 * static_cast<double>(reach - hero.spellTier) * habits.armyGold;
	if(!hero.book && (captain == general(position) || hero.army.total() >= 1000)
		&& position.purse[Res::Gold] >= context.atlas.start().rules.bookCost)
		gain += static_cast<double>(hero.army.total()) * 0.08 * habits.armyGold;
	return gain;
}

bool spent(const Context & context, const Position & position, int captain, Node node)
{
	uint8_t marks = position.marks[node];
	const NodeInfo & info = context.atlas.node(node);
	switch(info.kind)
	{
	case NodeKind::Lookout:
		return (marks & Taken) || info.unseen == 0;
	case NodeKind::Camp:
		return true;
	case NodeKind::Seat:
		return homecoming(context, position, captain, info.spec) <= 0 && !studies(context, position, captain, info.spec) && townMagicGain(context, position, captain, info.spec) <= 0.0;
	case NodeKind::Place:
		break;
	}
	if(const int seat = context.atlas.seatAt(node); seat >= 0)
		return context.rulebook.holds(position, seat) && homecoming(context, position, captain, seat) <= 0 && !studies(context, position, captain, seat) && townMagicGain(context, position, captain, seat) <= 0.0;
	if(context.atlas.place(node)->kind == "well")
	{
		const Captain & hero = position.captains[captain];
		return hero.manaCap <= 0 || hero.mana * 2 >= hero.manaCap;
	}
	if(!context.atlas.place(node)->offers.empty())
		return bestOffer(context, position, captain, node) < 0;
	if(context.atlas.place(node)->kind == "dwelling" && !(marks & (Ours | Taken)))
		return false;
	if(barren(context, position, node))
		return true;
	switch(context.atlas.place(node)->renewal)
	{
	case Renewal::Never:
	case Renewal::Weekly:
		return marks & Taken;
	case Renewal::PerHero:
		return position.visitedBy[node] & (1u << (captain % 8));
	case Renewal::Owned:
		return marks & Ours;
	}
	return false;
}

bool aimedByOther(const Position & position, int captain, Node node)
{
	for(size_t i = 0; i < position.captains.size(); ++i)
		if(static_cast<int>(i) != captain && position.captains[i].alive && position.captains[i].aim == node)
			return true;
	return false;
}

bool claimed(const Context & context, const Position & position, int captain, Node node)
{
	if(general(position) >= 0 && heldSeat(context, position, node) >= 0)
		return false;
	return aimedByOther(position, captain, node);
}

bool questing(const Context & context, const Position & position, int captain)
{
	const Quest & quest = context.plan.quest;
	if(quest.captain != captain || quest.node < 0 || quest.node >= context.atlas.size())
		return false;
	const int seat = context.atlas.seatAt(quest.node);
	if(quest.home)
		return seat >= 0 && context.rulebook.holds(position, seat) && position.captains[captain].at != quest.node && waits(position, captain, seat);
	if(seat >= 0)
		return !context.rulebook.holds(position, seat);
	return !(position.marks[quest.node] & (Ours | Taken));
}

double cautionOf(const Context & context, const Position & position, int captain)
{
	const double caution = context.plan.habits.caution;
	return questing(context, position, captain) ? std::min(caution, QuestCaution) : caution;
}

bool fightable(const Context & context, const Position & position, int captain, int64_t ours, Node guard, double & lossShare, double & experience)
{
	const PlaceSpec & place = *context.atlas.place(guard);
	int64_t theirs = context.rulebook.guardAt(position, guard);
	if(context.rulebook.meeting().chance(ours, theirs) < cautionOf(context, position, captain))
		return false;
	lossShare += context.rulebook.meeting().loss(ours, theirs);
	experience += static_cast<double>(place.guardExperience);
	return true;
}

Reading read(const Context & context, const Position & position, int captain, Node node, const Way * way)
{
	const Habits & habits = context.plan.habits;
	const Captain & hero = position.captains[captain];
	Reading reading;
	if(spent(context, position, captain, node))
		return reading;

	int64_t ours = static_cast<int64_t>(hero.battleForce());
	double experience = 0.0;
	if(way)
		for(const Stop & stop : context.atlas.stops(*way))
			if(!(position.marks[stop.guard] & Fallen) && !fightable(context, position, captain, ours, stop.guard, reading.lossShare, experience))
				return reading;

	if(captain != general(position))
	{
		for(Node rival : context.atlas.rivals())
		{
			if(rival == node || (position.marks[rival] & Fallen))
				continue;
			const int eta = context.rulebook.threat(position, rival, node);
			if(eta >= 0 && eta <= 1 && context.rulebook.meeting().chance(ours, context.rulebook.guardAt(position, rival)) < 0.5)
				return reading;
		}
	}

	const double days = way ? std::max(1.0, static_cast<double>(way->cost)) / std::max(1, hero.daily) : 0.0;
	const NodeInfo & info = context.atlas.node(node);
	double gain = 0.0;
	switch(info.kind)
	{
	case NodeKind::Lookout:
		gain = habits.explore * info.unseen;
		break;
	case NodeKind::Camp:
		break;
	case NodeKind::Seat:
		gain = static_cast<double>(homecoming(context, position, captain, info.spec)) * habits.armyGold
			+ townMagicGain(context, position, captain, info.spec);
		break;
	case NodeKind::Place:
	{
		const int seat = context.atlas.seatAt(node);
		if(seat >= 0 && context.rulebook.holds(position, seat))
		{
			gain = static_cast<double>(homecoming(context, position, captain, seat)) * habits.armyGold
				+ townMagicGain(context, position, captain, seat);
			break;
		}
		const PlaceSpec & place = *context.atlas.place(node);
		if(place.guard > 0 && !(position.marks[node] & Fallen) && !fightable(context, position, captain, ours, node, reading.lossShare, experience))
			return reading;
		if(place.kind == "well")
		{
			gain += manaRefillGain(hero, habits);
			break;
		}
		if(place.kind == "rival" && !(position.marks[node] & Fallen))
			gain += static_cast<double>(context.rulebook.guardAt(position, node)) * habits.armyGold * 1.25;
		if(!place.offers.empty())
		{
			double net = 0.0;
			bestOffer(context, position, captain, node, &net);
			gain += net;
		}
		const Gift & gift = place.gift;
		gain += giftGold(gift, habits, static_cast<double>(hero.army.total()));
		if(place.renewal == Renewal::Owned)
		{
			double left = std::max(0.0, static_cast<double>(context.lastDay - position.day) - days);
			gain += static_cast<double>(goldValue(gift.daily)) * left;
		}
		for(size_t i = 0; i < gift.units.size(); ++i)
			gain += BoughtShare * static_cast<double>(buyable(context, position, node, i) * gift.units[i].unitStrength) * habits.armyGold;
		if(seat >= 0)
		{
			const int arrive = position.day + static_cast<int>(std::ceil(days));
			const int weeks = std::max(0, (context.lastDay - 1) / 7 - (arrive - 1) / 7);
			gain += BoughtShare * static_cast<double>(context.rulebook.sells(position, seat, weeks)) * habits.armyGold;
			if(place.owner == Owner::Other)
				gain += 15000.0;
		}
		break;
	}
	}
	gain += experience * habits.experienceGold;
	reading.gain = gain;
	reading.allowed = true;
	return reading;
}

bool dares(const Context & context, const Position & position, int captain)
{
	const Captain & hero = position.captains[captain];
	const double whole = hero.force();
	double lossShare = 0.0;
	double experience = 0.0;
	auto faces = [&](Node guard)
	{
		if(position.marks[guard] & Fallen)
			return true;
		int64_t ours = static_cast<int64_t>(whole * std::max(0.0, 1.0 - lossShare));
		return fightable(context, position, captain, ours, guard, lossShare, experience);
	};

	bool met = false;
	if(const Way * way = context.atlas.way(hero.at, hero.to))
		for(const Stop & stop : context.atlas.stops(*way))
		{
			met = met || stop.guard == hero.to;
			if(!faces(stop.guard))
				return false;
		}
	const PlaceSpec * place = context.atlas.place(hero.to);
	return met || !place || place->guard <= 0 || faces(hero.to);
}

void halt(Captain & hero)
{
	hero.to = NoNode;
	hero.aim = NoNode;
	hero.gone = 0;
	hero.carries = false;
}

bool portal(const Context & context, Position & position, int captain, int seat)
{
	if(!context.rulebook.portal(position, captain, seat))
		return false;
	if(context.orders)
		context.orders->push_back(Cast{captain, "townPortal", context.atlas.seatNode(seat)});
	return true;
}

bool portalAhead(const Context & context, Position & position, int captain, Node target)
{
	const int seat = context.atlas.seatAt(target);
	const Captain & hero = position.captains[captain];
	if(seat < 0 || hero.to != NoNode || hero.gone != 0 || !context.rulebook.holds(position, seat))
		return false;
	const int walk = context.atlas.far(hero.at, target);
	return walk > hero.daily && portal(context, position, captain, seat);
}

bool door(const Context & context, Position & position, int captain, Node node)
{
	const Captain & hero = position.captains[captain];
	if(const PlaceSpec * place = context.atlas.place(node); place && place->guard > 0 && !(position.marks[node] & Fallen))
	{
		double lossShare = 0.0;
		double experience = 0.0;
		if(!fightable(context, position, captain, static_cast<int64_t>(hero.force()), node, lossShare, experience))
			return false;
	}
	if(!context.rulebook.door(position, captain, node))
		return false;
	if(context.orders)
		context.orders->push_back(Cast{captain, "dimensionDoor", node});
	return true;
}

bool doorAhead(const Context & context, Position & position, int captain, Node target)
{
	const Captain & hero = position.captains[captain];
	if(hero.to != NoNode || hero.gone != 0)
		return false;
	const int walk = context.atlas.far(hero.at, target);
	const int taken = context.atlas.start().rules.door.taken;
	return (walk < 0 || walk > std::max(hero.points, taken)) && door(context, position, captain, target);
}

void flyAhead(const Context & context, Position & position, int captain)
{
	const Captain & hero = position.captains[captain];
	if(hero.flying || hero.to == NoNode)
		return;
	const Way * leg = context.atlas.way(hero.at, hero.to);
	if(!leg)
		return;
	Captain flown = hero;
	flown.flying = true;
	const int walk = leg->cost - hero.gone;
	const int air = context.rulebook.cost(flown, *leg) - hero.gone;
	auto days = [&](int left) { return left <= hero.points ? 0 : 1 + (left - hero.points - 1) / std::max(1, hero.daily); };
	if(days(air) >= days(walk) || !context.rulebook.fly(position, captain))
		return;
	if(context.orders)
		context.orders->push_back(Cast{captain, "fly", NoNode});
}

void floatAhead(const Context & context, Position & position, int captain)
{
	const Captain & hero = position.captains[captain];
	if(hero.afloat || hero.to == NoNode || hero.gone > 0)
		return;
	const Way * leg = context.atlas.way(hero.at, hero.to);
	if(!leg || !leg->wet)
		return;
	const bool walked = context.rulebook.waterWalk(position, captain);
	if(!walked && !context.rulebook.boat(position, captain))
		return;
	if(context.orders)
		context.orders->push_back(Cast{captain, walked ? "waterWalk" : "summonBoat", NoNode});
}

bool orderFromPlan(const Context & context, Position & position, int captain)
{
	if(captain >= static_cast<int>(context.plan.targets.size()))
		return false;
	const std::vector<Target> & targets = context.plan.targets[captain];
	Captain & hero = position.captains[captain];
	for(int i = 0; i < static_cast<int>(targets.size()); ++i)
		if(targets[i].until > 0 && targets[i].node == hero.at)
			hero.passed = std::max(hero.passed, i);
	for(int i = 0; i < static_cast<int>(targets.size()); ++i)
	{
		const Target & target = targets[i];
		if(i < hero.passed && target.until > 0)
			continue;
		if(target.node < 0 || target.node >= context.atlas.size() || (!(position.marks[target.node] & Known) && context.atlas.node(target.node).kind != NodeKind::Lookout))
			continue;
		if(spent(context, position, captain, target.node) || (target.until > 0 && position.day > target.until))
			continue;
		if(portalAhead(context, position, captain, target.node) || doorAhead(context, position, captain, target.node))
			continue;
		if(!context.rulebook.go(position, captain, target.node, target.learn))
			continue;
		if(dares(context, position, captain))
			return true;
		halt(position.captains[captain]);
		if(door(context, position, captain, target.node))
			continue;
	}
	return false;
}

bool orderFromQuest(const Context & context, Position & position, int captain)
{
	if(!questing(context, position, captain))
		return false;
	const Node node = context.plan.quest.node;
	if(portalAhead(context, position, captain, node) || doorAhead(context, position, captain, node))
		return true;
	if(context.rulebook.go(position, captain, node, context.plan.habits.learn) && !dares(context, position, captain))
		halt(position.captains[captain]);
	return false;
}

bool carried(const Context & context, Position & position, int captain)
{
	const int with = position.captains[captain].with;
	if(context.rulebook.deliver(position, captain))
	{
		if(context.orders)
			context.orders->push_back(Carry{captain, with});
		return true;
	}
	if(context.rulebook.carry(position, captain, with) && !dares(context, position, captain))
		halt(position.captains[captain]);
	return false;
}

bool meet(const Context & context, Position & position, int captain)
{
	const int count = static_cast<int>(position.captains.size());
	for(const Meet & meeting : context.plan.meets)
	{
		if(meeting.day != position.day || meeting.giver != captain || meeting.taker == captain || meeting.taker < 0 || meeting.taker >= count || !position.captains[meeting.taker].alive)
			continue;
		Captain & hero = position.captains[captain];
		hero.with = meeting.taker;
		const bool delivered = carried(context, position, captain);
		if(!delivered && !hero.carries)
			hero.with = -1;
		return delivered;
	}
	return false;
}

struct Errand
{
	Node via = NoNode;
	double score = 0.0;
	int from = -1;
};

Errand errand(const Context & context, const Position & position, int captain, bool field = false)
{
	Errand best;
	const Rulebook & rulebook = context.rulebook;
	const int direct = rulebook.apart(position, captain);
	if(direct < 0)
		return best;
	const Captain & hero = position.captains[captain];
	const Captain & chief = position.captains[general(position)];
	const int under = rulebook.seatUnder(position, captain);
	for(int seat = -1; seat < (field ? 0 : static_cast<int>(position.seats.size())); ++seat)
	{
		if(seat >= 0 && (seat == under || !rulebook.holds(position, seat)))
			continue;
		const Node home = seat < 0 ? NoNode : context.atlas.seatNode(seat);
		const int from = seat < 0 ? under : seat;
		if(from >= 0 && chief.aim == context.atlas.seatNode(from))
			continue;
		int walk = direct;
		if(seat >= 0)
		{
			const int there = context.atlas.far(hero.at, home);
			const int onward = context.atlas.far(home, chief.at);
			if(home == chief.at || there < 0 || onward < 0 || !(position.marks[home] & Known))
				continue;
			walk = there + onward + chief.gone;
		}
		const double gain = static_cast<double>(rulebook.delivery(position, captain, from).moved) * context.plan.habits.armyGold;
		const double score = gain / (std::max(1.0, static_cast<double>(walk)) / std::max(1, hero.daily));
		if(score > best.score)
			best = Errand{home, score, from};
	}
	return best;
}

bool canPortalTo(const Context & context, const Position & position, int captain, int seat)
{
	const Captain & hero = position.captains[captain];
	if(!hero.alive || !hero.book || hero.to != NoNode || hero.gone != 0 || !context.rulebook.holds(position, seat))
		return false;
	const auto known = std::find_if(hero.spells.begin(), hero.spells.end(), [](const KnownSpell & spell) { return spell.key == "townPortal"; });
	if(known == hero.spells.end() || hero.mana < known->mana)
		return false;
	const Start & start = context.atlas.start();
	const SpellCost & cost = known->mastery >= 3 ? start.rules.portalExpert : start.rules.portal;
	if(hero.points < cost.needed)
		return false;
	const Node node = context.atlas.seatNode(seat);
	if(node == hero.at)
		return false;
	for(const Captain & other : position.captains)
		if(&other != &hero && other.alive && other.at == node && other.gone == 0)
			return false;
	if(known->mastery < 2)
	{
		const Tile from = context.atlas.node(hero.at).tile;
		auto apart = [&](int each)
		{
			const Tile at = start.towns[each].tile;
			return (at.x - from.x) * (at.x - from.x) + (at.y - from.y) * (at.y - from.y);
		};
		for(int other = 0; other < static_cast<int>(start.towns.size()); ++other)
			if(context.rulebook.holds(position, other) && (apart(other) < apart(seat) || (apart(other) == apart(seat) && other < seat)))
				return false;
	}
	return true;
}

bool defendByPortal(const Context & context, Position & position, int captain)
{
	if(captain != general(position))
		return false;
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.to != NoNode || hero.gone != 0)
		return false;
	const int64_t ours = static_cast<int64_t>(hero.battleForce());
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
	{
		if(!canPortalTo(context, position, captain, seat))
			continue;
		const Node home = context.atlas.seatNode(seat);
		for(Node rival : context.atlas.rivals())
		{
			if(position.marks[rival] & Fallen)
				continue;
			const int eta = context.rulebook.threat(position, rival, home);
			if(eta >= 0 && eta <= 2 && context.rulebook.meeting().chance(ours, context.rulebook.guardAt(position, rival)) >= 0.65)
				return portal(context, position, captain, seat);
		}
	}
	return false;
}

Errand fetch(const Context & context, const Position & position, int captain)
{
	Errand best;
	const int lead = general(position);
	if(lead >= 0 && lead != captain)
		return best;
	const Captain & hero = position.captains[captain];
	for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
	{
		const Node home = context.atlas.seatNode(seat);
		const int walk = context.atlas.far(hero.at, home);
		if(walk <= 0 || !context.rulebook.holds(position, seat) || !(position.marks[home] & Known) || claimed(context, position, captain, home))
			continue;
		const double gain = static_cast<double>(homecoming(context, position, captain, seat)) * context.plan.habits.armyGold
			+ townMagicGain(context, position, captain, seat);
		if(gain <= 0.0)
			continue;
		const double time = canPortalTo(context, position, captain, seat)
			? 0.5
			: static_cast<double>(walk) / std::max(1, hero.daily);
		const double score = gain / std::max(0.25, time);
		if(score > best.score)
			best = Errand{home, score};
	}
	return best;
}

int relayFor(const Context & context, const Position & position, int captain, int lead)
{
	const Captain & hero = position.captains[captain];
	const Captain & chief = position.captains[lead];
	const int direct = context.rulebook.apart(position, captain);
	if(direct <= hero.points)
		return -1;
	int best = -1;
	int bestOnward = direct;
	for(int other = 0; other < static_cast<int>(position.captains.size()); ++other)
	{
		if(other == captain || other == lead)
			continue;
		const Captain & mate = position.captains[other];
		if(!mate.alive || mate.carries || mate.gone > 0)
			continue;
		const int hop = context.atlas.far(hero.at, mate.at);
		const int onward = context.atlas.far(mate.at, chief.at);
		if(hop < 0 || hop > hero.points || onward < 0)
			continue;
		if(onward + hero.daily / 2 < bestOnward)
		{
			best = other;
			bestOnward = onward;
		}
	}
	return best;
}

bool courier(const Context & context, Position & position, int captain)
{
	const int lead = general(position);
	if(lead < 0 || captain == lead || (!context.plan.habits.couriers && captain != courierOf(position, lead)))
		return false;
	Errand best = errand(context, position, captain);
	if(best.score <= 0.0)
		return false;
	const double rawBar = context.plan.habits.courierShare * static_cast<double>(position.captains[lead].army.total());
	const double bar = context.plan.habits.couriers ? std::clamp(rawBar, context.plan.habits.courierFloor, 12000.0) : std::min(10000.0, rawBar);
	const bool own = static_cast<double>(position.captains[captain].army.total()) >= bar
		&& static_cast<double>(context.rulebook.delivery(position, captain, -1).moved) >= bar * 0.5;
	if(best.from >= 0 && best.via != NoNode && own && static_cast<double>(position.seats[best.from].garrison.total()) < bar)
	{
		best = errand(context, position, captain, true);
		if(best.score <= 0.0)
			return false;
	}
	if(best.from < 0)
	{
		if(best.via != NoNode || !own)
			return false;
		if(const int relay = relayFor(context, position, captain, lead); relay >= 0)
			position.captains[captain].with = relay;
		return carried(context, position, captain);
	}
	if(!own && static_cast<double>(position.seats[best.from].garrison.total()) < bar)
		return false;
	if(best.via == NoNode)
	{
		if(static_cast<double>(context.rulebook.delivery(position, captain, best.from).moved) < bar * 0.5)
			return false;
		if(const int relay = relayFor(context, position, captain, lead); relay >= 0)
			position.captains[captain].with = relay;
		return carried(context, position, captain);
	}
	if(context.rulebook.go(position, captain, best.via, context.plan.habits.learn) && !dares(context, position, captain))
		halt(position.captains[captain]);
	return false;
}

struct Pace
{
	Node to = NoNode;
	double score = 0.0;
};

bool standing(const Context & context, const Position & position, Node node)
{
	const PlaceSpec * spec = context.atlas.place(node);
	return spec && spec->zone && spec->guard > 0 && !(position.marks[node] & Fallen);
}

Pace bestWay(const Context & context, const Position & position, int captain)
{
	const Captain & hero = position.captains[captain];
	const double armyCost = static_cast<double>(hero.army.total()) * context.plan.habits.armyGold;
	const auto open = [&](Node node)
	{
		return (position.marks[node] & Known || context.atlas.node(node).kind == NodeKind::Lookout) && !claimed(context, position, captain, node);
	};
	const auto pace = [&](double gain, double lossShare, int cost)
	{
		return (gain - lossShare * armyCost) / (std::max(1.0, static_cast<double>(cost)) / std::max(1, hero.daily));
	};
	Pace best;
	for(const Way & way : context.atlas.ways(hero.at))
	{
		if(!open(way.to))
			continue;
		Reading reading = read(context, position, captain, way.to, &way);
		if(!reading.allowed)
			continue;
		double score = pace(reading.gain, reading.lossShare, way.cost);
		if(standing(context, position, way.to))
			for(const Way & beyond : context.atlas.ways(way.to))
			{
				if(beyond.to == hero.at || !open(beyond.to))
					continue;
				Reading prize = read(context, position, captain, beyond.to, &beyond);
				if(prize.allowed)
					score = std::max(score, pace(reading.gain + prize.gain, reading.lossShare + prize.lossShare, way.cost + beyond.cost));
			}
		if(score > best.score)
			best = {way.to, score};
	}
	return best;
}

bool orderFromDefault(const Context & context, Position & position, int captain)
{
	if(defendByPortal(context, position, captain))
		return true;
	const Captain & hero = position.captains[captain];
	const Pace pace = bestWay(context, position, captain);
	Node best = pace.to;
	double bestScore = pace.score;
	const Errand home = fetch(context, position, captain);
	if(home.score > bestScore)
	{
		if(portalAhead(context, position, captain, home.via))
			return true;
		if(context.rulebook.go(position, captain, home.via, context.plan.habits.learn))
		{
			if(dares(context, position, captain))
				return false;
			halt(position.captains[captain]);
		}
	}
	const int lead = general(position);
	const Errand toChief = context.plan.habits.couriers || captain == courierOf(position, lead) ? errand(context, position, captain) : Errand{};
	if(toChief.score > bestScore && lead >= 0 && captain != lead)
	{
		const double rawBar = context.plan.habits.courierShare * static_cast<double>(position.captains[lead].army.total());
		const double bar = context.plan.habits.couriers ? std::clamp(rawBar, context.plan.habits.courierFloor, 12000.0) : 0.0;
		const double moved = static_cast<double>(context.rulebook.delivery(position, captain, toChief.from).moved);
		if(moved >= bar * 0.5)
		{
			if(toChief.via == NoNode)
			{
				if(const int relay = relayFor(context, position, captain, lead); relay >= 0)
					position.captains[captain].with = relay;
				return carried(context, position, captain);
			}
			best = toChief.via;
		}
	}
	if(best == NoNode)
	{
		Position & view = position;
		best = context.atlas.nearest(hero.at, [&](Node node)
		{
			if(!(view.marks[node] & Known) || claimed(context, view, captain, node))
				return false;
			Reading reading = read(context, view, captain, node, nullptr);
			return reading.allowed && reading.gain > 0.0;
		});
	}
	if(best != NoNode)
	{
		if(doorAhead(context, position, captain, best))
			return true;
		if(context.rulebook.go(position, captain, best, context.plan.habits.learn) && !dares(context, position, captain))
			halt(position.captains[captain]);
	}
	return false;
}

int defaultBuilding(const Context & context, const Position & position, int seat)
{
	const TownSpec & town = context.atlas.start().towns[seat];
	const Seat & state = position.seats[seat];
	const Rulebook & rulebook = context.rulebook;
	const bool dwell = context.plan.habits.dwell;
	int count = static_cast<int>(town.buildings.size());

	int bestIncome = -1;
	int bestDwelling = -1;
	for(int i = 0; i < count; ++i)
	{
		if(!rulebook.canBuild(position, seat, i))
			continue;
		const BuildingSpec & spec = town.buildings[i];
		if(spec.daily[Res::Gold] > 0 && (bestIncome < 0 || spec.daily[Res::Gold] > town.buildings[bestIncome].daily[Res::Gold]))
			bestIncome = i;
		if(dwell && spec.level >= 0 && (bestDwelling < 0 || goldValue(spec.cost) < goldValue(town.buildings[bestDwelling].cost)))
			bestDwelling = i;
	}
	if(bestIncome >= 0)
		return bestIncome;
	if(bestDwelling >= 0)
		return bestDwelling;

	std::vector<uint8_t> wanted(count, 0);
	std::vector<int> pending;
	for(int i = 0; i < count; ++i)
		if(!state.built[i] && ((dwell && town.buildings[i].level >= 0) || town.buildings[i].daily[Res::Gold] > 0))
			pending.push_back(i);
	while(!pending.empty())
	{
		int at = pending.back();
		pending.pop_back();
		for(int need : town.buildings[at].needs)
		{
			int index = context.atlas.buildingIndex(seat, need);
			if(index >= 0 && !state.built[index] && !wanted[index])
			{
				wanted[index] = 1;
				pending.push_back(index);
			}
		}
	}
	int cheapest = -1;
	for(int i = 0; i < count; ++i)
		if(wanted[i] && rulebook.canBuild(position, seat, i) && (cheapest < 0 || goldValue(town.buildings[i].cost) < goldValue(town.buildings[cheapest].cost)))
			cheapest = i;
	return cheapest;
}

int stepToward(const Context & context, const Position & position, int seat, int goal)
{
	const TownSpec & town = context.atlas.start().towns[seat];
	const Seat & state = position.seats[seat];
	std::vector<uint8_t> queued(town.buildings.size(), 0);
	std::vector<int> pending{goal};
	queued[goal] = 1;
	while(!pending.empty())
	{
		int at = pending.back();
		pending.pop_back();
		if(context.rulebook.needsMet(position, seat, at))
			return at;
		for(int need : town.buildings[at].needs)
		{
			int index = context.atlas.buildingIndex(seat, need);
			if(index >= 0 && !state.built[index] && !queued[index])
			{
				queued[index] = 1;
				pending.push_back(index);
			}
		}
	}
	return -1;
}

bool raise(const Context & context, Position & position, int seat, int building)
{
	if(!context.rulebook.build(position, seat, building))
		return false;
	if(context.orders)
		context.orders->push_back(Raise{seat, building});
	return true;
}

int64_t awaited(const Position & position, const Resources & cost)
{
	int64_t days = 0;
	for(int i = 0; i < ResCount; ++i)
	{
		const int64_t missing = cost.amount[i] - position.purse.amount[i];
		if(i == static_cast<int>(Res::Gold) || missing <= 0)
			continue;
		const int64_t daily = position.income.amount[i];
		if(daily <= 0)
			return 0;
		days = std::max(days, (missing + daily - 1) / daily);
	}
	return std::max<int64_t>(0, cost[Res::Gold] - position.income[Res::Gold] * days);
}

Resources unearned(const Position & position, const Resources & cost)
{
	Resources lack;
	for(int i = 0; i < ResCount; ++i)
		if(i != static_cast<int>(Res::Gold) && cost.amount[i] > position.purse.amount[i] && position.income.amount[i] <= 0)
			lack.amount[i] = cost.amount[i] - position.purse.amount[i];
	return lack;
}

bool stranded(const Context & context, const Position & position, const Resources & cost)
{
	const Resources & price = context.atlas.start().rules.price;
	const Resources lack = unearned(position, cost);
	for(int i = 0; i < ResCount; ++i)
		if(lack.amount[i] > 0 && price.amount[i] <= 0)
			return true;
	return false;
}

int64_t outlay(const Context & context, const Resources & lack)
{
	const Resources & price = context.atlas.start().rules.price;
	int64_t gold = 0;
	for(int i = 0; i < ResCount; ++i)
		gold += lack.amount[i] * price.amount[i];
	return gold;
}

void stock(const Context & context, Position & position, const Resources & lack)
{
	for(int i = 0; i < ResCount; ++i)
		if(lack.amount[i] > 0 && context.rulebook.buy(position, static_cast<Res>(i), lack.amount[i]) && context.orders)
			context.orders->push_back(Buy{static_cast<Res>(i), lack.amount[i]});
}

std::vector<int> targets(const Context & context, const Position & position, int seat, size_t limit)
{
	std::vector<int> found;
	const TownSpec & town = context.atlas.start().towns[seat];
	if(seat >= static_cast<int>(context.plan.builds.size()))
		return found;
	for(int goal : context.plan.builds[seat])
	{
		if(found.size() >= limit)
			break;
		if(goal < 0 || goal >= static_cast<int>(town.buildings.size()) || position.seats[seat].built[goal])
			continue;
		if(context.rulebook.heldElsewhere(position, seat, goal))
			continue;
		int index = stepToward(context, position, seat, goal);
		if(index >= 0 && !stranded(context, position, town.buildings[index].cost) && std::find(found.begin(), found.end(), index) == found.end())
			found.push_back(index);
	}
	return found;
}

int target(const Context & context, const Position & position, int seat)
{
	const std::vector<int> found = targets(context, position, seat, 1);
	return found.empty() ? -1 : found.front();
}

int aim(const Context & context, const Position & position, int seat)
{
	return context.rulebook.holds(position, seat) ? target(context, position, seat) : -1;
}

int64_t works(const Context & context, Position & position, int seat)
{
	const TownSpec & town = context.atlas.start().towns[seat];
	const int index = target(context, position, seat);
	if(index >= 0)
	{
		if(raise(context, position, seat, index))
			return 0;
		const Resources & cost = town.buildings[index].cost;
		const Resources lack = unearned(position, cost);
		Resources need = cost;
		if(const int64_t gold = outlay(context, lack); gold > 0)
		{
			need -= lack;
			need[Res::Gold] = std::max(cost[Res::Gold], context.plan.habits.reserve) + gold;
		}
		return awaited(position, need);
	}
	const int fallback = defaultBuilding(context, position, seat);
	if(fallback >= 0)
		raise(context, position, seat, fallback);
	return 0;
}

int living(const Position & position)
{
	int count = 0;
	for(const Captain & hero : position.captains)
		count += hero.alive ? 1 : 0;
	return count;
}

void levy(const Context & context, Position & position, int seat, int64_t keep)
{
	if(!context.orders)
	{
		context.rulebook.recruit(position, seat, keep);
		return;
	}
	const std::vector<int> before = position.seats[seat].waiting;
	context.rulebook.recruit(position, seat, keep);
	const std::vector<int> & after = position.seats[seat].waiting;
	for(size_t level = 0; level < before.size(); ++level)
		if(after[level] < before[level])
			context.orders->push_back(Levy{seat, static_cast<int>(level), before[level] - after[level]});
}

void route(const Context & context, const Position & position, int captain)
{
	const Captain & hero = position.captains[captain];
	const Way * way = context.atlas.way(hero.at, hero.to);
	if(!way)
		return;
	const std::optional<Tile> edge = context.atlas.edge(*way);
	for(const Stop & stop : context.atlas.stops(*way))
		if(stop.guard != hero.to && !(position.marks[stop.guard] & Fallen) && (!edge || stop.at <= way->edgeAt))
			context.orders->push_back(Leg{captain, stop.guard, hero.learn});
	if(!edge)
		context.orders->push_back(Leg{captain, hero.to, hero.learn});
	else if(way->edgeAt > 0)
		context.orders->push_back(Venture{captain, *edge});
}

void refit(const Context & context, Position & position, int seat, int64_t keep)
{
	for(int kind : context.rulebook.refit(position, seat, keep))
		if(context.orders)
			context.orders->push_back(Refit{seat, kind});
}

Captain evening(const Context & context, const Captain & hero)
{
	Captain end = hero;
	const Way * way = context.atlas.way(hero.at, hero.to);
	if(!way)
		return end;
	if(hero.points >= context.rulebook.cost(hero, *way) - hero.gone)
	{
		end.at = hero.to;
		end.to = NoNode;
		end.gone = 0;
	}
	else
		end.gone += hero.points;
	return end;
}

bool flee(const Context & context, Position & position, int captain)
{
	const Captain & hero = position.captains[captain];
	const Rulebook & rulebook = context.rulebook;
	auto wanted = [&](Node node)
	{
		if(!(position.marks[node] & Known))
			return false;
		const PlaceSpec * place = context.atlas.place(node);
		if(place && place->guard > 0 && !(position.marks[node] & Fallen))
			return false;
		if(const int seat = context.atlas.seatAt(node); seat >= 0 && rulebook.holds(position, seat))
			return true;
		Captain there = hero;
		there.at = node;
		there.to = NoNode;
		there.aim = NoNode;
		there.gone = 0;
		return !rulebook.exposed(position, there);
	};
	const Node refuge = context.atlas.nearest(hero.at, wanted);
	if(refuge == NoNode || context.atlas.far(hero.at, refuge) > hero.points)
		for(int seat = 0; seat < static_cast<int>(position.seats.size()); ++seat)
			if(portal(context, position, captain, seat))
				return true;
	return refuge != NoNode && rulebook.go(position, captain, refuge, false);
}

void shop(const Context & context, Position & position, int captain)
{
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.gone > 0 || hero.to != NoNode || hero.at == NoNode)
		return;
	const Tile tile = context.atlas.node(hero.at).tile;
	for(const int index : context.atlas.merchants())
	{
		const PlaceSpec & place = context.atlas.start().places[index];
		if(place.tile != tile)
			continue;
		const Node node = context.atlas.placeNode(index);
		for(;;)
		{
			const int best = bestOffer(context, position, captain, node);
			if(best < 0 || !context.rulebook.shop(position, captain, index, best))
				return;
			if(context.orders)
				context.orders->push_back(Shop{captain, index, place.offers[best].key});
		}
	}
}

void studyHero(const Context & context, Position & position, int captain);
void forge(const Context & context, Position & position);

void act(const Context & context, Position & position)
{
	int count = static_cast<int>(position.captains.size());
	std::vector<int> orders(count, 0);
	std::vector<uint8_t> done(count, 0);
	std::vector<uint8_t> fled(count, 0);
	std::vector<uint8_t> met(count, 0);
	bool moved = true;
	while(moved)
	{
		moved = false;
		count = static_cast<int>(position.captains.size());
		orders.resize(count, 0);
		done.resize(count, 0);
		fled.resize(count, 0);
		auto settle = [&](int i)
		{
			Captain & hero = position.captains[i];
			if(!fled[i] && hero.to == NoNode && context.rulebook.exposed(position, hero))
			{
				fled[i] = 1;
				if(flee(context, position, i))
				{
					moved = true;
					return;
				}
			}
			done[i] = 1;
		};
		for(int i = 0; i < count; ++i)
		{
			Captain & hero = position.captains[i];
			if(done[i] || !hero.alive || hero.points <= 0)
				continue;
			if(hero.to == NoNode)
			{
				if(fled[i] || orders[i] >= OrdersPerDay)
				{
					if(fled[i])
						done[i] = 1;
					else
						settle(i);
					continue;
				}
				++orders[i];
				if(orderFromQuest(context, position, i))
				{
					moved = true;
					continue;
				}
				if(hero.to == NoNode && !met[i])
				{
					met[i] = 1;
					if(meet(context, position, i))
					{
						moved = true;
						continue;
					}
				}
				if((hero.to == NoNode && courier(context, position, i)) || (hero.to == NoNode && !orderFromPlan(context, position, i) && orderFromDefault(context, position, i)))
				{
					moved = true;
					continue;
				}
				if(hero.to == NoNode)
				{
					settle(i);
					continue;
				}
			}
			if(hero.gone == 0 && !dares(context, position, i))
			{
				halt(hero);
				continue;
			}
			if(!fled[i])
			{
				const Way * leg = context.atlas.way(hero.at, hero.to);
				const int remaining = leg ? context.rulebook.cost(hero, *leg) - hero.gone : 0;
				if((hero.gone == 0 || hero.points < remaining) && context.rulebook.exposed(position, evening(context, hero)))
				{
					if(!context.rulebook.exposed(position, hero))
					{
						halt(hero);
						done[i] = 1;
						continue;
					}
					fled[i] = 1;
					halt(hero);
					if(!flee(context, position, i) || !dares(context, position, i))
					{
						halt(hero);
						done[i] = 1;
						continue;
					}
				}
			}
			floatAhead(context, position, i);
			flyAhead(context, position, i);
			if(context.orders && hero.gone == 0 && hero.carries)
				context.orders->push_back(Carry{i, hero.with});
			else if(context.orders && hero.gone == 0)
				route(context, position, i);
			const bool carrying = hero.carries;
			if(!context.rulebook.march(position, i))
			{
				if(hero.to == NoNode)
					settle(i);
				else
					done[i] = 1;
				continue;
			}
			moved = true;
			if(carrying && hero.to == NoNode && hero.alive)
				carried(context, position, i);
			shop(context, position, i);
			if(const int seat = context.rulebook.seatUnder(position, i); seat >= 0)
			{
				if(i == general(position) || position.captains[i].army.total() >= 1000)
					studyHero(context, position, i);
				if(i == general(position))
					forge(context, position);
				refit(context, position, seat, kept(context, seat));
			}
		}
	}
}

void trade(const Context & context, Position & position)
{
	const Resources sold = context.rulebook.sell(position, context.plan.builds, context.plan.habits.horizon);
	if(context.orders)
		for(int i = 0; i < ResCount; ++i)
			if(sold.amount[i] > 0)
				context.orders->push_back(Sell{static_cast<Res>(i), sold.amount[i]});
	const int seats = static_cast<int>(position.seats.size());
	for(int s = 0; s < seats; ++s)
	{
		const int index = aim(context, position, s);
		if(index < 0)
			continue;
		const Resources & cost = context.atlas.start().towns[s].buildings[index].cost;
		const Resources lack = unearned(position, cost);
		const int64_t gold = outlay(context, lack);
		if(gold > 0 && position.purse[Res::Gold] >= std::max(cost[Res::Gold], context.plan.habits.reserve) + gold)
			stock(context, position, lack);
	}
}

std::vector<int64_t> toil(const Context & context, Position & position)
{
	const int seats = static_cast<int>(position.seats.size());
	std::vector<int64_t> keep(seats, context.plan.habits.reserve);
	trade(context, position);
	for(int s = 0; s < seats; ++s)
		if(context.rulebook.holds(position, s))
			keep[s] = std::max(keep[s], works(context, position, s));
	return keep;
}

void provision(const Context & context, Position & position, int seat, int64_t keep)
{
	if(!context.rulebook.holds(position, seat))
		return;
	const TownSpec & town = context.atlas.start().towns[seat];
	const Seat & state = position.seats[seat];
	for(size_t level = 0; level < state.waiting.size(); ++level)
	{
		const int dwelling = context.rulebook.dwellingOf(position, seat, static_cast<int>(level));
		if(dwelling < 0)
			continue;
		const Resources & unit = town.buildings[dwelling].unitCost;
		for(int count = state.waiting[level]; count > 0; --count)
		{
			Resources cost;
			for(int i = 0; i < ResCount; ++i)
				cost.amount[i] = unit.amount[i] * count;
			if(stranded(context, position, cost))
				continue;
			const Resources lack = unearned(position, cost);
			const int64_t gold = outlay(context, lack);
			if(position.purse[Res::Gold] - keep < cost[Res::Gold] + gold)
				continue;
			stock(context, position, lack);
			break;
		}
	}
}

void enlist(const Context & context, Position & position)
{
	const int seats = static_cast<int>(position.seats.size());
	for(int s = 0; s < seats; ++s)
		provision(context, position, s, kept(context, s));
	for(int s = 0; s < seats; ++s)
		levy(context, position, s, kept(context, s));
	for(int s = 0; s < seats; ++s)
		refit(context, position, s, kept(context, s));
}

std::vector<int64_t> saving(const Context & context, const Position & position)
{
	const int seats = static_cast<int>(position.seats.size());
	std::vector<int64_t> keep(seats, context.plan.habits.reserve);
	for(int s = 0; s < seats; ++s)
	{
		if(!context.rulebook.holds(position, s))
			continue;
		for(int index : targets(context, position, s, 2))
		{
			const BuildingSpec & spec = context.atlas.start().towns[s].buildings[index];
			if(spec.daily[Res::Gold] <= 0)
				continue;
			Resources lacking;
			for(int i = 0; i < ResCount; ++i)
				if(i != static_cast<int>(Res::Gold))
					lacking.amount[i] = std::max<int64_t>(0, spec.cost.amount[i] - position.purse.amount[i]);
			const int64_t need = spec.cost[Res::Gold] + outlay(context, lacking);
			if(position.purse[Res::Gold] + position.income[Res::Gold] >= need)
				keep[s] = std::max(keep[s], awaited(position, spec.cost));
			break;
		}
	}
	return keep;
}

void studyHero(const Context & context, Position & position, int captain)
{
	if(captain < 0 || !context.plan.habits.book)
		return;
	const Captain & hero = position.captains[captain];
	if(!hero.alive || hero.book)
		return;
	const int seat = context.rulebook.seatUnder(position, captain);
	if(seat < 0 || !context.rulebook.teaches(position, captain))
		return;
	if(position.purse[Res::Gold] - kept(context, seat) < context.atlas.start().rules.bookCost)
		return;
	if(context.rulebook.bindBook(position, captain) && context.orders)
		context.orders->push_back(Study{captain, seat});
}

void study(const Context & context, Position & position)
{
	const int lead = general(position);
	if(lead >= 0)
		studyHero(context, position, lead);
	for(int i = 0; i < static_cast<int>(position.captains.size()); ++i)
		if(i != lead && position.captains[i].army.total() >= 1000)
			studyHero(context, position, i);
}

void forge(const Context & context, Position & position)
{
	const int lead = general(position);
	if(lead < 0 || !context.plan.habits.forge)
		return;
	const int seat = context.rulebook.seatUnder(position, lead);
	if(seat < 0)
		return;
	const std::vector<Machine> & machines = context.atlas.start().towns[seat].machines;
	for(;;)
	{
		int best = -1;
		for(int i = 0; i < static_cast<int>(machines.size()); ++i)
		{
			const Captain & hero = position.captains[lead];
			if(std::find(hero.machines.begin(), hero.machines.end(), machines[i].key) != hero.machines.end())
				continue;
			if(position.purse[Res::Gold] - kept(context, seat) < machines[i].cost)
				continue;
			if(best < 0 || machines[i].strength > machines[best].strength)
				best = i;
		}
		if(best < 0 || !context.rulebook.forge(position, lead, seat, best))
			return;
		if(context.orders)
			context.orders->push_back(Forge{lead, seat, machines[best].key});
	}
}

void day(Context & context, Position & position)
{
	const Habits & habits = context.plan.habits;
	const Rules & rules = context.atlas.start().rules;
	const int seats = static_cast<int>(position.seats.size());
	for(const Hiring & hire : context.plan.hires)
		if(hire.day == position.day && hire.seat >= 0 && hire.seat < seats && context.rulebook.hire(position, hire.seat) && context.orders)
			context.orders->push_back(Call{hire.seat});
	if(habits.buyAll)
		for(int s = 0; s < seats; ++s)
			levy(context, position, s, 0);
	if(habits.troopsFirst)
	{
		context.keep = saving(context, position);
		enlist(context, position);
	}
	std::vector<int64_t> keep = toil(context, position);
	for(int s = 0; s < seats; ++s)
		if(living(position) < habits.heroes && hiresLeft(position, habits) && position.purse[Res::Gold] - habits.reserve >= rules.hireCost[Res::Gold] && context.rulebook.hire(position, s))
		{
			if(context.orders)
				context.orders->push_back(Call{s});
			break;
		}
	context.keep = std::move(keep);
	study(context, position);
	forge(context, position);
	for(int i = 0; i < static_cast<int>(position.captains.size()); ++i)
		shop(context, position, i);
	enlist(context, position);
	context.rulebook.rally(position);
	act(context, position);
}

}

bool hiresLeft(const Position & position, const Habits & habits)
{
	return position.hired < habits.heroes + (position.day - position.began) / 7;
}

DayRow dayRow(const Position & position)
{
	DayRow row;
	row.day = position.day;
	row.army = static_cast<int64_t>(ArmyWorth().of(position));
	row.lead = static_cast<int64_t>(LeadWorth().of(position));
	for(const Seat & seat : position.seats)
		row.garrison += seat.garrison.total();
	row.income = position.income[Res::Gold];
	row.gold = position.purse[Res::Gold];
	row.heroes = living(position);
	for(const Captain & hero : position.captains)
		if(hero.alive)
		{
			row.level = std::max(row.level, hero.level);
			row.host += hero.army.total();
		}
	for(uint8_t marks : position.marks)
	{
		row.taken += (marks & Taken) ? 1 : 0;
		row.known += (marks & Known) ? 1 : 0;
	}
	row.won = position.won;
	row.lost = position.lost;
	row.tally = position.tally;
	return row;
}

Position play(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, std::vector<DayRow> * log)
{
	return play(rulebook, std::move(position), plan, lastDay, log ? Evening([log](const Position & evening) { log->push_back(dayRow(evening)); }) : Evening());
}

Position play(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, const Evening & evening)
{
	Context context{rulebook, rulebook.atlas(), plan, lastDay, nullptr, {}};
	position.lead = plan.lead;
	position.shares = plan.shares;
	position.hold = plan.hold;

	while(position.day <= lastDay)
	{
		day(context, position);
		if(evening)
			evening(position);
		if(position.day >= lastDay)
			break;
		rulebook.dawn(position);
	}
	return position;
}

std::vector<DayRow> ahead(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, const std::vector<int> & days)
{
	std::vector<DayRow> rows;
	if(days.empty())
		return rows;
	const int first = position.day;
	const int last = std::max(lastDay, first + *std::max_element(days.begin(), days.end()) - 1);
	play(rulebook, std::move(position), plan, last, Evening([&](const Position & evening)
	{
		for(int k : days)
			if(evening.day == first + k - 1)
			{
				Position morning = evening;
				rulebook.dawn(morning);
				rows.push_back(dayRow(morning));
			}
	}));
	return rows;
}

namespace
{

void playOut(const Rulebook & rulebook, Position & position, const Plan & plan, int lastDay, int span, const std::function<void(const Position &, const std::vector<Order> &)> & evening)
{
	std::vector<Order> orders;
	const int end = position.day + span - 1;
	Context context{rulebook, rulebook.atlas(), plan, std::max(lastDay, end), &orders, {}};
	position.lead = plan.lead;
	position.shares = plan.shares;
	position.hold = plan.hold;
	while(position.day <= end)
	{
		orders.clear();
		day(context, position);
		evening(position, orders);
		if(position.day >= end)
			break;
		rulebook.dawn(position);
	}
}

}

Plan itinerary(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, int span)
{
	Plan carried = plan;
	carried.targets.assign(std::max(plan.targets.size(), position.captains.size()), {});
	std::vector<uint8_t> marks = position.marks;
	std::vector<Leg> legs;
	std::set<std::pair<int, Node>> reached;
	playOut(rulebook, position, plan, lastDay, span, [&](const Position & evening, const std::vector<Order> & orders)
	{
		for(const Order & order : orders)
			if(const auto * leg = std::get_if<Leg>(&order); leg && leg->captain >= 0 && leg->to != NoNode && static_cast<size_t>(leg->captain) < carried.targets.size())
				legs.push_back(*leg);
		for(size_t node = 0; node < marks.size() && node < evening.marks.size(); ++node)
		{
			if(!(evening.marks[node] & ~marks[node] & (Fallen | Ours | Taken)))
				continue;
			int taker = -1;
			for(const Order & order : orders)
				if(const auto * leg = std::get_if<Leg>(&order); leg && leg->to == static_cast<Node>(node))
					taker = leg->captain;
			for(size_t c = 0; c < evening.captains.size() && taker < 0; ++c)
				if(evening.captains[c].at == static_cast<Node>(node))
					taker = static_cast<int>(c);
			if(taker >= 0)
				reached.emplace(taker, static_cast<Node>(node));
		}
		marks = evening.marks;
	});
	for(const Leg & leg : legs)
	{
		if(!reached.contains({leg.captain, leg.to}))
			continue;
		std::vector<Target> & route = carried.targets[leg.captain];
		if(std::none_of(route.begin(), route.end(), [&](const Target & kept) { return kept.node == leg.to; }))
			route.push_back(Target{leg.to, leg.learn});
	}
	for(size_t captain = 0; captain < plan.targets.size(); ++captain)
		for(const Target & target : plan.targets[captain])
		{
			std::vector<Target> & route = carried.targets[captain];
			if(std::none_of(route.begin(), route.end(), [&](const Target & kept) { return kept.node == target.node; }))
				route.push_back(target);
		}
	while(!carried.targets.empty() && carried.targets.back().empty())
		carried.targets.pop_back();
	return carried;
}

void keepOpen(Plan & plan, const Position & position, const Atlas & atlas)
{
	for(size_t captain = 0; captain < plan.targets.size() && captain < position.captains.size(); ++captain)
	{
		const Node at = position.captains[captain].at;
		std::erase_if(plan.targets[captain], [&](const Target & target)
		{
			if(target.node < 0 || target.node >= atlas.size())
				return true;
			if(atlas.node(target.node).kind == NodeKind::Place && (position.marks[target.node] & Ours))
				return true;
			return atlas.far(at, target.node) < 0;
		});
	}
}

std::vector<Promise> promises(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, int span)
{
	std::vector<Promise> out;
	const Start & start = rulebook.atlas().start();
	std::vector<uint8_t> marks = position.marks;
	std::vector<Seat> seats = position.seats;
	int64_t troops = position.tally.troopGold;
	const auto heroOf = [&](int captain) { return captain < 0 ? -1 : (static_cast<size_t>(captain) < start.heroes.size() ? start.heroes[captain].id : -10 - captain); };
	playOut(rulebook, position, plan, lastDay, span, [&](const Position &, const std::vector<Order> & orders)
	{
		for(size_t i = 0; i < position.marks.size() && i < start.places.size(); ++i)
		{
			const uint8_t fresh = static_cast<uint8_t>(position.marks[i] & ~marks[i]);
			if(!(fresh & (Fallen | Ours | Taken)))
				continue;
			int captain = -1;
			for(const Order & order : orders)
				if(const auto * leg = std::get_if<Leg>(&order); leg && leg->to == static_cast<Node>(i))
					captain = leg->captain;
			for(size_t c = 0; c < position.captains.size() && captain < 0; ++c)
				if(position.captains[c].at == static_cast<Node>(i))
					captain = static_cast<int>(c);
			const Pledge kind = (fresh & Fallen) ? Pledge::Fell : ((fresh & Ours) ? Pledge::Owned : Pledge::Taken);
			out.push_back(Promise{position.day, kind, start.places[i].id, heroOf(captain), 0});
		}
		marks = position.marks;
		for(size_t s = 0; s < position.seats.size() && s < seats.size() && s < start.towns.size(); ++s)
			for(size_t b = 0; b < position.seats[s].built.size() && b < seats[s].built.size() && b < start.towns[s].buildings.size(); ++b)
				if(position.seats[s].built[b] && !seats[s].built[b])
					out.push_back(Promise{position.day, Pledge::Built, start.towns[s].buildings[b].id, start.towns[s].id, 0});
		seats = position.seats;
		if(position.tally.troopGold > troops)
			out.push_back(Promise{position.day, Pledge::Levy, -1, -1, position.tally.troopGold - troops});
		troops = position.tally.troopGold;
	});
	return out;
}

Position seatsAlone(const Rulebook & rulebook, Position position, int days, bool fetching)
{
	const Plan plan;
	Context context{rulebook, rulebook.atlas(), plan, position.day + days, nullptr, {}};
	for(int i = 0; i < days; ++i)
	{
		rulebook.dawn(position);
		context.keep = toil(context, position);
		enlist(context, position);
		if(fetching)
			rulebook.fetch(position);
	}
	return position;
}

double bestPace(const Rulebook & rulebook, const Position & position, int captain, const Plan & plan)
{
	const Context context{rulebook, rulebook.atlas(), plan, 0, nullptr, {}};
	return bestWay(context, position, captain).score;
}

Position oneDay(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay)
{
	Context context{rulebook, rulebook.atlas(), plan, lastDay, nullptr, {}};
	position.lead = plan.lead;
	position.shares = plan.shares;
	position.hold = plan.hold;
	day(context, position);
	return position;
}

std::vector<Order> today(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay)
{
	std::vector<Order> orders;
	Context context{rulebook, rulebook.atlas(), plan, lastDay, &orders, {}};
	position.lead = plan.lead;
	position.shares = plan.shares;
	position.hold = plan.hold;
	day(context, position);
	return orders;
}

}
