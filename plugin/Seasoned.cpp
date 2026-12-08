#include "StdInc.h"

#include "Seasoned.h"

#include <Engine/Nullkiller.h>
#include <Engine/Settings.h>
#include <lib/constants/StringConstants.h>

Seasoned::Seasoned(int profile)
	: profile(profile)
{
}

void Seasoned::initGameInterface(std::shared_ptr<Environment> env, std::shared_ptr<CCallback> callback)
{
	NK2AI::AIGateway::initGameInterface(env, callback);
	if(profile >= 0)
		nullkiller->settings = std::make_unique<NK2AI::Settings>(profile);
	logAi->info("Vanguard %s: Nullkiller2 base with the %s profile", playerID.toString(), profile >= 0 ? GameConstants::DIFFICULTY_NAMES[profile] : "game's");
}
