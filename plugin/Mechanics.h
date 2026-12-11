#pragma once

#include "vanguard/foresight.h"

#include "lib/constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN
class CGHeroInstance;
VCMI_LIB_NAMESPACE_END

vanguard::Traits traitsOf(const CGHeroInstance & hero);
int64_t strengthOf(const CGHeroInstance & hero);
double mightPerArmy(const CGHeroInstance & hero);
double castMightOf(const CGHeroInstance & hero);
bool castsOf(const CGHeroInstance & hero);
double levelGainOf(const CGHeroInstance & hero);
vanguard::Boon boonOf(const CGHeroInstance & hero, SecondarySkill skill);
