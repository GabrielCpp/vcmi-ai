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
	options.heroStrength = 6000;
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
	recruit.unitStrength = 550;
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

TEST(Kingdom, AHeroAtTheTownBuysTroopsBeforeTheIncomeBuildingTakesTheGold)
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
	BuildOption hall;
	hall.id = 11;
	hall.kind = BuildKind::Income;
	hall.cost[Res::Gold] = 1000;
	hall.dailyGold = 500;
	options.builds = {hall};
	ScriptedGame game({
		"#######",
		"#H..T.#",
		"#######",
	}, options);
	const ObjectId hero = game.idAt({1, 1, 0});

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	const auto & commands = game.commands();
	EXPECT_TRUE(std::none_of(commands.begin(), commands.end(), [](const Command & c) {
		return c.kind == Command::Kind::Build;
	}));
	EXPECT_EQ(game.strengthOf(hero), 500 + 10 * 400);
}

TEST(Kingdom, WithNoHeroToCarryTroopsTheIncomeBuildingTakesTheGold)
{
	ScriptedOptions options;
	options.sight = 20;
	options.purse[Res::Gold] = 1000;
	RecruitOption recruit;
	recruit.level = 1;
	recruit.available = 10;
	recruit.unitCost[Res::Gold] = 100;
	recruit.unitStrength = 400;
	options.recruits = {recruit};
	BuildOption hall;
	hall.id = 11;
	hall.kind = BuildKind::Income;
	hall.cost[Res::Gold] = 1000;
	hall.dailyGold = 500;
	options.builds = {hall};
	ScriptedGame game({
		"#####",
		"#.T.#",
		"#####",
	}, options);

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	const auto & commands = game.commands();
	EXPECT_TRUE(std::any_of(commands.begin(), commands.end(), [](const Command & c) {
		return c.kind == Command::Kind::Build && c.a == 11;
	}));
	EXPECT_TRUE(std::none_of(commands.begin(), commands.end(), [](const Command & c) {
		return c.kind == Command::Kind::Recruit;
	}));
}

namespace
{

ScriptedOptions dwellingOptions()
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	options.heroStrength = 500;
	options.purse[Res::Gold] = 1000;
	RecruitOption recruit;
	recruit.level = 0;
	recruit.available = 5;
	recruit.unitCost[Res::Gold] = 100;
	recruit.unitStrength = 300;
	options.dwellingRecruits = {recruit};
	return options;
}

}

TEST(Kingdom, AHeroWalksToADwellingFlagsItAndBuysItsCreatures)
{
	ScriptedGame game({
		"#######",
		"#H..D.#",
		"#######",
	}, dwellingOptions());
	const ObjectId hero = game.idAt({1, 1, 0});

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	EXPECT_EQ(game.strengthOf(hero), 500 + 5 * 300);
	EXPECT_EQ(game.purse()[Res::Gold], 500);
	ASSERT_EQ(game.dwellings().size(), 1u);
	EXPECT_EQ(game.dwellings().front().owner, Owner::Us);
}

TEST(Kingdom, ADwellingWithFreeCreaturesIsWorthTheWalkWithAnEmptyPurse)
{
	ScriptedOptions options = dwellingOptions();
	options.purse = Resources{};
	options.dwellingRecruits.front().unitCost = Resources{};
	ScriptedGame game({
		"#######",
		"#H..D.#",
		"#######",
	}, options);
	const ObjectId hero = game.idAt({1, 1, 0});

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	EXPECT_EQ(game.strengthOf(hero), 500 + 5 * 300);
}

TEST(Kingdom, ADwellingTheGoldCannotBuyFromDrawsNoHero)
{
	ScriptedOptions options = dwellingOptions();
	options.purse = Resources{};
	ScriptedGame game({
		"#######",
		"#H..D.#",
		"#######",
	}, options);

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	EXPECT_TRUE(game.commands().empty());
	EXPECT_EQ(game.dwellings().front().owner, Owner::None);
}

TEST(Kingdom, ADwellingWhoseGuardWouldWinIsLeftAlone)
{
	ScriptedOptions options = dwellingOptions();
	options.dwellingGuard = 5000;
	ScriptedGame game({
		"#######",
		"#H..D.#",
		"#######",
	}, options);
	const ObjectId hero = game.idAt({1, 1, 0});

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	EXPECT_TRUE(game.heroAlive(hero));
	EXPECT_EQ(game.strengthOf(hero), 500);
	EXPECT_EQ(game.dwellings().front().owner, Owner::None);
}

TEST(Kingdom, AnOwnedDwellingIsVisitedAgainOnceItRefills)
{
	ScriptedGame game({
		"#######",
		"#H..D.#",
		"#######",
	}, dwellingOptions());
	const ObjectId hero = game.idAt({1, 1, 0});
	const ObjectId dwelling = game.idAt({4, 1, 0});

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 2);
	EXPECT_EQ(game.strengthOf(hero), 500 + 5 * 300);

	game.refill(dwelling, 0, 2);
	play(kingdom, game, 1);

	EXPECT_EQ(game.strengthOf(hero), 500 + 7 * 300);
}

TEST(Kingdom, ASecondHeroIsHiredTheSameDayOnceTheFirstHasLeftTheTown)
{
	std::vector<std::string> rows(7, "#" + std::string(38, '.') + "#");
	rows[0] = std::string(40, '#');
	rows[6] = std::string(40, '#');
	rows[3][2] = 'T';

	ScriptedOptions options;
	options.tilesPerDay = 3;
	options.sight = 4;
	options.canHire = true;
	options.hireCost[Res::Gold] = 500;
	options.hiredStrength = 300;
	options.purse[Res::Gold] = 1000;
	ScriptedGame game(rows, options);
	ASSERT_TRUE(game.heroes().empty());

	Kingdom kingdom = makeKingdom();
	kingdom.takeTurn(game);

	EXPECT_EQ(game.heroes().size(), 2u);
	EXPECT_EQ(game.purse()[Res::Gold], 0);
}

TEST(Kingdom, SpareResourcesAreSoldAndTheGoldHiresAHeroTheSameDay)
{
	std::vector<std::string> rows(7, "#" + std::string(38, '.') + "#");
	rows[0] = std::string(40, '#');
	rows[6] = std::string(40, '#');
	rows[3][2] = 'T';

	ScriptedOptions options;
	options.tilesPerDay = 3;
	options.sight = 4;
	options.canHire = true;
	options.hireCost[Res::Gold] = 500;
	options.salePrices[Res::Wood] = 25;
	options.stillToBuild[Res::Wood] = 10;
	options.purse[Res::Wood] = 30;
	ScriptedGame game(rows, options);

	Kingdom kingdom = makeKingdom();
	const TurnReport report = kingdom.takeTurn(game);

	EXPECT_EQ(game.purse()[Res::Wood], 10);
	EXPECT_EQ(game.heroes().size(), 1u);
	ASSERT_FALSE(report.events.empty());
	const Event sold = Sold{Sale{Res::Wood, 20}, true};
	EXPECT_EQ(report.events.front(), sold);
}

TEST(Kingdom, NothingIsSoldWithoutAMarket)
{
	std::vector<std::string> rows(7, "#" + std::string(38, '.') + "#");
	rows[0] = std::string(40, '#');
	rows[6] = std::string(40, '#');
	rows[3][2] = 'T';

	ScriptedOptions options;
	options.purse[Res::Wood] = 30;
	ScriptedGame game(rows, options);

	Kingdom kingdom = makeKingdom();
	kingdom.takeTurn(game);

	EXPECT_EQ(game.purse()[Res::Wood], 30);
	for(const Command & command : game.commands())
		EXPECT_NE(command.kind, Command::Kind::Sell);
}

TEST(Kingdom, UpgradesTheTroopsOfTheHeroThatComesHome)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	options.heroStrength = 1000;
	options.garrison = 300;
	options.purse[Res::Gold] = 700;
	ScriptedGame game({
		"######",
		"#H.T.#",
		"######",
	}, options);
	const ObjectId hero = game.idAt({1, 1, 0});
	const ObjectId town = game.idAt({3, 1, 0});
	UpgradeOption carried;
	carried.holder = hero;
	carried.slot = 2;
	carried.count = 12;
	carried.cost[Res::Gold] = 400;
	carried.gain = 900;
	UpgradeOption housed;
	housed.slot = 0;
	housed.count = 5;
	housed.cost[Res::Gold] = 200;
	housed.gain = 250;
	game.offerUpgrade(town, carried);
	game.offerUpgrade(town, housed);

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	std::vector<Spent> spent;
	for(const TurnReport & report : reports)
		for(const Event & event : report.events)
			if(const Spent * s = std::get_if<Spent>(&event))
				spent.push_back(*s);
	ASSERT_EQ(spent.size(), 2u);
	EXPECT_EQ(spent[0], (Spent{Upgrade{town, hero, 2}, 12}));
	EXPECT_EQ(spent[1], (Spent{Upgrade{town, NoObject, 0}, 5}));
	EXPECT_EQ(game.strengthOf(hero), 1000 + 900 + 300 + 250);
	EXPECT_EQ(game.garrisonOf(town), 0);
	EXPECT_EQ(game.purse()[Res::Gold], 100);
	EXPECT_TRUE(game.towns().front().upgrades.empty());
}

namespace
{

ScriptedOptions farFromHome(int64_t goldInPurse)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	options.heroStrength = 100000;
	options.purse[Res::Gold] = goldInPurse;
	RecruitOption recruit;
	recruit.level = 1;
	recruit.available = 5;
	recruit.unitCost[Res::Gold] = 100;
	recruit.unitStrength = 10;
	options.recruits = {recruit};
	return options;
}

const std::vector<std::string> LongRoad = {
	"##############",
	"#T..........H#",
	"##############",
};

}

TEST(Kingdom, BuysTheTroopsOnOfferWithNoHeroInTown)
{
	ScriptedGame game(LongRoad, farFromHome(700));
	const ObjectId town = game.idAt({1, 1, 0});

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	EXPECT_EQ(game.garrisonOf(town), 50);
	EXPECT_EQ(game.purse()[Res::Gold], 200);
}

TEST(Kingdom, KeepsTheGoldAnIncomeBuildingWaitsFor)
{
	ScriptedOptions options = farFromHome(700);
	BuildOption hall;
	hall.id = 11;
	hall.kind = BuildKind::Income;
	hall.cost[Res::Gold] = 1000;
	hall.dailyGold = 500;
	options.builds = {hall};
	ScriptedGame game(LongRoad, options);
	const ObjectId town = game.idAt({1, 1, 0});

	Kingdom kingdom = makeKingdom();
	play(kingdom, game, 1);

	EXPECT_EQ(game.garrisonOf(town), 0);
	EXPECT_EQ(game.purse()[Res::Gold], 700);
}

TEST(Kingdom, DoesNotSendTwoHeroesToTheSameTargetAcrossRounds)
{
	ScriptedOptions options;
	options.tilesPerDay = 2;
	options.sight = 20;
	ScriptedGame game({
		"###############",
		"#H.....c......#",
		"#H............#",
		"###############",
	}, options);
	const ObjectId chest = game.idAt({7, 1, 0});

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	int chestSteps = 0;
	for(const Step & step : stepsOf(reports))
		if(step.aim.kind == AimKind::Collect && step.aim.target == chest)
			++chestSteps;
	EXPECT_EQ(chestSteps, 1);
}

TEST(Kingdom, EvadesStrongerEnemyHeroInsteadOfWalkingCloser)
{
	struct EnemyGame : ScriptedGame
	{
		Prize enemy;
		EnemyGame(const std::vector<std::string> & rows, const ScriptedOptions & options, Prize foe)
			: ScriptedGame(rows, options)
			, enemy(foe)
		{
		}
		std::vector<Prize> prizes() const override
		{
			auto list = ScriptedGame::prizes();
			list.push_back(enemy);
			return list;
		}
	};

	ScriptedOptions options;
	options.heroStrength = 5000;
	options.tilesPerDay = 2;
	options.sight = 20;
	Prize foe;
	foe.id = 9001;
	foe.tile = {8, 1, 0};
	foe.kind = PrizeKind::Hero;
	foe.owner = Owner::Other;
	foe.ownGuard = 20000;
	EnemyGame game({
		"###############",
		"#c...H..c..c..#",
		"###############",
	}, options, foe);
	const ObjectId safeChest = game.idAt({1, 1, 0});
	const ObjectId dangerChest = game.idAt({11, 1, 0});

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	bool pickedSafe = false;
	bool pickedDanger = false;
	for(const Step & step : stepsOf(reports))
	{
		if(step.aim.target == safeChest)
			pickedSafe = true;
		if(step.aim.target == dangerChest)
			pickedDanger = true;
	}
	EXPECT_TRUE(pickedSafe);
	EXPECT_FALSE(pickedDanger);
}

TEST(Kingdom, DoesNotMoveCloserToStrongerEnemyWhenAllAimsIncurDanger)
{
	struct EnemyGame : ScriptedGame
	{
		Prize enemy;
		EnemyGame(const std::vector<std::string> & rows, const ScriptedOptions & options, Prize foe)
			: ScriptedGame(rows, options)
			, enemy(foe)
		{
		}
		std::vector<Prize> prizes() const override
		{
			auto list = ScriptedGame::prizes();
			list.push_back(enemy);
			return list;
		}
	};

	ScriptedOptions options;
	options.heroStrength = 5000;
	options.tilesPerDay = 2;
	options.sight = 20;
	Prize foe;
	foe.id = 9002;
	foe.tile = {8, 1, 0};
	foe.kind = PrizeKind::Hero;
	foe.owner = Owner::Other;
	foe.ownGuard = 20000;
	EnemyGame game({
		"###############",
		"#...H..c..c...#",
		"###############",
	}, options, foe);
	const ObjectId saferChest = game.idAt({7, 1, 0});
	const ObjectId closerChest = game.idAt({10, 1, 0});

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	bool pickedSafer = false;
	bool pickedCloser = false;
	for(const Step & step : stepsOf(reports))
	{
		if(step.aim.target == saferChest)
			pickedSafer = true;
		if(step.aim.target == closerChest)
			pickedCloser = true;
	}
	EXPECT_FALSE(pickedSafer);
	EXPECT_FALSE(pickedCloser);
}

TEST(Kingdom, DoesNotMarchIntoLethalEnemyForHighValueTarget)
{
	struct HighValueEnemyGame : ScriptedGame
	{
		Prize enemy;
		Prize target;
		HighValueEnemyGame(const std::vector<std::string> & rows, const ScriptedOptions & opts, Prize foe, Prize tgt)
			: ScriptedGame(rows, opts)
			, enemy(foe)
			, target(tgt)
		{
		}
		std::vector<Prize> prizes() const override
		{
			auto list = ScriptedGame::prizes();
			list.push_back(enemy);
			list.push_back(target);
			return list;
		}
	};

	ScriptedOptions options;
	options.heroStrength = 10000;
	options.tilesPerDay = 4;
	options.sight = 20;
	Prize foe;
	foe.id = 9004;
	foe.tile = {10, 1, 0};
	foe.kind = PrizeKind::Hero;
	foe.owner = Owner::Other;
	foe.ownGuard = 20000;
	Prize highValue;
	highValue.id = 9005;
	highValue.tile = {8, 1, 0};
	highValue.kind = PrizeKind::Pile;
	highValue.once[Res::Gold] = 50000;
	HighValueEnemyGame richGame({
		"#############",
		"#H..........#",
		"#############",
	}, options, foe, highValue);
	const ObjectId highValueTarget = highValue.id;

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, richGame, 1);

	bool pickedTarget = false;
	for(const Step & step : stepsOf(reports))
	{
		if(step.aim.target == highValueTarget)
			pickedTarget = true;
	}
	EXPECT_FALSE(pickedTarget);
}

TEST(Kingdom, DoesNotEndTurnInEnemyReachOnWayToFarTarget)
{
	struct HighValueEnemyGame : ScriptedGame
	{
		Prize enemy;
		Prize target;
		HighValueEnemyGame(const std::vector<std::string> & rows, const ScriptedOptions & opts, Prize foe, Prize tgt)
			: ScriptedGame(rows, opts)
			, enemy(foe)
			, target(tgt)
		{
		}
		std::vector<Prize> prizes() const override
		{
			auto list = ScriptedGame::prizes();
			list.push_back(enemy);
			list.push_back(target);
			return list;
		}
	};

	ScriptedOptions options;
	options.heroStrength = 10000;
	options.tilesPerDay = 4;
	options.sight = 25;
	Prize foe;
	foe.id = 9006;
	foe.tile = {7, 2, 0};
	foe.kind = PrizeKind::Hero;
	foe.owner = Owner::Other;
	foe.ownGuard = 20000;
	Prize farTarget;
	farTarget.id = 9007;
	farTarget.tile = {17, 1, 0};
	farTarget.kind = PrizeKind::Pile;
	farTarget.once[Res::Gold] = 50000;
	HighValueEnemyGame game({
		"####################",
		"#H.................#",
		"#..................#",
		"####################",
	}, options, foe, farTarget);

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	bool pickedTarget = false;
	for(const Step & step : stepsOf(reports))
	{
		if(step.aim.target == farTarget.id)
			pickedTarget = true;
	}
	EXPECT_FALSE(pickedTarget);
}

TEST(Kingdom, DoesNotEndTurnInEnemyReachAlongDetouredPath)
{
	struct DetourEnemyGame : ScriptedGame
	{
		Prize enemy;
		Prize target;
		DetourEnemyGame(const std::vector<std::string> & rows, const ScriptedOptions & opts, Prize foe, Prize tgt)
			: ScriptedGame(rows, opts)
			, enemy(foe)
			, target(tgt)
		{
		}
		std::vector<Prize> prizes() const override
		{
			auto list = ScriptedGame::prizes();
			list.push_back(enemy);
			list.push_back(target);
			return list;
		}
	};

	ScriptedOptions options;
	options.heroStrength = 10000;
	options.tilesPerDay = 4;
	options.sight = 25;
	Prize foe;
	foe.id = 9008;
	foe.tile = {1, 8, 0};
	foe.kind = PrizeKind::Hero;
	foe.owner = Owner::Other;
	foe.ownGuard = 20000;
	Prize farTarget;
	farTarget.id = 9009;
	farTarget.tile = {12, 1, 0};
	farTarget.kind = PrizeKind::Pile;
	farTarget.once[Res::Gold] = 50000;
	DetourEnemyGame game({
		"##############",
		"#H#..........#",
		"#.#..........#",
		"#.#..........#",
		"#.#..........#",
		"#.#..........#",
		"#.#..........#",
		"#............#",
		"#............#",
		"##############",
	}, options, foe, farTarget);

	const std::vector<Hero> heroes = game.heroes();
	ASSERT_EQ(heroes.size(), 1u);
	EXPECT_EQ(game.turnEndTile(heroes[0].id, farTarget.tile), (Tile{1, 5, 0}));

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	bool pickedTarget = false;
	for(const Step & step : stepsOf(reports))
	{
		if(step.aim.target == farTarget.id)
			pickedTarget = true;
	}
	EXPECT_FALSE(pickedTarget);
}

TEST(Kingdom, DoesNotDoubleCountTargetEnemyDangerWhenAttacking)
{
	struct EnemyGame : ScriptedGame
	{
		Prize enemy;
		EnemyGame(const std::vector<std::string> & rows, const ScriptedOptions & options, Prize foe)
			: ScriptedGame(rows, options)
			, enemy(foe)
		{
		}
		std::vector<Prize> prizes() const override
		{
			auto list = ScriptedGame::prizes();
			list.push_back(enemy);
			return list;
		}
	};

	ScriptedOptions options;
	options.heroStrength = 10000;
	options.tilesPerDay = 4;
	options.sight = 20;
	Prize foe;
	foe.id = 9003;
	foe.tile = {4, 1, 0};
	foe.kind = PrizeKind::Hero;
	foe.owner = Owner::Other;
	foe.ownGuard = 6000;
	foe.once[Res::Gold] = 1000;
	EnemyGame game({
		"##########",
		"#H.......#",
		"##########",
	}, options, foe);

	Kingdom kingdom = makeKingdom();
	const std::vector<TurnReport> reports = play(kingdom, game, 1);

	bool attacked = false;
	for(const Step & step : stepsOf(reports))
	{
		if(step.aim.kind == AimKind::Collect && step.aim.target == foe.id)
		{
			attacked = true;
			EXPECT_NEAR(step.aim.losses, 0.2 * 10000.0 * GoldPerStrength, 1e-6);
		}
	}
	EXPECT_TRUE(attacked);
}

TEST(Kingdom, ExecutesCarryBeforeReceiverMovesAndReplansReceiver)
{
	struct CarryOrderGame : ScriptedGame
	{
		Hero courier;
		Hero leader;
		std::vector<std::string> log;
		CarryOrderGame(const std::vector<std::string> & rows, const ScriptedOptions & options, Hero c, Hero l)
			: ScriptedGame(rows, options)
			, courier(c)
			, leader(l)
		{
		}
		std::vector<Hero> heroes() const override
		{
			return {courier, leader};
		}
		MoveResult carry(ObjectId, ObjectId) override
		{
			log.push_back("carry");
			leader.strength += courier.cargoStrength;
			courier.cargoStrength = 0;
			courier.movePoints = 0;
			return MoveResult::Arrived;
		}
		MoveResult moveToward(ObjectId hero, Tile) override
		{
			log.push_back("move");
			if(hero == leader.id)
				leader.movePoints = 0;
			return MoveResult::OnTheWay;
		}
		std::optional<double> daysTo(ObjectId, Tile) const override
		{
			return 0.5;
		}
	};

	struct StubSource : AimSource
	{
		ObjectId courierId;
		ObjectId leaderId;
		std::vector<Aim> propose(const Hero & hero, const Situation &) const override
		{
			if(hero.id == courierId && hero.cargoStrength > 0)
			{
				Aim aim;
				aim.kind = AimKind::Carry;
				aim.hero = courierId;
				aim.target = leaderId;
				aim.tile = {3, 1, 0};
				aim.days = 0.5;
				aim.worth = 100.0;
				return {aim};
			}
			if(hero.id == leaderId)
			{
				Aim aim;
				aim.kind = AimKind::Explore;
				aim.hero = leaderId;
				aim.target = NoObject;
				aim.tile = {6, 1, 0};
				aim.days = 0.5;
				aim.worth = 1000.0;
				return {aim};
			}
			return {};
		}
	};

	Hero c;
	c.id = 101;
	c.tile = {2, 1, 0};
	c.strength = 2000;
	c.cargoStrength = 1500;
	c.level = 1;
	c.movePoints = 100;

	Hero l;
	l.id = 102;
	l.tile = {3, 1, 0};
	l.strength = 5000;
	l.level = 5;
	l.movePoints = 100;

	ScriptedOptions options;
	options.sight = 20;
	CarryOrderGame game({
		"########",
		"#..HH..#",
		"########",
	}, options, c, l);

	std::vector<std::unique_ptr<AimSource>> sources;
	auto stub = std::make_unique<StubSource>();
	stub->courierId = c.id;
	stub->leaderId = l.id;
	sources.push_back(std::move(stub));

	Kingdom kingdom(std::make_unique<StrengthForecast>(1.5), Yield{}, std::move(sources));
	const TurnReport report = kingdom.takeTurn(game);

	ASSERT_GE(game.log.size(), 2u);
	EXPECT_EQ(game.log[0], "carry");
	EXPECT_EQ(game.log[1], "move");
	EXPECT_EQ(game.leader.strength, 6500);
	EXPECT_GE(report.rounds, 2);
}

TEST(CarrySource, CreditsUnlockingEnemyHeroFight)
{
	ScriptedOptions options;
	options.tilesPerDay = 4;
	options.sight = 20;
	ScriptedGame game({
		"##########",
		"#..H.H...#",
		"##########",
	}, options);

	const std::vector<Hero> base = game.heroes();
	ASSERT_EQ(base.size(), 2u);
	std::vector<Hero> heroes = base;
	heroes[0].strength = 4000;
	heroes[0].cargoStrength = 4000;
	heroes[0].level = 1;
	heroes[1].strength = 10000;
	heroes[1].level = 5;

	Prize enemy;
	enemy.id = 301;
	enemy.kind = PrizeKind::Hero;
	enemy.owner = Owner::Other;
	enemy.tile = {7, 1, 0};
	enemy.ownGuard = 8000;

	Town town;
	town.id = 401;
	town.tile = {2, 1, 0};
	town.garrisonStrength = 1000;

	const Land land = survey(game);
	const StrengthForecast forecast(1.5);
	Yield yield;
	yield.horizonDays = 28;
	std::vector<Guard> guards;
	std::vector<Town> towns{town};
	std::vector<Dwelling> dwellings;
	std::set<Ban> banned;

	CarrySource source;
	const Situation withoutEnemy{game, land, {}, guards, towns, dwellings, heroes, {}, forecast, yield, banned};
	const Situation withEnemy{game, land, {enemy}, guards, towns, dwellings, heroes, {}, forecast, yield, banned};

	const auto aimsWithout = source.propose(heroes[0], withoutEnemy);
	const auto aimsWith = source.propose(heroes[0], withEnemy);

	ASSERT_EQ(aimsWithout.size(), 1u);
	ASSERT_EQ(aimsWith.size(), 1u);
	EXPECT_GT(aimsWith[0].worth, aimsWithout[0].worth);
}
