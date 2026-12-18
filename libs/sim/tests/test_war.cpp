#include "vanguard/sim/campaign.h"
#include "vanguard/sim/worth.h"

#include "world.h"

#include <gtest/gtest.h>

#include <algorithm>

namespace vanguard::sim
{
namespace
{

using namespace fixture;

TEST(WarMagic, BattleForceDropsWhenManaIsDepleted)
{
	Captain hero;
	hero.army = Army(10000);
	hero.might = 1.5;
	hero.castMight = 1.5;
	hero.casts = true;
	hero.manaCap = 100;
	hero.mana = 100;
	EXPECT_NEAR(hero.battleForce(), 15000.0, 1.0);

	hero.mana = 0;
	EXPECT_NEAR(hero.battleForce(), 10000.0, 1.0);

	hero.mana = 15;
	EXPECT_LT(hero.battleForce(), 13000.0);
	EXPECT_GT(hero.battleForce(), 11000.0);
}

TEST(WarMagic, MagicWellRefillsManaForLowManaHero)
{
	Start start = grass(12, 3);
	addHero(start, 0, 1);
	const int well = addPlace(start, 3, 1);
	start.places[well].kind = "well";
	start.places[well].renewal = Renewal::Never;
	start.heroes[0].daily = 1500;
	start.heroes[0].points = 1500;
	start.heroes[0].manaCap = 100;
	start.heroes[0].mana = 10;
	start.heroes[0].book = true;
	start.heroes[0].casts = true;
	start.heroes[0].castMight = 1.4;
	start.heroes[0].might = 1.4;
	World world(start);
	world.position.captains[0].army = Army(20000);
	Plan plan;
	plan.lead = 0;

	const Position end = oneDay(world.rules, world.position, plan, 5);
	EXPECT_EQ(end.captains[0].mana, 100);
}

TEST(WarMagic, GeneralUsesTownPortalToDefendThreatenedTown)
{
	Start start = grass(46, 3);
	start.rules.hireCost[Res::Gold] = 2500;
	addTown(start, 0, 1);
	addHero(start, 40, 1);
	const int rival = addPlace(start, 5, 1);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 10000;
	start.places[rival].reach = 1500;
	start.heroes[0].daily = 1500;
	start.heroes[0].points = 1500;
	start.heroes[0].book = true;
	start.heroes[0].mana = 40;
	start.heroes[0].manaCap = 60;
	start.heroes[0].spells.push_back(KnownSpell{"townPortal", 16, 3});
	World world(start);
	world.position.captains[0].army = Army(30000);
	Plan plan;
	plan.lead = 0;

	EXPECT_EQ(world.atlas.rivals().size(), 1u);
	EXPECT_GE(world.rules.threat(world.position, world.place(rival), world.atlas.seatNode(0)), 0);
	const std::vector<Order> orders = today(world.rules, world.position, plan, 5);
	const bool portaled = std::any_of(orders.begin(), orders.end(), [](const Order & order)
	{
		const auto * cast = std::get_if<Cast>(&order);
		return cast && cast->spell == "townPortal";
	});
	EXPECT_TRUE(portaled);
}

TEST(WarMagic, WarWorthPrefersMobilizedArmyAndRivalKills)
{
	Start start = grass(12, 3);
	addTown(start, 0, 1);
	addHero(start, 4, 1);
	World world(start);
	WarWorth worth(14);

	Position stranded = world.position;
	stranded.captains[0].army = Army(20000);
	stranded.seats[0].garrison = Army(40000);

	Position mobilized = world.position;
	mobilized.captains[0].army = Army(60000);
	mobilized.seats[0].garrison = Army();

	EXPECT_GT(worth.of(world.rules, mobilized), worth.of(world.rules, stranded));

	Position afterKill = mobilized;
	afterKill.captains[0].army = Army(45000);
	afterKill.tally.rivalsSlain = 50000;
	EXPECT_GT(worth.of(world.rules, afterKill), worth.of(world.rules, mobilized));
}

TEST(WarMagic, GeneralTargetsBeatableEnemyHero)
{
	Start start = grass(12, 3);
	addHero(start, 0, 1);
	const int rival = addPlace(start, 4, 1);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 10000;
	start.places[rival].guardExperience = 1000;
	start.places[rival].reach = 1500;
	start.heroes[0].daily = 1500;
	start.heroes[0].points = 1500;
	World world(start);
	world.position.captains[0].army = Army(40000);
	Plan plan;
	plan.lead = 0;

	const Position end = oneDay(world.rules, world.position, plan, 5);
	EXPECT_GT(end.tally.rivalsSlain, 0);
	EXPECT_TRUE(end.marks[world.place(rival)] & Fallen);
}

TEST(WarMagic, MageGuildUpgradesBoostSpellTierAndTeachTownPortal)
{
	Start start = grass(12, 3);
	start.rules.hireCost[Res::Gold] = 2500;
	const int town = addTown(start, 4, 1);
	start.towns[town].guild = 4;
	start.towns[town].spells.push_back(GuildSpell{"core:townPortal", 4, false, true});
	addHero(start, 0, 1);
	start.heroes[0].book = true;
	start.heroes[0].casts = true;
	start.heroes[0].spellTier = 1;
	start.heroes[0].guildCap = 4;
	start.heroes[0].might = 1.2;
	start.heroes[0].daily = 1500;
	start.heroes[0].points = 1500;
	World world(start);
	world.position.captains[0].army = Army(20000);
	Plan plan;
	plan.lead = 0;

	const Position end = oneDay(world.rules, world.position, plan, 5);
	EXPECT_EQ(end.captains[0].spellTier, 4);
	EXPECT_GT(end.captains[0].might, 1.2);
	const bool learnedPortal = std::any_of(end.captains[0].spells.begin(), end.captains[0].spells.end(), [](const KnownSpell & s)
	{
		return s.key == "townPortal";
	});
	EXPECT_TRUE(learnedPortal);
}

}
}
