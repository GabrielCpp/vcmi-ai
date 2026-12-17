#pragma once

namespace vanguard::sim
{

struct Skills
{
	int attack = 0;
	int defence = 0;
	int power = 0;
	int knowledge = 0;
};

struct ClassOdds
{
	int attack = 0;
	int defence = 0;
	int power = 0;
	int knowledge = 0;
};

double fightingStrength(const Skills & skills, double charge);

double levelGain(const Skills & skills, const ClassOdds & odds, double charge);

}
