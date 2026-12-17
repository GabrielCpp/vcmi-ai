#include "StdInc.h"

#include "Config.h"
#include "Seasoned.h"

#include <lib/constants/StringConstants.h>

#include <algorithm>
#include <cstring>

static const char * const AiName = "NullkillerBench";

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
	const PluginConfig config = PluginConfig::load();
	const auto named = config.text("profile");
	const auto * names = std::begin(GameConstants::DIFFICULTY_NAMES);
	const auto * found = named ? std::find(names, std::end(GameConstants::DIFFICULTY_NAMES), *named) : std::end(GameConstants::DIFFICULTY_NAMES);
	const int profile = found == std::end(GameConstants::DIFFICULTY_NAMES) ? -1 : static_cast<int>(found - names);
	const double surrender = config.real("surrender").value_or(0.0);
	const std::string battleAi = config.text("battle_ai", "");
	out = std::make_shared<Seasoned>(profile, surrender, battleAi);
}
