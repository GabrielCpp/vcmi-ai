#pragma once

#include "vanguard/sim/rulebook.h"

#include <functional>
#include <string>
#include <variant>
#include <vector>

namespace vanguard::sim
{

struct Target
{
	Node node = NoNode;
	bool learn = false;
	int until = 0;

	friend bool operator==(const Target &, const Target &) = default;
};

constexpr double CautionFloor = 0.78;

struct Habits
{
	double caution = CautionFloor;
	double explore = 15.0;
	double armyGold = 0.7;
	double experienceGold = 1.0;
	int64_t reserve = 0;
	int horizon = 0;
	int heroes = 2;
	bool learn = false;
	bool dwell = true;
	bool book = true;
	bool forge = true;
	bool troopsFirst = false;
	bool buyAll = false;
	double courierShare = 0.25;
	double courierFloor = 0.0;
	bool couriers = false;

	friend bool operator==(const Habits &, const Habits &) = default;
};

struct Hiring
{
	int day = 0;
	int seat = 0;

	friend bool operator==(const Hiring &, const Hiring &) = default;
};

struct Meet
{
	int day = 0;
	int giver = 0;
	int taker = 0;

	friend bool operator==(const Meet &, const Meet &) = default;
};

constexpr double QuestCaution = 0.95;
constexpr double DeliveryShare = 0.25;

struct Quest
{
	int captain = -1;
	Node node = NoNode;
	bool home = false;

	friend bool operator==(const Quest &, const Quest &) = default;
};

struct Plan
{
	std::vector<std::vector<int>> builds;
	std::vector<std::vector<Target>> targets;
	Habits habits;
	int lead = -1;
	std::vector<Hiring> hires;
	std::vector<int> shares;
	int hold = 0;
	std::vector<Meet> meets;
	Quest quest;

	friend bool operator==(const Plan &, const Plan &) = default;
};

struct DayRow
{
	int day = 0;
	int64_t army = 0;
	int64_t garrison = 0;
	int64_t income = 0;
	int64_t gold = 0;
	int level = 0;
	int heroes = 0;
	int taken = 0;
	int known = 0;
	int won = 0;
	int lost = 0;
	Tally tally;
	int64_t host = 0;
	int64_t lead = 0;
};

bool waits(const Position & position, int captain, int seat);

double giftGold(const Gift & gift, const Habits & habits, double wearer);

bool hiresLeft(const Position & position, const Habits & habits);

DayRow dayRow(const Position & position);

using Evening = std::function<void(const Position &)>;

Position play(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, std::vector<DayRow> * log = nullptr);
Position play(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, const Evening & evening);

double bestPace(const Rulebook & rulebook, const Position & position, int captain, const Plan & plan);

Position oneDay(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay);

std::vector<DayRow> ahead(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, const std::vector<int> & days);

enum class Pledge
{
	Fell,
	Owned,
	Taken,
	Built,
	Levy
};

struct Promise
{
	int day = 0;
	Pledge kind = Pledge::Taken;
	int id = -1;
	int by = -1;
	int64_t gold = 0;

	friend bool operator==(const Promise &, const Promise &) = default;
};

Plan itinerary(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, int span);
void keepOpen(Plan & plan, const Position & position, const Atlas & atlas);

std::vector<Promise> promises(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay, int span);

Position seatsAlone(const Rulebook & rulebook, Position position, int days, bool fetching = false);

struct Sell
{
	Res resource = Res::Wood;
	int64_t amount = 0;

	friend bool operator==(const Sell &, const Sell &) = default;
};

struct Buy
{
	Res resource = Res::Ore;
	int64_t amount = 0;

	friend bool operator==(const Buy &, const Buy &) = default;
};

struct Raise
{
	int seat = 0;
	int building = 0;

	friend bool operator==(const Raise &, const Raise &) = default;
};

struct Call
{
	int seat = 0;

	friend bool operator==(const Call &, const Call &) = default;
};

struct Levy
{
	int seat = 0;
	int level = 0;
	int count = 0;

	friend bool operator==(const Levy &, const Levy &) = default;
};

struct Refit
{
	int seat = 0;
	int kind = NoKind;

	friend bool operator==(const Refit &, const Refit &) = default;
};

struct Leg
{
	int captain = 0;
	Node to = NoNode;
	bool learn = false;

	friend bool operator==(const Leg &, const Leg &) = default;
};

struct Venture
{
	int captain = 0;
	Tile to;

	friend bool operator==(const Venture &, const Venture &) = default;
};

struct Carry
{
	int captain = 0;
	int with = -1;

	friend bool operator==(const Carry &, const Carry &) = default;
};

struct Study
{
	int captain = 0;
	int seat = 0;

	friend bool operator==(const Study &, const Study &) = default;
};

struct Forge
{
	int captain = 0;
	int seat = 0;
	std::string machine;

	friend bool operator==(const Forge &, const Forge &) = default;
};

struct Shop
{
	int captain = 0;
	int place = 0;
	std::string artifact;

	friend bool operator==(const Shop &, const Shop &) = default;
};

struct Cast
{
	int captain = 0;
	std::string spell;
	Node node = NoNode;

	friend bool operator==(const Cast &, const Cast &) = default;
};

struct Station
{
	int captain = 0;
	int seat = 0;
	bool inside = true;

	friend bool operator==(const Station &, const Station &) = default;
};

struct Kit
{
	int captain = 0;
	int seat = 0;
	int minSpeed = 0;
	int primaryFaction = -1;
	bool fullMobilize = false;

	friend bool operator==(const Kit &, const Kit &) = default;
};

using Order = std::variant<Sell, Buy, Raise, Call, Levy, Refit, Leg, Venture, Carry, Study, Forge, Shop, Cast, Station, Kit>;

std::vector<Order> today(const Rulebook & rulebook, Position position, const Plan & plan, int lastDay);

}
