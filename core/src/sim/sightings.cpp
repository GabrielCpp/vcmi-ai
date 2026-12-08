#include "vanguard/sim/sightings.h"

#include <algorithm>

namespace vanguard::sim
{

namespace
{

bool rival(const PlaceSpec & place)
{
	return place.reach > 0 && place.guard > 0;
}

}

Sightings::Sightings(int keep) : keep_(keep) {}

void Sightings::recall(Start & start)
{
	std::vector<int> present;
	for(const PlaceSpec & place : start.places)
	{
		if(!rival(place))
			continue;
		present.push_back(place.id);
		auto known = std::find_if(seen_.begin(), seen_.end(), [&](const Sighting & s) { return s.rival.id == place.id; });
		if(known == seen_.end())
			seen_.push_back(Sighting{place, start.day});
		else
			*known = Sighting{place, start.day};
	}
	std::erase_if(seen_, [&](const Sighting & s) { return start.day - s.day > keep_; });
	for(const Sighting & sighting : seen_)
	{
		if(std::find(present.begin(), present.end(), sighting.rival.id) != present.end())
			continue;
		PlaceSpec remembered = sighting.rival;
		remembered.seen = false;
		remembered.age = start.day - sighting.day;
		start.places.push_back(remembered);
	}
}

}
