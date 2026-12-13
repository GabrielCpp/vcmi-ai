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

enum class Role
{
	General,
	Collector,
	Scout,
	Count
};

inline constexpr size_t RoleCount = static_cast<size_t>(Role::Count);

struct Scorer
{
	std::array<double, FeatureCount> weights{};
	std::array<Features, RoleCount> roles{};

	double operator[](Feature feature) const { return weights[static_cast<size_t>(feature)]; }
	double weight(Role role, Feature feature) const { return roles[static_cast<size_t>(role)][static_cast<size_t>(feature)]; }
	bool weighs(Feature feature) const;

	bool operator==(const Scorer &) const = default;
};

std::string_view featureName(Feature feature);
std::string_view roleName(Role role);
Scorer parseScorer(std::string_view text);
std::string scorerText(const Scorer & scorer);
double score(const Scorer & scorer, const Features & features);
double score(const Scorer & scorer, Role role, const Features & features);

}
