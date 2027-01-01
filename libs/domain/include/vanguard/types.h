#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <vector>

#include "vanguard/regroup.h"

namespace vanguard
{

struct Tile
{
	int x = 0;
	int y = 0;
	int z = 0;

	friend auto operator<=>(const Tile &, const Tile &) = default;
};

using ObjectId = int;
inline constexpr ObjectId NoObject = -1;

enum class Res
{
	Wood,
	Mercury,
	Ore,
	Sulfur,
	Crystal,
	Gems,
	Gold
};

inline constexpr int ResCount = 7;

struct Resources
{
	std::array<int64_t, ResCount> amount{};

	int64_t & operator[](Res r) { return amount[static_cast<int>(r)]; }
	int64_t operator[](Res r) const { return amount[static_cast<int>(r)]; }

	bool covers(const Resources & cost) const
	{
		for(int i = 0; i < ResCount; ++i)
			if(amount[i] < cost.amount[i])
				return false;
		return true;
	}

	Resources & operator+=(const Resources & other)
	{
		for(int i = 0; i < ResCount; ++i)
			amount[i] += other.amount[i];
		return *this;
	}

	Resources & operator-=(const Resources & other)
	{
		for(int i = 0; i < ResCount; ++i)
			amount[i] -= other.amount[i];
		return *this;
	}

	friend bool operator==(const Resources &, const Resources &) = default;
};

inline int64_t goldValue(const Resources & resources)
{
	int64_t total = resources[Res::Gold];
	total += 250 * (resources[Res::Wood] + resources[Res::Ore]);
	total += 500 * (resources[Res::Mercury] + resources[Res::Sulfur] + resources[Res::Crystal] + resources[Res::Gems]);
	return total;
}

enum class Ground
{
	Unseen,
	Blocked,
	Open
};

struct TileView
{
	Ground ground = Ground::Unseen;
	ObjectId guard = NoObject;
};

enum class Owner
{
	None,
	Us,
	Other
};

enum class PrizeKind
{
	Pile,
	Mine,
	Treasure,
	Artifact,
	Boost,
	Town,
	Hero
};

struct Prize
{
	ObjectId id = NoObject;
	Tile tile;
	PrizeKind kind = PrizeKind::Pile;
	Owner owner = Owner::None;
	Resources once;
	Resources daily;
	int64_t ownGuard = 0;
	int fortLevel = 0;
	int primaryPoints = 0;
	int64_t experience = 0;
};

struct Guard
{
	ObjectId id = NoObject;
	Tile tile;
	int64_t strength = 0;
};

struct Traits
{
	double pace = 0.0;
	double might = 1.0;
};

struct Hero
{
	ObjectId id = NoObject;
	Tile tile;
	int64_t strength = 0;
	int64_t cargoStrength = -1;
	bool carriesArtifacts = false;
	std::vector<Stack> stacks;
	int keepSlot = NoSlot;
	int armySlots = 7;
	int level = 1;
	int movePoints = 0;
	Traits traits;
};

enum class BuildKind
{
	Income,
	Dwelling,
	Fort,
	Other
};

struct BuildOption
{
	int id = 0;
	BuildKind kind = BuildKind::Other;
	Resources cost;
	int64_t dailyGold = 0;
	int level = 0;
	int64_t opensDailyGold = 0;
	int opensLevel = -1;
};

struct RecruitOption
{
	int level = 0;
	int available = 0;
	Resources unitCost;
	int64_t unitStrength = 0;
};

struct UpgradeOption
{
	ObjectId holder = NoObject;
	int slot = 0;
	int count = 0;
	Resources cost;
	int64_t gain = 0;
	int kind = -1;

	friend bool operator==(const UpgradeOption &, const UpgradeOption &) = default;
};

struct Town
{
	ObjectId id = NoObject;
	Tile tile;
	int64_t garrisonStrength = 0;
	std::vector<Stack> garrisonStacks;
	bool canBuildToday = false;
	bool canHire = false;
	Resources hireCost;
	Resources stillToBuild;
	std::vector<BuildOption> builds;
	std::vector<RecruitOption> recruits;
	std::vector<UpgradeOption> upgrades;
};

struct Dwelling
{
	ObjectId id = NoObject;
	Tile tile;
	Owner owner = Owner::None;
	int64_t ownGuard = 0;
	std::vector<RecruitOption> recruits;
};

enum class MoveResult
{
	Arrived,
	OnTheWay,
	Stuck,
	Halted,
	HeroLost
};

}
