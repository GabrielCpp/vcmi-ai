#pragma once

#include "vanguard/sim/start.h"

#include <vector>

namespace vanguard::sim
{

class Sightings
{
public:
	void recall(Start & start);

private:
	void presume(Start & start) const;

	struct Sighting
	{
		PlaceSpec rival;
		int day = 0;
	};

	std::vector<Sighting> seen_;
	std::vector<Sighting> strongest_;
};

}
