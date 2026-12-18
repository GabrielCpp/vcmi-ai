#pragma once

#include "vanguard/sim/position.h"

#include <memory>
#include <vector>

namespace vanguard::sim
{

class Atlas;
class Rulebook;

class Worth
{
public:
	virtual ~Worth() = default;
	virtual double of(const Rulebook & rulebook, const Position & position) const = 0;
};

class ArmyWorth : public Worth
{
public:
	double of(const Rulebook & rulebook, const Position & position) const override;
	double of(const Position & position) const;
};

class LeadWorth : public Worth
{
public:
	double of(const Rulebook & rulebook, const Position & position) const override;
	double of(const Position & position) const;
};

class ProspectWorth : public Worth
{
public:
	explicit ProspectWorth(int days);
	double of(const Rulebook & rulebook, const Position & position) const override;
	double of(const Position & position) const;

private:
	int days;
};

class MusterWorth : public Worth
{
public:
	explicit MusterWorth(int days);
	double of(const Rulebook & rulebook, const Position & position) const override;
	double of(const Position & position) const;
	static double mustered(const Position & position, double home = 1.0);
	static double fallen(const Rulebook & rulebook, const Position & position);

private:
	int days;
};

class OutputWorth : public Worth
{
public:
	explicit OutputWorth(int days);
	double of(const Rulebook & rulebook, const Position & position) const override;

private:
	int days;
};

inline constexpr int PotentialWeeks = 10;
inline constexpr int WarWeeks = 10;
inline constexpr double WarHome = 0.35;
inline constexpr double SurplusShare = 0.5;

class PotentialWorth : public Worth
{
public:
	PotentialWorth(int days, int weeks, double home = 1.0, bool fetching = false);
	double of(const Rulebook & rulebook, const Position & position) const override;

private:
	int days;
	int weeks;
	double home;
	bool fetching;
};

class WarWorth : public Worth
{
public:
	WarWorth(int days, int weeks = WarWeeks, double home = WarHome, bool fetching = true);
	double of(const Rulebook & rulebook, const Position & position) const override;

private:
	int days;
	int weeks;
	double home;
	bool fetching;
};

class TailWorth : public Worth
{
public:
	TailWorth(std::shared_ptr<const Worth> inner, double stretch, int span);
	double of(const Rulebook & rulebook, const Position & position) const override;

private:
	std::shared_ptr<const Worth> inner;
	double stretch;
	int span;
};

int revealed(const Atlas & atlas, const Position & position);

class RevealWorth : public Worth
{
public:
	RevealWorth(std::shared_ptr<const Worth> inner, double price);
	double of(const Rulebook & rulebook, const Position & position) const override;

private:
	std::shared_ptr<const Worth> inner;
	double price;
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
