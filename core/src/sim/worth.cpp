#include "vanguard/sim/worth.h"

#include <algorithm>

namespace vanguard::sim
{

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

double LeadWorth::of(const Position & position) const
{
	double best = 0.0;
	for(const Captain & hero : position.captains)
		if(hero.alive)
			best = std::max(best, static_cast<double>(hero.army.total()) * hero.might);
	return best;
}

}
