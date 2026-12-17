#include "vanguard/sim/hazard.h"

#include "vanguard/sim/pairs.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace vanguard::sim
{

namespace
{

constexpr int FarthestRival = 60;
constexpr int FreshDays = 7;
constexpr int GuardRange = 5;

int chebyshev(Tile one, Tile other)
{
	return std::max(std::abs(one.x - other.x), std::abs(one.y - other.y));
}

double sigmoid(double x)
{
	return 1.0 / (1.0 + std::exp(-x));
}

}

Hazard parseHazard(std::string_view text)
{
	const std::string noun = "hazard";
	Hazard out;
	eachPair(noun, text, [&](const std::string & key, const std::string & value)
	{
		if(key == "bias")
			out.bias = realOf(noun, key, value);
		else if(key == "distance")
			out.distance = realOf(noun, key, value);
		else if(key == "odds")
			out.odds = realOf(noun, key, value);
		else if(key == "age")
			out.age = realOf(noun, key, value);
		else if(key == "alone")
			out.alone = realOf(noun, key, value);
		else if(key != "days")
			throw std::invalid_argument("hazard has no key " + key);
	});
	return out;
}

std::string hazardText(const Hazard & hazard)
{
	std::ostringstream out;
	out.precision(17);
	out << "bias=" << hazard.bias << " distance=" << hazard.distance << " odds=" << hazard.odds << " age=" << hazard.age << " alone=" << hazard.alone;
	return out.str();
}

Exposure exposure(const Atlas & atlas, const Position & position, Tile at, int64_t garrison)
{
	Exposure out;
	out.garrison = garrison;
	for(Node rival : atlas.rivals())
	{
		const PlaceSpec * place = atlas.place(rival);
		const Tile tile = atlas.node(rival).tile;
		if(!place || place->kind != "rival" || (position.marks[rival] & Fallen) || place->age > FreshDays || tile.z != at.z)
			continue;
		const int distance = chebyshev(tile, at);
		if(out.alone || distance < out.distance)
		{
			out.alone = false;
			out.rival = rival;
			out.distance = distance;
			out.strength = place->guard;
			out.age = place->age;
		}
	}
	for(const Captain & hero : position.captains)
	{
		if(!hero.alive || hero.at == NoNode)
			continue;
		const Tile tile = atlas.node(hero.at).tile;
		if(tile.z == at.z && chebyshev(tile, at) <= GuardRange)
			out.guard = std::max(out.guard, static_cast<int64_t>(hero.force()));
	}
	return out;
}

double lossChance(const Hazard & hazard, const Exposure & exposure)
{
	if(exposure.alone)
		return sigmoid(hazard.bias + hazard.distance * std::log(static_cast<double>(FarthestRival)) + hazard.alone);
	const double distance = std::clamp(exposure.distance, 1, FarthestRival);
	const double odds = static_cast<double>(exposure.strength) / (static_cast<double>(exposure.guard + exposure.garrison) + 1.0);
	return sigmoid(hazard.bias + hazard.distance * std::log(distance) + hazard.odds * std::log(odds) + hazard.age * exposure.age);
}

}
