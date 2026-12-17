#pragma once

#include <charconv>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace vanguard::sim
{

template<typename T>
T numberOf(const std::string & noun, const std::string & key, const std::string & value)
{
	T out{};
	const char * end = value.data() + value.size();
	const auto parsed = std::from_chars(value.data(), end, out);
	if(value.empty() || parsed.ec != std::errc() || parsed.ptr != end)
		throw std::invalid_argument(noun + " " + key + " is not a number: " + value);
	return out;
}

inline double realOf(const std::string & noun, const std::string & key, const std::string & value)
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
	throw std::invalid_argument(noun + " " + key + " is not a number: " + value);
}

template<typename Visit>
void eachPair(const std::string & noun, std::string_view text, Visit visit)
{
	std::string spaced(text);
	for(char & c : spaced)
		if(c == ',')
			c = ' ';
	std::istringstream in(spaced);
	std::string pair;
	while(in >> pair)
	{
		const size_t at = pair.find('=');
		if(at == std::string::npos)
			throw std::invalid_argument(noun + " needs key=value: " + pair);
		visit(pair.substr(0, at), pair.substr(at + 1));
	}
}

}
