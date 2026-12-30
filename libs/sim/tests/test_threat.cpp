#include "world.h"

#include "vanguard/sim/threat.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

TEST(ThreatMap, ReportsEtaAndDangerAcrossHorizons)
{
	Start start = grass(30, 1);
	addHero(start, 0, 0);
	start.heroes[0].army = Army(5000);
	const int rival = addRival(start, 20, 0, 40000, 1000);
	const int near = addPlace(start, 12, 0);
	const int far = addPlace(start, 2, 0);
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const ThreatMap map = ThreatMap::build(rules, position);

	EXPECT_EQ(map.eta(atlas.placeNode(rival)), 0);
	EXPECT_EQ(map.danger(atlas.placeNode(rival), 0), 40000);
	EXPECT_EQ(map.eta(atlas.placeNode(near)), 1);
	EXPECT_EQ(map.danger(atlas.placeNode(near), 0), 0);
	EXPECT_EQ(map.danger(atlas.placeNode(near), 1), 40000);
	EXPECT_EQ(map.eta(atlas.placeNode(far)), 2);
	EXPECT_EQ(map.danger(atlas.placeNode(far), 1), 0);
	EXPECT_EQ(map.danger(atlas.placeNode(far), 2), 40000);
	EXPECT_FALSE(map.safeNode(odds, 5000, atlas.placeNode(near), 1));
	EXPECT_TRUE(map.safeNode(odds, 5000, atlas.placeNode(far), 1));
	EXPECT_FALSE(map.safeNode(odds, 5000, atlas.placeNode(far), 2));
}

TEST(ThreatMap, CapsUnseenRivalAgeDriftAtTwoDays)
{
	Start start = grass(80, 1);
	addHero(start, 0, 0);
	start.heroes[0].army = Army(5000);
	const int rival = addRival(start, 70, 0, 30000, 1000);
	start.places[rival].seen = false;
	start.places[rival].age = 6;
	const int veryFar = addPlace(start, 10, 0);
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const ThreatMap map = ThreatMap::build(rules, position);

	EXPECT_EQ(map.eta(atlas.placeNode(veryFar)), 999);
	EXPECT_EQ(map.danger(atlas.placeNode(veryFar), 3), 0);
}

TEST(ThreatMap, SafeStepCatchesIntermediateRivalStop)
{
	Start start = grass(12, 3);
	addHero(start, 0, 1);
	start.heroes[0].army = Army(5000);
	const int rival = addRival(start, 5, 1, 50000, 1000);
	start.places[rival].zone = true;
	const int dest = addPlace(start, 10, 1);
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const ThreatMap map = ThreatMap::build(rules, position);

	EXPECT_FALSE(map.safeStep(atlas, position, odds, 5000, atlas.campNode(0), atlas.placeNode(dest), 0));
}

TEST(ThreatMap, FogPinRivalProjectsConservativeBorderDanger)
{
	Start start = grass(40, 1);
	addHero(start, 0, 0);
	start.heroes[0].army = Army(20000);
	const int close = addPlace(start, 20, 0);
	const int remote = addPlace(start, 1, 0);
	start.fogPins.push_back(FogPin{Tile{25, 0, 0}, "rival", 0});
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const ThreatMap map = ThreatMap::build(rules, position);

	EXPECT_LE(map.eta(atlas.placeNode(close)), 1);
	EXPECT_GE(map.danger(atlas.placeNode(close), 1), 25000);
	EXPECT_EQ(map.danger(atlas.placeNode(remote), 1), 0);
}

TEST(ThreatMap, UnseenRivalCannotProjectAgeHeadStartAcrossVisibleOpenGround)
{
	Start start = grass(72, 1);
	start.ground.seen.assign(static_cast<size_t>(72), 1);
	for(int x = 0; x < 44; ++x)
		start.ground.seen[start.ground.index(Tile{x, 0, 0})] = 0;

	addHero(start, 66, 0);
	start.heroes[0].army = Army(50000);
	const int enemyTown = addPlace(start, 49, 0);
	start.places[enemyTown].kind = "town";
	start.places[enemyTown].owner = Owner::Other;
	const int rival = addRival(start, 49, 0, 200000, 1600);
	start.places[rival].seen = false;
	start.places[rival].age = 1;
	const int nearStop = addPlace(start, 55, 0);
	const int farVisibleMine = addPlace(start, 68, 0);

	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const ThreatMap map = ThreatMap::build(rules, position);

	EXPECT_EQ(map.danger(atlas.placeNode(nearStop), 1), 200000);
	EXPECT_EQ(map.danger(atlas.placeNode(farVisibleMine), 1), 0);
	EXPECT_EQ(map.danger(atlas.placeNode(farVisibleMine), 2), 200000);
}
