#include "StdInc.h"

#include "Config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>

namespace
{

std::string trim(std::string_view raw)
{
	size_t start = 0;
	while(start < raw.size() && std::isspace(static_cast<unsigned char>(raw[start])))
		++start;
	size_t end = raw.size();
	while(end > start && std::isspace(static_cast<unsigned char>(raw[end - 1])))
		--end;
	return std::string(raw.substr(start, end - start));
}

std::string normalize(std::string_view raw)
{
	std::string out;
	out.reserve(raw.size());
	for(char c : raw)
		out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
	if(out.rfind("vanguard_", 0) == 0)
		out.erase(0, 9);
	return out;
}

std::string envName(std::string_view key)
{
	std::string out = "VANGUARD_";
	out.reserve(out.size() + key.size());
	for(char c : key)
		out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
	return out;
}

}

PluginConfig PluginConfig::load()
{
	PluginConfig config;
	const char * path = std::getenv("VANGUARD_CONFIG");
	if(!path || !*path)
		return config;
	std::ifstream in(path);
	std::string line;
	while(std::getline(in, line))
	{
		const std::string clean = trim(line);
		if(clean.empty() || clean[0] == '#')
			continue;
		const size_t eq = clean.find('=');
		if(eq == std::string::npos)
			continue;
		const std::string key = normalize(trim(std::string_view(clean).substr(0, eq)));
		const std::string value = trim(std::string_view(clean).substr(eq + 1));
		if(!key.empty())
			config.values[key] = value;
	}
	return config;
}

std::optional<std::string> PluginConfig::text(std::string_view key) const
{
	const std::string norm = normalize(key);
	const std::string env = envName(norm);
	if(const char * given = std::getenv(env.c_str()); given && *given)
		return std::string(given);
	if(const auto found = values.find(norm); found != values.end() && !found->second.empty())
		return found->second;
	return std::nullopt;
}

std::string PluginConfig::text(std::string_view key, std::string fallback) const
{
	if(const auto found = text(key))
		return *found;
	return fallback;
}

std::optional<int> PluginConfig::integer(std::string_view key) const
{
	const auto found = text(key);
	if(!found)
		return std::nullopt;
	return std::atoi(found->c_str());
}

std::optional<double> PluginConfig::real(std::string_view key) const
{
	const auto found = text(key);
	if(!found)
		return std::nullopt;
	return std::atof(found->c_str());
}

bool PluginConfig::flag(std::string_view key) const
{
	const auto found = text(key);
	if(!found)
		return false;
	return *found == "1" || *found == "true" || *found == "yes";
}
