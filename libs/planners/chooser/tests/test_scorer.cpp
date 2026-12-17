#include "vanguard/chooser/scorer.h"

#include <gtest/gtest.h>

using namespace vanguard::sim;

TEST(Scorer, ParsesNamedWeights)
{
	const Scorer scorer = parseScorer("worth=1.5,days=-2 neutralTown=0.25");
	EXPECT_EQ(scorer[Feature::Worth], 1.5);
	EXPECT_EQ(scorer[Feature::Days], -2.0);
	EXPECT_EQ(scorer[Feature::NeutralTown], 0.25);
	EXPECT_EQ(scorer[Feature::Bias], 0.0);
	EXPECT_EQ(parseScorer(""), Scorer{});
	EXPECT_THROW(parseScorer("luck=1"), std::invalid_argument);
	EXPECT_THROW(parseScorer("worth"), std::invalid_argument);
	EXPECT_THROW(parseScorer("worth=high"), std::invalid_argument);
}

TEST(Scorer, ParsesThePrizeWeight)
{
	const Scorer scorer = parseScorer("prize=0.5");
	EXPECT_EQ(scorer[Feature::Prize], 0.5);
	EXPECT_EQ(scorer[Feature::Home], 0.0);
	EXPECT_EQ(featureName(Feature::Prize), "prize");
}

TEST(Scorer, ParsesTheExploreWeight)
{
	const Scorer scorer = parseScorer("explore=0.5");
	EXPECT_EQ(scorer[Feature::Explore], 0.5);
	EXPECT_EQ(scorer[Feature::Prize], 0.0);
	EXPECT_EQ(featureName(Feature::Explore), "explore");
	EXPECT_EQ(FeatureCount, 20u);
}

TEST(Scorer, TextRoundTrips)
{
	Scorer scorer;
	for(size_t i = 0; i < FeatureCount; ++i)
		scorer.weights[i] = (static_cast<double>(i) + 1.0) / 7.0 - 1.0;
	EXPECT_EQ(parseScorer(scorerText(scorer)), scorer);
	EXPECT_EQ(parseScorer(scorerText(Scorer{})), Scorer{});
}

TEST(Scorer, ScoreIsTheDotProduct)
{
	const Scorer scorer = parseScorer("worth=2 days=-1 bias=0.5");
	Features features{};
	features[static_cast<size_t>(Feature::Worth)] = 3.0;
	features[static_cast<size_t>(Feature::Days)] = 4.0;
	features[static_cast<size_t>(Feature::Bias)] = 1.0;
	features[static_cast<size_t>(Feature::Rival)] = 9.0;
	EXPECT_DOUBLE_EQ(score(scorer, features), 2.0 * 3.0 - 4.0 + 0.5);
}

TEST(Scorer, ARoleKeyOverridesTheSharedWeightForThatRoleAlone)
{
	const Scorer scorer = parseScorer("scout.guard=-20 guard=-12 worth=1");
	EXPECT_EQ(scorer[Feature::Guard], -12.0);
	EXPECT_EQ(scorer.weight(Role::Scout, Feature::Guard), -20.0);
	EXPECT_EQ(scorer.weight(Role::General, Feature::Guard), -12.0);
	EXPECT_EQ(scorer.weight(Role::Collector, Feature::Worth), 1.0);
	EXPECT_EQ(parseScorer(scorerText(scorer)), scorer);
	EXPECT_THROW(parseScorer("thief.guard=1"), std::invalid_argument);
	EXPECT_THROW(parseScorer("scout.luck=1"), std::invalid_argument);
}

TEST(Scorer, ARoleScoresWithItsOwnWeights)
{
	const Scorer scorer = parseScorer("worth=2 collector.worth=5");
	Features features{};
	features[static_cast<size_t>(Feature::Worth)] = 3.0;
	EXPECT_DOUBLE_EQ(score(scorer, Role::General, features), 6.0);
	EXPECT_DOUBLE_EQ(score(scorer, Role::Collector, features), 15.0);
	EXPECT_TRUE(scorer.weighs(Feature::Worth));
	EXPECT_TRUE(parseScorer("scout.prize=1").weighs(Feature::Prize));
	EXPECT_FALSE(scorer.weighs(Feature::Prize));
}
