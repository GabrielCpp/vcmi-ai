#pragma once

#include "vanguard/bred/breeder.h"
#include "vanguard/sim/campaign.h"

#include <optional>
#include <vector>

namespace vanguard::sim
{

enum class Aspiration
{
	Town,
	Delivery,
	Dwelling
};

struct Objective
{
	Aspiration kind = Aspiration::Town;
	int id = NoObject;
	Tile tile;
	int hero = NoObject;
	int opened = 0;
	int due = 0;

	friend bool operator==(const Objective &, const Objective &) = default;
};

enum class Verdict
{
	Opened,
	Held,
	Done,
	Lost,
	Dangerous,
	Beaten
};

struct Ruling
{
	Verdict verdict = Verdict::Opened;
	Objective objective;

	friend bool operator==(const Ruling &, const Ruling &) = default;
};

const char * name(Aspiration kind);
const char * name(Verdict verdict);

class Purpose
{
public:
	Quest review(const Season & season, const Plan & plan, std::vector<Ruling> & rulings);
	const std::optional<Objective> & objective() const;

private:
	std::optional<Objective> held;
};

}
