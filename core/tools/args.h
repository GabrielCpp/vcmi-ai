#pragma once

#include "vanguard/sim/start.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

struct Args
{
	std::vector<std::string> words;
	std::map<std::string, std::string> options;

	Args(int argc, char ** argv)
	{
		for(int i = 2; i < argc; ++i)
		{
			std::string word = argv[i];
			if(word.rfind("--", 0) == 0)
			{
				bool flag = i + 1 >= argc || std::string(argv[i + 1]).rfind("--", 0) == 0;
				options[word.substr(2)] = flag ? "1" : argv[++i];
			}
			else
				words.push_back(word);
		}
	}

	long number(const std::string & name, long fallback) const
	{
		auto found = options.find(name);
		return found == options.end() ? fallback : std::stol(found->second);
	}

	double real(const std::string & name, double fallback) const
	{
		auto found = options.find(name);
		return found == options.end() ? fallback : std::stod(found->second);
	}

	std::string text(const std::string & name, const std::string & fallback) const
	{
		auto found = options.find(name);
		return found == options.end() ? fallback : found->second;
	}

	bool has(const std::string & name) const
	{
		return options.count(name) > 0;
	}
};

inline vanguard::sim::Start load(const std::string & path)
{
	std::ifstream in(path);
	if(!in)
	{
		std::fprintf(stderr, "cannot open %s\n", path.c_str());
		std::exit(1);
	}
	return vanguard::sim::read(in);
}
