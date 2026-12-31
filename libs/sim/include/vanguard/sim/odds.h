#pragma once

#include <cstdint>

namespace vanguard::sim
{

constexpr double MeasuredToll = 1.55;
constexpr double MeasuredSharpness = 6.0;
constexpr double MeasuredBoldness = 0.1;
constexpr double VcmiSafeAttackRatio = 1.1;

struct Result
{
	bool win = false;
	double lossShare = 0.0;
};

class Meeting
{
public:
	virtual ~Meeting() = default;
	virtual double chance(int64_t ours, int64_t theirs) const = 0;
	virtual double loss(int64_t ours, int64_t theirs) const = 0;
	Result meet(int64_t ours, int64_t theirs, uint64_t draw) const;
};

class RatioOdds : public Meeting
{
public:
	explicit RatioOdds(double sharpness = MeasuredSharpness, double toll = MeasuredToll);
	double chance(int64_t ours, int64_t theirs) const override;
	double loss(int64_t ours, int64_t theirs) const override;

private:
	double sharpness;
	double toll;
};

class FixedOdds : public Meeting
{
public:
	explicit FixedOdds(double margin = 1.0, double toll = 1.0);
	double chance(int64_t ours, int64_t theirs) const override;
	double loss(int64_t ours, int64_t theirs) const override;

private:
	double margin;
	double toll;
};

class VcmiOdds : public Meeting
{
public:
	explicit VcmiOdds(double safeAttackRatio = VcmiSafeAttackRatio);
	double chance(int64_t ours, int64_t theirs) const override;
	double loss(int64_t ours, int64_t theirs) const override;

private:
	double safeAttackRatio;
};

double unit(uint64_t draw);
uint64_t splitmix(uint64_t & state);

}
