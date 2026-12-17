#include "scripted_game.h"
#include "vanguard/kingdom/foresight.h"

#include <gtest/gtest.h>

using namespace vanguard;

namespace
{

const std::vector<std::string> Road = {
	"########################################",
	"#H..g..g..g..g..g..g..g..g..g..g..g..g.#",
	"########################################",
};

const std::vector<std::string> GuardedHoard = {
	"##########",
	"#H..1.ccc#",
	"##########",
};

const std::vector<std::string> Scattered = {
	"############",
	"#Mg...g....#",
	"#..gg.H....#",
	"#g..M......#",
	"#........M.#",
	"############",
};

const std::vector<std::string> EmptyRoom = {
	"#####",
	"#H..#",
	"#####",
};

ScriptedOptions allSeen(int tilesPerDay, int64_t heroStrength)
{
	ScriptedOptions options;
	options.sight = 50;
	options.tilesPerDay = tilesPerDay;
	options.heroStrength = heroStrength;
	return options;
}

Foresight foresight(int days)
{
	return Foresight(makeKingdom(), std::make_unique<StrengthForecast>(), Yield{}, days);
}

Boon pace(double factor)
{
	Boon boon;
	boon.pace = factor;
	return boon;
}

Boon might(double factor)
{
	Boon boon;
	boon.might = factor;
	return boon;
}

Boon gold(int64_t daily)
{
	Boon boon;
	boon.dailyGold = daily;
	return boon;
}

}

TEST(Foresight, ProjectionSendsNoCommandToTheGame)
{
	ScriptedGame game(Road, allSeen(4, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	planner.choose(game, hero, {pace(1.5), might(1.5)});

	EXPECT_TRUE(game.commands().empty());
	EXPECT_EQ(game.day(), 0);
	EXPECT_EQ(game.purse(), Resources{});
}

TEST(Foresight, WorthGrowsWithPaceOnALongRoad)
{
	ScriptedGame game(Road, allSeen(4, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	const double slow = planner.worth(game, hero, Boon{});
	const double fast = planner.worth(game, hero, pace(1.5));

	EXPECT_DOUBLE_EQ(slow, 4 * 1000 + 1000 * GoldPerStrength);
	EXPECT_DOUBLE_EQ(fast, 6 * 1000 + 1000 * GoldPerStrength);
}

TEST(Foresight, HeroWithAFreeRoadAheadTakesPace)
{
	ScriptedGame game(Road, allSeen(4, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	EXPECT_EQ(planner.choose(game, hero, {might(1.5), pace(1.5)}).pick, 1u);
	EXPECT_EQ(planner.choose(game, hero, {pace(1.5), might(1.5)}).pick, 0u);
}

TEST(Foresight, HeroJustShortOfARichGuardTakesMight)
{
	ScriptedGame game(GuardedHoard, allSeen(8, 1400));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	EXPECT_EQ(planner.choose(game, hero, {pace(1.1), might(1.1)}).pick, 1u);
	EXPECT_GT(planner.worth(game, hero, might(1.1)), 3 * 1500.0);
	EXPECT_DOUBLE_EQ(planner.worth(game, hero, pace(1.1)), 1400 * GoldPerStrength);
}

TEST(Foresight, MightBeyondTheGuardAddsOnlyItsStrength)
{
	ScriptedGame game(GuardedHoard, allSeen(8, 3000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	const double plain = planner.worth(game, hero, Boon{});
	const double stronger = planner.worth(game, hero, might(1.1));

	EXPECT_GT(plain, 3 * 1500.0);
	EXPECT_LT(stronger - plain, 3000 * 0.1 * GoldPerStrength + 200);
}

TEST(Foresight, DailyGoldIsWorthTheProjectedDays)
{
	ScriptedGame game(EmptyRoom, allSeen(8, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	EXPECT_DOUBLE_EQ(planner.worth(game, hero, gold(125)) - planner.worth(game, hero, Boon{}), 3 * 125.0);
}

TEST(Foresight, EqualOffersKeepTheFirst)
{
	ScriptedGame game(Road, allSeen(4, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	EXPECT_EQ(planner.choose(game, hero, {Boon{}, Boon{}}).pick, 0u);
	EXPECT_EQ(planner.choose(game, hero, {Boon{}, pace(1.5)}).pick, 1u);
}

TEST(Foresight, FasterHeroLiftsMoreFog)
{
	std::vector<std::string> field(30, "#" + std::string(28, '.') + "#");
	field.front() = std::string(30, '#');
	field.back() = std::string(30, '#');
	field[15][15] = 'H';
	ScriptedOptions options;
	options.sight = 2;
	options.tilesPerDay = 4;
	ScriptedGame game(field, options);
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	EXPECT_GT(planner.worth(game, hero, pace(2.0)), planner.worth(game, hero, Boon{}));
}

TEST(Foresight, MineTakenInProjectionPaysToTheHorizon)
{
	ScriptedGame game({"#####", "#H.M#", "#####"}, allSeen(8, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);
	Yield yield;

	EXPECT_DOUBLE_EQ(planner.worth(game, hero, Boon{}), 250.0 * 3 + 250.0 * (yield.horizonDays - 3) + 1000 * GoldPerStrength);
}

TEST(Foresight, BoonIsNeverWorthLessThanNone)
{
	ScriptedGame game(Scattered, allSeen(3, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);
	const Boon quicker = pace(1.0 + 1.0 / 3);

	ASSERT_LT(planner.worth(game, hero, quicker), planner.worth(game, hero, Boon{}));

	const Choice choice = planner.choose(game, hero, {Boon{}, quicker});

	EXPECT_DOUBLE_EQ(choice.worth[1], choice.worth[0]);
	EXPECT_EQ(choice.pick, 1u);
}

TEST(Foresight, DailyGoldStillCountsWhenTheProjectionFallsShort)
{
	ScriptedGame game(Scattered, allSeen(3, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);
	Boon quickAndPaid = pace(1.0 + 1.0 / 3);
	quickAndPaid.dailyGold = 100;

	const Choice choice = planner.choose(game, hero, {Boon{}, quickAndPaid});

	EXPECT_GE(choice.worth[1], choice.worth[0] + 3 * 100.0);
}

TEST(Foresight, OnATieTheLargerBoonWins)
{
	ScriptedGame game(EmptyRoom, allSeen(8, 1000));
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	EXPECT_EQ(planner.choose(game, hero, {Boon{}, pace(1.5)}).pick, 1u);
	EXPECT_EQ(planner.choose(game, hero, {pace(1.5), Boon{}}).pick, 0u);
}

TEST(Foresight, ProjectionPlaysAnUpgradeAtHome)
{
	ScriptedOptions options = allSeen(8, 1000);
	options.purse[Res::Gold] = 1000;
	ScriptedGame game({"#####", "#HT.#", "#####"}, options);
	const ObjectId hero = game.heroes().front().id;
	Foresight planner = foresight(3);

	const double plain = planner.worth(game, hero, Boon{});
	UpgradeOption option;
	option.holder = hero;
	option.count = 10;
	option.cost[Res::Gold] = 400;
	option.gain = 2000;
	game.offerUpgrade(game.towns().front().id, option);

	EXPECT_DOUBLE_EQ(planner.worth(game, hero, Boon{}) - plain, 2000 * GoldPerStrength - 400);
}

TEST(Foresight, WorthCountsTheTroopsBoughtIntoATown)
{
	ScriptedOptions options = allSeen(8, 100000);
	options.purse[Res::Gold] = 1000;
	ScriptedGame plain({"#####", "#HT.#", "#####"}, options);
	RecruitOption recruit;
	recruit.level = 1;
	recruit.available = 10;
	recruit.unitCost[Res::Gold] = 100;
	recruit.unitStrength = 300;
	options.recruits = {recruit};
	ScriptedGame stocked({"#####", "#HT.#", "#####"}, options);
	Foresight planner = foresight(3);

	const double without = planner.worth(plain, plain.heroes().front().id, Boon{});
	const double with = planner.worth(stocked, stocked.heroes().front().id, Boon{});

	EXPECT_DOUBLE_EQ(with - without, 3000 * GoldPerStrength - 1000);
}
