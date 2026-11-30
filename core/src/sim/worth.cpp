#include "vanguard/sim/worth.h"

namespace vanguard::sim
{

double ArmyWorth::of(const Position & position) const
{
	double total = 0.0;
	for(const Captain & hero : position.captains)
		if(hero.alive)
			total += static_cast<double>(hero.army);
	for(const Seat & seat : position.seats)
		total += static_cast<double>(seat.garrison);
	return total;
}

}
