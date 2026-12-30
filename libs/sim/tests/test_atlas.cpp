#include "world.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

int costOf(const Atlas & atlas, Node from, Node to)
{
	const Way * way = atlas.way(from, to);
	return way ? way->cost : -1;
}

}

TEST(Atlas, StraightGrassCostsAHundredATile)
{
	Start start = grass(10, 3);
	addHero(start, 0, 0);
	int a = addPlace(start, 5, 0);
	Atlas atlas(start, quiet());
	EXPECT_EQ(costOf(atlas, atlas.campNode(0), atlas.placeNode(a)), 500);
}

TEST(Atlas, ADiagonalCostsOneHundredFortyOne)
{
	Start start = grass(10, 10);
	addHero(start, 0, 0);
	int a = addPlace(start, 3, 3);
	Atlas atlas(start, quiet());
	EXPECT_EQ(costOf(atlas, atlas.campNode(0), atlas.placeNode(a)), 3 * 141);
}

TEST(Atlas, ARoadUnderBothTilesCostsSeventyFive)
{
	Start start = grass(10, 3);
	addHero(start, 0, 0);
	int a = addPlace(start, 5, 0);
	for(int x = 0; x <= 5; ++x)
		start.ground.road[start.ground.index({x, 0, 0})] = 75;
	Atlas atlas(start, quiet());
	EXPECT_EQ(costOf(atlas, atlas.campNode(0), atlas.placeNode(a)), 5 * 75);
}

TEST(Atlas, ABlockedWallForcesTheDetourCost)
{
	Start start = grass(7, 5);
	addHero(start, 0, 0);
	int a = addPlace(start, 4, 0);
	for(int y = 0; y < 4; ++y)
		start.ground.step[start.ground.index({2, y, 0})] = 0;
	Atlas atlas(start, quiet());
	EXPECT_EQ(costOf(atlas, atlas.campNode(0), atlas.placeNode(a)), 2 * (2 * 141 + 2 * 100));
}

TEST(Atlas, APlaceClosedFromAboveIsEnteredFromItsSide)
{
	Start start = grass(5, 5);
	addHero(start, 2, 0);
	int a = addPlace(start, 2, 2);
	closeAbove(start, 2, 2);
	Atlas atlas(start, quiet());
	EXPECT_EQ(costOf(atlas, atlas.campNode(0), atlas.placeNode(a)), 141 + 100 + 100);
}

TEST(Atlas, AHeroOnAPlaceClosedFromAboveLeavesByItsSide)
{
	Start start = grass(5, 5);
	addPlace(start, 2, 2);
	closeAbove(start, 2, 2);
	addHero(start, 2, 2);
	int b = addPlace(start, 2, 0);
	Atlas atlas(start, quiet());
	EXPECT_EQ(costOf(atlas, atlas.campNode(0), atlas.placeNode(b)), 100 + 100 + 141);
}

TEST(Atlas, APlaceWalledBelowAndClosedFromAboveHasNoWay)
{
	Start start = grass(5, 3);
	addHero(start, 2, 0);
	int a = addPlace(start, 2, 1);
	closeAbove(start, 2, 1);
	for(int x = 0; x < 5; ++x)
		start.ground.step[start.ground.index({x, 2, 0})] = 0;
	start.ground.step[start.ground.index({1, 1, 0})] = 0;
	start.ground.step[start.ground.index({3, 1, 0})] = 0;
	Atlas atlas(start, quiet());
	EXPECT_EQ(atlas.way(atlas.campNode(0), atlas.placeNode(a)), nullptr);
}

TEST(Atlas, APathNeverPassesThroughAnotherPlacesTile)
{
	Start start = grass(5, 1);
	addHero(start, 0, 0);
	int a = addPlace(start, 2, 0);
	int b = addPlace(start, 4, 0);
	Atlas atlas(start, quiet());
	EXPECT_EQ(costOf(atlas, atlas.campNode(0), atlas.placeNode(a)), 200);
	EXPECT_EQ(atlas.way(atlas.campNode(0), atlas.placeNode(b)), nullptr);
	EXPECT_EQ(costOf(atlas, atlas.placeNode(a), atlas.placeNode(b)), 200);
}

TEST(Atlas, AZoneCrossedIsAStopWithTheRightOffsetAndNotInTheCost)
{
	Start start = corridor();
	int far = addPlace(start, 10, 1);
	int monster = addPlace(start, 5, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 900;
	Atlas atlas(start, quiet());
	const Way * way = atlas.way(atlas.campNode(0), atlas.placeNode(far));
	ASSERT_NE(way, nullptr);
	EXPECT_EQ(way->cost, 1000);
	auto stops = atlas.stops(*way);
	ASSERT_EQ(stops.size(), 1u);
	EXPECT_EQ(stops[0].guard, atlas.placeNode(monster));
	EXPECT_EQ(stops[0].at, 400);
}

TEST(Atlas, AWayThroughFogNamesItsLastSeenTile)
{
	Start start = grass(10, 1);
	addHero(start, 0, 0);
	int far = addPlace(start, 8, 0);
	for(int x = 4; x < 7; ++x)
		start.ground.seen[start.ground.index({x, 0, 0})] = 0;
	Atlas atlas(start, quiet());
	const Way * way = atlas.way(atlas.campNode(0), atlas.placeNode(far));
	ASSERT_NE(way, nullptr);
	ASSERT_TRUE(atlas.edge(*way).has_value());
	EXPECT_EQ(*atlas.edge(*way), (Tile{3, 0, 0}));
	EXPECT_EQ(way->edgeAt, 300);
}

TEST(Atlas, AWayOverSeenGroundHasNoFogEdge)
{
	Start start = grass(10, 1);
	addHero(start, 0, 0);
	int far = addPlace(start, 8, 0);
	Atlas atlas(start, quiet());
	const Way * way = atlas.way(atlas.campNode(0), atlas.placeNode(far));
	ASSERT_NE(way, nullptr);
	EXPECT_FALSE(atlas.edge(*way).has_value());
}

TEST(Atlas, AWayEndingOnTheMonsterListsNoStopForIt)
{
	Start start = corridor();
	int monster = addPlace(start, 5, 0);
	start.places[monster].zone = true;
	Atlas atlas(start, quiet());
	const Way * way = atlas.way(atlas.campNode(0), atlas.placeNode(monster));
	ASSERT_NE(way, nullptr);
	EXPECT_EQ(way->cost, 400 + 141);
	EXPECT_TRUE(atlas.stops(*way).empty());
}

TEST(Atlas, APathGoesAroundAZoneWhenTheDetourIsCheap)
{
	Start start = grass(11, 9);
	addHero(start, 0, 4);
	int far = addPlace(start, 10, 4);
	int monster = addPlace(start, 5, 4);
	start.places[monster].zone = true;
	Atlas atlas(start, quiet());
	const Way * way = atlas.way(atlas.campNode(0), atlas.placeNode(far));
	ASSERT_NE(way, nullptr);
	EXPECT_TRUE(atlas.stops(*way).empty());
	EXPECT_GT(way->cost, 1000);
}

TEST(Atlas, NoWayCrossesLevels)
{
	Start start = grass(5, 5, 2);
	addHero(start, 0, 0, 0);
	int up = addPlace(start, 1, 1, 1);
	int same = addPlace(start, 1, 1, 0);
	Atlas atlas(start, quiet());
	EXPECT_EQ(atlas.way(atlas.campNode(0), atlas.placeNode(up)), nullptr);
	EXPECT_NE(atlas.way(atlas.campNode(0), atlas.placeNode(same)), nullptr);
}

TEST(Atlas, WaysAreSortedCheapestFirst)
{
	Start start = grass(20, 20);
	addHero(start, 10, 10);
	addPlace(start, 18, 3);
	addPlace(start, 11, 10);
	addPlace(start, 2, 17);
	addPlace(start, 10, 14);
	Atlas atlas(start, quiet());
	auto ways = atlas.ways(atlas.campNode(0));
	ASSERT_GE(ways.size(), 4u);
	for(size_t i = 1; i < ways.size(); ++i)
		EXPECT_LE(ways[i - 1].cost, ways[i].cost);
}

TEST(Atlas, TheReachCutsFarNodes)
{
	Start start = grass(20, 1);
	addHero(start, 0, 0);
	int near = addPlace(start, 2, 0);
	int far = addPlace(start, 15, 0);
	AtlasOptions options = quiet();
	options.reach = 300;
	Atlas atlas(start, options);
	EXPECT_NE(atlas.way(atlas.campNode(0), atlas.placeNode(near)), nullptr);
	EXPECT_EQ(atlas.way(atlas.campNode(0), atlas.placeNode(far)), nullptr);
}

TEST(Atlas, NextHopsOverALookoutToAFarNode)
{
	Start start = grass(20, 1);
	addHero(start, 0, 0);
	int far = addPlace(start, 15, 0);
	AtlasOptions options;
	options.lookoutGap = 5;
	options.reach = 800;
	Atlas atlas(start, options);
	Node from = atlas.campNode(0);
	Node to = atlas.placeNode(far);
	ASSERT_EQ(atlas.way(from, to), nullptr);
	Node hop = atlas.next(from, to);
	ASSERT_NE(hop, NoNode);
	EXPECT_EQ(atlas.node(hop).kind, NodeKind::Lookout);
	EXPECT_NE(atlas.way(from, hop), nullptr);
	EXPECT_EQ(atlas.next(from, hop), hop);
}

TEST(Atlas, NextLeavesAPlaceWalledInByAnotherPlaceThroughThatPlace)
{
	Start start = grass(7, 1);
	addHero(start, 0, 0);
	int near = addPlace(start, 1, 0);
	int gate = addPlace(start, 3, 0);
	int inner = addPlace(start, 5, 0);
	Atlas atlas(start, quiet());
	ASSERT_EQ(atlas.way(atlas.placeNode(inner), atlas.placeNode(near)), nullptr);
	EXPECT_EQ(atlas.next(atlas.placeNode(inner), atlas.placeNode(near)), atlas.placeNode(gate));
	EXPECT_EQ(atlas.next(atlas.placeNode(near), atlas.placeNode(inner)), atlas.placeNode(gate));
}

TEST(Atlas, NextGoesThroughAFreePlaceBeforeItCrossesAGuardZone)
{
	Start start = grass(9, 3);
	addHero(start, 0, 2);
	int monster = addPlace(start, 4, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 900;
	int pile = addPlace(start, 4, 2);
	int far = addPlace(start, 8, 2);
	Atlas atlas(start, quiet());
	const Way * direct = atlas.way(atlas.campNode(0), atlas.placeNode(far));
	ASSERT_NE(direct, nullptr);
	EXPECT_EQ(direct->stopCount, 1);
	EXPECT_EQ(atlas.next(atlas.campNode(0), atlas.placeNode(far)), atlas.placeNode(pile));
}

TEST(Atlas, NextCrossesAGuardZoneWhenNoFreePlaceLeadsAround)
{
	Start start = grass(9, 2);
	addHero(start, 0, 1);
	int monster = addPlace(start, 4, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 900;
	int far = addPlace(start, 8, 1);
	Atlas atlas(start, quiet());
	EXPECT_EQ(atlas.next(atlas.campNode(0), atlas.placeNode(far)), atlas.placeNode(far));
}

TEST(Atlas, NextPrefersAFreePlaceToAGuardedOneAsItsHop)
{
	Start start = grass(7, 3);
	for(int x = 2; x <= 4; ++x)
		start.ground.step[start.ground.index({x, 1, 0})] = 0;
	addHero(start, 0, 1);
	int guarded = addPlace(start, 3, 0);
	start.places[guarded].guard = 900;
	int open = addPlace(start, 3, 2);
	int far = addPlace(start, 6, 1);
	Atlas atlas(start, quiet());
	ASSERT_EQ(atlas.way(atlas.campNode(0), atlas.placeNode(far)), nullptr);
	EXPECT_EQ(atlas.next(atlas.campNode(0), atlas.placeNode(far)), atlas.placeNode(open));
}

TEST(Atlas, FarAddsTheWalkOfEveryHopToAFarNode)
{
	Start start = grass(20, 1);
	addHero(start, 0, 0);
	int near = addPlace(start, 5, 0);
	int far = addPlace(start, 15, 0);
	AtlasOptions options;
	options.lookoutGap = 5;
	options.reach = 800;
	Atlas atlas(start, options);
	Node from = atlas.campNode(0);
	ASSERT_EQ(atlas.way(from, atlas.placeNode(far)), nullptr);
	EXPECT_EQ(atlas.far(from, from), 0);
	EXPECT_EQ(atlas.far(from, atlas.placeNode(near)), atlas.way(from, atlas.placeNode(near))->cost);
	EXPECT_EQ(atlas.far(from, atlas.placeNode(far)), 1500);
	EXPECT_EQ(atlas.far(from, NoNode), -1);
}

TEST(Atlas, NextIsNoNodeWhenNothingChains)
{
	Start start = grass(20, 1);
	addHero(start, 0, 0);
	int far = addPlace(start, 15, 0);
	AtlasOptions options = quiet();
	options.reach = 800;
	Atlas atlas(start, options);
	EXPECT_EQ(atlas.next(atlas.campNode(0), atlas.placeNode(far)), NoNode);
}

TEST(Atlas, NearestFindsTheFirstWantedNodeByChainCost)
{
	Start start = grass(30, 1);
	addHero(start, 0, 0);
	int far = addPlace(start, 25, 0);
	AtlasOptions options;
	options.lookoutGap = 5;
	options.reach = 800;
	Atlas atlas(start, options);
	Node found = atlas.nearest(atlas.campNode(0), [&](Node node) { return node == atlas.placeNode(far); });
	EXPECT_EQ(found, atlas.placeNode(far));
	EXPECT_EQ(atlas.nearest(atlas.campNode(0), [](Node) { return false; }), NoNode);
}

TEST(Atlas, SightedListsAPlaceBesidePathButNotOneFarAway)
{
	Start start = grass(11, 21);
	addHero(start, 0, 5);
	int goal = addPlace(start, 10, 5);
	int beside = addPlace(start, 5, 8);
	int away = addPlace(start, 5, 18);
	Atlas atlas(start, quiet());
	const Way * way = atlas.way(atlas.campNode(0), atlas.placeNode(goal));
	ASSERT_NE(way, nullptr);
	auto seen = atlas.sighted(*way);
	auto has = [&](int index) { return std::find(seen.begin(), seen.end(), atlas.placeNode(index)) != seen.end(); };
	EXPECT_TRUE(has(beside));
	EXPECT_FALSE(has(away));
}

TEST(Atlas, AroundListsTheNodesInSightOfATile)
{
	Start start = grass(20, 20);
	int a = addPlace(start, 5, 5);
	int b = addPlace(start, 8, 9);
	int c = addPlace(start, 15, 15);
	addHero(start, 0, 0);
	Atlas atlas(start, quiet());
	auto around = atlas.around(atlas.placeNode(a));
	auto has = [&](int index) { return std::find(around.begin(), around.end(), atlas.placeNode(index)) != around.end(); };
	EXPECT_TRUE(has(b));
	EXPECT_FALSE(has(c));
}

TEST(Atlas, NodesRunPlacesThenSeatsThenCampsThenLookouts)
{
	Start start = grass(10, 10);
	int a = addPlace(start, 2, 2);
	int town = addTown(start, 4, 4);
	addHero(start, 4, 4);
	addHero(start, 6, 6);
	AtlasOptions options;
	options.lookoutGap = 10;
	Atlas atlas(start, options);
	EXPECT_EQ(atlas.placeNode(a), 0);
	EXPECT_EQ(atlas.seatNode(town), 1);
	EXPECT_EQ(atlas.campNode(0), atlas.seatNode(town));
	EXPECT_EQ(atlas.node(atlas.campNode(1)).kind, NodeKind::Camp);
	EXPECT_EQ(atlas.node(atlas.size() - 1).kind, NodeKind::Lookout);
}

TEST(Atlas, ALookoutCountsTheUnseenTilesInSight)
{
	Start start = grass(11, 11);
	std::fill(start.ground.seen.begin(), start.ground.seen.end(), 0);
	addHero(start, 0, 0);
	AtlasOptions options;
	options.lookoutGap = 11;
	Atlas atlas(start, options);
	const NodeInfo & lookout = atlas.node(atlas.size() - 1);
	ASSERT_EQ(lookout.kind, NodeKind::Lookout);
	EXPECT_EQ(lookout.tile.x, 5);
	EXPECT_EQ(lookout.tile.y, 5);
	EXPECT_EQ(lookout.unseen, 81);
}

TEST(Atlas, UnitsAreNumberedFlatAcrossPlaces)
{
	Start start = grass(10, 10);
	int a = addPlace(start, 1, 1);
	int b = addPlace(start, 2, 2);
	start.places[a].gift.units.resize(2);
	start.places[b].gift.units.resize(3);
	addHero(start, 5, 5);
	Atlas atlas(start, quiet());
	EXPECT_EQ(atlas.unitsBase(atlas.placeNode(a)), 0);
	EXPECT_EQ(atlas.unitsBase(atlas.placeNode(b)), 2);
	EXPECT_EQ(atlas.unitsTotal(), 5);
}

TEST(Atlas, ARivalsWalkPassesPlacesAndStopsAtMonsters)
{
	Start open = grass(12, 1);
	addHero(open, 0, 0);
	int gift = addPlace(open, 3, 0);
	open.places[gift].gift.once[Res::Gold] = 100;
	int far = addPlace(open, 6, 0);
	open.places[far].kind = "rival";
	open.places[far].guard = 5000;
	open.places[far].reach = 1500;
	Atlas passing(open, quiet());
	ASSERT_EQ(passing.rivals().size(), 1u);
	const Node rival = passing.placeNode(far);
	EXPECT_EQ(passing.stalk(rival, passing.placeNode(gift)), 300);
	EXPECT_EQ(passing.stalk(rival, passing.campNode(0)), 600);
	EXPECT_EQ(passing.stalk(rival, rival), 0);
	EXPECT_EQ(passing.stalk(passing.placeNode(gift), rival), -1);

	Start walled = open;
	walled.places[gift].zone = true;
	walled.places[gift].guard = 400;
	Atlas blocked(walled, quiet());
	EXPECT_EQ(blocked.stalk(blocked.placeNode(far), blocked.placeNode(gift)), 300);
	EXPECT_EQ(blocked.stalk(blocked.placeNode(far), blocked.campNode(0)), -1);
}

TEST(Atlas, AFogCellGetsALookoutNearItsCentre)
{
	Start start = grass(14, 7);
	fogFrom(start, 7);
	addHero(start, 0, 0);
	Atlas atlas(start, gapped(7));
	Node fog = lookoutAt(atlas, {10, 3, 0});
	ASSERT_NE(fog, NoNode);
	const NodeInfo & info = atlas.node(fog);
	EXPECT_TRUE(info.fog);
	EXPECT_TRUE(info.frontier);
	EXPECT_GT(info.unseen, 0);
	EXPECT_TRUE(atlas.ways(fog).empty());
	for(Node node = 0; node < atlas.size(); ++node)
		EXPECT_EQ(atlas.way(node, fog), nullptr);
}

TEST(Atlas, OnlyAFogCellBesideSeenGroundIsAFrontier)
{
	Start start = grass(28, 7);
	fogFrom(start, 7);
	addHero(start, 0, 0);
	Atlas atlas(start, gapped(7));
	Node near = lookoutAt(atlas, {10, 3, 0});
	Node middle = lookoutAt(atlas, {17, 3, 0});
	Node deep = lookoutAt(atlas, {24, 3, 0});
	ASSERT_NE(near, NoNode);
	ASSERT_NE(middle, NoNode);
	ASSERT_NE(deep, NoNode);
	EXPECT_TRUE(atlas.node(near).frontier);
	EXPECT_TRUE(atlas.node(middle).fog);
	EXPECT_FALSE(atlas.node(middle).frontier);
	EXPECT_TRUE(atlas.node(deep).fog);
	EXPECT_FALSE(atlas.node(deep).frontier);
}

TEST(Atlas, AMixedCellKeepsItsLookoutOnSeenGround)
{
	Start start = grass(14, 7);
	fogFrom(start, 10);
	addHero(start, 0, 0);
	Atlas atlas(start, gapped(7));
	Node mixed = lookoutAt(atlas, {9, 3, 0});
	ASSERT_NE(mixed, NoNode);
	EXPECT_FALSE(atlas.node(mixed).fog);
	EXPECT_EQ(lookoutAt(atlas, {10, 3, 0}), NoNode);
}

TEST(Atlas, WithinFindsNodesAcrossABlock)
{
	Start start = grass(30, 20);
	addHero(start, 5, 0);
	const int near = addPlace(start, 14, 0);
	const int far = addPlace(start, 15, 0);
	const int below = addPlace(start, 5, 8);
	const int past = addPlace(start, 5, 9);
	Atlas atlas(start, quiet());
	const std::vector<Node> found = atlas.within(atlas.campNode(0), 9, 8);
	auto has = [&](int place) { return std::find(found.begin(), found.end(), atlas.placeNode(place)) != found.end(); };
	EXPECT_TRUE(has(near));
	EXPECT_FALSE(has(far));
	EXPECT_TRUE(has(below));
	EXPECT_FALSE(has(past));
	EXPECT_EQ(std::find(found.begin(), found.end(), atlas.campNode(0)), found.end());
}

TEST(Atlas, WaterWaysOpenOnlyToAWaterWalker)
{
	Start start = strait();
	addHero(start, 0, 1);
	const int dry = addPlace(start, 3, 1);
	const int across = addPlace(start, 10, 1);
	Atlas atlas(start, quiet());
	const Way * near = atlas.way(atlas.campNode(0), atlas.placeNode(dry));
	const Way * far = atlas.way(atlas.campNode(0), atlas.placeNode(across));
	ASSERT_NE(near, nullptr);
	ASSERT_NE(far, nullptr);
	EXPECT_FALSE(near->wet);
	EXPECT_TRUE(far->wet);
	EXPECT_FALSE(atlas.shore(atlas.campNode(0)));
	Start none = start;
	none.ground.water.clear();
	Atlas land(none, quiet());
	EXPECT_FALSE(land.way(land.campNode(0), land.placeNode(across))->wet);
}

TEST(Atlas, AnEnemyHeroInsideATownIsNoRival)
{
	Start start = grass(12, 1);
	addHero(start, 0, 0);
	addRival(start, 6, 0, 5000, 1500);
	const int inside = addRival(start, 8, 0, 5000, 1500);
	start.places[inside].inside = true;
	Atlas atlas(start, quiet());
	EXPECT_EQ(atlas.rivals().size(), 1u);
	EXPECT_EQ(atlas.start().places.size(), 1u);
}

TEST(Atlas, AnInsideHeroIsARivalWhenTheRivalryTakesThemIn)
{
	Start start = grass(12, 1);
	addHero(start, 0, 0);
	addRival(start, 6, 0, 5000, 1500);
	const int inside = addRival(start, 8, 0, 5000, 1500);
	start.places[inside].inside = true;
	start.rules.rivalry.inside = true;
	Atlas atlas(start, quiet());
	EXPECT_EQ(atlas.rivals().size(), 2u);
	EXPECT_EQ(atlas.start().places.size(), 2u);
}

TEST(Atlas, ColocatedRivalOnStaticPlaceHasZeroStalkAndIsNotShadowed)
{
	Start start = grass(10, 1);
	addHero(start, 0, 0);
	const int pile = addPlace(start, 5, 0);
	start.places[pile].kind = "pile";
	const int rival = addRival(start, 5, 0, 20000, 1500);
	Atlas atlas(start, quiet());
	EXPECT_EQ(atlas.stalk(atlas.placeNode(rival), atlas.placeNode(pile)), 0);
	EXPECT_FALSE(atlas.colocated(atlas.placeNode(rival)).empty());
	EXPECT_NE(atlas.way(atlas.campNode(0), atlas.placeNode(rival)), nullptr);
}

TEST(Atlas, PortalLinkConnectsTwoWayAndOneWayIslands)
{
	Start start = grass(12, 1);
	for(int x = 4; x <= 7; ++x)
		start.ground.step[start.ground.index({x, 0, 0})] = 0;
	addHero(start, 0, 0);
	const int far = addPlace(start, 10, 0);
	start.ground.portals.push_back(PortalLink{Tile{2, 0, 0}, Tile{9, 0, 0}, true, 100});
	Atlas atlas(start, quiet());
	const Way * forward = atlas.way(atlas.campNode(0), atlas.placeNode(far));
	ASSERT_NE(forward, nullptr);
	EXPECT_EQ(atlas.way(atlas.placeNode(far), atlas.campNode(0)), nullptr);

	start.ground.portals[0].oneWay = false;
	Atlas twoWay(start, quiet());
	EXPECT_NE(twoWay.way(twoWay.placeNode(far), twoWay.campNode(0)), nullptr);
}
