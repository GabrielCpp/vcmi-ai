#pragma once

#include "vanguard/planner.h"
#include "vanguard/sim/beyond.h"
#include "vanguard/bred/breeder.h"
#include "vanguard/bred/objective.h"
#include "vanguard/sim/loan.h"
#include "vanguard/sim/worth.h"

#include <chrono>
#include <functional>
#include <iosfwd>
#include <memory>
#include <utility>
#include <vector>

namespace vanguard::sim
{

struct Spot
{
	NodeKind kind = NodeKind::Place;
	int id = NoObject;
	Tile tile;
	bool learn = false;

	friend bool operator==(const Spot &, const Spot &) = default;
};

struct Works
{
	int town = NoObject;
	std::vector<int> buildings;

	friend bool operator==(const Works &, const Works &) = default;
};

struct Route
{
	int hero = NoObject;
	std::vector<Spot> spots;

	friend bool operator==(const Route &, const Route &) = default;
};

struct Brief
{
	std::vector<Works> works;
	std::vector<Route> routes;
	Habits habits;
	int lead = NoObject;

	friend bool operator==(const Brief &, const Brief &) = default;
};

Brief lift(const Plan & plan, const Atlas & atlas);
Plan settle(const Brief & brief, const Atlas & atlas);
void write(const Brief & brief, std::ostream & out);
Brief readBrief(std::istream & in);

struct Drill
{
	int months = 1500;
	int seeds = 8;
	int lastDay = 28;
	int ahead = 14;
	std::optional<std::chrono::milliseconds> time;
	int lands = 3;
	std::optional<int> judged;
	int rounds = 4;
	double leadMargin = 0.5;
	bool strongestLeads = false;
	bool buyAll = false;
	bool itinerary = false;
	bool objective = false;
	bool couriers = false;
	double courierShare = 0.25;
	double courierFloor = 0.0;
	double strikeFloor = 0.985;
	double boldness = MeasuredBoldness;
	Loan loan{};
};

int horizon(const Drill & drill, int day);

struct Outlook
{
	DayRow morning;
	DayRow evening;
	std::vector<DayRow> ahead;
	std::vector<PlaceSpec> rivals;
	int general = -1;
	std::vector<Promise> promised{};
	std::vector<PlaceSpec> promisedPlaces{};
	std::vector<std::pair<int, std::vector<int>>> legs{};
	Brief carried{};
	int months = 0;
	std::vector<Ruling> rulings{};
	std::chrono::milliseconds scout{0};
	std::chrono::milliseconds breed{0};
	std::chrono::milliseconds herald{0};
};

class Campaigner : public Planner
{
public:
	using Scout = vanguard::sim::Scout;

	Campaigner(Scout scout, std::shared_ptr<const Breeder> breeder, std::shared_ptr<const Meeting> meeting, Drill drill = {}, std::shared_ptr<const Beyond> beyond = std::make_shared<Bare>(), std::shared_ptr<const Worth> worth = std::make_shared<ArmyWorth>(), std::shared_ptr<const Reckoning> reckoning = std::make_shared<LastEvening>());

	TurnReport takeTurn(Game & game) override;
	const Bred & bred() const;
	const Brief & brief() const;
	const Outlook & outlook() const;

private:
	Scout scout;
	std::shared_ptr<const Breeder> breeder;
	std::shared_ptr<const Meeting> meeting;
	Drill drill;
	std::shared_ptr<const Beyond> beyond;
	std::shared_ptr<const Worth> worth;
	std::shared_ptr<const Reckoning> reckoning;
	Brief carried;
	Bred last;
	Outlook view;
	Purpose purpose;

	bool playRound(Game & game, int round, TurnReport & report);
};

}
