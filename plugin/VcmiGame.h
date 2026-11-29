#pragma once

#include "vanguard/game.h"

#include "lib/constants/EntityIdentifiers.h"
#include "lib/int3.h"

VCMI_LIB_NAMESPACE_BEGIN
class CCallback;
class CGHeroInstance;
class CGObjectInstance;
class CGTownInstance;
struct CPathsInfo;
VCMI_LIB_NAMESPACE_END

class Busy;

class VcmiGame : public vanguard::Game
{
public:
	using Visited = std::function<bool(ObjectInstanceID)>;

	VcmiGame(CCallback & cb, PlayerColor player, Busy & busy, Visited visited);
	~VcmiGame() override;

	vanguard::Tile mapSize() const override;
	vanguard::TileView tile(vanguard::Tile at) const override;
	int day() const override;
	vanguard::Resources purse() const override;
	std::vector<vanguard::Hero> heroes() const override;
	std::vector<vanguard::Town> towns() const override;
	std::vector<vanguard::Prize> prizes() const override;
	std::vector<vanguard::Guard> guards() const override;
	std::optional<double> daysTo(vanguard::ObjectId hero, vanguard::Tile to) const override;

	vanguard::MoveResult moveToward(vanguard::ObjectId hero, vanguard::Tile to) override;
	bool build(vanguard::ObjectId town, int building) override;
	int recruit(vanguard::ObjectId town, int level, int count) override;
	bool hire(vanguard::ObjectId town) override;
	bool takeGarrison(vanguard::ObjectId hero, vanguard::ObjectId town) override;

private:
	struct Look;

	Look & look() const;
	std::unique_ptr<Look> read() const;
	std::optional<vanguard::Prize> prizeOf(const CGObjectInstance * object) const;
	vanguard::Town townOf(const CGTownInstance * town) const;
	std::shared_ptr<CPathsInfo> pathsOf(const CGHeroInstance * hero) const;
	const CGHeroInstance * ourHero(vanguard::ObjectId id) const;
	const CGTownInstance * ourTown(vanguard::ObjectId id) const;
	bool monsterAt(const int3 & at) const;
	void settle();

	CCallback & cb;
	PlayerColor player;
	Busy & busy;
	Visited visited;
	mutable std::unique_ptr<Look> seen;
};
