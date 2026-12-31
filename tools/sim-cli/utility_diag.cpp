#include "utility_diag.h"

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"
#include "vanguard/utility/utility.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

int utilityDiagCommand(const Args & args)
{
	const std::string dirPath = args.text("dir", "data/corpora/2026-12-19_13-32_Shattered_Odys/views");
	const int maxViews = static_cast<int>(args.number("max", 24));
	std::vector<std::filesystem::path> files;
	if(std::filesystem::exists(dirPath))
	{
		for(const auto & entry : std::filesystem::directory_iterator(dirPath))
		{
			if(!entry.is_regular_file())
				continue;
			const std::string fname = entry.path().filename().string();
			if(fname.rfind("day-", 0) == 0 || fname.rfind("belief-0-", 0) == 0)
				files.push_back(entry.path());
		}
	}
	std::sort(files.begin(), files.end(), [](const std::filesystem::path & a, const std::filesystem::path & b)
	{
		auto dayOf = [](const std::filesystem::path & p)
		{
			const std::string name = p.stem().string();
			const auto dash = name.rfind('-');
			if(dash == std::string::npos)
				return 0;
			try { return std::stoi(name.substr(dash + 1)); } catch(...) { return 0; }
		};
		const int da = dayOf(a);
		const int db = dayOf(b);
		return da != db ? da < db : a.filename().string() < b.filename().string();
	});
	if(static_cast<int>(files.size()) > maxViews)
	{
		const size_t stride = std::max<size_t>(1, files.size() / static_cast<size_t>(std::max(1, maxViews)));
		std::vector<std::filesystem::path> sampled;
		for(size_t i = 0; i < files.size() && static_cast<int>(sampled.size()) < maxViews; i += stride)
			sampled.push_back(files[i]);
		files.swap(sampled);
	}

	double totalMs = 0.0;
	double maxMs = 0.0;
	size_t totalHeroOrders = 0;
	size_t totalEconOrders = 0;
	int cautionHighDiffs = 0;
	int cautionLowDiffs = 0;
	int strikeLowDiffs = 0;
	int strikeHighDiffs = 0;
	int guardedChosen = 0;
	int feasibleGuarded = 0;
	int count = 0;
	for(const auto & path : files)
	{
		std::ifstream in(path);
		if(!in)
			continue;
		const vanguard::sim::Start st = vanguard::sim::read(in);
		const vanguard::sim::Atlas atlas(st);
		vanguard::sim::UtilityOptions base;
		vanguard::sim::UtilityPlanner planner([st]() { return st; }, std::make_shared<vanguard::sim::RatioOdds>(), base);
		(void)planner.planDayWithAtlas(st, atlas);
		const auto & diag = planner.lastDiagnostics();
		const std::string baseSig = diag.signature();
		totalMs += diag.evalMs;
		maxMs = std::max(maxMs, diag.evalMs);
		totalHeroOrders += diag.chosenHeroCandidates.size();
		totalEconOrders += diag.chosenEconomyCandidates.size();
		for(const auto & c : diag.feasibleHeroCandidates)
			if(c.kind == vanguard::sim::UtilityActionKind::StrikeGuard)
				++feasibleGuarded;
		for(const auto & c : diag.chosenHeroCandidates)
			if(c.kind == vanguard::sim::UtilityActionKind::StrikeGuard)
				++guardedChosen;

		if(count < 8)
		{
			const vanguard::sim::UtilityCandidate * bestU = nullptr;
			const vanguard::sim::UtilityCandidate * bestG = nullptr;
			for(const auto & c : diag.feasibleHeroCandidates)
			{
				if(c.kind == vanguard::sim::UtilityActionKind::StrikeGuard)
				{
					if(!bestG || c.utility > bestG->utility)
						bestG = &c;
				}
				else
				{
					if(!bestU || c.utility > bestU->utility)
						bestU = &c;
				}
			}
			if(bestU && bestG)
			{
				std::printf("  view=%s U(util=%.3f pay=%.0f d=%.2f r=%.3f v=%.3f) G(util=%.3f pay=%.0f d=%.2f r=%.3f v=%.3f)\n",
					path.filename().c_str(),
					bestU->utility, bestU->payoffPerDay, bestU->days, bestU->reasonScore, bestU->valueScore,
					bestG->utility, bestG->payoffPerDay, bestG->days, bestG->reasonScore, bestG->valueScore);
			}
		}

		auto diffFor = [&](vanguard::sim::UtilityOptions o)
		{
			vanguard::sim::UtilityPlanner p([st]() { return st; }, std::make_shared<vanguard::sim::RatioOdds>(), o);
			(void)p.planDayWithAtlas(st, atlas);
			return p.lastDiagnostics().signature() != baseSig;
		};

		vanguard::sim::UtilityOptions oCH = base;
		oCH.caution = 0.96;
		if(diffFor(oCH))
			++cautionHighDiffs;

		vanguard::sim::UtilityOptions oCL = base;
		oCL.caution = 0.20;
		if(diffFor(oCL))
			++cautionLowDiffs;

		vanguard::sim::UtilityOptions oSL = base;
		oSL.strikeBar = 0.30;
		if(diffFor(oSL))
			++strikeLowDiffs;

		vanguard::sim::UtilityOptions oSH = base;
		oSH.strikeBar = 0.96;
		if(diffFor(oSH))
			++strikeHighDiffs;

		++count;
	}
	const double meanMs = count > 0 ? totalMs / static_cast<double>(count) : 0.0;
	std::printf("utility_diag views=%d mean_ms=%.3f max_ms=%.3f hero_orders=%zu econ_orders=%zu feas_g=%d guarded=%d c_hi=%d c_lo=%d s_lo=%d s_hi=%d\n",
		count, meanMs, maxMs, totalHeroOrders, totalEconOrders, feasibleGuarded, guardedChosen, cautionHighDiffs, cautionLowDiffs, strikeLowDiffs, strikeHighDiffs);
	return count > 0 ? 0 : 1;
}
