#include "vanguard/sim/rivalry.h"

#include "vanguard/sim/pairs.h"
#include "vanguard/sim/start.h"

#include <cmath>
#include <sstream>
#include <stdexcept>

namespace vanguard::sim
{

Rivalry parseRivalry(std::string_view text)
{
	const std::string noun = "rivalry";
	Rivalry out;
	eachPair(noun, text, [&](const std::string & key, const std::string & value)
	{
		if(key == "keep")
			out.keep = numberOf<int>(noun, key, value);
		else if(key == "inside")
			out.inside = value == "true" || (value != "false" && numberOf<int>(noun, key, value) != 0);
		else if(key == "rate")
			out.rate = realOf(noun, key, value);
		else if(key == "lead")
			out.lead = numberOf<int64_t>(noun, key, value);
		else if(key == "pace")
			out.pace = numberOf<int>(noun, key, value);
		else
			throw std::invalid_argument("rivalry has no key " + key);
	});
	return out;
}

std::string rivalryText(const Rivalry & rivalry)
{
	std::ostringstream out;
	out.precision(17);
	out << "keep=" << rivalry.keep << " inside=" << (rivalry.inside ? 1 : 0) << " rate=" << rivalry.rate << " lead=" << rivalry.lead << " pace=" << rivalry.pace;
	return out.str();
}

int64_t rivalForce(const PlaceSpec & place, const Rivalry & rivalry, int days)
{
	if(rivalry.rate == 0.0)
		return place.guard;
	return std::llround(static_cast<double>(place.guard) * std::exp(rivalry.rate * days));
}

}
