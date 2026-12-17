#include "scripted_game.h"
#include "vanguard/kingdom/judgement.h"
#include "vanguard/kingdom/sight.h"

#include <gtest/gtest.h>

using namespace vanguard;

TEST(Sight, ThreeRoomsJoinedByTwoGuards)
{
	ScriptedOptions options;
	options.sight = 20;
	ScriptedGame game({
		"###############",
		"#g.....w......#",
		"#...1.....2...#",
		"#......H.....c#",
		"###############",
	}, options);
	const Land land = survey(game);

	ASSERT_EQ(land.territories.size(), 3u);
	ASSERT_EQ(land.gates.size(), 2u);

	const ObjectId smallGuard = game.idAt({4, 2, 0});
	const ObjectId bigGuard = game.idAt({10, 2, 0});
	ASSERT_NE(land.gate(smallGuard), nullptr);
	ASSERT_NE(land.gate(bigGuard), nullptr);
	EXPECT_EQ(land.gate(smallGuard)->territories, (std::vector<int>{0, 1}));
	EXPECT_EQ(land.gate(bigGuard)->territories, (std::vector<int>{1, 2}));
	EXPECT_EQ(land.gate(smallGuard)->strength, 1000);
	EXPECT_EQ(land.gate(bigGuard)->strength, 2000);
	EXPECT_EQ(land.gate(smallGuard)->frontier, 0);
	EXPECT_EQ(land.gate(12345), nullptr);

	EXPECT_EQ(land.territory(0).prizes, (std::vector<ObjectId>{game.idAt({1, 1, 0})}));
	EXPECT_EQ(land.territory(1).prizes, (std::vector<ObjectId>{game.idAt({7, 1, 0})}));
	EXPECT_EQ(land.territory(2).prizes, (std::vector<ObjectId>{game.idAt({13, 3, 0})}));
	EXPECT_EQ(land.territory(1).gates, (std::vector<ObjectId>{smallGuard, bigGuard}));

	EXPECT_EQ(land.territoryAt({1, 1, 0}), 0);
	EXPECT_EQ(land.territoryAt({7, 3, 0}), 1);
	EXPECT_EQ(land.territoryAt({13, 1, 0}), 2);
	EXPECT_EQ(land.territoryAt({4, 2, 0}), -1);
	EXPECT_EQ(land.territoryAt({0, 0, 0}), -1);
	EXPECT_EQ(land.territoryAt({99, 0, 0}), -1);
}

TEST(Sight, PrizeOnWatchedTileIsItsGuardsLoot)
{
	ScriptedOptions options;
	options.sight = 20;
	ScriptedGame game({
		"#########",
		"#.H.2g..#",
		"#.......#",
		"#########",
	}, options);
	const Land land = survey(game);
	const ObjectId prize = game.idAt({5, 1, 0});
	EXPECT_TRUE(land.holds(prize));
	for(const Territory & t : land.territories)
		EXPECT_TRUE(t.prizes.empty());
	const Gate * gate = land.gate(game.idAt({4, 1, 0}));
	ASSERT_NE(gate, nullptr);
	EXPECT_EQ(gate->loot, (std::vector<ObjectId>{prize}));

	const Yield yield;
	const std::vector<Prize> prizes = game.prizes();
	const std::set<int> reachable{land.territoryAt({2, 1, 0})};
	EXPECT_GT(yield.behind(*gate, land.territoryAt({2, 1, 0}), land, prizes, 0.0, reachable), 0.0);
}

TEST(Sight, FrontierCountsTilesTouchingUnseen)
{
	ScriptedOptions options;
	options.sight = 2;
	ScriptedGame game({
		"..........",
		"....H.....",
		"..........",
	}, options);
	const Land land = survey(game);
	ASSERT_EQ(land.territories.size(), 1u);
	EXPECT_GT(land.territories[0].frontier, 0);
	EXPECT_EQ(land.territories[0].tiles.front(), (Tile{2, 0, 0}));
}
