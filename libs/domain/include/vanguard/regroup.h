#pragma once

#include <cstdint>
#include <vector>

namespace vanguard
{

constexpr int NoSlot = -1;

struct Stack
{
	int slot = 0;
	int kind = 0;
	int64_t count = 0;
	int64_t worth = 0;
	bool flying = false;
	bool shooter = false;
};

struct Shift
{
	int from = 0;
	int to = 0;
	int64_t count = 0;
	bool swap = false;

	friend bool operator==(const Shift &, const Shift &) = default;
};

struct KitStack
{
	int slot = 0;
	int kind = 0;
	int64_t count = 0;
	int64_t worth = 0;
	int speed = 0;
	int faction = -1;
	bool undead = false;
};

std::vector<Shift> regroup(std::vector<Stack> giver, std::vector<Stack> receiver, int slots, int keep);
std::vector<Shift> expeditionPeel(std::vector<KitStack> expedition, std::vector<KitStack> vault, int slots, int minSpeed, int primaryFaction);

}
