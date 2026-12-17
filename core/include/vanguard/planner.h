#pragma once

#include "game.h"

#include <string>
#include <variant>
#include <vector>

namespace vanguard
{

inline constexpr double StepDays = 0.05;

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

	double rate() const { return (worth - losses) / (days + StepDays); }

	friend bool operator==(const Aim &, const Aim &) = default;
};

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

struct Spent
{
	Purchase purchase;
	int done = 0;

	friend bool operator==(const Spent &, const Spent &) = default;
};

struct Step
{
	Aim aim;
	MoveResult result = MoveResult::Stuck;
	bool garrisonTaken = false;

	friend bool operator==(const Step &, const Step &) = default;
};

struct Sold
{
	Sale sale;
	bool done = false;

	friend bool operator==(const Sold &, const Sold &) = default;
};

struct Bought
{
	Sale sale;
	bool done = false;

	friend bool operator==(const Bought &, const Bought &) = default;
};

using Event = std::variant<Spent, Step, Sold, Bought>;

struct TurnReport
{
	std::vector<Event> events;
	int rounds = 0;
	std::vector<size_t> roundEnds;

	friend bool operator==(const TurnReport &, const TurnReport &) = default;
};

class Planner
{
public:
	virtual ~Planner() = default;
	virtual TurnReport takeTurn(Game & game) = 0;
};

}
