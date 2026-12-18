#pragma once

#include "vanguard/sim/campaign.h"
#include "vanguard/sim/worth.h"
#include "vanguard/types.h"

#include <iosfwd>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace vanguard::sim
{

struct Milestone
{
	int day = 1;
	std::string kind;
	Tile tile;

	friend bool operator==(const Milestone &, const Milestone &) = default;
};

struct Loan
{
	std::vector<Milestone> milestones;

	bool empty() const { return milestones.empty(); }

	friend bool operator==(const Loan &, const Loan &) = default;
};

Loan readLoan(std::istream & in);

void seedLoan(Plan & plan, const Rulebook & rulebook, const Position & position, const Loan & loan, int lookahead = 21);

class LoanWorth : public Worth
{
public:
	LoanWorth(std::shared_ptr<const Worth> inner, Loan loan);
	double of(const Rulebook & rulebook, const Position & position) const override;

private:
	struct Key
	{
		const Atlas * atlas = nullptr;
		int size = 0;
		int day = 0;

		friend bool operator==(const Key &, const Key &) = default;
	};

	const std::vector<Node> & resolve(const Atlas & atlas) const;

	std::shared_ptr<const Worth> inner;
	Loan loan;
	mutable std::vector<std::pair<Key, std::vector<Node>>> cache;
};

}
