#pragma once

#include "vanguard/sim/position.h"

namespace vanguard::sim
{

class Worth
{
public:
	virtual ~Worth() = default;
	virtual double of(const Position & position) const = 0;
};

class ArmyWorth : public Worth
{
public:
	double of(const Position & position) const override;
};

class LeadWorth : public Worth
{
public:
	double of(const Position & position) const override;
};

}
