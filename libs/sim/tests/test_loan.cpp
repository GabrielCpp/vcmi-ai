#include "vanguard/sim/loan.h"

#include "world.h"

#include <sstream>

using namespace vanguard;
using namespace vanguard::sim;
using namespace vanguard::sim::fixture;

TEST(Loan, readsAndSortsMilestonesSkippingComments)
{
	std::istringstream in("# comment\n\n12 town 10 20 0\n2 mine 5 6 0 # ore\n7 dwelling 8 9 0\n");
	const Loan loan = readLoan(in);
	ASSERT_EQ(loan.milestones.size(), 3u);
	EXPECT_EQ(loan.milestones[0], (Milestone{2, "mine", Tile{5, 6, 0}}));
	EXPECT_EQ(loan.milestones[1], (Milestone{7, "dwelling", Tile{8, 9, 0}}));
	EXPECT_EQ(loan.milestones[2], (Milestone{12, "town", Tile{10, 20, 0}}));
}

TEST(Loan, worthRewardsOwnedHoldingAndApproachTowardFoggedHolding)
{
	Start start = grass(20, 10);
	PlaceSpec mine;
	mine.id = 10;
	mine.kind = "mine";
	mine.tile = {5, 5, 0};
	mine.renewal = Renewal::Owned;
	mine.owner = Owner::None;
	mine.seen = true;
	start.places.push_back(mine);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {1, 5, 0};
	hero.army = Army(1000);
	hero.daily = 1500;
	hero.points = 1500;
	start.heroes.push_back(hero);

	Atlas atlas(start, quiet());
	FixedOdds odds;
	Rulebook rules(atlas, odds);
	const Position base = first(atlas, 0);

	Loan loan;
	loan.milestones.push_back(Milestone{2, "mine", Tile{5, 5, 0}});
	loan.milestones.push_back(Milestone{10, "town", Tile{19, 5, 0}});
	LoanWorth worth(std::make_shared<ArmyWorth>(), loan);

	Position owned = base;
	owned.marks[atlas.placeNode(0)] |= Ours;
	EXPECT_GT(worth.of(rules, owned), worth.of(rules, base) + 100000.0);

	Position closer = base;
	closer.captains[0].at = atlas.placeNode(0);
	EXPECT_GT(worth.of(rules, closer), worth.of(rules, base));
}

TEST(Loan, seedLoanPrependsSeenUnownedHoldingAndSkipsOwned)
{
	Start start = grass(20, 10);
	PlaceSpec mine;
	mine.id = 10;
	mine.kind = "mine";
	mine.tile = {5, 5, 0};
	mine.renewal = Renewal::Owned;
	mine.owner = Owner::None;
	mine.seen = true;
	start.places.push_back(mine);

	HeroSpec hero;
	hero.id = 1;
	hero.tile = {1, 5, 0};
	hero.army = Army(1000);
	hero.daily = 1500;
	hero.points = 1500;
	start.heroes.push_back(hero);

	Atlas atlas(start, quiet());
	FixedOdds odds;
	Rulebook rules(atlas, odds);
	Position pos = first(atlas, 0);

	Loan loan;
	loan.milestones.push_back(Milestone{2, "mine", Tile{5, 5, 0}});

	Plan plan;
	seedLoan(plan, rules, pos, loan);
	ASSERT_EQ(plan.targets.size(), 1u);
	ASSERT_EQ(plan.targets[0].size(), 1u);
	EXPECT_EQ(plan.targets[0][0].node, atlas.placeNode(0));

	pos.marks[atlas.placeNode(0)] |= Ours;
	Plan ownedPlan;
	seedLoan(ownedPlan, rules, pos, loan);
	EXPECT_TRUE(ownedPlan.targets.empty());
}
