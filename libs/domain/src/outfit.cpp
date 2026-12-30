#include "vanguard/outfit.h"

#include <algorithm>

namespace vanguard
{

std::vector<Wear> outfit(std::map<int, int64_t> worn, std::vector<Piece> offered)
{
	std::stable_sort(offered.begin(), offered.end(), [](const Piece & one, const Piece & other) { return one.worth > other.worth; });
	std::vector<Wear> wears;
	for(const Piece & piece : offered)
	{
		if(piece.worth <= 0)
			continue;
		int best = -1;
		for(const int slot : piece.slots)
		{
			const auto held = worn.find(slot);
			if(held == worn.end())
			{
				best = slot;
				break;
			}
			if(held->second < piece.worth && (best < 0 || held->second < worn.at(best)))
				best = slot;
		}
		if(best < 0)
			continue;
		worn[best] = piece.worth;
		wears.push_back({piece.id, best});
	}
	return wears;
}

}
