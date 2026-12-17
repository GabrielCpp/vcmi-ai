#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace vanguard
{

struct Piece
{
	int id = 0;
	int64_t worth = 0;
	std::vector<int> slots;
};

struct Wear
{
	int piece = 0;
	int slot = 0;

	friend bool operator==(const Wear &, const Wear &) = default;
};

std::vector<Wear> outfit(std::map<int, int64_t> worn, std::vector<Piece> offered);

}
