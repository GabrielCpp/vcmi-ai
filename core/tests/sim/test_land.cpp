#include "vanguard/sim/breeder.h"

#include "world.h"

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

PlaceSpec hidden(int id, int x, int y)
{
	PlaceSpec place;
	place.id = id;
	place.tile = {x, y, 0};
	place.kind = "place";
	return place;
}

Start known()
{
	Start start = townStart();
	start.places[addPlace(start, 3, 0)].id = 30;
	start.places[addPlace(start, 5, 0)].id = 31;
	return start;
}

Start wider(int64_t army)
{
	Start start = known();
	PlaceSpec kept = start.places[0];
	kept.gift.army = Army(army);
	start.places = {hidden(-1, 9, 9), kept};
	return start;
}

Node lookoutOf(const Atlas & atlas)
{
	for(Node node = 0; node < atlas.size(); ++node)
		if(atlas.node(node).kind == NodeKind::Lookout)
			return node;
	return NoNode;
}

}

TEST(Lands, ANodeKeepsItsNameInALandThatHoldsMore)
{
	Atlas seen(known(), quiet());
	Atlas land(wider(0), quiet());
	std::vector<Node> names = namesIn(seen, land);

	ASSERT_EQ(names.size(), static_cast<size_t>(seen.size()));
	EXPECT_EQ(names[seen.placeNode(0)], land.placeNode(1));
	EXPECT_EQ(names[seen.placeNode(1)], NoNode);
	EXPECT_EQ(names[seen.seatNode(0)], land.seatNode(0));
	EXPECT_EQ(names[seen.campNode(0)], land.campNode(0));
}

TEST(Lands, ALookoutIsNamedByItsCell)
{
	Start open = grass(7, 7);
	Start narrow = open;
	for(size_t i = 2; i < narrow.ground.step.size(); ++i)
		narrow.ground.step[i] = 0;
	Atlas seen(narrow);
	Atlas land(open);

	ASSERT_NE(lookoutOf(seen), NoNode);
	ASSERT_NE(lookoutOf(land), NoNode);
	EXPECT_NE(seen.node(lookoutOf(seen)).tile, land.node(lookoutOf(land)).tile);
	EXPECT_EQ(namesIn(seen, land)[lookoutOf(seen)], lookoutOf(land));
}

TEST(Lands, AFogLookoutIsNamedByItsCellInTheLand)
{
	Start seenStart = grass(14, 7);
	for(int y = 0; y < 7; ++y)
		for(int x = 7; x < 14; ++x)
		{
			size_t at = seenStart.ground.index({x, y, 0});
			seenStart.ground.seen[at] = 0;
			seenStart.ground.step[at] = 0;
		}
	addHero(seenStart, 0, 0);
	Start landStart = seenStart;
	std::fill(landStart.ground.step.begin(), landStart.ground.step.end(), 100);
	AtlasOptions options;
	options.lookoutGap = 7;
	Atlas seen(seenStart, options);
	Atlas land(landStart, options);

	Node fog = NoNode;
	for(Node node = 0; node < seen.size(); ++node)
		if(seen.node(node).kind == NodeKind::Lookout && seen.node(node).fog)
			fog = node;
	ASSERT_NE(fog, NoNode);
	Node there = namesIn(seen, land)[fog];
	ASSERT_NE(there, NoNode);
	EXPECT_EQ(land.node(there).kind, NodeKind::Lookout);
	EXPECT_EQ(cellOf(land.node(there).tile, 7), cellOf(seen.node(fog).tile, 7));
}

TEST(Lands, APlanIsRewrittenInTheLandsOwnNodes)
{
	World world(known());
	Land land(wider(0), world.atlas, world.odds);
	Plan plan;
	plan.targets = {{Target{world.place(1), false}, Target{world.place(0), true}}};

	EXPECT_EQ(land.named(plan).targets, (std::vector<std::vector<Target>>{{Target{land.atlas.placeNode(1), true}}}));
}

TEST(Lands, ASeasonJudgesAPlanInTheLandOfItsSeed)
{
	World world(known());
	ArmyWorth worth;
	LastEvening reckoning;
	Land poor(wider(0), world.atlas, world.odds);
	Land rich(wider(500), world.atlas, world.odds);
	Season season{world.rules, worth, reckoning, world.position, 3, {0, 1}, {&poor, &rich}};
	Plan plan;
	plan.targets = {{Target{world.place(0), false}}};

	Season bare{world.rules, worth, reckoning, world.position, 3, {0, 1}, {}};
	const double idle = bare.month(plan, 0);
	EXPECT_EQ(season.month(plan, 0), idle);
	EXPECT_EQ(season.month(plan, 1), idle + 500);
	EXPECT_EQ(season.score(plan), idle + 250);
}

TEST(Lands, TheMarksOfAnEndComeBackInTheSeenNodes)
{
	World world(known());
	ArmyWorth worth;
	LastEvening reckoning;
	Land land(wider(500), world.atlas, world.odds);
	Season season{world.rules, worth, reckoning, world.position, 3, {0}, {&land}};
	Plan plan;
	plan.targets = {{Target{world.place(0), false}}};
	std::vector<uint8_t> marks = season.marks(season.end(plan, 0), 0);

	ASSERT_EQ(marks.size(), world.position.marks.size());
	EXPECT_TRUE(marks[world.place(0)] & Taken);
	EXPECT_EQ(marks[world.place(1)], world.position.marks[world.place(1)]);
}
