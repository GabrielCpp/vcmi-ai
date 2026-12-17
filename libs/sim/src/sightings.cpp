#include "vanguard/sim/sightings.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace vanguard::sim
{

namespace
{

constexpr int PhantomBase = 1 << 30;

bool rival(const PlaceSpec & place)
{
	return place.reach > 0 && place.guard > 0;
}

int64_t presumed(const Rivalry & rivalry, int day)
{
	return std::llround(static_cast<double>(rivalry.lead) * std::exp(rivalry.rate * (day - 1)));
}

int64_t distance(const Tile & a, const Tile & b)
{
	const int64_t dx = a.x - b.x;
	const int64_t dy = a.y - b.y;
	const int64_t dz = a.z - b.z;
	return dx * dx + dy * dy + dz * dz * 1000000;
}

}

void Sightings::recall(Start & start)
{
	const Rivalry & rivalry = start.rules.rivalry;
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
		if(place.player < 0)
			continue;
		auto strongest = std::find_if(strongest_.begin(), strongest_.end(), [&](const Sighting & s) { return s.rival.player == place.player; });
		if(strongest == strongest_.end())
			strongest_.push_back(Sighting{place, start.day});
		else if(place.guard >= strongest->rival.guard)
			*strongest = Sighting{place, start.day};
	}
	std::erase_if(seen_, [&](const Sighting & s) { return start.day - s.day > rivalry.keep; });
	for(const Sighting & sighting : seen_)
	{
		if(std::find(present.begin(), present.end(), sighting.rival.id) != present.end())
			continue;
		PlaceSpec remembered = sighting.rival;
		remembered.seen = false;
		remembered.age = start.day - sighting.day;
		start.places.push_back(remembered);
	}
	if(rivalry.lead > 0)
		presume(start);
}

void Sightings::presume(Start & start) const
{
	const Rivalry & rivalry = start.rules.rivalry;
	std::set<int> players;
	for(const PlaceSpec & place : start.places)
		if(place.owner == Owner::Other && place.player >= 0)
			players.insert(place.player);
	const int64_t force = presumed(rivalry, start.day);
	std::vector<PlaceSpec> phantoms;
	for(int player : players)
	{
		const bool matched = std::any_of(start.places.begin(), start.places.end(), [&](const PlaceSpec & place)
		{
			return rival(place) && place.player == player && (rivalry.inside || !place.inside) && rivalForce(place, rivalry, place.age) >= force;
		});
		if(matched)
			continue;
		PlaceSpec phantom;
		phantom.id = PhantomBase + player;
		phantom.kind = "rival";
		phantom.owner = Owner::Other;
		phantom.player = player;
		phantom.seen = false;
		phantom.reach = rivalry.pace;
		const auto last = std::find_if(strongest_.begin(), strongest_.end(), [&](const Sighting & s) { return s.rival.player == player; });
		int anchor = start.day;
		if(last != strongest_.end())
		{
			phantom.tile = last->rival.tile;
			phantom.age = start.day - last->day;
			anchor = last->day;
		}
		else
		{
			int64_t nearest = std::numeric_limits<int64_t>::max();
			bool found = false;
			for(const PlaceSpec & town : start.places)
			{
				if(town.kind != "town" || town.owner != Owner::Other || town.player != player)
					continue;
				int64_t gap = std::numeric_limits<int64_t>::max() / 2;
				for(const TownSpec & ours : start.towns)
					if(ours.held)
						gap = std::min(gap, distance(town.tile, ours.tile));
				if(gap < nearest)
				{
					nearest = gap;
					phantom.tile = town.tile;
					found = true;
				}
			}
			if(!found)
				continue;
		}
		phantom.guard = presumed(rivalry, anchor);
		phantoms.push_back(std::move(phantom));
	}
	start.places.insert(start.places.end(), phantoms.begin(), phantoms.end());
}

}
