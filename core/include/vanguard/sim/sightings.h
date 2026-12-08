#pragma once

#include "vanguard/sim/start.h"

#include <vector>

namespace vanguard::sim
{

class Sightings
{
public:
	explicit Sightings(int keep = 7);

	void recall(Start & start);

private:
	struct Sighting
	{
		PlaceSpec rival;
		int day = 0;
	};

	int keep_;
	std::vector<Sighting> seen_;
};

}
