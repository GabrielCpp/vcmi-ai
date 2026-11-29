#pragma once

#include "sight.h"

#include <set>
#include <vector>

namespace vanguard
{

struct Outcome
{
	bool win = false;
	double lossShare = 1.0;
};

class Forecast
{
public:
	virtual ~Forecast() = default;
	virtual Outcome meet(int64_t ours, int64_t theirs) const = 0;
};

class StrengthForecast : public Forecast
{
public:
	explicit StrengthForecast(double margin = 1.5);
	Outcome meet(int64_t ours, int64_t theirs) const override;

private:
	double margin;
};

int64_t goldValue(const Resources & resources);

struct Yield
{
	int horizonDays = 28;
	double unseenPerTile = 25.0;

	double prize(const Prize & prize, double daysAway) const;
	double density(const Land & land, const std::vector<Prize> & prizes) const;
	double behind(const Gate & gate, int fromTerritory, const Land & land, const std::vector<Prize> & prizes, double daysAway, const std::set<int> & reachable) const;
};

struct Purse
{
	Resources free;
	Resources held;

	bool pay(const Resources & cost);
	void hold(const Resources & cost);
};

int64_t muster(const Hero & hero, const Town & town);

}
