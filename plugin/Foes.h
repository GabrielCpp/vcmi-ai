#pragma once

#include "vanguard/bestiary.h"

#include <mutex>

VCMI_LIB_NAMESPACE_BEGIN
class CCreatureSet;
VCMI_LIB_NAMESPACE_END

class Foes
{
public:
	static std::vector<vanguard::Troop> troops(const CCreatureSet & army);

	void load();
	int64_t strength(const CCreatureSet & army) const;
	double defeat(int64_t ours, const std::vector<vanguard::Troop> & theirs);

private:
	mutable std::mutex mx;
	vanguard::Bestiary bestiary;
};
