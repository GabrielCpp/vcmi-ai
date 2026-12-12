#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace vanguard::sim
{

enum class Feature
{
	Worth,
	Days,
	Odds,
	Win,
	Risky,
	Mine,
	Dwelling,
	NeutralTown,
	EnemyTown,
	Rival,
	Guard,
	Home,
	Prize,
	Explore,
	Lead,
	Share,
	Hazard,
	Threat,
	Experience,
	Bias,
	Count
};

inline constexpr size_t FeatureCount = static_cast<size_t>(Feature::Count);

using Features = std::array<double, FeatureCount>;

struct Scorer
{
	std::array<double, FeatureCount> weights{};

	double operator[](Feature feature) const { return weights[static_cast<size_t>(feature)]; }

	bool operator==(const Scorer &) const = default;
};

std::string_view featureName(Feature feature);
Scorer parseScorer(std::string_view text);
std::string scorerText(const Scorer & scorer);
double score(const Scorer & scorer, const Features & features);

}
