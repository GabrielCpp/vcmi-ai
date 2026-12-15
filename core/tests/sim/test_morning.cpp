#include "vanguard/sim/morning.h"

#include "vanguard/sim/position.h"

#include "world.h"

#include <gtest/gtest.h>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start fogged()
{
	Start start = townStart();
	start.began = start.day;
	const int seen = addPlace(start, 3, 0);
	start.places[seen].id = 30;
	const int hidden = addPlace(start, 9, 0);
	start.places[hidden].id = 31;
	start.places[hidden].seen = false;
	return start;
}

}

TEST(Morning, AStartPlayedForNoTimeWritesItselfBack)
{
	const Start start = fogged();
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	EXPECT_EQ(morning(rules, first(atlas, 1), false).places, start.places);
	EXPECT_EQ(morning(rules, first(atlas, 1), false).heroes, start.heroes);
	EXPECT_EQ(morning(rules, first(atlas, 1), false).towns, start.towns);
}

TEST(Morning, AFoggedMorningHoldsOnlyThePlacesTheSeatKnows)
{
	const Start start = fogged();
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const Start before = morning(rules, position, true);
	ASSERT_EQ(before.places.size(), start.places.size() - 1);
	EXPECT_EQ(before.places.back().id, 30);

	position.marks[atlas.placeNode(static_cast<int>(start.places.size()) - 1)] |= Known;
	const Start after = morning(rules, position, true);
	ASSERT_EQ(after.places.size(), start.places.size());
	EXPECT_TRUE(after.places.back().seen);
}

TEST(Morning, ATakenPlaceIsSpentAndTheMorningCarriesTheDay)
{
	const Start start = fogged();
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	position.day = 4;
	position.hired = 2;
	position.marks[atlas.placeNode(static_cast<int>(start.places.size()) - 2)] |= Taken;
	const Start today = morning(rules, position, true);
	EXPECT_EQ(today.day, 4);
	EXPECT_EQ(today.hired, 2);
	EXPECT_EQ(today.began, start.day);
	EXPECT_TRUE(today.places.back().spent);
}
