#include <gtest/gtest.h>

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"
#include "vanguard/wave/wave.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace vanguard::sim
{
namespace
{

std::vector<std::filesystem::path> loadCorpusViews(size_t maxViews)
{
	const std::filesystem::path dir = "data/corpora/2026-12-19_13-32_Shattered_Odys/views";
	if(!std::filesystem::exists(dir))
		return {};

	std::vector<std::filesystem::path> files;
	for(const auto & entry : std::filesystem::directory_iterator(dir))
	{
		if(!entry.is_regular_file())
			continue;
		const std::string fname = entry.path().filename().string();
		if(fname.rfind("day-", 0) == 0 || fname.rfind("belief-0-", 0) == 0)
			files.push_back(entry.path());
	}
	std::sort(files.begin(), files.end());
	if(files.size() <= maxViews)
		return files;

	std::vector<std::filesystem::path> sampled;
	const size_t stride = std::max<size_t>(1, files.size() / maxViews);
	for(size_t i = 0; i < files.size() && sampled.size() < maxViews; i += stride)
		sampled.push_back(files[i]);
	return sampled;
}

double zoneUtility(const ChokeZone & z)
{
	const double raw = z.weeklyOwnReproDelta + z.weeklyRivalReproDelta + z.oneShotPulseValue;
	return raw / std::max(0.5, z.internalSweepDays);
}

std::string decisionSignature(const WaveDiagnostics & diag)
{
	std::string sig = std::to_string(static_cast<int>(diag.chosenAction));
	sig += ":";
	sig += std::to_string(diag.activeZoneId);
	sig += ":";
	for(int zId : diag.zoneDagPlan.zoneSequence)
	{
		sig += std::to_string(zId);
		sig += ",";
	}
	sig += "|";
	for(const WaveStep & s : diag.primaryPlan.steps)
	{
		sig += std::to_string(s.node);
		sig += ",";
	}
	return sig;
}

}

TEST(WaveGeneralityTest, StrategyBeatsRandomZoneSelection)
{
	const auto files = loadCorpusViews(24);
	if(files.empty())
		GTEST_SKIP() << "Shattered Odys corpus views not present";

	std::mt19937_64 rng(0x5A17C0DEULL);
	int multiZoneViews = 0;
	int beatsRandom = 0;
	double plannerSum = 0.0;
	double randomSum = 0.0;

	for(const auto & path : files)
	{
		std::ifstream in(path);
		ASSERT_TRUE(static_cast<bool>(in)) << path.string();
		const Start st = read(in);
		const Atlas atlas(st);
		WavePlanner planner([st]() { return st; }, std::make_shared<RatioOdds>());
		(void)planner.planDayWithAtlas(st, atlas, false);
		const WaveDiagnostics & diag = planner.lastDiagnostics();
		if(diag.zones.size() < 2)
			continue;

		std::vector<int> feasible;
		for(size_t i = 0; i < diag.zones.size(); ++i)
			if(!diag.zones[i].rewardNodes.empty() || diag.zones[i].containsEnemyHub || !diag.zones[i].rivalNodes.empty())
				feasible.push_back(static_cast<int>(i));
		if(feasible.size() < 2)
			continue;

		int chosen = diag.activeZoneId;
		if((chosen < 0 || chosen >= static_cast<int>(diag.zones.size())) && !diag.zoneDagPlan.zoneSequence.empty())
			chosen = diag.zoneDagPlan.zoneSequence.front();
		if(chosen < 0 || chosen >= static_cast<int>(diag.zones.size()))
			continue;

		const double chosenVal = zoneUtility(diag.zones[chosen]);
		std::uniform_int_distribution<size_t> dist(0, feasible.size() - 1);
		double randTrialSum = 0.0;
		constexpr int trials = 64;
		for(int t = 0; t < trials; ++t)
			randTrialSum += zoneUtility(diag.zones[feasible[dist(rng)]]);
		const double randMean = randTrialSum / static_cast<double>(trials);

		++multiZoneViews;
		plannerSum += chosenVal;
		randomSum += randMean;
		if(chosenVal > randMean)
			++beatsRandom;
	}

	ASSERT_GT(multiZoneViews, 0);
	const double plannerMean = plannerSum / static_cast<double>(multiZoneViews);
	const double randomMean = randomSum / static_cast<double>(multiZoneViews);
	const double winRate = static_cast<double>(beatsRandom) / static_cast<double>(multiZoneViews);
	RecordProperty("multi_zone_views", multiZoneViews);
	RecordProperty("planner_mean_utility", std::to_string(plannerMean));
	RecordProperty("random_mean_utility", std::to_string(randomMean));
	RecordProperty("win_rate_vs_random", std::to_string(winRate));

	EXPECT_GT(plannerMean, randomMean)
		<< "WavePlanner mean zone utility did not beat uniform random selection";
	EXPECT_GT(winRate, 0.50)
		<< "WavePlanner beat random on <= 50% of multi-zone views";
}

TEST(WaveGeneralityTest, StrategyParametersChangeHeroDecisions)
{
	const auto files = loadCorpusViews(24);
	if(files.empty())
		GTEST_SKIP() << "Shattered Odys corpus views not present";

	auto countDiffs = [&](WaveOptions a, WaveOptions b) {
		int changed = 0;
		for(const auto & path : files)
		{
			std::ifstream in(path);
			if(!in)
				continue;
			const Start st = read(in);
			const Atlas atlas(st);
			WavePlanner pa([st]() { return st; }, std::make_shared<RatioOdds>(), a);
			WavePlanner pb([st]() { return st; }, std::make_shared<RatioOdds>(), b);
			(void)pa.planDayWithAtlas(st, atlas, false);
			(void)pb.planDayWithAtlas(st, atlas, false);
			if(decisionSignature(pa.lastDiagnostics()) != decisionSignature(pb.lastDiagnostics()))
				++changed;
		}
		return changed;
	};

	WaveOptions depthLow;
	depthLow.maxZoneDpDepth = 1;
	WaveOptions depthHigh;
	depthHigh.maxZoneDpDepth = 5;
	const int depthDiffs = countDiffs(depthLow, depthHigh);

	WaveOptions cautionLow;
	cautionLow.caution = 0.25;
	WaveOptions cautionHigh;
	cautionHigh.caution = 0.95;
	const int cautionDiffs = countDiffs(cautionLow, cautionHigh);

	WaveOptions strikeLow;
	strikeLow.strikeBar = 0.50;
	WaveOptions strikeHigh;
	strikeHigh.strikeBar = 1.60;
	const int strikeDiffs = countDiffs(strikeLow, strikeHigh);

	WaveOptions sweepLow;
	sweepLow.sweepDepth = 1;
	WaveOptions sweepHigh;
	sweepHigh.sweepDepth = 5;
	const int sweepDiffs = countDiffs(sweepLow, sweepHigh);

	RecordProperty("dp_depth_diffs", depthDiffs);
	RecordProperty("caution_diffs", cautionDiffs);
	RecordProperty("strike_bar_diffs", strikeDiffs);
	RecordProperty("sweep_depth_diffs", sweepDiffs);

	EXPECT_GT(depthDiffs, 0) << "maxZoneDpDepth had zero effect on decisions";
	EXPECT_GT(cautionDiffs, 0) << "caution had zero effect on decisions";
	EXPECT_GT(strikeDiffs, 0) << "strikeBar had zero effect on decisions";
	EXPECT_GT(sweepDiffs, 0) << "sweepDepth had zero effect on decisions";
}

}
