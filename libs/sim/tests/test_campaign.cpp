#include "vanguard/sim/campaign.h"
#include "vanguard/sim/worth.h"

#include "world.h"

#include <random>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

namespace
{

class CoinOdds : public Meeting
{
public:
	double chance(int64_t, int64_t) const override { return 0.5; }
	double loss(int64_t, int64_t) const override { return 0.2; }
};

Start busy(uint32_t seed)
{
	std::mt19937 random(seed);
	auto pick = [&](int low, int high) { return static_cast<int>(random() % (high - low + 1)) + low; };
	Start start = grass(36, 36);
	start.purse[Res::Gold] = 6000;
	start.purse[Res::Wood] = 10;
	start.rules.hireCost[Res::Gold] = 2500;
	start.rules.hireArmy = 400;
	start.rules.tavern = {Army(400), Army(400)};
	start.rules.hireGain = 0.03;
	for(int i = 0; i < 40; ++i)
	{
		int x = pick(0, 35);
		int y = pick(0, 35);
		int step = pick(0, 6) == 0 ? 0 : 100;
		start.ground.step[start.ground.index({x, y, 0})] = static_cast<uint16_t>(step);
	}
	for(size_t i = 0; i < start.ground.seen.size(); ++i)
	{
		int x = static_cast<int>(i) % 36;
		int y = static_cast<int>(i) / 36;
		start.ground.seen[i] = (x - 18) * (x - 18) + (y - 18) * (y - 18) < 100 ? 1 : 0;
	}
	start.ground.step[start.ground.index({18, 18, 0})] = 100;
	TownSpec town;
	town.id = 0;
	town.tile = {18, 18, 0};
	BuildingSpec hall = building(1, 1500);
	hall.daily[Res::Gold] = 1000;
	BuildingSpec lair = building(2, 800);
	lair.level = 0;
	lair.growth = 12;
	lair.unitStrength = 70;
	lair.unitCost[Res::Gold] = 60;
	lair.needs = {1};
	BuildingSpec upgrade = building(3, 900);
	upgrade.level = 0;
	upgrade.growth = 12;
	upgrade.unitStrength = 100;
	upgrade.unitCost[Res::Gold] = 90;
	upgrade.replaces = 2;
	upgrade.needs = {2};
	BuildingSpec fort = building(4, 400);
	fort.fort = 50;
	fort.needs = {1};
	BuildingSpec second = building(5, 1000);
	second.level = 1;
	second.growth = 6;
	second.unitStrength = 250;
	second.unitCost[Res::Gold] = 250;
	second.unitCost[Res::Wood] = 1;
	second.needs = {4};
	town.buildings = {hall, lair, upgrade, fort, second};
	town.waiting = {0, 0};
	start.towns.push_back(town);
	addHero(start, 18, 18);
	start.heroes[0].gain = 0.05;
	for(int i = 0; i < 40; ++i)
	{
		int x = pick(0, 35);
		int y = pick(0, 35);
		if(start.ground.step[start.ground.index({x, y, 0})] == 0 || (x == 18 && y == 18))
			continue;
		bool taken = false;
		for(const PlaceSpec & other : start.places)
			taken = taken || (other.tile.x == x && other.tile.y == y);
		if(taken)
			continue;
		int index = addPlace(start, x, y);
		PlaceSpec & place = start.places[index];
		place.seen = start.ground.seen[start.ground.index({x, y, 0})] != 0;
		switch(pick(0, 5))
		{
		case 0:
			place.gift.once[Res::Gold] = pick(100, 800);
			break;
		case 1:
			place.gift.either = true;
			place.gift.once[Res::Gold] = 1500;
			place.gift.experience = 1000;
			place.guard = pick(100, 900);
			break;
		case 2:
			place.renewal = Renewal::Owned;
			place.gift.daily[Res::Gold] = 1000;
			place.guard = pick(100, 1500);
			place.guardExperience = 100;
			break;
		case 3:
			place.zone = true;
			place.guard = pick(200, 3000);
			place.guardExperience = pick(50, 400);
			break;
		case 4:
		{
			place.renewal = Renewal::Weekly;
			place.guard = pick(0, 800);
			Units units;
			units.available = pick(2, 9);
			units.growth = 4;
			units.unitStrength = 120;
			units.unitCost[Res::Gold] = 150;
			place.gift.units = {units};
			break;
		}
		default:
			place.renewal = Renewal::PerHero;
			place.gift.experience = 400;
			break;
		}
	}
	return start;
}

}

TEST(Play, TheSameSeedGivesAnEqualPositionTwice)
{
	Start start = busy(3);
	RatioOdds odds;
	Atlas atlas(start);
	Rulebook rules(atlas, odds);
	Plan plan;
	Position a = play(rules, first(atlas, 9), plan, 28);
	Position b = play(rules, first(atlas, 9), plan, 28);
	EXPECT_EQ(a, b);
	EXPECT_GT(a.won + a.lost, 0);
}

TEST(Play, AMonthPlayedOneDayAtATimeEndsLikeTheMonthPlayedWhole)
{
	Start start = busy(3);
	RatioOdds odds;
	Atlas atlas(start);
	Rulebook rules(atlas, odds);
	Plan plan;
	Position whole = play(rules, first(atlas, 9), plan, 28);
	Position stepped = first(atlas, 9);
	while(true)
	{
		stepped = oneDay(rules, std::move(stepped), plan, 28);
		if(stepped.day >= 28)
			break;
		rules.dawn(stepped);
	}
	EXPECT_EQ(stepped, whole);
	EXPECT_GT(whole.won + whole.lost, 0);
}

TEST(Play, ADifferentSeedCanGiveADifferentMonth)
{
	Start start = busy(3);
	RatioOdds odds(2.0);
	Atlas atlas(start);
	Rulebook rules(atlas, odds);
	Plan plan;
	bool differs = false;
	Position base = play(rules, first(atlas, 1), plan, 28);
	for(uint64_t seed = 2; seed < 12; ++seed)
		differs = differs || !(play(rules, first(atlas, seed), plan, 28) == base);
	EXPECT_TRUE(differs);
}

TEST(Play, ThePurseNeverGoesNegativeUnderARandomMonth)
{
	RatioOdds odds;
	for(uint32_t layout = 1; layout <= 6; ++layout)
	{
		Start start = busy(layout);
		Atlas atlas(start);
		Rulebook rules(atlas, odds);
		Plan plan;
		plan.habits.heroes = 3;
		for(int lastDay = 1; lastDay <= 28; ++lastDay)
		{
			Position position = play(rules, first(atlas, layout), plan, lastDay);
			for(int64_t amount : position.purse.amount)
				ASSERT_GE(amount, 0) << "layout " << layout << " day " << lastDay;
		}
	}
}

TEST(Play, ARowIsWrittenForEveryDay)
{
	Start start = busy(2);
	RatioOdds odds;
	Atlas atlas(start);
	Rulebook rules(atlas, odds);
	std::vector<DayRow> log;
	play(rules, first(atlas, 1), Plan{}, 10, &log);
	ASSERT_EQ(log.size(), 10u);
	for(size_t i = 0; i < log.size(); ++i)
		EXPECT_EQ(log[i].day, static_cast<int>(i) + 1);
	EXPECT_GE(log.back().known, log.front().known);
}

TEST(Play, TheDefaultGrowsTheArmyOverAMonth)
{
	Start start = busy(2);
	RatioOdds odds;
	Atlas atlas(start);
	Rulebook rules(atlas, odds);
	ArmyWorth worth;
	Position begin = first(atlas, 1);
	Position end = play(rules, begin, Plan{}, 28);
	EXPECT_GT(worth.of(end), worth.of(begin));
}

TEST(Play, APlansBuildOrderIsFollowed)
{
	Start start = grass(10, 10);
	start.purse[Res::Gold] = 150;
	TownSpec town;
	town.tile = {5, 5, 0};
	BuildingSpec big = building(1, 100);
	big.daily[Res::Gold] = 900;
	BuildingSpec small = building(2, 100);
	small.daily[Res::Gold] = 100;
	town.buildings = {big, small};
	start.towns.push_back(town);
	addHero(start, 0, 0);
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);

	Position byDefault = play(rules, first(atlas, 1), Plan{}, 1);
	EXPECT_EQ(byDefault.seats[0].built, (std::vector<uint8_t>{1, 0}));

	Plan plan;
	plan.builds = {{1, 0}};
	Position byPlan = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(byPlan.seats[0].built, (std::vector<uint8_t>{0, 1}));
}

TEST(Play, APlanAimsAtABuildingThroughWhatItNeeds)
{
	Start start = grass(10, 10);
	start.purse[Res::Gold] = 1000;
	TownSpec town;
	town.tile = {5, 5, 0};
	BuildingSpec income = building(1, 100);
	income.daily[Res::Gold] = 500;
	BuildingSpec base = building(2, 100);
	BuildingSpec middle = building(3, 100);
	middle.needs = {2};
	BuildingSpec top = building(4, 100);
	top.needs = {3};
	town.buildings = {income, base, middle, top};
	start.towns.push_back(town);
	addHero(start, 0, 0);
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.builds = {{3}};
	Position first = play(rules, sim::first(atlas, 1), plan, 1);
	EXPECT_EQ(first.seats[0].built, (std::vector<uint8_t>{0, 1, 0, 0}));
	Position third = play(rules, sim::first(atlas, 1), plan, 3);
	EXPECT_EQ(third.seats[0].built, (std::vector<uint8_t>{0, 1, 1, 1}));
}

TEST(Play, APlanBuildWaitsForGoldInsteadOfSkipping)
{
	Start start = grass(10, 10);
	start.purse[Res::Gold] = 50;
	TownSpec town;
	town.tile = {5, 5, 0};
	town.buildings = {building(1, 100), building(2, 10)};
	start.towns.push_back(town);
	addHero(start, 0, 0);
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.builds = {{0, 1}};
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(position.seats[0].built, (std::vector<uint8_t>{0, 0}));
}

TEST(Play, APlanPassesOverALoneBuildingAnotherSeatHolds)
{
	Start start = townStart();
	addTown(start, 2, 2);
	start.purse[Res::Gold] = 50;
	BuildingSpec capitol = building(13, 100);
	capitol.lone = true;
	BuildingSpec hall = building(11, 10);
	hall.daily[Res::Gold] = 5;
	start.towns[1].buildings = {capitol, hall};
	capitol.built = true;
	start.towns[0].buildings = {capitol};
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.builds = {{}, {0, 1}};
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(position.seats[1].built, (std::vector<uint8_t>{0, 1}));
}

TEST(Play, ATargetOrderIsFollowed)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int a = addPlace(start, 0, 5);
	int c = addPlace(start, 5, 0);
	start.places[a].gift.once[Res::Gold] = 100;
	start.places[c].gift.once[Res::Gold] = 100;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.targets = {{{atlas.placeNode(c), false}, {atlas.placeNode(a), false}}};
	Position cThenA = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(cThenA.captains[0].at, atlas.placeNode(a));
	EXPECT_TRUE(cThenA.marks[atlas.placeNode(c)] & Taken);
	plan.targets = {{{atlas.placeNode(a), false}, {atlas.placeNode(c), false}}};
	Position aThenC = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(aThenC.captains[0].at, atlas.placeNode(c));
}

TEST(Play, TheItineraryNamesTheDwellingThePlayOutReachesOnDayThree)
{
	Start start = grass(40, 3);
	addHero(start, 0, 0);
	const int dwelling = addPlace(start, 30, 0);
	start.places[dwelling].kind = "dwelling";
	start.places[dwelling].renewal = Renewal::Weekly;
	start.places[dwelling].gift.once[Res::Gold] = 1000;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	const Plan plan;
	Position reached = play(rules, first(atlas, 1), plan, 3);
	ASSERT_TRUE(reached.marks[atlas.placeNode(dwelling)] & Ours);
	Position second = play(rules, first(atlas, 1), plan, 1);
	ASSERT_FALSE(second.marks[atlas.placeNode(dwelling)] & Ours);
	const Plan carried = itinerary(rules, first(atlas, 1), plan, 3, 5);
	ASSERT_EQ(carried.targets.size(), 1u);
	EXPECT_EQ(carried.targets[0], (std::vector<Target>{Target{atlas.placeNode(dwelling), false}}));
}

TEST(Play, TheItineraryLeavesOutAPlaceTheHeroSetOutForButNeverReached)
{
	Start start = grass(40, 3);
	addHero(start, 0, 0);
	const int dwelling = addPlace(start, 30, 0);
	start.places[dwelling].kind = "dwelling";
	start.places[dwelling].renewal = Renewal::Weekly;
	start.places[dwelling].gift.once[Res::Gold] = 1000;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	const std::vector<Order> orders = today(rules, first(atlas, 1), Plan{}, 3);
	ASSERT_TRUE(std::any_of(orders.begin(), orders.end(), [&](const Order & order) { const auto * leg = std::get_if<Leg>(&order); return leg && leg->to == atlas.placeNode(dwelling); }));
	const Plan carried = itinerary(rules, first(atlas, 1), Plan{}, 3, 1);
	EXPECT_TRUE(carried.targets.empty() || carried.targets[0].empty());
}

TEST(Play, KeepingOpenDropsAPlaceAlreadyOursAndKeepsTheRest)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	const int owned = addPlace(start, 0, 5);
	const int open = addPlace(start, 5, 0);
	Atlas atlas(start, quiet());
	Position position = first(atlas, 1);
	position.marks[atlas.placeNode(owned)] |= Ours;
	Plan plan;
	plan.targets = {{{atlas.placeNode(owned), false}, {atlas.placeNode(open), false}}};
	keepOpen(plan, position, atlas);
	EXPECT_EQ(plan.targets[0], (std::vector<Target>{Target{atlas.placeNode(open), false}}));
}

TEST(Play, APlannedDwellingTheSeatCannotAffordIsPassedOver)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int lair = addPlace(start, 0, 5);
	int c = addPlace(start, 5, 0);
	Units units;
	units.available = 3;
	units.unitStrength = 120;
	units.unitCost[Res::Gold] = 150;
	start.places[lair].gift.units = {units};
	start.places[lair].renewal = Renewal::Weekly;
	start.places[c].gift.once[Res::Gold] = 100;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.targets = {{{atlas.placeNode(lair), false}, {atlas.placeNode(c), false}}};
	Position broke = play(rules, first(atlas, 1), plan, 1);
	EXPECT_FALSE(broke.marks[atlas.placeNode(lair)] & Taken);
	EXPECT_EQ(broke.captains[0].at, atlas.placeNode(c));

	Position rich = first(atlas, 1);
	rich.purse[Res::Gold] = 150;
	rich = play(rules, rich, plan, 1);
	EXPECT_TRUE(rich.marks[atlas.placeNode(lair)] & Taken);
	EXPECT_EQ(rich.captains[0].army.total(), 1120);
}

TEST(Play, APlannedLookoutWithNothingLeftToSeeIsPassedOver)
{
	Start start = grass(24, 24);
	addHero(start, 0, 0);
	int c = addPlace(start, 5, 0);
	start.places[c].gift.once[Res::Gold] = 100;
	AtlasOptions options;
	options.lookoutGap = 12;
	FixedOdds odds;
	Atlas atlas(start, options);
	Rulebook rules(atlas, odds);
	Node lookout = NoNode;
	for(Node node = 0; node < atlas.size(); ++node)
		if(atlas.node(node).kind == NodeKind::Lookout && atlas.node(node).tile == Tile{18, 18, 0})
			lookout = node;
	ASSERT_NE(lookout, NoNode);
	Plan plan;
	plan.targets = {{{lookout, false}, {atlas.placeNode(c), false}}};
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(c));
	EXPECT_EQ(position.purse[Res::Gold], 100);
}

TEST(Play, AFogLookoutWithNoWayIsPassedOver)
{
	Start start = grass(14, 7);
	fogFrom(start, 7);
	addHero(start, 0, 0);
	int pile = addPlace(start, 3, 3);
	start.places[pile].gift.once[Res::Gold] = 100;
	FixedOdds odds;
	Atlas atlas(start, gapped(7));
	Rulebook rules(atlas, odds);
	Node fog = fogLookout(atlas);
	ASSERT_NE(fog, NoNode);
	Plan plan;
	plan.targets = {{{fog, false}, {atlas.placeNode(pile), false}}};
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(pile));
	EXPECT_EQ(position.purse[Res::Gold], 100);
}

TEST(Play, TheDefaultWalksPastTheLastSeenTile)
{
	Start start = grass(21, 7);
	fogFrom(start, 7, 100);
	addHero(start, 0, 3);
	FixedOdds odds;
	Atlas atlas(start, gapped(7));
	Rulebook rules(atlas, odds);
	Node lookout = lookoutAt(atlas, {10, 3, 0});
	ASSERT_NE(lookout, NoNode);
	Position position = play(rules, first(atlas, 1), Plan{}, 1);
	EXPECT_TRUE(position.marks[lookout] & Taken);
}

TEST(Play, TheDefaultLeavesAnUnseenPlaceAlone)
{
	Start start = grass(21, 7);
	fogFrom(start, 7, 100);
	addHero(start, 0, 3);
	int hidden = addPlace(start, 9, 3);
	start.places[hidden].seen = false;
	start.places[hidden].gift.once[Res::Gold] = 100;
	FixedOdds odds;
	Atlas atlas(start, gapped(7));
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.habits.explore = 0;
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_FALSE(position.marks[atlas.placeNode(hidden)] & Taken);
	EXPECT_EQ(position.purse[Res::Gold], first(atlas, 1).purse[Res::Gold]);
}

TEST(Play, AnImpossibleEntryIsSkipped)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int hidden = addPlace(start, 8, 8);
	int c = addPlace(start, 5, 0);
	start.places[hidden].seen = false;
	start.places[c].gift.once[Res::Gold] = 100;
	std::fill(start.ground.seen.begin(), start.ground.seen.end(), 0);
	start.places[c].seen = true;
	start.towns.push_back({});
	start.towns[0].tile = {11, 11, 0};
	start.towns[0].buildings = {building(1, 10)};
	start.towns[0].buildings[0].needs = {99};
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.targets = {{{atlas.placeNode(hidden), false}, {NoNode, false}, {999, false}, {atlas.campNode(0), false}, {atlas.placeNode(c), false}}};
	plan.builds = {{-1, 7, 0}};
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(c));
	EXPECT_EQ(position.purse[Res::Gold], 100);
}

TEST(Play, APlannedTargetWhoseGuardTheHeroCannotBeatIsDeclined)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int strong = addPlace(start, 3, 0);
	int c = addPlace(start, 0, 5);
	start.places[strong].guard = 9000;
	start.places[strong].gift.once[Res::Gold] = 5000;
	start.places[c].gift.once[Res::Gold] = 100;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.targets = {{{atlas.placeNode(strong), false}, {atlas.placeNode(c), false}}};
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_TRUE(position.captains[0].alive);
	EXPECT_EQ(position.lost, 0);
	EXPECT_EQ(position.captains[0].at, atlas.placeNode(c));
	EXPECT_EQ(position.purse[Res::Gold], 100);
}

TEST(Play, APlannedTargetIsDeclinedWhenAGuardOnTheWayIsTooStrong)
{
	Start start = corridor();
	int beyond = addPlace(start, 10, 1);
	int monster = addPlace(start, 5, 0);
	start.places[beyond].gift.once[Res::Gold] = 5000;
	start.places[monster].zone = true;
	start.places[monster].guard = 9000;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.targets = {{{atlas.placeNode(beyond), false}}};
	Position position = play(rules, first(atlas, 1), plan, 4);
	EXPECT_TRUE(position.captains[0].alive);
	EXPECT_EQ(position.lost, 0);
	EXPECT_EQ(position.purse[Res::Gold], 0);
}

TEST(Play, AHeroWeakenedOnTheWayDeclinesTheNextGuard)
{
	Start start = corridor();
	int beyond = addPlace(start, 10, 1);
	int monster = addPlace(start, 5, 0);
	start.places[beyond].guard = 900;
	start.places[beyond].gift.once[Res::Gold] = 5000;
	start.places[monster].zone = true;
	start.places[monster].guard = 900;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.targets = {{{atlas.placeNode(beyond), false}}};
	Position position = play(rules, first(atlas, 1), plan, 4);
	EXPECT_TRUE(position.captains[0].alive);
	EXPECT_EQ(position.lost, 0);
	EXPECT_EQ(position.purse[Res::Gold], 0);
}

TEST(Play, ADefaultCaptainAvoidsAGuardItCannotBeat)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int strong = addPlace(start, 3, 0);
	start.places[strong].guard = 9000;
	start.places[strong].gift.once[Res::Gold] = 5000;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Position position = play(rules, first(atlas, 1), Plan{}, 5);
	EXPECT_TRUE(position.captains[0].alive);
	EXPECT_EQ(position.lost, 0);
	EXPECT_EQ(position.purse[Res::Gold], 0);
}

namespace
{

Start gapGuardStart()
{
	Start start = grass(13, 3);
	for(int y = 0; y < 3; ++y)
		start.ground.step[start.ground.index({8, y, 0})] = y == 1 ? 100 : 0;
	const int hero = addHero(start, 5, 1);
	start.heroes[hero].points = 800;
	start.heroes[hero].daily = 800;
	const int monster = addPlace(start, 8, 1);
	start.places[monster].zone = true;
	start.places[monster].guard = 300;
	const int mine = addPlace(start, 11, 1);
	start.places[mine].renewal = Renewal::Owned;
	start.places[mine].gift.daily[Res::Gold] = 1000;
	const int pile = addPlace(start, 0, 1);
	start.places[pile].gift.once[Res::Gold] = 300;
	return start;
}

}

TEST(Play, TheDefaultBeatsTheGuardInTheGapBeforeTheMineBehindIt)
{
	FixedOdds odds;
	Atlas atlas(gapGuardStart(), quiet());
	Rulebook rules(atlas, odds);
	ASSERT_EQ(atlas.way(atlas.campNode(0), atlas.placeNode(1)), nullptr);
	Plan plan;
	plan.habits.explore = 0;
	const Position position = oneDay(rules, first(atlas, 1), plan, 28);
	EXPECT_TRUE(position.marks[atlas.placeNode(0)] & Fallen);
	EXPECT_TRUE(position.marks[atlas.placeNode(1)] & Ours);
}

TEST(Play, TheDefaultLeavesTheGuardInTheGapWhenItCannotBeatIt)
{
	Start start = gapGuardStart();
	start.places[0].guard = 9000;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.habits.explore = 0;
	const Position position = play(rules, first(atlas, 1), plan, 5);
	EXPECT_EQ(position.lost, 0);
	EXPECT_FALSE(position.marks[atlas.placeNode(1)] & Ours);
	EXPECT_TRUE(position.marks[atlas.placeNode(2)] & Taken);
}

namespace
{

Start bareGuardStart()
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	start.heroes[0].gain = 0.05;
	addHero(start, 11, 11);
	start.heroes[1].army = Army(20000);
	start.heroes[1].points = 100;
	start.heroes[1].daily = 100;
	int guard = addPlace(start, 2, 0);
	start.places[guard].guard = 300;
	start.places[guard].guardExperience = 20;
	start.heroes[0].points = 300;
	start.heroes[0].daily = 300;
	for(int y = 1; y <= 3; ++y)
	{
		int chest = addPlace(start, 0, y);
		start.places[chest].gift.once[Res::Gold] = 15;
	}
	return start;
}

}

TEST(Play, ACaptainThatIsNotTheGeneralStillSkipsABareGuard)
{
	FixedOdds odds;
	Atlas atlas(bareGuardStart(), quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.lead = 1;
	plan.habits.heroes = 2;
	const Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_FALSE(position.marks[atlas.placeNode(0)] & Fallen);
}

TEST(Play, TheDefaultBuildsIncomeThenDwellingsThenTheirNeeds)
{
	Start start = grass(10, 10);
	start.purse[Res::Gold] = 100000;
	TownSpec town;
	town.tile = {5, 5, 0};
	BuildingSpec hall = building(1, 100);
	hall.daily[Res::Gold] = 500;
	BuildingSpec lair = building(2, 300);
	lair.level = 0;
	lair.growth = 5;
	lair.needs = {3};
	BuildingSpec tower = building(3, 200);
	BuildingSpec idle = building(4, 10);
	town.buildings = {hall, lair, tower, idle};
	town.waiting = {0};
	start.towns.push_back(town);
	addHero(start, 0, 0);
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	EXPECT_EQ(play(rules, first(atlas, 1), Plan{}, 1).seats[0].built, (std::vector<uint8_t>{1, 0, 0, 0}));
	EXPECT_EQ(play(rules, first(atlas, 1), Plan{}, 2).seats[0].built, (std::vector<uint8_t>{1, 0, 1, 0}));
	EXPECT_EQ(play(rules, first(atlas, 1), Plan{}, 3).seats[0].built, (std::vector<uint8_t>{1, 1, 1, 0}));
}

TEST(Play, TheDefaultHiresUpToTheHabitAndRecruits)
{
	Start start = grass(10, 10);
	start.purse[Res::Gold] = 20000;
	start.rules.hireCost[Res::Gold] = 2500;
	start.rules.hireArmy = 300;
	start.rules.tavern = {Army(300), Army(300)};
	TownSpec town;
	town.tile = {5, 5, 0};
	town.waiting = {10};
	BuildingSpec lair = building(1, 0);
	lair.built = true;
	lair.level = 0;
	lair.growth = 5;
	lair.unitStrength = 50;
	lair.unitCost[Res::Gold] = 10;
	town.buildings = {lair};
	start.towns.push_back(town);
	addHero(start, 0, 0);
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.habits.heroes = 2;
	Position position = play(rules, first(atlas, 1), plan, 1);
	EXPECT_EQ(position.captains.size(), 2u);
	EXPECT_EQ(position.captains[1].army.total(), 300 + 500);
	EXPECT_EQ(position.purse[Res::Gold], 20000 - 2500 - 100);
}

TEST(Campaign, ADayRowCountsGoldIncomeAndCopiesTheTally)
{
	Start start = grass(8, 8);
	addHero(start, 0, 0);
	World world(start);
	world.position.income[Res::Gold] = 700;
	world.position.income[Res::Wood] = 3;
	world.position.tally.buildGold = 12;
	DayRow row = dayRow(world.position);
	EXPECT_EQ(row.income, 700);
	EXPECT_EQ(row.tally, world.position.tally);
}

TEST(Play, APlanWithAGeneralGathersTheHiredArmyOnIt)
{
	Start start = townStart();
	start.heroes[0].tile = {6, 6, 0};
	start.rules.hireToken = 40;
	World world(start);
	Plan plan;
	plan.habits.heroes = 2;
	plan.lead = 0;
	Position end = oneDay(world.rules, world.position, plan, 3);
	ASSERT_EQ(end.captains.size(), 2u);
	EXPECT_EQ(end.captains[1].army.total(), 40);
	EXPECT_EQ(end.captains[0].army.total(), 1260);
}

TEST(Play, ACaptainThatIsNotTheGeneralBringsItsTroopsHome)
{
	Start start = townStart();
	addHero(start, 6, 6);
	start.purse[Res::Gold] = 0;
	start.rules.hireToken = 40;
	World world(start);
	Plan plan;
	plan.lead = 1;
	Position end = play(world.rules, world.position, plan, 3);
	ASSERT_EQ(end.captains.size(), 2u);
	EXPECT_EQ(end.captains[0].army.total(), 40);
	EXPECT_EQ(end.captains[1].army.total(), 1960);
}

TEST(Play, ACaptainWithOneCreatureIsNotSentHome)
{
	Start start = townStart();
	start.heroes[0].army = Army();
	start.heroes[0].army.troops[0] = Troop{46, 357};
	addHero(start, 6, 6);
	start.purse[Res::Gold] = 0;
	start.rules.hireToken = 59;
	start.rules.heads.assign(47, 0);
	start.rules.heads[46] = 357;
	World world(start);
	Plan plan;
	plan.lead = 1;
	for(const Order & order : today(world.rules, world.position, plan, 3))
	{
		const Leg * leg = std::get_if<Leg>(&order);
		EXPECT_FALSE(leg && leg->captain == 0 && leg->to == world.atlas.seatNode(0));
	}
}

TEST(Play, ACaptainBesideTheGeneralIsToldToCarryItsTroopsOver)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	addHero(start, 3, 0);
	start.rules.hireToken = 40;
	World world(start);
	Plan plan;
	plan.lead = 1;
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
	Position end = oneDay(world.rules, world.position, plan, 3);
	EXPECT_EQ(end.captains[0].army.total(), 40);
	EXPECT_EQ(end.captains[1].army.total(), 1960);
}

TEST(Play, ACaptainFarFromTheGeneralWalksItsTroopsOverInTwoDays)
{
	Start start = grass(30, 1);
	addHero(start, 0, 0);
	addHero(start, 20, 0);
	start.rules.hireToken = 40;
	World world(start);
	Plan plan;
	plan.lead = 1;
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
	Position evening = oneDay(world.rules, world.position, plan, 3);
	EXPECT_EQ(evening.captains[0].army.total(), 1000);
	Position end = play(world.rules, world.position, plan, 3);
	EXPECT_EQ(end.captains[0].army.total(), 40);
	EXPECT_EQ(end.captains[1].army.total(), 1960);
}

TEST(Play, ACaptainWithNothingToGiveFetchesTheGarrisonForTheGeneral)
{
	Start start = townStart();
	start.heroes[0].tile = {5, 6, 0};
	start.heroes[0].army = Army(40);
	addHero(start, 11, 6);
	int prize = addPlace(start, 11, 0);
	start.places[prize].gift.once[Res::Gold] = 100;
	start.purse[Res::Gold] = 0;
	start.rules.hireToken = 40;
	World world(start);
	world.position.seats[0].garrison = Army(500);
	Plan plan;
	plan.lead = 1;
	plan.targets = {{}, {Target{world.place(prize), false}}};
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Leg{0, world.atlas.seatNode(0), false})}), orders.end());
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
}

namespace
{

Start courierStart(std::vector<int> & prizes, std::vector<int> & chiefs)
{
	Start start = townStart();
	start.heroes[0].tile = {5, 6, 0};
	start.heroes[0].army = Army(40);
	addHero(start, 11, 6);
	for(const Tile corner : {Tile{0, 0, 0}, Tile{0, 11, 0}, Tile{0, 5, 0}, Tile{0, 7, 0}})
	{
		const int prize = addPlace(start, corner.x, corner.y);
		start.places[prize].gift.once[Res::Gold] = 100;
		prizes.push_back(prize);
	}
	const int far = addPlace(start, 11, 0);
	start.places[far].gift.once[Res::Gold] = 100;
	chiefs.push_back(far);
	start.heroes[1].points = 300;
	start.heroes[1].daily = 300;
	start.purse[Res::Gold] = 0;
	start.rules.hireToken = 40;
	std::fill(start.ground.step.begin(), start.ground.step.end(), 400);
	return start;
}

}

TEST(Play, ACaptainWithItsOwnTargetsStillCarriesABigGarrisonToTheGeneral)
{
	std::vector<int> prizes;
	std::vector<int> chiefs;
	World world(courierStart(prizes, chiefs));
	world.position.seats[0].garrison = Army(500);
	world.position.captains[1].army = Army(1000);
	Plan plan;
	plan.lead = 1;
	plan.targets = {{}, {}};
	for(const int prize : prizes)
		plan.targets[0].push_back(Target{world.place(prize), false});
	for(const int prize : chiefs)
		plan.targets[1].push_back(Target{world.place(prize), false});
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	const bool legged = std::find(orders.begin(), orders.end(), Order{(Leg{0, world.atlas.seatNode(0), false})}) != orders.end();
	const bool carried = std::find(orders.begin(), orders.end(), Order{(Carry{0})}) != orders.end();
	EXPECT_TRUE(legged || carried);
}

namespace
{

World fieldWorld(int64_t army, std::vector<int> & prizes, Plan & plan)
{
	std::vector<int> chiefs;
	World world(courierStart(prizes, chiefs));
	world.position.captains[1].army = Army(1000);
	world.position.captains[0].army = Army(army);
	world.position.captains[1].points = 0;
	world.position.captains[1].daily = 0;
	plan.lead = 1;
	plan.targets = {{}, {}};
	for(const int prize : prizes)
		plan.targets[0].push_back(Target{world.place(prize), false});
	for(const int prize : chiefs)
		plan.targets[1].push_back(Target{world.place(prize), false});
	world.position.lead = plan.lead;
	return world;
}

}

TEST(Play, ACaptainInTheFieldWithABigArmyCarriesItToTheGeneralBeforeItsTargets)
{
	std::vector<int> prizes;
	Plan plan;
	World world = fieldWorld(500, prizes, plan);
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
}

TEST(Play, ACarryTheNightForgotStillGoesOn)
{
	std::vector<int> prizes;
	Plan plan;
	World world = fieldWorld(500, prizes, plan);
	Position evening = oneDay(world.rules, world.position, plan, 3);
	world.rules.dawn(evening);
	evening.captains[0].carries = false;
	evening.captains[0].to = NoNode;
	evening.captains[0].aim = NoNode;
	evening.captains[0].gone = 0;
	std::vector<Order> orders = today(world.rules, evening, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
	Position end = play(world.rules, evening, plan, 6);
	EXPECT_GE(end.captains[1].army.total(), 1000 + 500 - 100);
}

TEST(Play, ACaptainInTheFieldWithABigArmyPassesASmallGarrisonOnItsWay)
{
	std::vector<int> prizes;
	Plan plan;
	World world = fieldWorld(500, prizes, plan);
	world.position.seats[0].garrison = Army(100);
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Leg{0, world.atlas.seatNode(0), false})}), orders.end());
}

TEST(Play, ASmallArmyInTheFieldLeavesTheCaptainOnItsTargets)
{
	std::vector<int> prizes;
	Plan plan;
	World world = fieldWorld(200, prizes, plan);
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Leg{0, world.atlas.seatNode(0), false})}), orders.end());
}

TEST(Play, ASmallGarrisonLeavesTheCaptainOnItsTargets)
{
	std::vector<int> prizes;
	std::vector<int> chiefs;
	World world(courierStart(prizes, chiefs));
	world.position.seats[0].garrison = Army(100);
	world.position.captains[1].army = Army(1000);
	Plan plan;
	plan.lead = 1;
	plan.targets = {{}, {}};
	for(const int prize : prizes)
		plan.targets[0].push_back(Target{world.place(prize), false});
	for(const int prize : chiefs)
		plan.targets[1].push_back(Target{world.place(prize), false});
	std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Leg{0, world.atlas.seatNode(0), false})}), orders.end());
	EXPECT_EQ(std::find(orders.begin(), orders.end(), Order{(Carry{0})}), orders.end());
}

TEST(Play, ABigGarrisonReachesTheGeneralWithinDays)
{
	std::vector<int> prizes;
	std::vector<int> chiefs;
	World world(courierStart(prizes, chiefs));
	world.position.seats[0].garrison = Army(500);
	world.position.captains[1].army = Army(1000);
	Plan plan;
	plan.lead = 1;
	plan.targets = {{}, {}};
	for(const int prize : prizes)
		plan.targets[0].push_back(Target{world.place(prize), false});
	for(const int prize : chiefs)
		plan.targets[1].push_back(Target{world.place(prize), false});
	world.position.lead = plan.lead;
	const int64_t moved = world.rules.delivery(world.position, 0, 0).moved;
	Position end = play(world.rules, world.position, plan, 6);
	EXPECT_GE(end.captains[1].army.total(), 1000 + moved);
}

TEST(Play, ACourierHandsOffToAnIntermediateRelayHero)
{
	Start start = grass(46, 3);
	addTown(start, 0, 1);
	addHero(start, 0, 1);
	addHero(start, 10, 1);
	addHero(start, 40, 1);
	start.heroes[0].daily = 1500;
	start.heroes[1].daily = 1500;
	start.heroes[2].daily = 1500;
	World world(start);
	world.position.captains[0].army = Army(100);
	world.position.captains[1].army = Army(100);
	world.position.captains[2].army = Army(10000);
	world.position.seats[0].garrison = Army(5000);
	Plan plan;
	plan.lead = 2;
	plan.habits.couriers = true;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	const bool relayed = std::any_of(orders.begin(), orders.end(), [](const Order & order)
	{
		const auto * carry = std::get_if<Carry>(&order);
		return carry && carry->captain == 0 && carry->with == 1;
	});
	EXPECT_TRUE(relayed);
}

TEST(Play, TheGeneralItselfCarriesNothing)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	addHero(start, 3, 0);
	start.rules.hireToken = 40;
	World world(start);
	Plan plan;
	plan.lead = 1;
	for(const Order & order : today(world.rules, world.position, plan, 3))
	{
		const Carry * carry = std::get_if<Carry>(&order);
		EXPECT_FALSE(carry && carry->captain == 1);
	}
}

TEST(Play, ACaptainFarFromHomeComesBackForTheTroopsThatWait)
{
	Start start = grass(46, 3);
	addTown(start, 0, 1);
	addHero(start, 45, 1);
	addPlace(start, 22, 1);
	int pile = addPlace(start, 45, 2);
	start.places[pile].gift.once[Res::Gold] = 10;
	World world(start);
	world.position.seats[0].garrison = Army(5000);
	Plan plan;
	ASSERT_EQ(world.atlas.way(world.position.captains[0].at, world.atlas.seatNode(0)), nullptr);
	std::vector<Order> orders = today(world.rules, world.position, plan, 9);
	const Leg * first = nullptr;
	for(const Order & order : orders)
		if(!first)
			first = std::get_if<Leg>(&order);
	ASSERT_NE(first, nullptr);
	EXPECT_NE(first->to, world.place(pile));
	Position end = play(world.rules, world.position, plan, 9);
	EXPECT_EQ(end.seats[0].garrison.total(), 0);
	EXPECT_EQ(end.captains[0].army.total(), 6000);
}

TEST(Play, AGeneralComesHomeForTheTroopsThatWait)
{
	Start start = townStart();
	addHero(start, 6, 6);
	start.purse[Res::Gold] = 0;
	start.rules.hireToken = 40;
	World world(start);
	Plan plan;
	plan.lead = 0;
	Position end = play(world.rules, world.position, plan, 3);
	EXPECT_EQ(end.captains[0].army.total(), 1960);
	EXPECT_EQ(end.captains[1].army.total(), 40);
	EXPECT_EQ(end.seats[0].garrison.total(), 0);
}

TEST(Play, TailWorthTakesAFightThatPaysInLevels)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	start.heroes[0].gain = 0.02;
	int guard = addPlace(start, 3, 0);
	start.places[guard].guard = 600;
	start.places[guard].guardExperience = 2000;
	FixedOdds odds(1.0, 0.6);
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan fights;
	fights.targets = {{{atlas.placeNode(guard), false}}};
	Plan stays;
	stays.habits.experienceGold = 0.0;
	const Position took = play(rules, first(atlas, 1), fights, 1);
	const Position idled = play(rules, first(atlas, 1), stays, 1);
	ASSERT_EQ(took.won, 1);
	ASSERT_GT(took.captains[0].level, idled.captains[0].level);
	ASSERT_LT(took.captains[0].army.total(), idled.captains[0].army.total());
	const auto output = std::make_shared<const OutputWorth>(14);
	EXPECT_LT(output->of(rules, took), output->of(rules, idled));
	const TailWorth tail(output, 5.0, 14);
	EXPECT_GT(tail.of(rules, took), tail.of(rules, idled));
}

TEST(Play, TailWorthTakesAGoldMineOverAChestTheTownsCannotSpend)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int mine = addPlace(start, 8, 0);
	start.places[mine].renewal = Renewal::Owned;
	start.places[mine].gift.daily[Res::Gold] = 1000;
	int chest = addPlace(start, 0, 8);
	start.places[chest].renewal = Renewal::Never;
	start.places[chest].gift.once[Res::Gold] = 3000;
	FixedOdds odds(1.0, 0.6);
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan takesMine;
	takesMine.targets = {{{atlas.placeNode(mine), false}}};
	Plan takesChest;
	takesChest.targets = {{{atlas.placeNode(chest), false}}};
	const Position minePos = play(rules, first(atlas, 1), takesMine, 1);
	const Position chestPos = play(rules, first(atlas, 1), takesChest, 1);
	ASSERT_TRUE(minePos.marks[atlas.placeNode(mine)] & Ours);
	ASSERT_FALSE(minePos.marks[atlas.placeNode(chest)] & Taken);
	ASSERT_TRUE(chestPos.marks[atlas.placeNode(chest)] & Taken);
	ASSERT_FALSE(chestPos.marks[atlas.placeNode(mine)] & Ours);
	const TailWorth tail(std::make_shared<const OutputWorth>(14), 5.0, 14);
	EXPECT_GT(tail.of(rules, minePos), tail.of(rules, chestPos));
}

TEST(Play, HiresNoMoreThanTheHabitAllows)
{
	Start start = grass(30, 6);
	start.purse[Res::Gold] = 100000;
	start.rules.hireCost[Res::Gold] = 2500;
	start.rules.hireArmy = 300;
	start.rules.hireToken = 300;
	start.rules.tavern = {Army(300), Army(300)};
	start.rules.heroCap = 8;
	TownSpec town;
	town.tile = {0, 0, 0};
	town.waiting = {0};
	start.towns.push_back(town);
	for(int i = 0; i < 60; ++i)
	{
		int guard = addPlace(start, 3 + i / 6, i % 6);
		start.places[guard].guard = 100;
		start.places[guard].zone = true;
		start.places[guard].gift.once[Res::Gold] = 100;
	}
	CoinOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.habits.heroes = 1;
	plan.habits.caution = 0.4;
	Position position = play(rules, first(atlas, 1), plan, 28);
	const int hired = static_cast<int>(position.captains.size());
	EXPECT_GE(position.lost, 3);
	EXPECT_LE(hired, plan.habits.heroes + 4);
}

namespace
{

struct Ambush
{
	Start start = grass(12, 12);
	int far = 0;
	int rival = 0;

	explicit Ambush(int64_t army = 1000, int reach = 300)
	{
		addHero(start, 0, 0);
		start.heroes[0].army = Army(army);
		start.heroes[0].points = 600;
		start.heroes[0].daily = 600;
		far = addPlace(start, 11, 0);
		start.places[far].gift.once[Res::Gold] = 100;
		rival = addPlace(start, 6, 3);
		start.places[rival].kind = "rival";
		start.places[rival].owner = Owner::Other;
		start.places[rival].guard = 5000;
		start.places[rival].reach = reach;
	}
};

bool gives(const std::vector<Order> & orders, int captain)
{
	for(const Order & order : orders)
	{
		if(const Leg * leg = std::get_if<Leg>(&order); leg && leg->captain == captain)
			return true;
		if(const Venture * venture = std::get_if<Venture>(&order); venture && venture->captain == captain)
			return true;
	}
	return false;
}

}

TEST(Campaign, ACaptainStopsShortOfAStrongerRivalsReach)
{
	Ambush ambush;
	World world(ambush.start);
	Plan plan;
	plan.targets = {{{world.place(ambush.far), false}}};
	const Node camp = world.position.captains[0].at;
	ASSERT_FALSE(world.rules.exposed(world.position, world.position.captains[0]));
	EXPECT_FALSE(gives(today(world.rules, world.position, plan, 28), 0));
	const Position evening = oneDay(world.rules, world.position, plan, 28);
	EXPECT_EQ(evening.captains[0].at, camp);
	EXPECT_EQ(evening.captains[0].gone, 0);
	EXPECT_TRUE(evening.captains[0].alive);
}

TEST(Campaign, ACaptainStrongerThanTheRivalWalksOn)
{
	Ambush ambush(10000);
	World world(ambush.start);
	Plan plan;
	plan.targets = {{{world.place(ambush.far), false}}};
	EXPECT_TRUE(gives(today(world.rules, world.position, plan, 28), 0));
	EXPECT_EQ(oneDay(world.rules, world.position, plan, 28).captains[0].gone, 600);
}

TEST(Campaign, ACaptainInReachFleesToAHeldSeat)
{
	Start start = townStart();
	start.heroes[0].tile = {5, 6, 0};
	int near = addPlace(start, 2, 8);
	start.places[near].gift.once[Res::Gold] = 100;
	int rival = addPlace(start, 1, 6);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 5000;
	start.places[rival].reach = 400;
	World world(start);
	Plan plan;
	plan.targets = {{{world.place(near), false}}};
	ASSERT_TRUE(world.rules.exposed(world.position, world.position.captains[0]));
	const Position evening = oneDay(world.rules, world.position, plan, 28);
	EXPECT_EQ(evening.captains[0].at, world.atlas.seatNode(0));
	EXPECT_FALSE(world.rules.exposed(evening, evening.captains[0]));
}

TEST(Campaign, ACaptainWithNoRefugeStaysPut)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int far = addPlace(start, 11, 0);
	start.places[far].gift.once[Res::Gold] = 100;
	int rival = addPlace(start, 6, 3);
	start.places[rival].kind = "rival";
	start.places[rival].owner = Owner::Other;
	start.places[rival].guard = 5000;
	start.places[rival].reach = 100000;
	World world(start);
	Plan plan;
	plan.targets = {{{world.place(far), false}}};
	const Node camp = world.position.captains[0].at;
	const Position evening = oneDay(world.rules, world.position, plan, 28);
	EXPECT_EQ(evening.captains[0].at, camp);
	EXPECT_EQ(evening.captains[0].gone, 0);
}

TEST(Campaign, AMonthWithAShelteredCaptainKeepsIt)
{
	Ambush ambush;
	World world(ambush.start);
	Plan plan;
	plan.targets = {{{world.place(ambush.far), false}}};
	const Position month = play(world.rules, world.position, plan, 3);
	EXPECT_EQ(month.lost, 0);
	EXPECT_TRUE(month.captains[0].alive);
}

namespace
{

Start bookStart(bool combat)
{
	Start start = townStart();
	start.towns[0].guild = 1;
	start.towns[0].spells = {GuildSpell{"magicArrow", 1, combat, !combat}};
	start.heroes[0].tile = start.towns[0].tile;
	start.heroes[0].castMight = 1.5;
	return start;
}

}

TEST(Campaign, TheGeneralBuysABookWhenItsSpellsPay)
{
	World world(bookStart(true));
	Plan plan;
	plan.lead = 0;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Study{0, 0})}), orders.end());
	const Position end = oneDay(world.rules, world.position, plan, 3);
	EXPECT_TRUE(end.captains[0].book);
	EXPECT_TRUE(end.captains[0].casts);
}

TEST(Campaign, TheGeneralBuysNoBookWhenItsSpellsDoNotPay)
{
	Plan plan;
	plan.lead = 0;
	World adventure(bookStart(false));
	for(const Order & order : today(adventure.rules, adventure.position, plan, 3))
		EXPECT_FALSE(std::holds_alternative<Study>(order));
	World world(bookStart(true));
	plan.habits.book = false;
	for(const Order & order : today(world.rules, world.position, plan, 3))
		EXPECT_FALSE(std::holds_alternative<Study>(order));
	Start poor = bookStart(true);
	poor.purse[Res::Gold] = 400;
	World broke(poor);
	plan.habits.book = true;
	for(const Order & order : today(broke.rules, broke.position, plan, 3))
		EXPECT_FALSE(std::holds_alternative<Study>(order));
}

TEST(Campaign, TheGeneralForgesABallistaBeforeABorderlineFight)
{
	Start start = townStart();
	start.towns[0].machines = {Machine{"ballista", 2500, 300.0}};
	start.heroes[0].tile = start.towns[0].tile;
	World world(start);
	Plan plan;
	plan.lead = 0;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Forge{0, 0, "ballista"})}), orders.end());
	const Position end = oneDay(world.rules, world.position, plan, 3);
	EXPECT_DOUBLE_EQ(end.captains[0].extra, 300.0);
	plan.habits.forge = false;
	for(const Order & order : today(world.rules, world.position, plan, 3))
		EXPECT_FALSE(std::holds_alternative<Forge>(order));
}

namespace
{

Start merchantStart(int64_t cost, double might)
{
	Start start = grass(12, 12);
	start.purse[Res::Gold] = 1000;
	addHero(start, 0, 0);
	const int merchant = addPlace(start, 6, 0);
	start.places[merchant].kind = "merchant";
	start.places[merchant].offers = {Offer{"sword", cost, might}};
	return start;
}

}

TEST(Campaign, TheGeneralDetoursToAMerchantWhenTheOfferPays)
{
	World world(merchantStart(300, 2.0));
	Plan plan;
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{Leg{0, world.place(0), false}}), orders.end());
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Shop{0, 0, "sword"})}), orders.end());
	const Position end = oneDay(world.rules, world.position, plan, 3);
	EXPECT_EQ(end.purse[Res::Gold], 700);
	EXPECT_DOUBLE_EQ(end.captains[0].might, 2.0);
}

TEST(Campaign, TheGeneralSkipsAMerchantWhenTheOfferCostsMoreThanItAdds)
{
	World world(merchantStart(900, 1.2));
	Plan plan;
	for(const Order & order : today(world.rules, world.position, plan, 3))
	{
		EXPECT_FALSE(std::holds_alternative<Leg>(order));
		EXPECT_FALSE(std::holds_alternative<Shop>(order));
	}
}

TEST(Campaign, APortalBeatsAFourDayWalkHome)
{
	Start start = grass(60, 4);
	start.rules.hireCost[Res::Gold] = 2500;
	const int town = addTown(start, 0, 0);
	start.towns[town].garrison = Army(500);
	const int hero = addHero(start, 50, 0);
	bless(start, hero, 20, std::vector<KnownSpell>{KnownSpell{"townPortal", 8, 1}});
	AtlasOptions wide = quiet();
	wide.reach = 10000;
	World world(start, wide);
	Plan plan;
	plan.targets = {{Target{world.atlas.seatNode(0), false}}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 6);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Cast{0, "townPortal", world.atlas.seatNode(0)})}), orders.end());
	Start bare = start;
	bare.heroes[0].spells.clear();
	World walker(bare, wide);
	for(const Order & order : today(walker.rules, walker.position, plan, 6))
		EXPECT_FALSE(std::holds_alternative<Cast>(order));
}

TEST(Campaign, TheGeneralDoorsPastAGuardItWouldLose)
{
	Start start = grass(30, 1);
	const int hero = addHero(start, 0, 0);
	bless(start, hero, 40, std::vector<KnownSpell>{KnownSpell{"dimensionDoor", 15, 1}});
	const int guard = addPlace(start, 4, 0);
	start.places[guard].zone = true;
	start.places[guard].guard = 100000;
	const int prize = addPlace(start, 8, 0);
	start.places[prize].gift.once[Res::Gold] = 500;
	RatioOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.targets = {{Target{atlas.placeNode(prize), false}}};
	const std::vector<Order> orders = today(rules, first(atlas, 1), plan, 3);
	EXPECT_NE(std::find(orders.begin(), orders.end(), Order{(Cast{0, "dimensionDoor", atlas.placeNode(prize)})}), orders.end());
	const Position end = oneDay(rules, first(atlas, 1), plan, 3);
	EXPECT_EQ(end.purse[Res::Gold], 500);
}

TEST(Campaign, TheGeneralFliesWhenFlightSavesADay)
{
	Start start = grass(40, 4);
	for(int y = 0; y < 4; ++y)
		start.ground.step[start.ground.index({5, y, 0})] = 1000;
	const int hero = addHero(start, 0, 0);
	bless(start, hero, 20, std::vector<KnownSpell>{KnownSpell{"fly", 10, 3}});
	const int prize = addPlace(start, 14, 0);
	start.places[prize].gift.once[Res::Gold] = 500;
	AtlasOptions wide = quiet();
	wide.reach = 10000;
	World world(start, wide);
	Plan plan;
	plan.targets = {{Target{world.place(prize), false}}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	const auto cast = std::find(orders.begin(), orders.end(), Order{(Cast{0, "fly", NoNode})});
	const auto leg = std::find(orders.begin(), orders.end(), Order{(Leg{0, world.place(prize), false})});
	ASSERT_NE(cast, orders.end());
	ASSERT_NE(leg, orders.end());
	EXPECT_LT(cast, leg);
}

TEST(Campaign, TheGeneralWalksTheWaterBeforeALegAcrossIt)
{
	Start start = strait();
	const int hero = addHero(start, 4, 1);
	bless(start, hero, 20, std::vector<KnownSpell>{KnownSpell{"waterWalk", 5, 1}});
	const int prize = addPlace(start, 10, 1);
	start.places[prize].gift.once[Res::Gold] = 500;
	World world(start);
	Plan plan;
	plan.targets = {{Target{world.place(prize), false}}};
	const std::vector<Order> orders = today(world.rules, world.position, plan, 3);
	const auto cast = std::find(orders.begin(), orders.end(), Order{(Cast{0, "waterWalk", NoNode})});
	const auto leg = std::find(orders.begin(), orders.end(), Order{(Leg{0, world.place(prize), false})});
	ASSERT_NE(cast, orders.end());
	ASSERT_NE(leg, orders.end());
	EXPECT_LT(cast, leg);
}

TEST(Campaign, PromisesNameThePileTheHeroTakesAndTheDay)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	const int pile = addPlace(start, 2, 0);
	start.places[pile].gift.once[Res::Gold] = 500;
	World world(start);
	Plan plan;
	plan.targets = {{Target{world.place(pile), false}}};
	const std::vector<Promise> promised = promises(world.rules, world.position, plan, 3, 3);
	const Promise taken{world.position.day, Pledge::Taken, start.places[pile].id, start.heroes[0].id, 0};
	EXPECT_NE(std::find(promised.begin(), promised.end(), taken), promised.end());
}

TEST(Campaign, AheadRowsAreMorningsAfterTheDawn)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	addRival(start, 5, 0, 5000, 1500);
	World world(start);
	const Plan plan;
	const std::vector<DayRow> rows = ahead(world.rules, world.position, plan, 3, {1, 2});
	ASSERT_EQ(rows.size(), 2u);
	EXPECT_EQ(rows[0].day, world.position.day + 1);
	EXPECT_EQ(rows[1].day, world.position.day + 2);
	EXPECT_EQ(rows[0].lost, 1);
	EXPECT_EQ(dayRow(oneDay(world.rules, world.position, plan, 3)).lost, 0);
}

namespace
{

Plan meetingPlan(const Atlas & atlas)
{
	Plan plan;
	plan.lead = 1;
	plan.habits.heroes = 3;
	plan.shares = {0, 0, 1};
	plan.hold = 1000;
	plan.targets = {{}, {}, {{atlas.placeNode(static_cast<int>(atlas.start().places.size()) - 1), false}}};
	return plan;
}

}

TEST(Play, ACourierBringsTheRecruitsToItsMeetingAndTheGeneralWinsTheGuardItRefusedAlone)
{
	FixedOdds odds;
	Atlas atlas(meetingStart(), quiet());
	Rulebook rules(atlas, odds);
	const Position start = first(atlas, 1);
	Plan plan = meetingPlan(atlas);
	const Position alone = play(rules, start, plan, start.day);
	const Node guard = plan.targets[2][0].node;
	EXPECT_FALSE(alone.marks[guard] & Fallen);
	plan.meets = {{start.day, 0, 2}};
	const Position met = play(rules, start, plan, start.day);
	EXPECT_TRUE(met.marks[guard] & Fallen);
	EXPECT_TRUE(met.captains[2].alive);
}

TEST(Play, ATargetPastItsLastDayIsPassedOver)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int a = addPlace(start, 0, 5);
	int c = addPlace(start, 5, 0);
	start.places[a].gift.once[Res::Gold] = 100;
	start.places[c].gift.once[Res::Gold] = 100;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Position morning = first(atlas, 1);
	morning.day = 3;
	Plan plan;
	plan.targets = {{{atlas.placeNode(a), false, morning.day}, {atlas.placeNode(c), false}}};
	EXPECT_EQ(play(rules, morning, plan, morning.day).captains[0].at, atlas.placeNode(c));
	plan.targets = {{{atlas.placeNode(a), false, morning.day - 1}, {atlas.placeNode(c), false}}};
	EXPECT_EQ(play(rules, morning, plan, morning.day).captains[0].at, atlas.placeNode(a));
}

TEST(Play, ARouteStopBeforeOneTheHeroReachedIsPassedOver)
{
	Start start = grass(12, 12);
	addHero(start, 0, 0);
	int a = addPlace(start, 0, 5);
	int c = addPlace(start, 5, 0);
	start.places[a].gift.once[Res::Gold] = 100;
	start.places[c].gift.once[Res::Gold] = 100;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Position morning = first(atlas, 1);
	Plan plan;
	plan.targets = {{{atlas.placeNode(a), false, 9}, {atlas.placeNode(c), false, 9}}};
	const Position walked = play(rules, morning, plan, morning.day);
	EXPECT_EQ(walked.captains[0].at, atlas.placeNode(c));
	EXPECT_EQ(walked.captains[0].passed, 1);
	morning.captains[0].passed = 1;
	EXPECT_EQ(play(rules, morning, plan, morning.day).captains[0].at, atlas.placeNode(a));
}

TEST(Play, AMorningWhoseSeatHiredItsCapHiresNoMore)
{
	Start start = townStart();
	start.day = 8;
	start.began = 1;
	FixedOdds odds;
	Plan plan;
	plan.habits.heroes = 2;
	start.hired = 3;
	Atlas capped(start, quiet());
	Rulebook cappedRules(capped, odds);
	EXPECT_EQ(play(cappedRules, first(capped, 1), plan, 8).captains.size(), 1u);
	start.hired = 2;
	Atlas open(start, quiet());
	Rulebook openRules(open, odds);
	EXPECT_EQ(play(openRules, first(open, 1), plan, 8).captains.size(), 2u);
}

TEST(Play, AStartWithoutAHireCountCountsFromItsOwnDay)
{
	Start start = townStart();
	start.day = 8;
	FixedOdds odds;
	Atlas atlas(start, quiet());
	Rulebook rules(atlas, odds);
	Plan plan;
	plan.habits.heroes = 2;
	const Position position = play(rules, first(atlas, 1), plan, 8);
	EXPECT_EQ(position.began, 8);
	EXPECT_EQ(position.hired, 1);
	EXPECT_EQ(position.captains.size(), 2u);
}
