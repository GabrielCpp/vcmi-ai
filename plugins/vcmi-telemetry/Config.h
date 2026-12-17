#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>

class PluginConfig
{
public:
	static PluginConfig load();

	std::optional<std::string> text(std::string_view key) const;
	std::string text(std::string_view key, std::string fallback) const;
	std::optional<int> integer(std::string_view key) const;
	std::optional<double> real(std::string_view key) const;
	bool flag(std::string_view key) const;

private:
	std::map<std::string, std::string> values;
};
