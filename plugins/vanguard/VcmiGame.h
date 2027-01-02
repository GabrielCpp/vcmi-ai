#pragma once

#include "vanguard/books.h"
#include "vanguard/planner.h"

#include "lib/constants/EntityIdentifiers.h"
#include "lib/int3.h"

#include <set>

VCMI_LIB_NAMESPACE_BEGIN
class CCallback;
class CGDwelling;
class ResourceSet;
class CGHeroInstance;
class CGObjectInstance;
class CGTownInstance;
struct CGPathNode;
struct CPathsInfo;
VCMI_LIB_NAMESPACE_END

class Busy;
class Foes;
class Handover;

std::vector<vanguard::Recruit> purchasesAt(const CGDwelling & dwelling, const ResourceSet & gold);
vanguard::Resources resourcesOf(const ResourceSet & set);
vanguard::Tile tileOf(const int3 & at);

class VcmiGame : public vanguard::Game
{
public:
	using Visited = std::function<bool(ObjectInstanceID)>;

	VcmiGame(CCallback & cb, PlayerColor player, Busy & busy, const Foes & foes, Handover & handover, Visited visited);
	~VcmiGame() override;

	vanguard::Tile mapSize() const override;
	vanguard::TileView tile(vanguard::Tile at) const override;
	int day() const override;
	vanguard::Resources purse() const override;
	vanguard::Resources salePrices() const override;
	vanguard::Resources buyPrices() const;
	std::vector<vanguard::Hero> heroes() const override;
	std::vector<vanguard::Town> towns() const override;
	std::vector<vanguard::Prize> prizes() const override;
	std::vector<vanguard::Guard> guards() const override;
	std::vector<vanguard::Dwelling> dwellings() const override;
	std::optional<double> daysTo(vanguard::ObjectId hero, vanguard::Tile to) const override;
	std::optional<vanguard::Tile> turnEndTile(vanguard::ObjectId hero, vanguard::Tile to) const override;
	std::optional<vanguard::Prize> prizeOf(const CGObjectInstance * object) const;
	std::optional<vanguard::Dwelling> dwellingOf(const CGObjectInstance * object) const;
	bool allied(PlayerColor owner) const;

	vanguard::MoveResult moveToward(vanguard::ObjectId hero, vanguard::Tile to) override;
	bool build(vanguard::ObjectId town, int building) override;
	int recruit(vanguard::ObjectId town, int level, int count) override;
	int upgrade(vanguard::ObjectId town, vanguard::ObjectId holder, int slot) override;
	bool hire(vanguard::ObjectId town) override;
	bool buySpellbook(vanguard::ObjectId hero) override;
	bool buyWarMachine(vanguard::ObjectId hero, const std::string & machine) override;
	bool buyArtifact(vanguard::ObjectId hero, vanguard::ObjectId market, const std::string & artifact) override;
	bool cast(vanguard::ObjectId hero, const std::string & spell, vanguard::Tile target) override;
	bool sell(vanguard::Res resource, int64_t amount) override;
	bool buy(vanguard::Res resource, int64_t amount) override;
	bool takeGarrison(vanguard::ObjectId hero, vanguard::ObjectId town) override;
	bool leaveGarrison(vanguard::ObjectId hero, vanguard::ObjectId town) override;
	bool setGarrisoned(vanguard::ObjectId hero, vanguard::ObjectId town, bool inside) override;
	bool fitExpedition(vanguard::ObjectId hero, vanguard::ObjectId town, int minSpeed, int primaryFaction, bool fullMobilize) override;
	vanguard::MoveResult carry(vanguard::ObjectId hero, vanguard::ObjectId to) override;

private:
	struct Look;

	enum class Way
	{
		Free,
		Opened,
		Barred
	};

	struct Cleared
	{
		Way way = Way::Free;
		int3 wait;
	};

	Look & look() const;
	std::unique_ptr<Look> read() const;
	vanguard::Town townOf(const CGTownInstance * town) const;
	std::shared_ptr<CPathsInfo> pathsOf(const CGHeroInstance * hero) const;
	const CGPathNode * pathNode(vanguard::ObjectId hero, vanguard::Tile to) const;
	const CGHeroInstance * ourHero(vanguard::ObjectId id) const;
	const CGTownInstance * ourTown(vanguard::ObjectId id) const;
	const CGTownInstance * marketTown() const;
	vanguard::Resources marketPrices(bool selling) const;
	bool monsterAt(const int3 & at) const;
	void makeRoomAt(const CGHeroInstance & buyer, const int3 & at);
	bool atGate(const CGHeroInstance & walker, const CGTownInstance & town) const;
	bool pass(vanguard::ObjectId from, vanguard::ObjectId to, vanguard::ObjectId town);
	vanguard::MoveResult walk(vanguard::ObjectId hero, vanguard::Tile to, bool askFriends, vanguard::ObjectId meetTarget = vanguard::NoObject);
	bool heldByFriend(const CGHeroInstance & walker, const int3 & target) const;
	Cleared clearWay(vanguard::ObjectId walker, const int3 & target, vanguard::ObjectId meetTarget = vanguard::NoObject);
	bool stepAside(vanguard::ObjectId hero, const std::vector<vanguard::Tile> & refuges, std::set<vanguard::Tile> & taken);
	void settle();

	CCallback & cb;
	PlayerColor player;
	Busy & busy;
	const Foes & foes;
	Handover & handover;
	Visited visited;
	mutable std::unique_ptr<Look> seen;
};
