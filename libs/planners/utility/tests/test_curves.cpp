#include <gtest/gtest.h>

#include "vanguard/utility/curves.h"

#include <limits>

namespace vanguard::sim
{

TEST(UtilityCurvesTest, AlwaysClampsToUnitInterval)
{
	const auto lin = ResponseCurve::linear(2.0, 0.5, 0.2);
	EXPECT_DOUBLE_EQ(lin.evaluate(-10.0), 0.0);
	EXPECT_DOUBLE_EQ(lin.evaluate(10.0), 1.0);

	const auto pwr = ResponseCurve::power(0.0, 10.0, 2.0);
	EXPECT_DOUBLE_EQ(pwr.evaluate(-1.0), 0.0);
	EXPECT_NEAR(pwr.evaluate(5.0), 0.25, 1e-9);
	EXPECT_DOUBLE_EQ(pwr.evaluate(20.0), 1.0);

	const auto log = ResponseCurve::logistic(2.0, 1.0);
	EXPECT_NEAR(log.evaluate(1.0), 0.5, 1e-9);
	EXPECT_GT(log.evaluate(3.0), log.evaluate(1.0));
	EXPECT_LT(log.evaluate(-1.0), log.evaluate(1.0));

	const auto inv = ResponseCurve::inverse(10.0, 1.0);
	EXPECT_DOUBLE_EQ(inv.evaluate(0.0), 1.0);
	EXPECT_NEAR(inv.evaluate(5.0), 0.5, 1e-9);
	EXPECT_DOUBLE_EQ(inv.evaluate(20.0), 0.0);
}

TEST(UtilityCurvesTest, NonFiniteInputsYieldZeroVeto)
{
	const double nan = std::numeric_limits<double>::quiet_NaN();
	const double inf = std::numeric_limits<double>::infinity();
	const auto lin = ResponseCurve::linear(1.0);
	EXPECT_DOUBLE_EQ(lin.evaluate(nan), 0.0);
	EXPECT_DOUBLE_EQ(lin.evaluate(inf), 0.0);
	EXPECT_DOUBLE_EQ(compensatedGeometricMean({0.8, nan, 0.9}), 0.0);
	EXPECT_DOUBLE_EQ(dualUtility(nan, 0.9), 0.0);
}

TEST(UtilityCurvesTest, ZeroVetoAndCompensationLift)
{
	EXPECT_DOUBLE_EQ(geometricMean({0.9, 0.0, 0.8}), 0.0);
	EXPECT_DOUBLE_EQ(compensatedGeometricMean({0.9, 0.0, 0.8}), 0.0);

	const double g = geometricMean({0.8, 0.8, 0.8, 0.8});
	const double c = compensatedGeometricMean({0.8, 0.8, 0.8, 0.8});
	EXPECT_GT(c, g);
	EXPECT_LE(c, 1.0);
}

TEST(UtilityCurvesTest, DualUtilityAndInertia)
{
	EXPECT_DOUBLE_EQ(dualUtility(0.0, 0.95), 0.0);
	EXPECT_NEAR(dualUtility(0.5, 0.8), 0.4, 1e-9);
	EXPECT_GT(applyInertia(0.5, true, 0.15), applyInertia(0.5, false, 0.15));
	EXPECT_DOUBLE_EQ(applyInertia(0.5, true, 0.0), 0.5);
}

}
