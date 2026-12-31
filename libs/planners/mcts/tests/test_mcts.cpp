#include <gtest/gtest.h>

#include "vanguard/mcts/mcts.h"
#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/start.h"

#include <memory>

namespace vanguard::sim
{

TEST(MctsPlannerTest, EmitsRaiseVectorIndexAndRespectsBudget)
{
	Start st;
	st.day = 1;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.purse[Res::Gold] = 5000;
	st.purse[Res::Wood] = 20;
	st.purse[Res::Ore] = 20;

	TownSpec town;
	town.id = 1;
	town.held = true;
	town.tile = {5, 5, 0};

	BuildingSpec built;
	built.id = 10;
	built.built = true;
	town.buildings.push_back(built);

	BuildingSpec hall;
	hall.id = 11;
	hall.built = false;
	hall.cost[Res::Gold] = 2000;
	hall.daily[Res::Gold] = 500;
	town.buildings.push_back(hall);
	st.towns.push_back(town);

	HeroSpec hero;
	hero.id = 100;
	hero.tile = {5, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(1000);
	st.heroes.push_back(hero);

	PlaceSpec mine;
	mine.id = 200;
	mine.tile = {8, 5, 0};
	mine.renewal = Renewal::Owned;
	mine.owner = Owner::None;
	mine.gift.daily[Res::Gold] = 1000;
	mine.guard = 100;
	st.places.push_back(mine);

	Atlas atlas(st);
	MctsOptions opts;
	opts.turnBudgetMs = 1500;
	MctsPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	const auto orders = planner.planDayWithAtlas(st, atlas);
	EXPECT_FALSE(orders.empty());
	EXPECT_LT(planner.lastDiagnostics().evalMs, 2000.0);
	EXPECT_GT(planner.lastDiagnostics().iterations, 0);

	bool sawRaiseIdx1 = false;
	bool sawLeg = false;
	for(const Order & o : orders)
	{
		if(const auto * r = std::get_if<Raise>(&o))
			sawRaiseIdx1 = (r->seat == 0 && r->building == 1);
		if(std::get_if<Leg>(&o))
			sawLeg = true;
	}
	EXPECT_TRUE(sawRaiseIdx1);
	EXPECT_TRUE(sawLeg);
}

TEST(MctsPlannerTest, DeterministicUnderFixedSeed)
{
	Start st;
	st.day = 1;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);
	st.purse[Res::Gold] = 4000;

	TownSpec town;
	town.id = 1;
	town.held = true;
	town.tile = {5, 5, 0};
	st.towns.push_back(town);

	HeroSpec hero;
	hero.id = 10;
	hero.tile = {5, 5, 0};
	hero.daily = 1500;
	hero.might = 1.0;
	hero.army = Army(1200);
	st.heroes.push_back(hero);

	PlaceSpec a;
	a.id = 100;
	a.tile = {7, 5, 0};
	a.renewal = Renewal::Owned;
	a.owner = Owner::None;
	a.gift.daily[Res::Gold] = 500;
	a.guard = 100;
	st.places.push_back(a);

	PlaceSpec b;
	b.id = 101;
	b.tile = {5, 8, 0};
	b.renewal = Renewal::Never;
	b.owner = Owner::None;
	b.gift.once[Res::Gold] = 2000;
	b.guard = 100;
	st.places.push_back(b);

	Atlas atlas(st);
	MctsOptions opts;
	opts.seed = 123456;
	opts.maxIterations = 120;

	MctsPlanner p1([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	MctsPlanner p2([&]() { return st; }, std::make_shared<RatioOdds>(), opts);
	(void)p1.planDayWithAtlas(st, atlas);
	(void)p2.planDayWithAtlas(st, atlas);

	EXPECT_EQ(p1.lastDiagnostics().signature(), p2.lastDiagnostics().signature());
}

TEST(MctsPlannerTest, GatesCarryOnPositiveTransferableStrength)
{
	Start st;
	st.day = 1;
	st.ground.size = {16, 16, 1};
	const size_t n = 16 * 16;
	st.ground.step.assign(n, 100);
	st.ground.road.assign(n, 100);
	st.ground.seen.assign(n, 1);
	st.ground.sides.assign(n, 0xFF);

	HeroSpec lead;
	lead.id = 1;
	lead.tile = {5, 5, 0};
	lead.daily = 1500;
	lead.might = 1.0;
	lead.army = Army(5000);
	st.heroes.push_back(lead);

	HeroSpec weak;
	weak.id = 2;
	weak.tile = {6, 5, 0};
	weak.daily = 1500;
	weak.might = 1.0;
	weak.army = Army(100);
	st.heroes.push_back(weak);

	Atlas atlas(st);
	MctsPlanner planner([&]() { return st; }, std::make_shared<RatioOdds>(), {});
	const auto orders = planner.planDayWithAtlas(st, atlas);
	for(const Order & o : orders)
	{
		EXPECT_EQ(std::get_if<Carry>(&o), nullptr);
	}
}

}
