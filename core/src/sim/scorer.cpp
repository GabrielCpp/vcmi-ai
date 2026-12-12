#include "vanguard/sim/scorer.h"

#include "pairs.h"

#include <sstream>

namespace vanguard::sim
{

std::string_view featureName(Feature feature)
{
	static constexpr std::array<std::string_view, FeatureCount> names = {
		"worth", "days", "odds", "win", "risky", "mine", "dwelling", "neutralTown", "enemyTown",
		"rival", "guard", "home", "prize", "explore", "lead", "share", "hazard", "threat", "experience", "bias"};
	return names[static_cast<size_t>(feature)];
}

Scorer parseScorer(std::string_view text)
{
	const std::string noun = "scorer";
	Scorer out;
	eachPair(noun, text, [&](const std::string & key, const std::string & value)
	{
		for(size_t i = 0; i < FeatureCount; ++i)
		{
			if(featureName(static_cast<Feature>(i)) == key)
			{
				out.weights[i] = realOf(noun, key, value);
				return;
			}
		}
		throw std::invalid_argument("scorer has no key " + key);
	});
	return out;
}

std::string scorerText(const Scorer & scorer)
{
	std::ostringstream out;
	out.precision(17);
	for(size_t i = 0; i < FeatureCount; ++i)
		out << (i ? " " : "") << featureName(static_cast<Feature>(i)) << "=" << scorer.weights[i];
	return out.str();
}

double score(const Scorer & scorer, const Features & features)
{
	double total = 0.0;
	for(size_t i = 0; i < FeatureCount; ++i)
		total += scorer.weights[i] * features[i];
	return total;
}

}
