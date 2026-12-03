#pragma once

#include "vanguard/sim/position.h"

#include <vector>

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

class ProspectWorth : public Worth
{
public:
	explicit ProspectWorth(int days);
	double of(const Position & position) const override;

private:
	int days;
};

class MusterWorth : public Worth
{
public:
	explicit MusterWorth(int days);
	double of(const Position & position) const override;

private:
	int days;
};

class Reckoning
{
public:
	virtual ~Reckoning() = default;
	virtual double of(const std::vector<double> & evenings) const = 0;
};

class LastEvening : public Reckoning
{
public:
	double of(const std::vector<double> & evenings) const override;
};

class EveryEvening : public Reckoning
{
public:
	double of(const std::vector<double> & evenings) const override;
};

}
