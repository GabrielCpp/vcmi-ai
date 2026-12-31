#pragma once

#include <vector>

namespace vanguard::sim
{

enum class CurveKind
{
	Linear,
	Power,
	Logistic,
	Inverse
};

struct ResponseCurve
{
	CurveKind kind = CurveKind::Linear;
	double slope = 1.0;
	double exponent = 1.0;
	double shift = 0.0;
	double bias = 0.0;
	double scale = 1.0;

	double evaluate(double x) const;

	static ResponseCurve linear(double slope, double shift = 0.0, double bias = 0.0);
	static ResponseCurve power(double shift, double width, double exponent);
	static ResponseCurve logistic(double steepness, double midpoint);
	static ResponseCurve inverse(double scale, double exponent = 1.0);
};

double geometricMean(const std::vector<double> & values);
double compensatedGeometricMean(const std::vector<double> & values);
double dualUtility(double reasonScore, double valueScore);
double applyInertia(double utility, bool matchesPrevious, double inertiaWeight);

}
