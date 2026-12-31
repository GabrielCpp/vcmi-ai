#include <gtest/gtest.h>

#include "vanguard/rhea/model.h"
#include "vanguard/rhea/profile.h"
#include "vanguard/rhea/rhea.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"

namespace vanguard::sim
{
namespace
{

Start makeSimpleStart()
{
	Start st;
	st.ground.size = {10, 10, 1};
	const size_t n = 100;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.day = 1;
	st.purse[Res::Gold] = 5000;
	st.rules.hireCost[Res::Gold] = 2500;
	st.rules.bookCost = 500;

	TownSpec town;
	town.id = 1;
	town.tile = {0, 0, 0};
	town.held = true;
	BuildingSpec hall;
	hall.id = 10;
	hall.name = "TownHall";
	hall.cost[Res::Gold] = 2500;
	hall.daily[Res::Gold] = 1000;
	town.buildings.push_back(hall);
	BuildingSpec fort;
	fort.id = 11;
	fort.name = "Fort";
	fort.cost[Res::Gold] = 5000;
	fort.fort = 1;
	town.buildings.push_back(fort);
	st.towns.push_back(town);

	HeroSpec hero;
	hero.id = 100;
	hero.tile = {0, 0, 0};
	hero.points = 1500;
	hero.daily = 1500;
	hero.might = 1.2;
	hero.army = Army(500);
	st.heroes.push_back(hero);

	PlaceSpec goldPile;
	goldPile.id = 200;
	goldPile.tile = {2, 0, 0};
	goldPile.gift.once[Res::Gold] = 1500;
	st.places.push_back(goldPile);

	PlaceSpec mine;
	mine.id = 201;
	mine.tile = {4, 0, 0};
	mine.renewal = Renewal::Owned;
	mine.gift.daily[Res::Gold] = 1000;
	st.places.push_back(mine);

	PlaceSpec guarded;
	guarded.id = 202;
	guarded.tile = {6, 0, 0};
	guarded.guard = 2500;
	guarded.gift.once[Res::Gold] = 2000;
	st.places.push_back(guarded);

	return st;
}

}

TEST(RheaProfileTest, SpellsAndSkillsShiftEffectiveWeights)
{
	HeroSpec plain;
	plain.daily = 1500;
	plain.might = 1.0;

	HeroSpec specialist = plain;
	specialist.daily = 2000;
	specialist.book = true;
	specialist.gain = 0.30;
	specialist.artifacts = 4;
	specialist.spells.push_back({"townPortal", 12, 2});

	const RheaProfileWeights base;
	const auto pPlain = buildHeroRheaProfile(plain, base);
	const auto pSpec = buildHeroRheaProfile(specialist, base);

	EXPECT_GT(pSpec.mobilityFactor, pPlain.mobilityFactor);
	EXPECT_GT(pSpec.spellLeverage, pPlain.spellLeverage);
	EXPECT_GT(pSpec.necroLift, pPlain.necroLift);
	EXPECT_GT(pSpec.effectiveWeights.wTempo, pPlain.effectiveWeights.wTempo);
	EXPECT_GT(pSpec.effectiveWeights.wNecro, pPlain.effectiveWeights.wNecro);
}

TEST(RheaPlannerTest, ElitismPreservesBestFitnessAndHonorsDeadline)
{
	const Start st = makeSimpleStart();
	const Atlas atlas(st);
	RheaOptions opts;
	opts.population = 12;
	opts.horizon = 3;
	opts.maxGenerations = 10;
	opts.maxRollouts = 120;
	opts.turnDeadlineMs = 2000;
	RheaPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	EXPECT_FALSE(orders.empty());

	const auto & hist = planner.lastDiagnostics().generationBestHistory;
	ASSERT_GE(hist.size(), 2u);
	for(size_t i = 1; i < hist.size(); ++i)
		EXPECT_GE(hist[i], hist[i - 1] - 1e-6);
	EXPECT_LT(planner.lastDiagnostics().evalMs, 2000.0);
}

TEST(RheaPlannerTest, RaiseUsesBuildingVectorIndexNotId)
{
	const Start st = makeSimpleStart();
	const Atlas atlas(st);
	RheaOptions opts;
	opts.population = 8;
	opts.horizon = 2;
	opts.maxGenerations = 4;
	RheaPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	bool sawRaise = false;
	for(const Order & o : orders)
	{
		if(const auto * r = std::get_if<Raise>(&o))
		{
			sawRaise = true;
			EXPECT_GE(r->building, 0);
			EXPECT_LT(r->building, static_cast<int>(st.towns[r->seat].buildings.size()));
		}
	}
	EXPECT_TRUE(sawRaise);
}

}
