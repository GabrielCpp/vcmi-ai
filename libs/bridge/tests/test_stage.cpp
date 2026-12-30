#include "vanguard/bridge/stage.h"

#include "vanguard/bridge/herald.h"
#include "vanguard/bred/campaigner.h"
#include "vanguard/sim/morning.h"

#include "world.h"

#include <gtest/gtest.h>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

Start field()
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	const int pile = addPlace(start, 3, 0);
	start.places[pile].id = 30;
	start.places[pile].gift.once[Res::Gold] = 700;
	const int hidden = addPlace(start, 9, 0);
	start.places[hidden].id = 31;
	start.places[hidden].seen = false;
	const int beside = addPlace(start, 8, 0);
	start.places[beside].id = 32;
	const int monster = addPlace(start, 3, 6);
	start.places[monster].id = 33;
	start.places[monster].zone = true;
	start.places[monster].guard = 400;
	start.places[monster].seen = false;
	return start;
}

class Toward : public Breeder
{
public:
	explicit Toward(Tile tile)
		: tile(tile)
	{
	}

	Bred breed(const Season & season, Plan, const Budget &, uint64_t) const override
	{
		const Atlas & atlas = season.rulebook.atlas();
		Bred bred;
		bred.plan.targets.resize(1);
		for(Node node = 0; node < atlas.size(); ++node)
			if(atlas.node(node).kind == NodeKind::Place && atlas.node(node).tile == tile)
				bred.plan.targets[0].push_back(Target{node, false});
		return bred;
	}

private:
	Tile tile;
};

}

TEST(Stage, AWinOverAGuardTheSeatHadNotSeenIsCounted)
{
	Start start = corridor();
	const int monster = addPlace(start, 5, 0);
	start.places[monster].zone = true;
	start.places[monster].guard = 400;
	start.places[monster].seen = false;
	const int prize = addPlace(start, 10, 1);
	start.places[prize].id = 34;
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	position.captains[0].points = 100000;
	Stage stage(rules, position);

	EXPECT_EQ(stage.moveToward(0, {10, 1, 0}), MoveResult::Arrived);
	EXPECT_TRUE(position.marks[atlas.placeNode(monster)] & Fallen);
	EXPECT_EQ(stage.unseenFights(), 1);
}

TEST(Stage, AMoveTakesThePlaceAtTheTile)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	const int64_t gold = position.purse[Res::Gold];
	Stage stage(rules, position);

	EXPECT_EQ(stage.moveToward(0, {3, 0, 0}), MoveResult::Arrived);
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(0));
	EXPECT_TRUE(position.marks[atlas.placeNode(0)] & Taken);
	EXPECT_EQ(position.purse[Res::Gold], gold + 700);
}

TEST(Stage, AMoveTowardAnUnseenPlaceEndsAtTheNearestKnownStop)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);

	stage.moveToward(0, {9, 0, 0});
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(2));
	EXPECT_FALSE(position.marks[atlas.placeNode(1)] & Taken);
}

TEST(Stage, TheGuardsAreTheStandingOnesTheSeatKnows)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);
	EXPECT_TRUE(stage.guards().empty());

	position.marks[atlas.placeNode(3)] |= Known;
	ASSERT_EQ(stage.guards().size(), 1u);
	EXPECT_EQ(stage.guards()[0].id, 33);
	EXPECT_EQ(stage.guards()[0].strength, 400);

	position.marks[atlas.placeNode(3)] |= Fallen;
	EXPECT_TRUE(stage.guards().empty());
}

TEST(Stage, ATurnPlannedOnTheMorningIsPlayedOnTheWholeMap)
{
	Atlas atlas(field(), quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);
	Drill drill;
	drill.months = 1;
	drill.seeds = 1;
	drill.rounds = 1;
	Campaigner planner([&] { return morning(rules, position, true); }, std::make_shared<Toward>(Tile{3, 0, 0}), std::make_shared<RatioOdds>(), drill);

	planner.takeTurn(stage);
	EXPECT_TRUE(position.marks[atlas.placeNode(0)] & Taken);
	EXPECT_FALSE(position.marks[atlas.placeNode(1)] & Taken);
}

TEST(Stage, HeraldBlocksNonGeneralWalkInAndTriggersRescoutOnScoutingSpellAndPortal)
{
	Start start = grass(12, 1);
	addHero(start, 0, 0);
	start.heroes[0].army = Army(5000);
	start.heroes[0].book = true;
	start.heroes[0].mana = 10;
	start.heroes[0].manaCap = 10;
	start.heroes[0].spells.push_back(KnownSpell{"viewAir", 2, 2});
	const int rival = addRival(start, 4, 0, 50000, 1500);
	const int portal = addPlace(start, 2, 0);
	start.places[portal].id = 77;
	start.places[portal].kind = "portal";
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);

	Herald scoutHerald(atlas, stage, odds, 0.80, 0.99, -1, true);
	scoutHerald.carryOut({sim::Cast{0, "viewAir", NoNode}});
	EXPECT_TRUE(scoutHerald.sawMore());

	Herald blocked(atlas, stage, odds, 0.80, 0.99, 1, true);
	blocked.carryOut({Leg{0, atlas.placeNode(rival)}});
	EXPECT_EQ(position.captains[0].at, atlas.campNode(0));

	Herald portalHerald(atlas, stage, odds, 0.80, 0.99, 0, true);
	portalHerald.carryOut({Leg{0, atlas.placeNode(portal)}});
	EXPECT_TRUE(portalHerald.sawMore());
}

TEST(Stage, AutoRallyOffPreservesVaultAndFitsExpeditionKit)
{
	Start start = grass(8, 1);
	start.rules.heads = {0, 5000, 80, 100};
	start.rules.speeds = {0, 12, 4, 4};
	start.rules.alignments = {0, 4, 4, 13};
	addTown(start, 0, 0);
	addHero(start, 0, 0);
	addHero(start, 0, 0);
	start.heroes[0].army = Army{};
	join(start.heroes[0].army, Troop{1, 20000});
	join(start.heroes[0].army, Troop{2, 1600});
	join(start.heroes[0].army, Troop{3, 1500});
	start.heroes[1].army = Army{};
	join(start.heroes[1].army, Troop{2, 4000});

	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);

	Herald herald(atlas, stage, odds, 0.72, 0.99, 0, true, -1, false);
	herald.carryOut({Station{1, 0, true}, Kit{0, 0, 6, 0, false}});

	EXPECT_TRUE(position.captains[1].garrisoned);
	EXPECT_EQ(position.captains[0].army.total(), 20000);
	EXPECT_EQ(position.captains[1].army.total(), 7100);
}

TEST(Stage, SetGarrisonedSwapsAndRejectsWrongSeatOrHero)
{
	Start start = grass(8, 1);
	addTown(start, 0, 0);
	addTown(start, 5, 0);
	addHero(start, 0, 0);
	addHero(start, 0, 0);
	start.heroes[0].army = Army(5000);
	start.heroes[1].army = Army(3000);

	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);

	const ObjectId h0 = start.heroes[0].id;
	const ObjectId h1 = start.heroes[1].id;
	const ObjectId t0 = start.towns[0].id;
	const ObjectId t1 = start.towns[1].id;

	EXPECT_FALSE(stage.setGarrisoned(h0, t1, true));
	EXPECT_FALSE(stage.setGarrisoned(9999, t0, true));
	EXPECT_TRUE(stage.setGarrisoned(h0, t0, true));
	EXPECT_TRUE(position.captains[0].garrisoned);
	EXPECT_TRUE(stage.setGarrisoned(h1, t0, true));
	EXPECT_FALSE(position.captains[0].garrisoned);
	EXPECT_TRUE(position.captains[1].garrisoned);
	EXPECT_TRUE(stage.setGarrisoned(h1, t0, false));
	EXPECT_FALSE(position.captains[1].garrisoned);
}

TEST(Stage, FitExpeditionMobilizesAndPeelsSlowAndRejectsWrongSeat)
{
	Start start = grass(8, 1);
	start.rules.heads = {0, 5000, 80, 100};
	start.rules.speeds = {0, 12, 4, 4};
	start.rules.alignments = {0, 4, 4, 13};
	addTown(start, 0, 0);
	addTown(start, 5, 0);
	addHero(start, 0, 0);
	start.heroes[0].army = Army{};
	join(start.heroes[0].army, Troop{1, 10000});
	join(start.heroes[0].army, Troop{2, 800});
	start.towns[0].garrison = Army{};
	join(start.towns[0].garrison, Troop{3, 1500});

	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	Stage stage(rules, position);

	const ObjectId h0 = start.heroes[0].id;
	const ObjectId t0 = start.towns[0].id;
	const ObjectId t1 = start.towns[1].id;

	EXPECT_FALSE(stage.fitExpedition(h0, t1, 0, -1, true));
	EXPECT_TRUE(stage.fitExpedition(h0, t0, 6, 0, false));
	EXPECT_EQ(position.captains[0].army.total(), 10000);
	EXPECT_EQ(position.seats[0].garrison.total(), 2300);

	EXPECT_TRUE(stage.fitExpedition(h0, t0, 0, -1, true));
	EXPECT_EQ(position.captains[0].army.total(), 12300);
	EXPECT_EQ(position.seats[0].garrison.total(), 0);
}

TEST(Stage, HeraldRecordsStationAndKitEventsAndBlocksAfterFailedStation)
{
	class FailingStationStage : public Stage
	{
	public:
		using Stage::Stage;
		int kitCalls = 0;
		int carryCalls = 0;
		bool setGarrisoned(ObjectId, ObjectId, bool) override { return false; }
		bool fitExpedition(ObjectId, ObjectId, int, int, bool) override
		{
			++kitCalls;
			return true;
		}
		MoveResult carry(ObjectId, ObjectId) override
		{
			++carryCalls;
			return MoveResult::Arrived;
		}
	};

	Start start = grass(8, 1);
	addTown(start, 0, 0);
	addHero(start, 0, 0);
	addHero(start, 2, 0);
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	Position position = first(atlas, 1);
	FailingStationStage game(rules, position);

	Herald herald(atlas, game, odds, 0.72, 0.99, 1, false, -1, false);
	const TurnReport rep = herald.carryOut({
		Station{0, 0, false},
		Kit{0, 0, 0, -1, true},
		Carry{0, 1},
	});

	EXPECT_EQ(game.kitCalls, 0);
	EXPECT_EQ(game.carryCalls, 0);
	ASSERT_EQ(rep.events.size(), 2u);
	const Step * s0 = std::get_if<Step>(&rep.events[0]);
	const Step * s1 = std::get_if<Step>(&rep.events[1]);
	ASSERT_NE(s0, nullptr);
	ASSERT_NE(s1, nullptr);
	EXPECT_EQ(s0->aim.kind, AimKind::Enlist);
	EXPECT_DOUBLE_EQ(s0->aim.worth, 0.0);
	EXPECT_EQ(s0->result, MoveResult::Stuck);
	EXPECT_EQ(s1->aim.kind, AimKind::Enlist);
	EXPECT_DOUBLE_EQ(s1->aim.worth, 1.0);
	EXPECT_EQ(s1->result, MoveResult::Stuck);
}
