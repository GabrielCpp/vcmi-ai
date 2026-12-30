#pragma once

#include "vanguard/sim/atlas.h"
#include "vanguard/sim/odds.h"
#include "vanguard/sim/position.h"

namespace vanguard::sim
{

struct Delivery
{
	Army garrison;
	Army giver;
	Army taker;
	int64_t moved = 0;
};

class Rulebook
{
public:
	Rulebook(const Atlas & atlas, const Meeting & meeting, double boldness = 1.0);

	const Atlas & atlas() const;
	const Meeting & meeting() const;
	bool go(Position & position, int captain, Node to, bool learn) const;
	bool build(Position & position, int seat, int building) const;
	int64_t recruit(Position & position, int seat, int64_t keep) const;
	int64_t enlist(Position & position, int seat, int level, int64_t count, int64_t keep = 0) const;
	std::vector<int> refit(Position & position, int seat, int64_t keep) const;
	int64_t refits(const Position & position, int seat, const Army & army, int64_t keep) const;
	bool hire(Position & position, int seat) const;
	Resources sell(Position & position, const std::vector<std::vector<int>> & builds = {}, int horizon = 0) const;
	Resources kept(const Position & position, const std::vector<std::vector<int>> & builds, int horizon) const;
	bool buy(Position & position, Res resource, int64_t amount) const;
	bool muster(Position & position, int captain) const;
	bool leave(Position & position, int captain) const;
	int seatUnder(const Position & position, int captain) const;
	bool holds(const Position & position, int seat) const;
	int guildOf(const Position & position, int seat) const;
	bool teaches(const Position & position, int captain) const;
	bool teachesAt(const Position & position, int captain, int seat) const;
	void study(Position & position, int captain) const;
	bool bindBook(Position & position, int captain) const;
	bool forge(Position & position, int captain, int seat, int machine) const;
	bool shop(Position & position, int captain, int place, int offer) const;
	bool portal(Position & position, int captain, int seat) const;
	bool door(Position & position, int captain, Node to) const;
	bool fly(Position & position, int captain) const;
	bool waterWalk(Position & position, int captain) const;
	bool boat(Position & position, int captain) const;
	bool scoutSpell(Position & position, int captain, const std::string & spell) const;
	int cost(const Captain & hero, const Way & way) const;
	int grows(const Position & position, int seat, int level) const;
	int64_t sells(const Position & position, int seat, int weeks) const;
	void rally(Position & position) const;
	int taker(const Position & position, int captain) const;
	int apart(const Position & position, int captain) const;
	Delivery delivery(const Position & position, int captain, int seat) const;
	bool deliver(Position & position, int captain) const;
	bool carry(Position & position, int captain, int with = -1) const;
	int64_t token() const;
	Troop keeps(const Army & army) const;
	int pace(const Position & position, int captain) const;
	bool march(Position & position, int captain) const;
	void dawn(Position & position) const;
	void fetch(Position & position) const;
	bool canBuild(const Position & position, int seat, int building) const;
	bool needsMet(const Position & position, int seat, int building) const;
	bool heldElsewhere(const Position & position, int seat, int building) const;
	int dwellingOf(const Position & position, int seat, int level) const;
	int64_t guardAt(const Position & position, Node place) const;
	bool exposed(const Position & position, const Captain & hero) const;
	int threat(const Position & position, Node rival, Node target) const;

private:
	const Atlas & atlas_;
	const Meeting & meeting_;
	double boldness_;

	bool fight(Position & position, int captain, Node guard) const;
	void fall(Position & position, int captain) const;
	bool reaches(const Position & position, Node from, Node to, int budget) const;
	int reachOf(const Position & position, Node rival) const;
	bool nears(const Position & position, Node rival, int captain) const;
	bool nears(const Position & position, Node rival, const Captain & hero) const;
	void raid(Position & position, Node rival) const;
	void surrender(Position & position, int seat) const;
	bool visit(Position & position, int captain) const;
	void give(Position & position, int captain, Node place) const;
	int64_t sellTo(Position & position, Node node, Army & army) const;
	void earn(Position & position, int captain, int64_t experience) const;
	int64_t buy(Position & position, int seat, int dwelling, int64_t count, int64_t keep) const;
	int tierOf(int seat, int kind) const;
	int64_t promote(const Position & position, int seat, const std::vector<Army *> & armies, Resources & purse, int64_t keep, std::vector<int> * done) const;
	void collect(Position & position, int seat) const;
	Resources kept(const Position & position) const;
	Resources waitingCost(const Position & position, int seat) const;
	std::vector<int> due(const Position & position, int seat, const std::vector<int> & order, int horizon, int64_t budget) const;
	void handOver(Position & position, int captain) const;
	void share(Position & position, int seat) const;
	int64_t speedOf(const Troop & troop) const;
};

}
