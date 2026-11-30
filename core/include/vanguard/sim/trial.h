#pragma once

#include "vanguard/sim/campaign.h"

#include <iosfwd>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace vanguard::sim
{

enum class Step
{
	Build,
	Hire,
	Recruit,
	Visit,
	Reach
};

struct Entry
{
	int day = 1;
	Step step = Step::Visit;
	int a = 0;
	int b = 0;
	int c = 0;
	int d = 0;
};

struct Trace
{
	std::vector<int> captains;
	std::vector<Entry> entries;
};

class BadTrace : public std::runtime_error
{
public:
	using std::runtime_error::runtime_error;
};

Trace readTrace(std::istream & in);

Start withWaypoints(Start start, const Trace & trace);

struct TrialFight
{
	int day = 0;
	int captain = 0;
	int64_t army = 0;
	int64_t might = 0;
	int64_t after = 0;
	bool won = false;
	Node guard = NoNode;
	Node from = NoNode;
	Node to = NoNode;
	int64_t theirs = 0;
};

struct TrialMiss
{
	int day = 0;
	int captain = 0;
	Node from = NoNode;
	Node node = NoNode;
	std::string reason;
};

struct TrialDay
{
	DayRow row;
	int done = 0;
	int backlog = 0;
};

struct Trial
{
	std::vector<TrialDay> days;
	std::map<std::string, int64_t> failures;
	std::map<int, int> lag;
	std::vector<TrialFight> fights;
	std::vector<TrialMiss> misses;
	std::map<int, int> late;
	Position end;
};

Trial replay(const Rulebook & rulebook, Position position, const Trace & trace, int lastDay);

}
