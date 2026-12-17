#include "replay.h"

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/rulebook.h"
#include "vanguard/bridge/trial.h"

#include <cstdio>
#include <fstream>
#include <memory>

using namespace vanguard::sim;

namespace
{

Trace loadTrace(const std::string & path)
{
	std::ifstream in(path);
	if(!in)
	{
		std::fprintf(stderr, "cannot open %s\n", path.c_str());
		std::exit(1);
	}
	return readTrace(in);
}

long long wide(int64_t value)
{
	return static_cast<long long>(value);
}

struct Spot
{
	std::string kind = "none";
	vanguard::Tile tile{-1, -1, -1};
};

Spot spot(const Atlas & atlas, Node node)
{
	Spot out;
	if(node == NoNode)
		return out;
	const NodeInfo & info = atlas.node(node);
	out.tile = info.tile;
	switch(info.kind)
	{
	case NodeKind::Place:
		out.kind = atlas.place(node)->kind;
		break;
	case NodeKind::Seat:
		out.kind = "seat";
		break;
	case NodeKind::Camp:
		out.kind = "camp";
		break;
	case NodeKind::Lookout:
		out.kind = "lookout";
		break;
	}
	return out;
}

void printCsv(const Atlas & atlas, const Trial & trial)
{
	std::printf("#days\n");
	std::printf("day;army;income;gold;level;heroes;won;lost;troopGold;buildGold;hireGold;foundGold;fallen;done;backlog\n");
	for(const TrialDay & day : trial.days)
	{
		const DayRow & row = day.row;
		std::printf("%d;%lld;%lld;%lld;%d;%d;%d;%d;%lld;%lld;%lld;%lld;%lld;%d;%d\n", row.day, wide(row.army), wide(row.income), wide(row.gold), row.level, row.heroes, row.won, row.lost, wide(row.tally.troopGold), wide(row.tally.buildGold), wide(row.tally.hireGold), wide(row.tally.foundGold), wide(row.tally.fallen), day.done, day.backlog);
	}
	std::printf("#failures\nreason;count\n");
	for(const auto & [reason, count] : trial.failures)
		std::printf("%s;%lld\n", reason.c_str(), wide(count));
	std::printf("#lag\nlag;count\n");
	for(const auto & [lag, count] : trial.lag)
		std::printf("%d;%d\n", lag, count);
	std::printf("#late\nlate;count\n");
	for(const auto & [late, count] : trial.late)
		std::printf("%d;%d\n", late, count);
	std::printf("#fights\nday;captain;army;might;after;won;theirs;kind;x;y;z;fromKind;fromX;fromY;fromZ;toKind;toX;toY;toZ\n");
	for(const TrialFight & fight : trial.fights)
	{
		Spot at = spot(atlas, fight.guard);
		Spot from = spot(atlas, fight.from);
		Spot to = spot(atlas, fight.to);
		std::printf("%d;%d;%lld;%lld;%lld;%d;%lld;%s;%d;%d;%d;%s;%d;%d;%d;%s;%d;%d;%d\n", fight.day, fight.captain, wide(fight.army), wide(fight.might), wide(fight.after), fight.won ? 1 : 0, wide(fight.theirs), at.kind.c_str(), at.tile.x, at.tile.y, at.tile.z, from.kind.c_str(), from.tile.x, from.tile.y, from.tile.z, to.kind.c_str(), to.tile.x, to.tile.y, to.tile.z);
	}
	std::printf("#misses\nday;captain;reason;kind;x;y;z;fromKind;fromX;fromY;fromZ\n");
	for(const TrialMiss & miss : trial.misses)
	{
		Spot to = spot(atlas, miss.node);
		Spot from = spot(atlas, miss.from);
		std::printf("%d;%d;%s;%s;%d;%d;%d;%s;%d;%d;%d\n", miss.day, miss.captain, miss.reason.c_str(), to.kind.c_str(), to.tile.x, to.tile.y, to.tile.z, from.kind.c_str(), from.tile.x, from.tile.y, from.tile.z);
	}
}

void printTable(const Trial & trial)
{
	std::printf("day   army income   gold lvl heroes won lost troopGold buildGold hireGold foundGold fallen done backlog\n");
	for(const TrialDay & day : trial.days)
	{
		const DayRow & row = day.row;
		std::printf("%3d %7lld %6lld %6lld %3d %6d %3d %4d %9lld %9lld %8lld %9lld %6lld %4d %7d\n", row.day, wide(row.army), wide(row.income), wide(row.gold), row.level, row.heroes, row.won, row.lost, wide(row.tally.troopGold), wide(row.tally.buildGold), wide(row.tally.hireGold), wide(row.tally.foundGold), wide(row.tally.fallen), day.done, day.backlog);
	}
	std::printf("failures:");
	for(const auto & [reason, count] : trial.failures)
		std::printf(" %s %lld", reason.c_str(), wide(count));
	std::printf("\nlag (days late: targets):");
	for(const auto & [lag, count] : trial.lag)
		std::printf(" %d:%d", lag, count);
	std::printf("\nfights %zu\n", trial.fights.size());
	for(const TrialFight & fight : trial.fights)
		std::printf("day %d captain %d army %lld might %lld against %lld after %lld %s\n", fight.day, fight.captain, wide(fight.army), wide(fight.might), wide(fight.theirs), wide(fight.after), fight.won ? "won" : "lost");
}

}

int replayCommand(const Args & args)
{
	if(args.words.size() < 2)
	{
		std::fprintf(stderr, "usage: vanguard_sim replay <start> <trace> [--days 28] [--seed 1] [--odds ratio|fixed] [--sharpness 8] [--margin 1] [--toll 1.55] [--csv]\n");
		return 2;
	}
	Start start = load(args.words[0]);
	Trace trace = loadTrace(args.words[1]);
	int days = static_cast<int>(args.number("days", 28));
	uint64_t seed = static_cast<uint64_t>(args.number("seed", 1));
	int lastDay = start.day + days - 1;
	Atlas atlas(withWaypoints(std::move(start), trace));
	std::unique_ptr<Meeting> odds;
	if(args.text("odds", "ratio") == "fixed")
		odds = std::make_unique<FixedOdds>(args.real("margin", 1.0), args.real("toll", MeasuredToll));
	else
		odds = std::make_unique<RatioOdds>(args.real("sharpness", 8.0), args.real("toll", MeasuredToll));
	Rulebook rules(atlas, *odds);
	Trial trial = replay(rules, first(atlas, seed), trace, lastDay);
	if(args.has("csv"))
		printCsv(atlas, trial);
	else
		printTable(trial);
	return 0;
}
