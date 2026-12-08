#include "StdInc.h"

#include "VanguardAI.h"

#include <AIGateway.h>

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
		out = std::make_shared<NK2AI::AIGateway>();
	else
		out = std::make_shared<VanguardAI>();
}
