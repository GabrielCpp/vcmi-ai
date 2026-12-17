#include "vanguard/sim/growth.h"

#include <cmath>

namespace vanguard::sim
{

namespace
{

constexpr double PointWorth = 0.05;
constexpr double SkillWorth = 0.027;

double paired(int one, int other, double share)
{
	return std::sqrt((1.0 + PointWorth * one * share) * (1.0 + PointWorth * other * share));
}

}

double fightingStrength(const Skills & skills, double charge)
{
	return paired(skills.attack, skills.defence, 1.0) * paired(skills.power, skills.knowledge, charge);
}

double levelGain(const Skills & skills, const ClassOdds & odds, double charge)
{
	struct Draw
	{
		int Skills::* skill;
		int weight;
	};
	const Draw draws[] = {
		{&Skills::attack, odds.attack},
		{&Skills::defence, odds.defence},
		{&Skills::power, odds.power},
		{&Skills::knowledge, odds.knowledge},
	};

	const double before = fightingStrength(skills, charge);
	double gain = 0.0;
	int total = 0;
	for(const Draw & draw : draws)
	{
		Skills after = skills;
		++(after.*draw.skill);
		gain += draw.weight * (fightingStrength(after, charge) / before - 1.0);
		total += draw.weight;
	}
	return total > 0 ? gain / total + SkillWorth : 0.0;
}

}
