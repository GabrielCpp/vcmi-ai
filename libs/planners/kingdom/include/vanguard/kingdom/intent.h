#pragma once

#include "judgement.h"
#include "vanguard/planner.h"

#include <set>
#include <variant>
#include <vector>

namespace vanguard
{

inline constexpr double GoldPerStrength = 0.5;
inline constexpr double GatherReachDays = 2.0;
inline constexpr int HeroesPerTown = 2;
inline constexpr int HeroesBeyondTowns = 2;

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
	const std::vector<Dwelling> & dwellings;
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

class EnlistSource : public AimSource
{
public:
	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override;
};

class ExploreSource : public AimSource
{
public:
	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override;
};

class CarrySource : public AimSource
{
public:
	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override;
};

std::vector<Aim> rank(std::vector<Aim> aims);
std::vector<Aim> post(const std::vector<Aim> & ranked);

struct Muster
{
	std::vector<Purchase> purchases;
	int64_t strength = 0;
};

struct Outlay
{
	static std::vector<Purchase> plan(const std::vector<Town> & towns, int heroes, Purse & purse, const Yield & yield);
	static std::vector<Purchase> hires(const std::vector<Town> & towns, int heroes, Purse & purse, const std::vector<Prize> & prizes = {}, double enemyReach = 1.0);
	static std::vector<Purchase> builds(const std::vector<Town> & towns, Purse & purse, const Yield & yield);
	static Enlistment enlist(const Town & town, Purse & purse);
	static Muster muster(const Town & town, ObjectId hero, Purse & purse);
	static std::vector<Purchase> garrisons(const std::vector<Town> & towns, int heroes, Purse & purse, const std::vector<Prize> & prizes = {});
	static Enlistment enlist(ObjectId place, const std::vector<RecruitOption> & recruits, Purse & purse);
	static std::vector<Sale> sales(const std::vector<Town> & towns, const std::vector<Dwelling> & dwellings, const Resources & stock, const Resources & prices);
};

}
