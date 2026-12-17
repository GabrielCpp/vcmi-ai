#pragma once

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace vanguard
{

struct Troop
{
	int kind = 0;
	int64_t count = 0;
};

constexpr double ShooterWeight = 1.4;

class Bestiary
{
public:
	void declare(int kind, int64_t worth, bool shooter = false);
	void upgrade(int from, int to);

	int64_t worth(int kind) const;
	int64_t worth(const std::vector<Troop> & army) const;

	double defeat(int64_t ours, const std::vector<Troop> & theirs);

private:
	void settle();
	double sum(const std::vector<Troop> & army) const;

	std::map<int, double> value;
	std::vector<std::pair<int, int>> upgrades;
};

}
