#include "wave_diag.h"

#include "vanguard/sim/odds.h"
#include "vanguard/wave/wave.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <variant>
#include <vector>

int waveDiagCommand(const Args & args)
{
	std::filesystem::path dir = args.text("dir", "data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	if(!std::filesystem::exists(dir))
	{
		std::fprintf(stderr, "missing directory %s\n", dir.string().c_str());
		return 1;
	}

	std::vector<std::filesystem::path> files;
	for(const auto & entry : std::filesystem::directory_iterator(dir))
	{
		if(!entry.is_regular_file())
			continue;
		const std::string fname = entry.path().filename().string();
		if(fname.rfind("day-", 0) == 0 || fname.rfind("belief-0-", 0) == 0)
			files.push_back(entry.path());
	}
	if(files.empty())
	{
		std::fprintf(stderr, "no day-* or belief-0-* files in %s\n", dir.string().c_str());
		return 1;
	}
	std::sort(files.begin(), files.end());

	const long maxViews = args.number("limit", 48);
	const size_t stride = (maxViews > 0 && files.size() > static_cast<size_t>(maxViews))
		? std::max<size_t>(1, files.size() / static_cast<size_t>(maxViews))
		: 1;

	int count = 0;
	int multiZone = 0;
	int pocket4Plus = 0;
	int pocketViews = 0;
	int enemyHubSeen = 0;
	int enemyHubTargeted = 0;
	int unclosedEscrow = 0;
	int relayViews = 0;
	double totalMs = 0.0;
	double maxMs = 0.0;

	for(size_t i = 0; i < files.size(); i += stride)
	{
		std::ifstream in(files[i]);
		if(!in)
			continue;
		vanguard::sim::Start st = vanguard::sim::read(in);
		const vanguard::sim::Atlas atlas(st);
		vanguard::sim::WavePlanner planner([st]() { return st; }, std::make_shared<vanguard::sim::RatioOdds>());
		const auto t0 = std::chrono::steady_clock::now();
		const auto orders = planner.planDayWithAtlas(st, atlas, false);
		const auto t1 = std::chrono::steady_clock::now();
		const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
		totalMs += ms;
		maxMs = std::max(maxMs, ms);
		++count;

		const auto & diag = planner.lastDiagnostics();
		if(diag.zones.size() >= 3)
			++multiZone;

		bool hasRichZone = false;
		bool hasEnemyHub = false;
		for(const auto & z : diag.zones)
		{
			if(z.rewardNodes.size() >= 4)
				hasRichZone = true;
			if(z.containsEnemyHub)
				hasEnemyHub = true;
		}
		if(hasRichZone)
		{
			++pocketViews;
			int seqRewardSum = 0;
			for(int zId : diag.zoneDagPlan.zoneSequence)
				if(zId >= 0 && zId < static_cast<int>(diag.zones.size()))
					seqRewardSum += static_cast<int>(diag.zones[zId].rewardNodes.size());
			if(seqRewardSum >= 4)
				++pocket4Plus;
		}
		if(hasEnemyHub)
		{
			++enemyHubSeen;
			bool chosenEnemy = (diag.chosenAction == vanguard::sim::WaveActionKind::ExciseRivalHub
				|| diag.chosenAction == vanguard::sim::WaveActionKind::DecapitateRivalVector);
			for(int zId : diag.zoneDagPlan.zoneSequence)
				if(zId >= 0 && zId < static_cast<int>(diag.zones.size()) && diag.zones[zId].containsEnemyHub)
					chosenEnemy = true;
			if(chosenEnemy)
				++enemyHubTargeted;
		}
		if(!diag.cohortRelays.empty())
			++relayViews;

		int sells = 0;
		int buys = 0;
		int raises = 0;
		for(const auto & ord : orders)
		{
			if(std::holds_alternative<vanguard::sim::Sell>(ord))
				++sells;
			if(std::holds_alternative<vanguard::sim::Buy>(ord))
				++buys;
			if(std::holds_alternative<vanguard::sim::Raise>(ord))
				++raises;
		}
		if((sells > 0 || buys > 0) && raises == 0)
			++unclosedEscrow;
	}

	const double meanMs = count > 0 ? (totalMs / static_cast<double>(count)) : 0.0;
	const double multiPct = count > 0 ? (100.0 * static_cast<double>(multiZone) / static_cast<double>(count)) : 0.0;
	const double pocketPct = pocketViews > 0 ? (100.0 * static_cast<double>(pocket4Plus) / static_cast<double>(pocketViews)) : 100.0;
	const double enemyPct = enemyHubSeen > 0 ? (100.0 * static_cast<double>(enemyHubTargeted) / static_cast<double>(enemyHubSeen)) : 100.0;

	std::printf(
		"wave_diag views=%d mean_ms=%.2f max_ms=%.2f multi_zone_pct=%.1f pocket_4plus=%d/%d (%.1f%%) enemy_hub=%d/%d (%.1f%%) relay_views=%d unclosed_escrow=%d\n",
		count,
		meanMs,
		maxMs,
		multiPct,
		pocket4Plus,
		pocketViews,
		pocketPct,
		enemyHubTargeted,
		enemyHubSeen,
		enemyPct,
		relayViews,
		unclosedEscrow);
	return unclosedEscrow == 0 ? 0 : 1;
}
