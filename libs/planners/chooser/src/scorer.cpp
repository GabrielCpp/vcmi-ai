#include "vanguard/chooser/scorer.h"

#include "vanguard/sim/pairs.h"

#include <optional>
#include <sstream>
#include <utility>
#include <vector>

namespace vanguard::sim
{

std::string_view featureName(Feature feature)
{
	static constexpr std::array<std::string_view, FeatureCount> names = {
		"worth", "days", "odds", "win", "risky", "mine", "dwelling", "neutralTown", "enemyTown",
		"rival", "guard", "home", "prize", "explore", "lead", "share", "hazard", "threat", "experience", "bias"};
	return names[static_cast<size_t>(feature)];
}

std::string_view roleName(Role role)
{
	static constexpr std::array<std::string_view, RoleCount> names = {"general", "collector", "scout"};
	return names[static_cast<size_t>(role)];
}

bool Scorer::weighs(Feature feature) const
{
	const size_t at = static_cast<size_t>(feature);
	bool any = weights[at] != 0.0;
	for(const Features & role : roles)
		any = any || role[at] != 0.0;
	return any;
}

namespace
{

std::optional<size_t> featureIndex(std::string_view key)
{
	for(size_t i = 0; i < FeatureCount; ++i)
		if(featureName(static_cast<Feature>(i)) == key)
			return i;
	return std::nullopt;
}

std::optional<size_t> roleIndex(std::string_view key)
{
	for(size_t i = 0; i < RoleCount; ++i)
		if(roleName(static_cast<Role>(i)) == key)
			return i;
	return std::nullopt;
}

}

Scorer parseScorer(std::string_view text)
{
	const std::string noun = "scorer";
	Scorer out;
	std::vector<std::pair<std::pair<size_t, size_t>, double>> overrides;
	eachPair(noun, text, [&](const std::string & key, const std::string & value)
	{
		const size_t dot = key.find('.');
		const std::optional<size_t> role = dot == std::string::npos ? std::nullopt : roleIndex(std::string_view(key).substr(0, dot));
		const std::optional<size_t> feature = featureIndex(dot == std::string::npos ? std::string_view(key) : std::string_view(key).substr(dot + 1));
		if(!feature || (dot != std::string::npos && !role))
			throw std::invalid_argument("scorer has no key " + key);
		if(role)
			overrides.push_back({{*role, *feature}, realOf(noun, key, value)});
		else
			out.weights[*feature] = realOf(noun, key, value);
	});
	out.roles.fill(out.weights);
	for(const auto & [at, value] : overrides)
		out.roles[at.first][at.second] = value;
	return out;
}

std::string scorerText(const Scorer & scorer)
{
	std::ostringstream out;
	out.precision(17);
	for(size_t i = 0; i < FeatureCount; ++i)
		out << (i ? " " : "") << featureName(static_cast<Feature>(i)) << "=" << scorer.weights[i];
	for(size_t role = 0; role < RoleCount; ++role)
		for(size_t i = 0; i < FeatureCount; ++i)
			if(scorer.roles[role][i] != scorer.weights[i])
				out << " " << roleName(static_cast<Role>(role)) << "." << featureName(static_cast<Feature>(i)) << "=" << scorer.roles[role][i];
	return out.str();
}

double score(const Scorer & scorer, const Features & features)
{
	double total = 0.0;
	for(size_t i = 0; i < FeatureCount; ++i)
		total += scorer.weights[i] * features[i];
	return total;
}

double score(const Scorer & scorer, Role role, const Features & features)
{
	const Features & weights = scorer.roles[static_cast<size_t>(role)];
	double total = 0.0;
	for(size_t i = 0; i < FeatureCount; ++i)
		total += weights[i] * features[i];
	return total;
}

}
