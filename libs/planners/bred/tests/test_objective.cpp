#include "vanguard/bred/campaigner.h"
#include "vanguard/bred/objective.h"

#include "recorder.h"
#include "world.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

constexpr int FarTown = 50;
constexpr int NearTown = 51;
constexpr int Nest = 60;

int addFreeTown(Start & start, int id, int x, int y, int64_t guard)
{
	const int place = addPlace(start, x, y);
	start.places[place].id = id;
	start.places[place].kind = "town";
	start.places[place].renewal = Renewal::Owned;
	start.places[place].gift.daily[Res::Gold] = 500;
	start.places[place].guard = guard;
	TownSpec town;
	town.id = id;
	town.tile = {x, y, 0};
	town.held = false;
	start.towns.push_back(town);
	return place;
}

int addNest(Start & start, int x, int y)
{
	const int place = addPlace(start, x, y);
	start.places[place].id = Nest;
	start.places[place].kind = "dwelling";
	start.places[place].renewal = Renewal::Weekly;
	Units units;
	units.available = 5;
	units.growth = 5;
	units.unitStrength = 100;
	start.places[place].gift.units = {units};
	return place;
}

Start plain()
{
	Start start = grass(40, 3);
	addHero(start, 0, 1);
	start.heroes[0].id = 7;
	start.heroes[0].points = 500;
	start.heroes[0].daily = 500;
	return start;
}

struct Review
{
	Quest quest;
	std::vector<Ruling> rulings;
};

Review review(Purpose & purpose, const Start & start)
{
	Atlas atlas(start, quiet());
	RatioOdds odds;
	Rulebook rules(atlas, odds);
	const ArmyWorth worth;
	const LastEvening reckoning;
	Season season{rules, worth, reckoning, first(atlas, 1), 28, {1, 2, 3, 4}, {}};
	season.first.lead = 0;
	Plan plan;
	plan.lead = 0;
	Review out;
	out.quest = purpose.review(season, plan, out.rulings);
	return out;
}

}

TEST(Objectives, AMorningOpensTheFreeTownItsHeroBeats)
{
	Start start = plain();
	addNest(start, 2, 2);
	const int town = addFreeTown(start, FarTown, 20, 1, 200);
	Purpose purpose;
	const Review opened = review(purpose, start);

	EXPECT_EQ(opened.quest, (Quest{0, Atlas(start, quiet()).placeNode(town), false}));
	EXPECT_EQ(opened.rulings, (std::vector<Ruling>{{Verdict::Opened, Objective{Aspiration::Town, FarTown, {20, 1, 0}, 7, 1, 4}}}));
}

TEST(Objectives, ATownItsHeroCannotBeatIsNoObjective)
{
	Start start = plain();
	addFreeTown(start, FarTown, 20, 1, 5000);
	Purpose purpose;
	EXPECT_EQ(review(purpose, start).quest, Quest{});
	EXPECT_FALSE(purpose.objective());
}

TEST(Objectives, TheTownIsHeldOverTheNightAndANearerPrizeDoesNotMoveIt)
{
	Start start = plain();
	addFreeTown(start, FarTown, 20, 1, 200);
	Purpose purpose;
	review(purpose, start);
	start.day = 2;
	start.heroes[0].tile = {5, 1, 0};
	addNest(start, 6, 1);
	const Review held = review(purpose, start);

	ASSERT_EQ(held.rulings.size(), 1u);
	EXPECT_EQ(held.rulings[0].verdict, Verdict::Held);
	EXPECT_EQ(held.rulings[0].objective.opened, 1);
	EXPECT_EQ(held.quest.node, 0);
}

TEST(Objectives, ATownTakenIsDone)
{
	Start start = plain();
	const int town = addFreeTown(start, FarTown, 4, 1, 200);
	Purpose purpose;
	review(purpose, start);
	start.places[town].owner = Owner::Us;
	start.places[town].guard = 0;
	start.towns[0].held = true;

	EXPECT_EQ(review(purpose, start).rulings.front().verdict, Verdict::Done);
	EXPECT_FALSE(purpose.objective());
}

TEST(Objectives, ATownTheEnemyTookIsLost)
{
	Start start = plain();
	const int town = addFreeTown(start, FarTown, 20, 1, 200);
	Purpose purpose;
	review(purpose, start);
	start.places[town].owner = Owner::Other;

	EXPECT_EQ(review(purpose, start).rulings.front().verdict, Verdict::Lost);
}

TEST(Objectives, ATownWhoseGuardOutgrewTheHeroIsDropped)
{
	Start start = plain();
	const int town = addFreeTown(start, FarTown, 20, 1, 200);
	Purpose purpose;
	review(purpose, start);
	start.places[town].guard = 5000;

	EXPECT_EQ(review(purpose, start).rulings.front().verdict, Verdict::Dangerous);
	EXPECT_FALSE(purpose.objective());
}

TEST(Objectives, AnotherHeroTakesTheTownOverWhenTheFirstFell)
{
	Start start = plain();
	addFreeTown(start, FarTown, 20, 1, 200);
	Purpose purpose;
	review(purpose, start);
	start.heroes[0].id = 8;
	const Review held = review(purpose, start);

	ASSERT_EQ(held.rulings.size(), 1u);
	EXPECT_EQ(held.rulings[0].verdict, Verdict::Held);
	EXPECT_EQ(held.rulings[0].objective.hero, 8);
}

TEST(Objectives, ATownInHalfTheTimeBeatsTheOneHeld)
{
	Start start = plain();
	addFreeTown(start, FarTown, 28, 1, 200);
	Purpose purpose;
	ASSERT_EQ(review(purpose, start).rulings.size(), 1u);
	EXPECT_EQ(purpose.objective()->due, 6);
	addFreeTown(start, NearTown, 4, 1, 200);
	const Review turned = review(purpose, start);

	EXPECT_EQ(turned.rulings.back().objective.id, NearTown) << name(turned.rulings.back().verdict) << " due " << turned.rulings.back().objective.due;
	ASSERT_EQ(turned.rulings.size(), 2u);
	EXPECT_EQ(turned.rulings[0].verdict, Verdict::Beaten);
	EXPECT_EQ(turned.rulings[1].objective.id, NearTown);
}

TEST(Objectives, ATownBeatsADwellingHeld)
{
	Start start = plain();
	addNest(start, 10, 1);
	Purpose purpose;
	EXPECT_EQ(review(purpose, start).rulings.front().objective.kind, Aspiration::Dwelling);
	addFreeTown(start, FarTown, 20, 1, 200);

	EXPECT_EQ(review(purpose, start).rulings.back().objective.kind, Aspiration::Town);
}

TEST(Objectives, TroopsWaitingInATownAreFetchedWhenNoTownIsOpen)
{
	Start start = plain();
	addTown(start, 8, 1);
	start.towns[0].id = 3;
	start.towns[0].garrison = Army(3000);
	addNest(start, 2, 1);
	Purpose purpose;
	const Review opened = review(purpose, start);

	ASSERT_EQ(opened.rulings.size(), 1u);
	EXPECT_EQ(opened.rulings[0].objective.kind, Aspiration::Delivery);
	EXPECT_TRUE(opened.quest.home);

	start.towns[0].garrison = Army();
	start.heroes[0].army = Army(4000);
	EXPECT_EQ(review(purpose, start).rulings.front().verdict, Verdict::Done);
}

TEST(Objectives, ADeliveryBeatsADwellingHeld)
{
	Start start = plain();
	addNest(start, 15, 1);
	addTown(start, 8, 1);
	start.towns[0].id = 3;
	Purpose purpose;
	EXPECT_EQ(review(purpose, start).rulings.front().objective.kind, Aspiration::Dwelling);
	start.towns[0].garrison = Army(3000);
	const Review turned = review(purpose, start);

	ASSERT_EQ(turned.rulings.size(), 2u);
	EXPECT_EQ(turned.rulings[0].verdict, Verdict::Beaten);
	EXPECT_EQ(turned.rulings[1].objective.kind, Aspiration::Delivery);
}

TEST(Objectives, ADwellingItsHeroReachesLateIsHeld)
{
	Start start = plain();
	addNest(start, 22, 1);
	Purpose purpose;
	ASSERT_EQ(review(purpose, start).rulings.front().verdict, Verdict::Opened);
	start.heroes[0].points = 0;
	start.heroes[0].daily = 400;
	const Review late = review(purpose, start);

	ASSERT_EQ(late.rulings.size(), 1u);
	EXPECT_EQ(late.rulings[0].verdict, Verdict::Held);
	EXPECT_EQ(late.rulings[0].objective.due, 7);
}

TEST(Objectives, TheQuestComesBeforeThePlansTargets)
{
	Start start = plain();
	const int town = addFreeTown(start, FarTown, 12, 1, 200);
	const int near = addPlace(start, 1, 1);
	start.places[near].gift.once[Res::Gold] = 1000;
	start.heroes[0].tile = {3, 1, 0};
	RatioOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.habits.caution = 1.0;
	plan.targets = {{{atlas.placeNode(near), false}}};
	EXPECT_FALSE(rules.holds(play(rules, first(atlas, 1), plan, 2), 0));
	plan.quest = {0, atlas.placeNode(town), false};
	EXPECT_TRUE(rules.holds(play(rules, first(atlas, 1), plan, 2), 0));
}

TEST(Objectives, AGeneralOnAQuestStrikesNoOtherGuard)
{
	class Idle : public Breeder
	{
	public:
		Bred breed(const Season &, Plan from, const Budget &, uint64_t) const override
		{
			Bred bred;
			bred.plan = std::move(from);
			return bred;
		}
	};
	Start start = plain();
	addFreeTown(start, FarTown, 20, 1, 200);
	const auto walks = [&](bool objective)
	{
		Recorder game(start);
		game.band[0].strength = 1000;
		game.band[0].movePoints = 500;
		game.standing = {Guard{71, {0, 2, 0}, 100}};
		game.distance = {{{0, 2, 0}, 0.2}};
		Drill drill;
		drill.seeds = 4;
		drill.lands = 0;
		drill.strongestLeads = true;
		drill.objective = objective;
		Campaigner planner([&] { return start; }, std::make_shared<Idle>(), std::make_shared<RatioOdds>(), drill);
		planner.takeTurn(game);
		return std::count(game.said.begin(), game.said.end(), "move 7 0 2");
	};
	EXPECT_GT(walks(false), 0);
	EXPECT_EQ(walks(true), 0);
}
