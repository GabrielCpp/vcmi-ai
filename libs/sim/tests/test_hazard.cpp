#include "world.h"

#include "vanguard/sim/hazard.h"

#include <cmath>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

double logistic(double x)
{
	return 1.0 / (1.0 + std::exp(-x));
}

Hazard fitted()
{
	return Hazard{-1.0, -0.3, 0.8, 0.05, 0.4};
}

Exposure near(int distance, int64_t strength, int64_t garrison, int64_t guard, int age)
{
	Exposure out;
	out.alone = false;
	out.rival = 0;
	out.distance = distance;
	out.strength = strength;
	out.age = age;
	out.garrison = garrison;
	out.guard = guard;
	return out;
}

}

TEST(Hazard, ParsesKeyValuePairs)
{
	const Hazard hazard = parseHazard("bias=-1.5,distance=-0.25 odds=0.75\nage=0.125, alone=2 days=7");
	EXPECT_EQ(hazard, (Hazard{-1.5, -0.25, 0.75, 0.125, 2.0}));
	EXPECT_EQ(parseHazard(""), Hazard{});
	EXPECT_THROW(parseHazard("speed=3"), std::invalid_argument);
	EXPECT_THROW(parseHazard("bias"), std::invalid_argument);
	EXPECT_THROW(parseHazard("bias=x"), std::invalid_argument);
	EXPECT_THROW(parseHazard("bias=1 odds=1.5z"), std::invalid_argument);
}

TEST(Hazard, TextRoundTrips)
{
	const Hazard hazard{-1.1234567890123, 0.5, -0.25, 0.0625, 3.0};
	EXPECT_EQ(parseHazard(hazardText(hazard)), hazard);
	EXPECT_EQ(parseHazard(hazardText(Hazard{})), Hazard{});
}

TEST(Hazard, ChanceFollowsTheLogistic)
{
	const Hazard hazard = fitted();
	const Exposure seen = near(10, 4000, 300, 700, 3);
	const double expected = logistic(hazard.bias + hazard.distance * std::log(10.0) + hazard.odds * std::log(4000.0 / 1001.0) + hazard.age * 3);
	EXPECT_NEAR(lossChance(hazard, seen), expected, 1e-12);
	EXPECT_NEAR(lossChance(hazard, near(100, 4000, 300, 700, 3)), lossChance(hazard, near(60, 4000, 300, 700, 3)), 1e-12);
	const double close = lossChance(hazard, near(0, 4000, 300, 700, 3));
	EXPECT_TRUE(std::isfinite(close));
	EXPECT_NEAR(close, lossChance(hazard, near(1, 4000, 300, 700, 3)), 1e-12);
	Exposure alone;
	EXPECT_NEAR(lossChance(hazard, alone), logistic(hazard.bias + hazard.distance * std::log(60.0) + hazard.alone), 1e-12);
}

TEST(Hazard, ExposureFindsTheNearestFreshRival)
{
	Start start = grass(40, 3, 2);
	addRival(start, 8, 0, 9000, 300, 8);
	const int other = addRival(start, 7, 1, 8000, 300, 0);
	start.places[other].tile.z = 1;
	const int fresh = addRival(start, 20, 0, 5000, 300, 3);
	const int close = addHero(start, 4, 0);
	start.heroes[close].army = Army(600);
	const int far = addHero(start, 6, 1);
	start.heroes[far].army = Army(900);
	const int away = addHero(start, 5, 0, 1);
	start.heroes[away].army = Army(5000);
	Atlas atlas(start, quiet());
	const Position position = first(atlas, 1);
	const Exposure seen = exposure(atlas, position, Tile{0, 0, 0}, 250);
	EXPECT_FALSE(seen.alone);
	EXPECT_EQ(seen.rival, atlas.placeNode(fresh));
	EXPECT_EQ(seen.distance, 20);
	EXPECT_EQ(seen.strength, 5000);
	EXPECT_EQ(seen.age, 3);
	EXPECT_EQ(seen.garrison, 250);
	EXPECT_EQ(seen.guard, 600);
}

TEST(Hazard, ExposureIsAloneWithoutAFreshRival)
{
	Start start = grass(40, 3);
	addRival(start, 8, 0, 9000, 300, 8);
	addHero(start, 30, 0);
	Atlas atlas(start, quiet());
	const Position position = first(atlas, 1);
	const Exposure seen = exposure(atlas, position, Tile{0, 0, 0}, 100);
	EXPECT_TRUE(seen.alone);
	EXPECT_EQ(seen.guard, 0);
}
