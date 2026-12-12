#include "vanguard/sim/rivalry.h"

#include "vanguard/sim/start.h"

#include <charconv>
#include <cmath>
#include <sstream>
#include <stdexcept>

namespace vanguard::sim
{

namespace
{

template<typename T>
T numberOf(const std::string & key, const std::string & value)
{
	T out{};
	const char * end = value.data() + value.size();
	const auto parsed = std::from_chars(value.data(), end, out);
	if(value.empty() || parsed.ec != std::errc() || parsed.ptr != end)
		throw std::invalid_argument("rivalry " + key + " is not a number: " + value);
	return out;
}

double realOf(const std::string & key, const std::string & value)
{
	try
	{
		size_t used = 0;
		const double out = std::stod(value, &used);
		if(used == value.size())
			return out;
	}
	catch(const std::logic_error &)
	{
	}
	throw std::invalid_argument("rivalry " + key + " is not a number: " + value);
}

}

Rivalry parseRivalry(std::string_view text)
{
	std::string spaced(text);
	for(char & c : spaced)
		if(c == ',')
			c = ' ';
	std::istringstream in(spaced);
	Rivalry out;
	std::string pair;
	while(in >> pair)
	{
		const size_t at = pair.find('=');
		if(at == std::string::npos)
			throw std::invalid_argument("rivalry needs key=value: " + pair);
		const std::string key = pair.substr(0, at);
		const std::string value = pair.substr(at + 1);
		if(key == "keep")
			out.keep = numberOf<int>(key, value);
		else if(key == "inside")
			out.inside = value == "true" || (value != "false" && numberOf<int>(key, value) != 0);
		else if(key == "rate")
			out.rate = realOf(key, value);
		else if(key == "lead")
			out.lead = numberOf<int64_t>(key, value);
		else if(key == "pace")
			out.pace = numberOf<int>(key, value);
		else
			throw std::invalid_argument("rivalry has no key " + key);
	}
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
