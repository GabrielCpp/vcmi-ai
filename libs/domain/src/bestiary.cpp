#include "vanguard/bestiary.h"

#include <cmath>
#include <set>

namespace vanguard
{

void Bestiary::declare(int kind, int64_t worth, bool shooter)
{
	value[kind] = static_cast<double>(worth) * (shooter ? ShooterWeight : 1.0);
	settle();
}

void Bestiary::upgrade(int from, int to)
{
	upgrades.emplace_back(from, to);
	settle();
}

int64_t Bestiary::worth(int kind) const
{
	const auto found = value.find(kind);
	return found == value.end() ? 0 : std::llround(found->second);
}

int64_t Bestiary::worth(const std::vector<Troop> & army) const
{
	return std::llround(sum(army));
}

double Bestiary::sum(const std::vector<Troop> & army) const
{
	double total = 0.0;
	for(const Troop & troop : army)
	{
		const auto found = value.find(troop.kind);
		if(found != value.end())
			total += found->second * static_cast<double>(troop.count);
	}
	return total;
}

double Bestiary::defeat(int64_t ours, const std::vector<Troop> & theirs)
{
	const double total = sum(theirs);
	if(total <= 0.0 || static_cast<double>(ours) <= total)
		return 1.0;

	const double factor = static_cast<double>(ours) / total;
	std::set<int> raised;
	for(const Troop & troop : theirs)
	{
		const auto found = value.find(troop.kind);
		if(found != value.end() && raised.insert(troop.kind).second)
			found->second *= factor;
	}
	settle();
	return factor;
}

void Bestiary::settle()
{
	for(size_t pass = 0; pass <= upgrades.size(); ++pass)
	{
		bool moved = false;
		for(const auto & [from, to] : upgrades)
		{
			const auto base = value.find(from);
			const auto next = value.find(to);
			if(base == value.end() || next == value.end() || next->second >= base->second)
				continue;
			next->second = base->second;
			moved = true;
		}
		if(!moved)
			return;
	}
}

}
