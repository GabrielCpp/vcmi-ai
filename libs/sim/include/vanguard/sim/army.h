#pragma once

#include <array>
#include <cstdint>

namespace vanguard::sim
{

inline constexpr int ArmySlots = 7;
inline constexpr int NoKind = -1;

struct Troop
{
	int kind = NoKind;
	int64_t strength = 0;

	friend bool operator==(const Troop &, const Troop &) = default;
};

struct Army
{
	std::array<Troop, ArmySlots> troops;

	Army() = default;
	explicit Army(int64_t strength);

	int64_t total() const;
	bool empty() const;
	Troop weakest() const;
	Troop take(int kind, int64_t strength);
	int64_t lose(double share);

	friend bool operator==(const Army &, const Army &) = default;
};

void pass(Army & giver, Army & receiver);
bool join(Army & army, Troop troop);

}
