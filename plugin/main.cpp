#include "StdInc.h"

#include "VanguardAI.h"

#include "Seasoned.h"

#include <lib/constants/StringConstants.h>

#include <cstdlib>
#include <string_view>

static const char * const AiName = "Vanguard";

extern "C" DLL_EXPORT int GetGlobalAiVersion()
{
	return AI_INTERFACE_VER;
}

extern "C" DLL_EXPORT void GetAiName(char * name)
{
	strncpy(name, AiName, strlen(AiName) + 1);
}

extern "C" DLL_EXPORT void GetNewAI(std::shared_ptr<CGlobalAI> & out)
{
	const char * planner = std::getenv("VANGUARD_PLANNER");
	if(planner && std::string_view(planner) == "nullkiller")
	{
		const char * named = std::getenv("VANGUARD_PROFILE");
		const auto * names = std::begin(GameConstants::DIFFICULTY_NAMES);
		const auto * found = named ? std::find(names, std::end(GameConstants::DIFFICULTY_NAMES), std::string(named)) : std::end(GameConstants::DIFFICULTY_NAMES);
		const int profile = found == std::end(GameConstants::DIFFICULTY_NAMES) ? -1 : static_cast<int>(found - names);
		const char * surrender = std::getenv("VANGUARD_SURRENDER");
		const char * battleAi = std::getenv("VANGUARD_BATTLE_AI");
		out = std::make_shared<Seasoned>(profile, surrender ? std::atof(surrender) : 0.0, battleAi ? battleAi : "");
	}
	else
		out = std::make_shared<VanguardAI>();
}
