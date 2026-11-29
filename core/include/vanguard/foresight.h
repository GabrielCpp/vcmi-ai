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
};

class Foresight
{
public:
	Foresight(Kingdom policy, std::unique_ptr<Forecast> fights, Yield yield, int days);

	double worth(const View & now, ObjectId hero, const Boon & boon);
	size_t choose(const View & now, ObjectId hero, const std::vector<Boon> & offers);

private:
	Kingdom policy;
	std::unique_ptr<Forecast> fights;
	Yield yield;
	int days;
};

Foresight makeForesight();

}
