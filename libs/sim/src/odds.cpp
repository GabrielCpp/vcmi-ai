#include "vanguard/sim/odds.h"

#include <algorithm>
#include <cmath>

namespace vanguard::sim
{

namespace
{

double lossCurve(int64_t ours, int64_t theirs, double toll)
{
	if(theirs <= 0)
		return 0.0;
	if(ours <= 0)
		return 1.0;
	double ratio = std::min(1.0, static_cast<double>(theirs) / static_cast<double>(ours));
	return std::min(1.0, toll * (1.0 - std::sqrt(1.0 - ratio * ratio)));
}

}

double unit(uint64_t draw)
{
	return static_cast<double>(draw >> 11) / 9007199254740992.0;
}

uint64_t splitmix(uint64_t & state)
{
	state += 0x9E3779B97F4A7C15ULL;
	uint64_t z = state;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return z ^ (z >> 31);
}

Result Meeting::meet(int64_t ours, int64_t theirs, uint64_t draw) const
{
	Result result;
	result.win = unit(draw) < chance(ours, theirs);
	result.lossShare = result.win ? loss(ours, theirs) : 1.0;
	return result;
}

RatioOdds::RatioOdds(double sharpness, double toll)
	: sharpness(sharpness)
	, toll(toll)
{
}

double RatioOdds::chance(int64_t ours, int64_t theirs) const
{
	if(theirs <= 0)
		return 1.0;
	if(ours <= 0)
		return 0.0;
	double inverse = std::pow(static_cast<double>(theirs) / static_cast<double>(ours), sharpness);
	return 1.0 / (1.0 + inverse);
}

double RatioOdds::loss(int64_t ours, int64_t theirs) const
{
	return lossCurve(ours, theirs, toll);
}

FixedOdds::FixedOdds(double margin, double toll)
	: margin(margin)
	, toll(toll)
{
}

double FixedOdds::chance(int64_t ours, int64_t theirs) const
{
	if(theirs <= 0)
		return 1.0;
	if(ours <= 0)
		return 0.0;
	return static_cast<double>(ours) >= margin * static_cast<double>(theirs) ? 1.0 : 0.0;
}

double FixedOdds::loss(int64_t ours, int64_t theirs) const
{
	return lossCurve(ours, theirs, toll);
}

VcmiOdds::VcmiOdds(double safeAttackRatio)
	: safeAttackRatio(safeAttackRatio)
{
}

double VcmiOdds::chance(int64_t ours, int64_t theirs) const
{
	if(theirs <= 0)
		return 1.0;
	if(ours <= 0)
		return 0.0;
	return static_cast<double>(ours) > safeAttackRatio * static_cast<double>(theirs) ? 1.0 : 0.0;
}

double VcmiOdds::loss(int64_t ours, int64_t theirs) const
{
	if(theirs <= 0)
		return 0.0;
	if(ours <= 0)
		return 1.0;
	const double ratio = static_cast<double>(theirs) / static_cast<double>(ours);
	return std::min(1.0, ratio * ratio);
}

}
