#include "play.h"

#include <gtest/gtest.h>

#include <algorithm>

using namespace vanguard;

namespace
{

class RecklessSource : public AimSource
{
public:
	RecklessSource(ObjectId guard, Tile tile)
		: guard(guard)
		, tile(tile)
	{
	}

	std::vector<Aim> propose(const Hero & hero, const Situation & situation) const override
	{
		if(situation.banned.count(Ban{hero.id, guard, tile}))
			return {};
		Aim aim;
		aim.kind = AimKind::Open;
		aim.hero = hero.id;
		aim.target = guard;
		aim.tile = tile;
		aim.worth = 1e9;
		return {aim};
	}

private:
	ObjectId guard;
	Tile tile;
};

Kingdom withReckless(ObjectId guard, Tile tile)
{
	std::vector<std::unique_ptr<AimSource>> sources;
	sources.push_back(std::make_unique<CollectSource>());
	sources.push_back(std::make_unique<OpenSource>());
	sources.push_back(std::make_unique<GatherSource>());
	sources.push_back(std::make_unique<ExploreSource>());
	sources.push_back(std::make_unique<RecklessSource>(guard, tile));
	return Kingdom(std::make_unique<StrengthForecast>(), Yield{}, std::move(sources));
}

bool movedTo(const ScriptedGame & game, Tile tile)
{
	return std::any_of(game.commands().begin(), game.commands().end(), [&](const Command & c) {
		return c.kind == Command::Kind::Move && c.tile == tile;
	});
}

std::vector<ObjectId> collected(const std::vector<TurnReport> & reports)
{
	std::vector<ObjectId> order;
	for(const Step & s : stepsOf(reports))
		if(s.aim.kind == AimKind::Collect && s.result == MoveResult::Arrived)
			order.push_back(s.aim.target);
	return order;
}

const std::vector<std::string> mixedMap = {
	"###############",
	"#.............#",
	"#...2..H..2..M#",
	"#.............#",
	"###############",
};

}

TEST(Kingdom, CollectsMostValuablePerDayFirstAndThenStops)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"#########",
		"#.....w.#",
		"#.......#",
		"#H.g....#",
		"#.......#",
		"#......c#",
		"#########",
	}, options);
	const ObjectId pile = game.idAt({3, 3, 0});
	const ObjectId wood = game.idAt({6, 1, 0});
	const ObjectId treasure = game.idAt({7, 5, 0});

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 6);

	EXPECT_EQ(collected(reports), (std::vector<ObjectId>{pile, treasure, wood}));
	EXPECT_EQ(game.purse()[Res::Gold], 2500);
	EXPECT_EQ(game.purse()[Res::Wood], 5);
	EXPECT_TRUE(reports.back().events.empty());
	EXPECT_EQ(reports.back().rounds, 1);
}

TEST(Kingdom, NeverWalksToAGuardItLosesTo)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	options.heroStrength = 500;
	ScriptedGame game({
		"############",
		"#..g.......#",
		"#H...5...M.#",
		"#..........#",
		"############",
	}, options);
	const ObjectId guard = game.idAt({5, 2, 0});
	const Tile guardTile{5, 2, 0};

	Kingdom plain = makeKingdom();
	play(plain, game, 10);
	EXPECT_FALSE(movedTo(game, guardTile));
	EXPECT_TRUE(game.guardAlive(guard));
	EXPECT_EQ(game.purse()[Res::Gold], 1000);

	ScriptedGame second({
		"############",
		"#..g.......#",
		"#H...5...M.#",
		"#..........#",
		"############",
	}, options);
	Kingdom reckless = withReckless(guard, guardTile);
	play(reckless, second, 10);
	EXPECT_FALSE(movedTo(second, guardTile));
	EXPECT_TRUE(second.guardAlive(guard));
	EXPECT_TRUE(second.heroAlive(second.idAt({1, 2, 0})));
	EXPECT_EQ(second.purse()[Res::Gold], 1000);
}

TEST(Kingdom, StrongHeroOpensTheGateThenCollectsBehindIt)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	options.heroStrength = 5000;
	ScriptedGame game({
		"############",
		"#..........#",
		"#H...3...g.#",
		"#..........#",
		"############",
	}, options);
	const ObjectId guard = game.idAt({5, 2, 0});
	const ObjectId pile = game.idAt({9, 2, 0});

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 4);

	EXPECT_FALSE(game.guardAlive(guard));
	EXPECT_EQ(game.purse()[Res::Gold], 1000);
	const std::vector<Step> steps = stepsOf(reports);
	const auto opened = std::find_if(steps.begin(), steps.end(), [&](const Step & s) {
		return s.aim.kind == AimKind::Open && s.aim.target == guard && s.result == MoveResult::Arrived;
	});
	const auto took = std::find_if(steps.begin(), steps.end(), [&](const Step & s) {
		return s.aim.kind == AimKind::Collect && s.aim.target == pile && s.result == MoveResult::Arrived;
	});
	ASSERT_NE(opened, steps.end());
	ASSERT_NE(took, steps.end());
	EXPECT_LT(opened - steps.begin(), took - steps.begin());
}

TEST(Kingdom, OpensTheGateWithAVisibleMineBehindItFirst)
{
	ScriptedOptions options;
	options.tilesPerDay = 6;
	options.sight = 20;
	options.heroStrength = 5000;
	ScriptedGame game({
		"###############",
		"#.............#",
		"#...2..H..2..M#",
		"#.............#",
		"###############",
	}, options);
	const ObjectId leftGuard = game.idAt({4, 2, 0});
	const ObjectId rightGuard = game.idAt({10, 2, 0});
	ASSERT_LT(leftGuard, rightGuard);

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 3);

	const std::vector<Step> steps = stepsOf(reports);
	ASSERT_FALSE(steps.empty());
	EXPECT_EQ(steps.front().aim.kind, AimKind::Open);
	EXPECT_EQ(steps.front().aim.target, rightGuard);
	EXPECT_TRUE(game.guardAlive(leftGuard));
	EXPECT_FALSE(game.guardAlive(rightGuard));
}

TEST(Kingdom, SameScriptGivesTheSameReports)
{
	ScriptedOptions options;
	options.tilesPerDay = 5;
	options.sight = 20;
	options.heroStrength = 5000;

	ScriptedGame first(mixedMap, options);
	Kingdom k1 = makeKingdom();
	const std::vector<TurnReport> a = play(k1, first, 10);

	ScriptedGame second(mixedMap, options);
	Kingdom k2 = makeKingdom();
	const std::vector<TurnReport> b = play(k2, second, 10);

	EXPECT_EQ(a, b);
	EXPECT_FALSE(stepsOf(a).empty());
}

TEST(Kingdom, RecruitsThenGathersThenOpensTheGate)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	options.heroStrength = 500;
	options.purse[Res::Gold] = 1000;
	RecruitOption recruit;
	recruit.level = 1;
	recruit.available = 10;
	recruit.unitCost[Res::Gold] = 100;
	recruit.unitStrength = 400;
	options.recruits = {recruit};
	ScriptedGame game({
		"############",
		"#.T........#",
		"#H...3...M.#",
		"#..........#",
		"############",
	}, options);
	const ObjectId guard = game.idAt({5, 2, 0});
	const ObjectId town = game.idAt({2, 1, 0});
	const ObjectId hero = game.idAt({1, 2, 0});

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 3);

	bool recruited = false;
	for(const TurnReport & report : reports)
		for(const Event & event : report.events)
			if(const Spent * spent = std::get_if<Spent>(&event))
				if(spent->purchase == Purchase(Recruit{town, 1, 10}) && spent->done == 10)
					recruited = true;
	EXPECT_TRUE(recruited);

	const std::vector<Step> steps = stepsOf(reports);
	const auto gathered = std::find_if(steps.begin(), steps.end(), [&](const Step & s) {
		return s.aim.kind == AimKind::Gather && s.garrisonTaken;
	});
	ASSERT_NE(gathered, steps.end());
	EXPECT_EQ(game.garrisonOf(town), 0);
	EXPECT_FALSE(game.guardAlive(guard));
	EXPECT_TRUE(game.heroAlive(hero));
}

TEST(Kingdom, WalksTowardTheFrontierWhenNothingElseIsWorthIt)
{
	std::vector<std::string> rows(7, "#" + std::string(38, '.') + "#");
	rows[0] = std::string(40, '#');
	rows[6] = std::string(40, '#');
	rows[1][5] = '#';
	rows[1][6] = 'g';
	rows[1][7] = '#';
	rows[2].replace(5, 3, "###");
	rows[3][2] = 'H';

	ScriptedOptions options;
	options.tilesPerDay = 3;
	options.sight = 4;
	ScriptedGame game(rows, options);

	Kingdom kingdom = makeKingdom();
	int seen = game.seenCount();
	for(int day = 0; day < 5; ++day)
	{
		const TurnReport report = kingdom.takeTurn(game);
		game.endDay();
		EXPECT_FALSE(report.events.empty());
		EXPECT_GT(game.seenCount(), seen);
		seen = game.seenCount();
	}
	EXPECT_FALSE(movedTo(game, Tile{6, 1, 0}));
}

TEST(Kingdom, WalksOutWithNoPrizeInSight)
{
	std::vector<std::string> rows(7, "#" + std::string(38, '.') + "#");
	rows[0] = std::string(40, '#');
	rows[6] = std::string(40, '#');
	rows[3][2] = 'H';

	ScriptedOptions options;
	options.tilesPerDay = 3;
	options.sight = 4;
	ScriptedGame game(rows, options);
	ASSERT_TRUE(game.prizes().empty());

	Kingdom kingdom = makeKingdom();
	int seen = game.seenCount();
	for(int day = 0; day < 5; ++day)
	{
		const TurnReport report = kingdom.takeTurn(game);
		game.endDay();
		EXPECT_FALSE(report.events.empty());
		EXPECT_GT(game.seenCount(), seen);
		seen = game.seenCount();
	}
}

TEST(Kingdom, WalledInHeroDoesNothingAndDoesNotLoop)
{
	ScriptedOptions options;
	options.sight = 5;
	ScriptedGame game({
		"#####",
		"#.H.#",
		"#...#",
		"#####",
	}, options);
	Kingdom kingdom = makeKingdom();
	const TurnReport report = kingdom.takeTurn(game);
	EXPECT_TRUE(report.events.empty());
	EXPECT_EQ(report.rounds, 1);
	EXPECT_TRUE(game.commands().empty());
}

TEST(Kingdom, ArrivingForAGatherBuysTheRecruitsThenTakesThem)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	options.heroStrength = 500;
	options.garrison = 300;
	options.purse[Res::Gold] = 1000;
	RecruitOption recruit;
	recruit.level = 1;
	recruit.available = 10;
	recruit.unitCost[Res::Gold] = 100;
	recruit.unitStrength = 400;
	options.recruits = {recruit};
	ScriptedGame game({
		"#######",
		"#H..T.#",
		"#######",
	}, options);
	const ObjectId hero = game.idAt({1, 1, 0});
	const ObjectId town = game.idAt({4, 1, 0});

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	const auto & commands = game.commands();
	const auto recruitAt = std::find_if(commands.begin(), commands.end(), [](const Command & c) {
		return c.kind == Command::Kind::Recruit;
	});
	const auto garrisonAt = std::find_if(commands.begin(), commands.end(), [](const Command & c) {
		return c.kind == Command::Kind::Garrison;
	});
	ASSERT_NE(recruitAt, commands.end());
	ASSERT_NE(garrisonAt, commands.end());
	EXPECT_LT(recruitAt, garrisonAt);
	EXPECT_EQ(game.strengthOf(hero), 500 + 300 + 10 * 400);
	EXPECT_EQ(game.garrisonOf(town), 0);
}

TEST(Kingdom, ALostHeroIsReplacedByAHireAtTheStartOfTheTurn)
{
	ScriptedOptions options;
	options.sight = 20;
	options.canHire = true;
	options.hireCost[Res::Gold] = 500;
	options.hiredStrength = 300;
	options.purse[Res::Gold] = 1000;
	ScriptedGame game({
		"#####",
		"#.T.#",
		"#####",
	}, options);
	const ObjectId town = game.idAt({2, 1, 0});
	ASSERT_TRUE(game.heroes().empty());

	Kingdom kingdom = makeKingdom();
	const TurnReport report = kingdom.takeTurn(game);

	ASSERT_FALSE(report.events.empty());
	const Spent * spent = std::get_if<Spent>(&report.events.front());
	ASSERT_NE(spent, nullptr);
	EXPECT_EQ(spent->purchase, Purchase(Hire{town}));
	EXPECT_EQ(spent->done, 1);
	ASSERT_EQ(game.heroes().size(), 1u);
	EXPECT_EQ(game.heroes().front().strength, 300);
	EXPECT_EQ(game.purse()[Res::Gold], 500);
}
