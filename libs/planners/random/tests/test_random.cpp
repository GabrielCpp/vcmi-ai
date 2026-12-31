#include <gtest/gtest.h>

#include "vanguard/random/random.h"
#include "scripted_game.h"

namespace vanguard
{
namespace
{

Resources gold(int64_t amount)
{
	Resources r;
	r[Res::Gold] = amount;
	return r;
}

}

TEST(RandomPlannerTest, DeterministicForSameSeed)
{
	auto makeGame = []()
	{
		const std::vector<std::string> rows = {
			"T..g..",
			".H..M.",
			"...c..",
			"......",
		};
		ScriptedOptions opts;
		opts.purse = gold(5000);
		opts.builds.push_back({10, BuildKind::Income, gold(1000), 500, 0, 0, -1});
		opts.builds.push_back({11, BuildKind::Dwelling, gold(1000), 0, 1, 0, -1});
		opts.recruits.push_back({1, 5, gold(100), 50});
		opts.canHire = true;
		opts.hireCost = gold(2500);
		return ScriptedGame(rows, opts);
	};

	ScriptedGame g1 = makeGame();
	ScriptedGame g2 = makeGame();
	RandomPlanner p1({0xC0FFEEULL, 4, 3});
	RandomPlanner p2({0xC0FFEEULL, 4, 3});

	const TurnReport r1 = p1.takeTurn(g1);
	const TurnReport r2 = p2.takeTurn(g2);
	EXPECT_EQ(r1, r2);
	EXPECT_FALSE(r1.events.empty());
}

TEST(RandomPlannerTest, DifferentSeedsProduceDifferentSequences)
{
	auto makeGame = []()
	{
		const std::vector<std::string> rows = {
			"H.g.g.g.",
			"..g.g.g.",
			"..g.g.g.",
			"..g.g.g.",
		};
		ScriptedOptions opts;
		opts.purse = gold(5000);
		opts.tilesPerDay = 12;
		opts.sight = 10;
		return ScriptedGame(rows, opts);
	};

	bool sawDifference = false;
	for(uint64_t seed = 1; seed <= 8; ++seed)
	{
		ScriptedGame g1 = makeGame();
		ScriptedGame g2 = makeGame();
		RandomPlanner p1({seed, 4, 3});
		RandomPlanner p2({seed + 1000, 4, 3});
		if(p1.takeTurn(g1) != p2.takeTurn(g2))
		{
			sawDifference = true;
			break;
		}
	}
	EXPECT_TRUE(sawDifference);
}

TEST(RandomPlannerTest, HandlesEmptyGameGracefully)
{
	const std::vector<std::string> rows = {
		"...",
		"...",
	};
	ScriptedGame game(rows, {});
	RandomPlanner planner({42ULL});
	const TurnReport report = planner.takeTurn(game);
	EXPECT_TRUE(report.events.empty());
	EXPECT_EQ(report.rounds, 1);
}

}
