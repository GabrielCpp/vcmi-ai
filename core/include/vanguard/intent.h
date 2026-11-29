#pragma once

#include "judgement.h"

#include <set>
#include <variant>
#include <vector>

namespace vanguard
{

inline constexpr double GoldPerStrength = 0.5;
inline constexpr double StepDays = 0.05;
inline constexpr double GatherReachDays = 2.0;
inline constexpr int HeroesPerTown = 2;
inline constexpr int HeroesBeyondTowns = 2;

enum class AimKind
{
	Collect,
	Open,
	Gather,
	Explore
};

struct Aim
{
	AimKind kind = AimKind::Collect;
	ObjectId hero = NoObject;
	ObjectId target = NoObject;
	Tile tile;
	double days = 0.0;
	double worth = 0.0;
	double losses = 0.0;

	double rate() const;

	friend bool operator==(const Aim &, const Aim &) = default;
};

struct Ban
{
	ObjectId hero = NoObject;
	ObjectId target = NoObject;
	Tile tile;

	friend auto operator<=>(const Ban &, const Ban &) = default;
};

struct Situation
{
	const View & view;
	const Land & land;
	const std::vector<Prize> & prizes;
	const std::vector<Guard> & guards;
	const std::vector<Town> & towns;
	const std::vector<Hero> & heroes;
	const Resources & liquid;
	const Forecast & forecast;
	const Yield & yield;
	const std::set<Ban> & banned;
};

class AimSource
{
public:
	virtual ~AimSource() = default;
	virtual std::vector<Aim> propose(const Hero & hero, const Situation & situation) const = 0;
};

class CollectSource : public AimSource
{
public:
	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override;
};

class OpenSource : public AimSource
{
public:
	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override;
};

class GatherSource : public AimSource
{
public:
	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override;
};

class ExploreSource : public AimSource
{
public:
	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override;
};

std::vector<Aim> rank(std::vector<Aim> aims);
std::vector<Aim> post(const std::vector<Aim> & ranked);

struct Build
{
	ObjectId town = NoObject;
	int building = 0;

	friend bool operator==(const Build &, const Build &) = default;
};

struct Recruit
{
	ObjectId town = NoObject;
	int level = 0;
	int count = 0;

	friend bool operator==(const Recruit &, const Recruit &) = default;
};

struct Hire
{
	ObjectId town = NoObject;

	friend bool operator==(const Hire &, const Hire &) = default;
};

using Purchase = std::variant<Build, Recruit, Hire>;

struct Enlistment
{
	std::vector<Recruit> recruits;
	int64_t strength = 0;
};

struct Outlay
{
	static std::vector<Purchase> plan(const std::vector<Town> & towns, int heroes, Purse & purse, const Yield & yield);
	static Enlistment enlist(const Town & town, Purse & purse);
};

}
