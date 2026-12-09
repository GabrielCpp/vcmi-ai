#include "StdInc.h"

#include <Engine/Settings.h>
#include <lib/constants/StringConstants.h>
#include <lib/json/JsonUtils.h>

#include <cstdlib>

namespace NK2AI
{
	namespace
	{
		JsonNode tuned(int difficultyLevel)
		{
			JsonNode node = JsonUtils::assembleFromFiles("config/ai/nk2ai/nk2ai-settings")[GameConstants::DIFFICULTY_NAMES[difficultyLevel]];
			const char * tune = std::getenv("VANGUARD_TUNE");
			if(!tune)
				return node;
			std::vector<std::string> pairs;
			boost::split(pairs, std::string(tune), boost::is_any_of(","));
			for(const auto & pair : pairs)
			{
				const auto equals = pair.find('=');
				if(equals == std::string::npos)
					continue;
				const std::string key = pair.substr(0, equals);
				const std::string value = pair.substr(equals + 1);
				JsonNode & field = node[key];
				if(value == "true" || value == "false")
					field.Bool() = value == "true";
				else
					field.Float() = std::stod(value);
				logAi->info("Vanguard tunes %s to %s", key, value);
			}
			return node;
		}

		int whole(const JsonNode & field)
		{
			return field.isNumber() ? static_cast<int>(field.Float()) : 0;
		}
	}

	Settings::Settings(int difficultyLevel):
		maxRoamingHeroes(8),
		maxRoamingHeroesPerTown(0),
		mainHeroTurnDistanceLimit(10),
		scoutHeroTurnDistanceLimit(5),
		threatTurnDistanceLimit(5),
		maxPass(10),
		maxPriorityPass(10),
		pathfinderBucketsCount(1),
		pathfinderBucketSize(32),
		maxGoldPressure(0.3f),
		retreatThresholdRelative(0.3),
		retreatThresholdAbsolute(10000),
		safeAttackRatio(1.1),
		allowObjectGraph(true),
		useTroopsFromGarrisons(false),
		useOneWayMonoliths(false),
		updateHitmapOnTileReveal(false),
		openMap(true),
		useFuzzy(false)
	{
		const JsonNode node = tuned(difficultyLevel);

		maxRoamingHeroes = whole(node["maxRoamingHeroes"]);
		maxRoamingHeroesPerTown = whole(node["maxRoamingHeroesPerTown"]);
		mainHeroTurnDistanceLimit = whole(node["mainHeroTurnDistanceLimit"]);
		scoutHeroTurnDistanceLimit = whole(node["scoutHeroTurnDistanceLimit"]);
		maxPass = whole(node["maxPass"]);
		maxPriorityPass = whole(node["maxPriorityPass"]);
		pathfinderBucketsCount = whole(node["pathfinderBucketsCount"]);
		pathfinderBucketSize = whole(node["pathfinderBucketSize"]);
		maxGoldPressure = node["maxGoldPressure"].Float();
		retreatThresholdRelative = node["retreatThresholdRelative"].Float();
		retreatThresholdAbsolute = node["retreatThresholdAbsolute"].Float();
		maxArmyLossTarget = node["maxArmyLossTarget"].Float();
		safeAttackRatio = node["safeAttackRatio"].Float();
		allowObjectGraph = node["allowObjectGraph"].Bool();
		updateHitmapOnTileReveal = node["updateHitmapOnTileReveal"].Bool();
		openMap = node["openMap"].Bool();
		useFuzzy = node["useFuzzy"].Bool();
		useTroopsFromGarrisons = node["useTroopsFromGarrisons"].Bool();
		useOneWayMonoliths = node["useOneWayMonoliths"].Bool();
	}
}
