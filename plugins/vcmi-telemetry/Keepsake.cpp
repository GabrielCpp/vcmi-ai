#include "StdInc.h"

#include "Config.h"
#include "Keepsake.h"

#include <lib/callback/CCallback.h>

#include <cstdlib>
#include <sstream>

void keepMorning(CCallback & callback)
{
	const auto wanted = PluginConfig::load().text("save_days");
	if(!wanted)
		return;
	const int day = callback.getDate(Date::DAY);
	std::stringstream days(*wanted);
	std::string entry;
	while(std::getline(days, entry, ','))
	{
		if(std::atoi(entry.c_str()) != day)
			continue;
		const bool waits = callback.waitTillRealize;
		callback.waitTillRealize = false;
		callback.save("Saves/day" + std::to_string(day), false);
		callback.waitTillRealize = waits;
		return;
	}
}
