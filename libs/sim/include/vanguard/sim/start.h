#pragma once

#include "vanguard/sim/army.h"
#include "vanguard/sim/rivalry.h"
#include "vanguard/types.h"

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <stdexcept>
#include <string>
#include <vector>

namespace vanguard::sim
{

inline constexpr int StartVersion = 13;

enum class Renewal
{
	Never,
	PerHero,
	Weekly,
	Owned
};

struct Units
{
	int available = 0;
	int growth = 0;
	int64_t unitStrength = 0;
	Resources unitCost;
	int kind = NoKind;

	friend bool operator==(const Units &, const Units &) = default;
};

struct Gift
{
	Resources once;
	Resources daily;
	int64_t experience = 0;
	Army army;
	double might = 1.0;
	bool either = false;
	std::vector<Units> units;

	friend bool operator==(const Gift &, const Gift &) = default;
};

struct Offer
{
	std::string key;
	int64_t cost = 0;
	double might = 1.0;

	friend bool operator==(const Offer &, const Offer &) = default;
};

struct PlaceSpec
{
	int id = 0;
	Tile tile;
	std::string kind;
	Owner owner = Owner::None;
	bool seen = false;
	bool zone = false;
	int64_t guard = 0;
	int64_t guardExperience = 0;
	int reach = 0;
	int age = 0;
	int player = -1;
	bool inside = false;
	Renewal renewal = Renewal::Never;
	Gift gift;
	bool spent = false;
	std::vector<int> usedBy;
	std::vector<Offer> offers;

	friend bool operator==(const PlaceSpec &, const PlaceSpec &) = default;
};

struct KnownSpell
{
	std::string key;
	int mana = 0;
	int mastery = 0;

	friend bool operator==(const KnownSpell &, const KnownSpell &) = default;
};

struct GuildSpell
{
	std::string key;
	int level = 1;
	bool combat = false;
	bool adventure = false;

	friend bool operator==(const GuildSpell &, const GuildSpell &) = default;
};

struct Machine
{
	std::string key;
	int64_t cost = 0;
	double strength = 0.0;

	friend bool operator==(const Machine &, const Machine &) = default;
};

struct HeroSpec
{
	int id = 0;
	Tile tile;
	Army army;
	double might = 1.0;
	double gain = 0.0;
	int level = 1;
	int64_t experience = 0;
	int points = 0;
	int daily = 0;
	int mana = 0;
	int manaCap = 0;
	int manaDaily = 0;
	bool book = false;
	int guildCap = 2;
	std::vector<KnownSpell> spells;
	std::vector<std::string> machines;
	double castMight = 1.0;
	bool casts = false;
	int spellTier = 0;
	int artifacts = 0;
	int faction = -1;
	bool garrisoned = false;
	std::vector<int> strides;

	friend bool operator==(const HeroSpec &, const HeroSpec &) = default;
};

struct BuildingSpec
{
	int id = 0;
	std::string name;
	bool built = false;
	Resources cost;
	Resources daily;
	int replaces = -1;
	int level = -1;
	int growth = 0;
	int64_t unitStrength = 0;
	Resources unitCost;
	int kind = NoKind;
	bool lone = false;
	int fort = 0;
	int hordeLevel = -1;
	int hordeGrowth = 0;
	int guild = 0;
	bool market = false;
	std::vector<int> needs;

	friend bool operator==(const BuildingSpec &, const BuildingSpec &) = default;
};

struct TownSpec
{
	int id = 0;
	Tile tile;
	Army garrison;
	bool builtToday = false;
	bool held = true;
	int guild = 0;
	int faction = -1;
	bool tavernEmpty = false;
	std::vector<GuildSpell> spells;
	std::vector<Machine> machines;
	std::vector<BuildingSpec> buildings;
	std::vector<int> waiting;

	friend bool operator==(const TownSpec &, const TownSpec &) = default;
};

struct SpellCost
{
	int needed = 300;
	int taken = 300;

	friend bool operator==(const SpellCost &, const SpellCost &) = default;
};

struct Rules
{
	int sight = 5;
	std::vector<int64_t> levels;
	Resources hireCost;
	int64_t hireArmy = 0;
	double hireMight = 1.0;
	double hireGain = 0.0;
	int hireDaily = 1500;
	int64_t hireToken = 0;
	std::vector<int64_t> heads;
	std::vector<int64_t> speeds;
	std::vector<int64_t> alignments;
	std::vector<int> hireStrides;
	std::vector<Army> tavern;
	int heroCap = 8;
	int64_t bookCost = 500;
	SpellCost portal;
	SpellCost portalExpert{200, 200};
	SpellCost door{0, 300};
	SpellCost doorExpert{0, 200};
	int boats = 0;
	int guardGrowth = 0;
	int aliveRivals = 1;
	Resources sale;
	Resources price;
	Rivalry rivalry;

	friend bool operator==(const Rules &, const Rules &) = default;
};

inline constexpr uint8_t EverySide = 0xFF;

inline uint8_t sideBit(int dx, int dy)
{
	const int slot = (dy + 1) * 3 + (dx + 1);
	return static_cast<uint8_t>(1u << (slot > 4 ? slot - 1 : slot));
}

struct PortalLink
{
	Tile from;
	Tile to;
	bool oneWay = false;
	int cost = 100;

	friend bool operator==(const PortalLink &, const PortalLink &) = default;
};

struct FogPin
{
	Tile tile;
	std::string kind;
	int age = 0;

	friend bool operator==(const FogPin &, const FogPin &) = default;
};

struct Ground
{
	Tile size;
	std::vector<uint16_t> step;
	std::vector<uint16_t> road;
	std::vector<uint8_t> seen;
	std::vector<uint8_t> sides;
	std::vector<uint8_t> water;
	std::vector<PortalLink> portals;

	bool wet(size_t index) const
	{
		return index < water.size() && water[index] != 0;
	}

	size_t index(Tile at) const
	{
		return (static_cast<size_t>(at.z) * size.y + at.y) * size.x + at.x;
	}

	bool holds(Tile at) const
	{
		return at.x >= 0 && at.y >= 0 && at.z >= 0 && at.x < size.x && at.y < size.y && at.z < size.z;
	}

	int unseenWithin(Tile at, int sight) const
	{
		int count = 0;
		for(int dy = -sight; dy <= sight; ++dy)
			for(int dx = -sight; dx <= sight; ++dx)
			{
				const Tile near{at.x + dx, at.y + dy, at.z};
				if(dx * dx + dy * dy <= sight * sight && holds(near) && seen[index(near)] == 0)
					++count;
			}
		return count;
	}

	bool joins(size_t from, size_t to, int dx, int dy) const
	{
		return (sides[from] & sideBit(dx, dy)) != 0 && (sides[to] & sideBit(-dx, -dy)) != 0;
	}

	friend bool operator==(const Ground &, const Ground &) = default;
};

struct Start
{
	int day = 1;
	int began = 0;
	int hired = 0;
	int seat = 0;
	Resources purse;
	Rules rules;
	Ground ground;
	std::vector<PlaceSpec> places;
	std::vector<HeroSpec> heroes;
	std::vector<TownSpec> towns;
	std::vector<FogPin> fogPins;

	friend bool operator==(const Start &, const Start &) = default;
};

using Scout = std::function<Start()>;

class BadStart : public std::runtime_error
{
public:
	using std::runtime_error::runtime_error;
};

void write(const Start & start, std::ostream & out);
Start read(std::istream & in);

}
