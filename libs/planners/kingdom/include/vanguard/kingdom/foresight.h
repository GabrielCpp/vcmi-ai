#pragma once

#include "kingdom.h"

#include <memory>
#include <vector>

namespace vanguard
{

struct Boon
{
	double pace = 1.0;
	double might = 1.0;
	int64_t dailyGold = 0;

	friend bool operator==(const Boon &, const Boon &) = default;
};

struct Choice
{
	size_t pick = 0;
	std::vector<double> worth;
};

class Foresight
{
public:
	Foresight(Kingdom policy, std::unique_ptr<Forecast> fights, Yield yield, int days);

	double worth(const View & now, ObjectId hero, const Boon & boon);
	Choice choose(const View & now, ObjectId hero, const std::vector<Boon> & offers);

private:
	Kingdom policy;
	std::unique_ptr<Forecast> fights;
	Yield yield;
	int days;
};

Foresight makeForesight();

}
