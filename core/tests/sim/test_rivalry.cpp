#include <gtest/gtest.h>

#include "vanguard/sim/rivalry.h"
#include "vanguard/sim/start.h"

using namespace vanguard::sim;

TEST(Rivalry, ParsesKeyValuePairs)
{
	const Rivalry rivalry = parseRivalry("rate=0.05,lead=3000 keep=14\ninside=1, pace=1500");
	EXPECT_EQ(rivalry, (Rivalry{14, true, 0.05, 3000, 1500}));
	EXPECT_EQ(parseRivalry(""), Rivalry{});
	EXPECT_EQ(parseRivalry("inside=0 keep=3").keep, 3);
	EXPECT_FALSE(parseRivalry("inside=0").inside);
	EXPECT_THROW(parseRivalry("speed=3"), std::invalid_argument);
	EXPECT_THROW(parseRivalry("keep"), std::invalid_argument);
	EXPECT_THROW(parseRivalry("keep=x"), std::invalid_argument);
}

TEST(Rivalry, TheForceGrowsByTheRateEachDay)
{
	PlaceSpec place;
	place.guard = 1000;
	EXPECT_EQ(rivalForce(place, Rivalry{}, 9), 1000);
	Rivalry grows;
	grows.rate = 0.1;
	EXPECT_EQ(rivalForce(place, grows, 0), 1000);
	EXPECT_EQ(rivalForce(place, grows, 2), 1221);
}
