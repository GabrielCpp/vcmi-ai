#include "StdInc.h"

#include "VanguardAI.h"

#include <cstring>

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
	out = std::make_shared<VanguardAI>();
}
