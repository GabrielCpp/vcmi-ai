#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace vanguard::sim
{

struct PlaceSpec;

struct Rivalry
{
	int keep = 7;
	bool inside = false;
	double rate = 0.0;
	int64_t lead = 0;
	int pace = 0;

	friend bool operator==(const Rivalry &, const Rivalry &) = default;
};

Rivalry parseRivalry(std::string_view text);
std::string rivalryText(const Rivalry & rivalry);
int64_t rivalForce(const PlaceSpec & place, const Rivalry & rivalry, int days);

}
