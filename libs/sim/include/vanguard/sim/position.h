#pragma once

#include "vanguard/sim/army.h"
#include "vanguard/sim/atlas.h"

#include <cstdint>
#include <vector>

namespace vanguard::sim
{

enum Mark : uint8_t
{
	Known = 1,
	Taken = 2,
	Fallen = 4,
	Ours = 8,
	Lost = 16
};

struct Captain
{
	Node at = NoNode;
	Node to = NoNode;
	Node aim = NoNode;
	int gone = 0;
	int points = 0;
	int daily = 0;
	Army army;
	double might = 1.0;
	double born = 1.0;
	double gain = 0.0;
	int level = 1;
	int64_t experience = 0;
	int mana = 0;
	int manaCap = 0;
	int manaDaily = 0;
	bool book = false;
	int guildCap = 2;
	std::vector<KnownSpell> spells;
	std::vector<std::string> machines;
	double extra = 0.0;
	double castMight = 1.0;
	bool casts = false;
	int spellTier = 0;
	int artifacts = 0;
	int faction = -1;
	bool garrisoned = false;
	int doors = 0;
	bool flying = false;
	bool afloat = false;
	bool learn = false;
	bool carries = false;
	int with = -1;
	int passed = 0;
	bool alive = true;

	double force() const { return static_cast<double>(army.total()) * might + extra; }
	double battleForce() const
	{
		if(!casts || manaCap <= 0 || castMight <= 1.0)
			return force();
		const double floor = std::max(12.0, 0.35 * static_cast<double>(manaCap));
		const double share = std::clamp(static_cast<double>(mana) / floor, 0.0, 1.0);
		const double base = might / castMight;
		const double effective = base * (1.0 + (castMight - 1.0) * share);
		return static_cast<double>(army.total()) * effective + extra;
	}

	friend bool operator==(const Captain &, const Captain &) = default;
};

struct Seat
{
	std::vector<uint8_t> built;
	std::vector<int> waiting;
	Army garrison;
	bool builtToday = false;

	friend bool operator==(const Seat &, const Seat &) = default;
};

struct Tally
{
	int64_t troopGold = 0;
	int64_t buildGold = 0;
	int64_t hireGold = 0;
	int64_t foundGold = 0;
	int64_t soldGold = 0;
	int64_t fallen = 0;
	int64_t rivalsSlain = 0;
	int64_t enemyTownsTaken = 0;

	friend bool operator==(const Tally &, const Tally &) = default;
};

struct Clash
{
	Node at = NoNode;
	int64_t ours = 0;
	int64_t theirs = 0;
	bool won = false;

	friend bool operator==(const Clash &, const Clash &) = default;
};

struct Position
{
	int day = 1;
	int began = 1;
	int hired = 0;
	bool hiredToday = false;
	Resources purse;
	Resources income;
	uint64_t random = 0;
	int won = 0;
	int lost = 0;
	Tally tally;
	Clash clash;
	std::vector<Army> tavern;
	std::vector<uint8_t> marks;
	std::vector<uint8_t> visitedBy;
	std::vector<int> stock;
	std::vector<Captain> captains;
	std::vector<Seat> seats;
	int lead = -1;
	std::vector<int> shares;
	int hold = 0;

	friend bool operator==(const Position &, const Position &) = default;
};

Position first(const Atlas & atlas, uint64_t seed);

int general(const Position & position);

int courierOf(const Position & position, int lead);

constexpr double LeaderKeep = 0.8;

int leader(const Position & position, int carried, double keep);

}
