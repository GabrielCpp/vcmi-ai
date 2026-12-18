#include "vanguard/sim/worth.h"

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/campaign.h"
#include "vanguard/sim/rulebook.h"

#include <algorithm>
#include <numeric>

namespace vanguard::sim
{

double ArmyWorth::of(const Rulebook &, const Position & position) const
{
	return of(position);
}

double ArmyWorth::of(const Position & position) const
{
	double total = 0.0;
	for(const Captain & hero : position.captains)
		if(hero.alive)
			total += static_cast<double>(hero.army.total());
	for(const Seat & seat : position.seats)
		total += static_cast<double>(seat.garrison.total());
	return total;
}

double LeadWorth::of(const Rulebook &, const Position & position) const
{
	return of(position);
}

double LeadWorth::of(const Position & position) const
{
	double best = 0.0;
	for(const Captain & hero : position.captains)
		if(hero.alive)
			best = std::max(best, hero.force());
	return best;
}

ProspectWorth::ProspectWorth(int days)
	: days(days)
{
}

double ProspectWorth::of(const Rulebook &, const Position & position) const
{
	return of(position);
}

double ProspectWorth::of(const Position & position) const
{
	return LeadWorth().of(position) + static_cast<double>(position.income[Res::Gold] * days) / Habits{}.armyGold;
}

MusterWorth::MusterWorth(int days)
	: days(days)
{
}

double MusterWorth::of(const Rulebook & rulebook, const Position & position) const
{
	return of(position) - fallen(rulebook, position);
}

double MusterWorth::of(const Position & position) const
{
	return static_cast<double>(position.income[Res::Gold] * days) / Habits{}.armyGold + mustered(position);
}

double MusterWorth::mustered(const Position & position, double home)
{
	double total = 0.0;
	for(const Captain & hero : position.captains)
		if(hero.alive)
			total += hero.force();
	for(const Seat & seat : position.seats)
		total += home * static_cast<double>(seat.garrison.total());
	return total;
}

double MusterWorth::fallen(const Rulebook & rulebook, const Position & position)
{
	const auto lost = std::count_if(position.captains.begin(), position.captains.end(), [](const Captain & hero) { return !hero.alive; });
	return static_cast<double>(lost * rulebook.atlas().start().rules.hireCost[Res::Gold]) / Habits{}.armyGold;
}

OutputWorth::OutputWorth(int days)
	: days(days)
{
}

double OutputWorth::of(const Rulebook & rulebook, const Position & position) const
{
	return MusterWorth::mustered(seatsAlone(rulebook, position, days)) - MusterWorth::fallen(rulebook, position);
}

namespace
{

double leadMight(const Position & position)
{
	int best = general(position);
	if(best < 0)
		for(int i = 0; i < static_cast<int>(position.captains.size()); ++i)
			if(position.captains[i].alive && (best < 0 || position.captains[i].force() > position.captains[best].force()))
				best = i;
	return best < 0 ? 1.0 : position.captains[best].might;
}

}

PotentialWorth::PotentialWorth(int days, int weeks, double home, bool fetching)
	: days(days)
	, weeks(weeks)
	, home(home)
	, fetching(fetching)
{
}

double PotentialWorth::of(const Rulebook & rulebook, const Position & position) const
{
	const Position settled = seatsAlone(rulebook, position, days, fetching);
	const Position week = seatsAlone(rulebook, settled, 7, fetching);
	const double rate = std::max(0.0, ArmyWorth{}.of(week) - ArmyWorth{}.of(settled));
	const double funded = 7.0 * static_cast<double>(week.income[Res::Gold]) / Habits{}.armyGold;
	const double surplus = std::max(0.0, funded - rate);
	const double kept = static_cast<double>(std::max<int64_t>(0, week.purse[Res::Gold])) / Habits{}.armyGold;
	return MusterWorth::mustered(week, home) + (rate + SurplusShare * surplus) * weeks * leadMight(week) + SurplusShare * kept - MusterWorth::fallen(rulebook, position);
}

WarWorth::WarWorth(int days, int weeks, double home, bool fetching)
	: days(days)
	, weeks(weeks)
	, home(home)
	, fetching(fetching)
{
}

double WarWorth::of(const Rulebook & rulebook, const Position & position) const
{
	constexpr double LeadFocus = 0.75;
	constexpr double SecondaryShare = 0.70;
	constexpr double RivalKillWeight = 1.25;
	constexpr double EnemyTownBonus = 30000.0;

	const Position settled = seatsAlone(rulebook, position, days, fetching);
	const Position week = seatsAlone(rulebook, settled, 7, fetching);
	const double rate = std::max(0.0, ArmyWorth{}.of(week) - ArmyWorth{}.of(settled));
	const double funded = 7.0 * static_cast<double>(week.income[Res::Gold]) / Habits{}.armyGold;
	const double surplus = std::max(0.0, funded - rate);
	const double kept = static_cast<double>(std::max<int64_t>(0, week.purse[Res::Gold])) / Habits{}.armyGold;

	double field = 0.0;
	double bestHero = 0.0;
	const int chief = general(position);
	for(int i = 0; i < static_cast<int>(position.captains.size()); ++i)
	{
		const Captain & hero = position.captains[i];
		if(!hero.alive)
			continue;
		const double f = hero.battleForce();
		field += (chief < 0 || i == chief ? 1.0 : SecondaryShare) * f;
		bestHero = std::max(bestHero, f);
	}
	double garrisons = 0.0;
	const Atlas & atlas = rulebook.atlas();
	for(size_t s = 0; s < position.seats.size(); ++s)
	{
		const int64_t troops = position.seats[s].garrison.total();
		if(troops <= 0)
			continue;
		bool threatened = false;
		const Node seatNode = atlas.seatNode(static_cast<int>(s));
		for(Node rival : atlas.rivals())
		{
			if(!(position.marks[rival] & Fallen))
			{
				const int eta = rulebook.threat(position, rival, seatNode);
				if(eta >= 0 && eta <= 2)
				{
					threatened = true;
					break;
				}
			}
		}
		garrisons += (threatened ? 1.0 : home) * static_cast<double>(troops);
	}
	double dwellGrowth = 0.0;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const PlaceSpec * place = atlas.place(node);
		if(!place || place->kind != "dwelling" || !(position.marks[node] & Ours))
			continue;
		for(const Units & unit : place->gift.units)
			dwellGrowth += 0.5 * static_cast<double>(weeks) * static_cast<double>(unit.growth) * static_cast<double>(unit.unitStrength);
	}
	const double aloneGrowth = std::max(0.0, ArmyWorth{}.of(week) - ArmyWorth{}.of(position));
	const double warSwing = RivalKillWeight * static_cast<double>(position.tally.rivalsSlain)
		+ EnemyTownBonus * static_cast<double>(position.tally.enemyTownsTaken);
	return field + LeadFocus * bestHero + garrisons + aloneGrowth + dwellGrowth
		+ (rate + SurplusShare * surplus) * weeks * leadMight(week)
		+ SurplusShare * kept + warSwing - MusterWorth::fallen(rulebook, position);
}

TailWorth::TailWorth(std::shared_ptr<const Worth> inner, double stretch, int span)
	: inner(std::move(inner))
	, stretch(stretch)
	, span(span)
{
}

double TailWorth::of(const Rulebook & rulebook, const Position & position) const
{
	double tail = 0.0;
	const double whole = ArmyWorth{}.of(position);
	const int chief = general(position);
	for(int i = 0; i < static_cast<int>(position.captains.size()); ++i)
	{
		const Captain & hero = position.captains[i];
		if(hero.alive)
			tail += (i == chief ? whole : static_cast<double>(hero.army.total())) * (hero.might - hero.born) + hero.extra;
	}
	return inner->of(rulebook, position) + stretch * (tail + static_cast<double>(position.income[Res::Gold] * span) / Habits{}.armyGold);
}

int revealed(const Atlas & atlas, const Position & position)
{
	const int gap = std::max(1, atlas.options().lookoutGap);
	int total = 0;
	for(Node node = 0; node < atlas.size(); ++node)
	{
		const NodeInfo & info = atlas.node(node);
		if(info.kind == NodeKind::Lookout && (position.marks[node] & Taken))
			total += std::min(info.unseen, gap * gap);
	}
	return total;
}

RevealWorth::RevealWorth(std::shared_ptr<const Worth> inner, double price)
	: inner(std::move(inner))
	, price(price)
{
}

double RevealWorth::of(const Rulebook & rulebook, const Position & position) const
{
	return inner->of(rulebook, position) + price * revealed(rulebook.atlas(), position) / Habits{}.armyGold;
}

double LastEvening::of(const std::vector<double> & evenings) const
{
	return evenings.empty() ? 0.0 : evenings.back();
}

double EveryEvening::of(const std::vector<double> & evenings) const
{
	return evenings.empty() ? 0.0 : std::accumulate(evenings.begin(), evenings.end(), 0.0) / static_cast<double>(evenings.size());
}

}
