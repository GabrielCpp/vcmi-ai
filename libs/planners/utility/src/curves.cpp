#include "vanguard/utility/curves.h"

#include <algorithm>
#include <cmath>

namespace vanguard::sim
{
namespace
{

double clampUnit(double v)
{
	if(!std::isfinite(v))
		return 0.0;
	return std::clamp(v, 0.0, 1.0);
}

}

double ResponseCurve::evaluate(double x) const
{
	if(!std::isfinite(x))
		return 0.0;

	switch(kind)
	{
	case CurveKind::Linear:
		return clampUnit(slope * (x - shift) + bias);
	case CurveKind::Power:
	{
		if(scale <= 0.0 || !std::isfinite(scale) || !std::isfinite(exponent))
			return 0.0;
		const double norm = clampUnit((x - shift) / scale);
		if(norm <= 0.0)
			return 0.0;
		return clampUnit(std::pow(norm, std::max(0.05, exponent)));
	}
	case CurveKind::Logistic:
	{
		if(!std::isfinite(slope) || !std::isfinite(shift))
			return 0.0;
		const double z = std::clamp(-slope * (x - shift), -60.0, 60.0);
		return clampUnit(1.0 / (1.0 + std::exp(z)));
	}
	case CurveKind::Inverse:
	{
		if(scale <= 0.0 || !std::isfinite(scale) || !std::isfinite(exponent))
			return 0.0;
		const double norm = clampUnit(x / scale);
		return clampUnit(1.0 - std::pow(norm, std::max(0.05, exponent)));
	}
	}
	return 0.0;
}

ResponseCurve ResponseCurve::linear(double slope, double shift, double bias)
{
	ResponseCurve c;
	c.kind = CurveKind::Linear;
	c.slope = slope;
	c.shift = shift;
	c.bias = bias;
	return c;
}

ResponseCurve ResponseCurve::power(double shift, double width, double exponent)
{
	ResponseCurve c;
	c.kind = CurveKind::Power;
	c.shift = shift;
	c.scale = width;
	c.exponent = exponent;
	return c;
}

ResponseCurve ResponseCurve::logistic(double steepness, double midpoint)
{
	ResponseCurve c;
	c.kind = CurveKind::Logistic;
	c.slope = steepness;
	c.shift = midpoint;
	return c;
}

ResponseCurve ResponseCurve::inverse(double scale, double exponent)
{
	ResponseCurve c;
	c.kind = CurveKind::Inverse;
	c.scale = scale;
	c.exponent = exponent;
	return c;
}

double geometricMean(const std::vector<double> & values)
{
	if(values.empty())
		return 0.0;
	double logSum = 0.0;
	for(double raw : values)
	{
		const double v = clampUnit(raw);
		if(v <= 0.0)
			return 0.0;
		logSum += std::log(v);
	}
	return clampUnit(std::exp(logSum / static_cast<double>(values.size())));
}

double compensatedGeometricMean(const std::vector<double> & values)
{
	if(values.empty())
		return 0.0;
	double minVal = 1.0;
	double maxVal = 0.0;
	for(double raw : values)
	{
		const double v = clampUnit(raw);
		if(v <= 0.0)
			return 0.0;
		minVal = std::min(minVal, v);
		maxVal = std::max(maxVal, v);
	}
	const double g = geometricMean(values);
	if(values.size() == 1 || g <= 0.0)
		return g;
	const double n = static_cast<double>(values.size());
	const double spread = std::clamp(maxVal - minVal, 0.0, 1.0);
	const double mod = g * (1.0 - spread);
	const double compensated = g + (1.0 - g) * (1.0 - 1.0 / n) * mod;
	return clampUnit(compensated);
}

double dualUtility(double reasonScore, double valueScore)
{
	return clampUnit(clampUnit(reasonScore) * clampUnit(valueScore));
}

double applyInertia(double utility, bool matchesPrevious, double inertiaWeight)
{
	if(!matchesPrevious || !std::isfinite(inertiaWeight) || inertiaWeight <= 0.0)
		return clampUnit(utility);
	return std::max(0.0, clampUnit(utility) * (1.0 + inertiaWeight));
}

}
