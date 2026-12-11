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
	Enlist,
	Explore,
	Carry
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

struct Upgrade
{
	ObjectId town = NoObject;
	ObjectId holder = NoObject;
	int slot = 0;

	friend bool operator==(const Upgrade &, const Upgrade &) = default;
};

struct Study
{
	ObjectId hero = NoObject;

	friend bool operator==(const Study &, const Study &) = default;
};

struct Forge
{
	ObjectId hero = NoObject;
	std::string machine;

	friend bool operator==(const Forge &, const Forge &) = default;
};

struct Shop
{
	ObjectId hero = NoObject;
	ObjectId market = NoObject;
	std::string artifact;

	friend bool operator==(const Shop &, const Shop &) = default;
};

struct Cast
{
	ObjectId hero = NoObject;
	std::string spell;
	Tile target;

	friend bool operator==(const Cast &, const Cast &) = default;
};

using Purchase = std::variant<Build, Recruit, Hire, Upgrade, Study, Forge, Shop, Cast>;

struct Sale
{
	Res resource = Res::Wood;
	int64_t amount = 0;

	friend bool operator==(const Sale &, const Sale &) = default;
};

struct Enlistment
{
	std::vector<Recruit> recruits;
	int64_t strength = 0;
};

struct Muster
{
	std::vector<Purchase> purchases;
	int64_t strength = 0;
};

struct Outlay
{
	static std::vector<Purchase> plan(const std::vector<Town> & towns, int heroes, Purse & purse, const Yield & yield);
	static std::vector<Purchase> hires(const std::vector<Town> & towns, int heroes, Purse & purse);
	static std::vector<Purchase> builds(const std::vector<Town> & towns, Purse & purse, const Yield & yield);
	static Enlistment enlist(const Town & town, Purse & purse);
	static Muster muster(const Town & town, ObjectId hero, Purse & purse);
	static std::vector<Purchase> garrisons(const std::vector<Town> & towns, int heroes, Purse & purse);
	static Enlistment enlist(ObjectId place, const std::vector<RecruitOption> & recruits, Purse & purse);
	static std::vector<Sale> sales(const std::vector<Town> & towns, const std::vector<Dwelling> & dwellings, const Resources & stock, const Resources & prices);
};

}
