#pragma once

#include "vanguard/sim/start.h"

#include <limits>
#include <vector>

namespace vanguard::sim
{

class Beyond
{
public:
	virtual ~Beyond() = default;
	virtual std::vector<Start> lands(const Start & seen, int count) const = 0;
};

class Bare : public Beyond
{
public:
	std::vector<Start> lands(const Start & seen, int count) const override;
};

class Likeness : public Beyond
{
public:
	static constexpr int WholeFog = std::numeric_limits<int>::max();

	explicit Likeness(int reach = WholeFog, double winding = 1.0);

	std::vector<Start> lands(const Start & seen, int count) const override;

private:
	int reach;
	double winding;
};

}
