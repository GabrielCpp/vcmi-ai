#include "vanguard/sim/start.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <iomanip>
#include <istream>
#include <map>
#include <ostream>
#include <sstream>

namespace vanguard::sim
{

namespace
{

constexpr std::array<const char *, ResCount> ResNames{"wood", "mercury", "ore", "sulfur", "crystal", "gems", "gold"};
constexpr std::array<const char *, 4> RenewalNames{"never", "hero", "week", "owned"};
constexpr std::array<const char *, 3> OwnerNames{"none", "us", "other"};
constexpr int64_t MostKinds = 100000;
const std::string Letters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";

std::string text(const Resources & resources)
{
	std::string out;
	for(int i = 0; i < ResCount; ++i)
	{
		if(resources.amount[i] == 0)
			continue;
		if(!out.empty())
			out += ',';
		out += ResNames[i];
		out += ':';
		out += std::to_string(resources.amount[i]);
	}
	return out.empty() ? "-" : out;
}

std::string text(const Army & army)
{
	std::ostringstream out;
	const char * gap = "";
	for(const Troop & troop : army.troops)
	{
		if(troop.strength <= 0)
			continue;
		out << gap << troop.kind << ':' << troop.strength;
		gap = ",";
	}
	return gap[0] ? out.str() : "0";
}

std::string text(const std::vector<int> & strides)
{
	std::string out;
	for(int stride : strides)
		out += (out.empty() ? " strides " : ",") + std::to_string(stride);
	return out;
}

std::string text(const std::vector<KnownSpell> & spells)
{
	std::string out;
	for(const KnownSpell & spell : spells)
	{
		if(!out.empty())
			out += ',';
		out += (spell.key.empty() ? "-" : spell.key) + "@" + std::to_string(spell.mana) + "@" + std::to_string(spell.mastery);
	}
	return out;
}

std::string text(const std::vector<GuildSpell> & spells)
{
	std::string out;
	for(const GuildSpell & spell : spells)
	{
		if(!out.empty())
			out += ',';
		out += (spell.key.empty() ? "-" : spell.key) + "@" + std::to_string(spell.level) + "@" + (spell.combat ? "1" : "0") + "@" + (spell.adventure ? "1" : "0");
	}
	return out;
}

std::string text(const std::vector<Machine> & machines)
{
	std::string out;
	for(const Machine & machine : machines)
	{
		if(!out.empty())
			out += ',';
		std::ostringstream strength;
		strength << std::setprecision(17) << machine.strength;
		out += (machine.key.empty() ? "-" : machine.key) + "@" + std::to_string(machine.cost) + "@" + strength.str();
	}
	return out;
}

std::string text(const std::vector<Offer> & offers)
{
	std::string out;
	for(const Offer & offer : offers)
	{
		if(!out.empty())
			out += ',';
		std::ostringstream might;
		might << std::setprecision(17) << offer.might;
		out += (offer.key.empty() ? "-" : offer.key) + "@" + std::to_string(offer.cost) + "@" + might.str();
	}
	return out;
}

std::string text(const std::vector<std::string> & names)
{
	std::string out;
	for(const std::string & name : names)
	{
		if(!out.empty())
			out += ',';
		out += name.empty() ? "-" : name;
	}
	return out;
}

void writeKinds(std::ostream & out, const char * key, const std::vector<int64_t> & values)
{
	out << key;
	for(size_t kind = 0; kind < values.size(); ++kind)
		if(values[kind] > 0)
			out << ' ' << kind << ':' << values[kind];
	out << '\n';
}

std::string word(const std::string & name)
{
	std::string out = name.empty() ? "-" : name;
	for(char & c : out)
		if(std::isspace(static_cast<unsigned char>(c)))
			c = '_';
	return out;
}

std::map<uint16_t, char> legend(const std::vector<uint16_t> & values)
{
	std::map<uint16_t, char> out;
	for(uint16_t value : values)
	{
		if(value == 0 || out.count(value))
			continue;
		if(out.size() >= Letters.size())
			throw BadStart("the ground has more distinct costs than the legend has letters");
		out[value] = Letters[out.size()];
	}
	return out;
}

void writeRows(std::ostream & out, const Ground & ground, const std::vector<uint16_t> & values, const std::map<uint16_t, char> & letters, char none)
{
	for(int z = 0; z < ground.size.z; ++z)
	{
		for(int y = 0; y < ground.size.y; ++y)
		{
			std::string row(static_cast<size_t>(ground.size.x), none);
			for(int x = 0; x < ground.size.x; ++x)
			{
				const uint16_t value = values[ground.index({x, y, z})];
				if(value != 0)
					row[static_cast<size_t>(x)] = letters.at(value);
			}
			out << row << '\n';
		}
	}
}

class Line
{
public:
	Line(const std::string & content, int row)
		: in(content)
		, row(row)
	{
	}

	bool next(std::string & out)
	{
		return static_cast<bool>(in >> out);
	}

	std::string word()
	{
		std::string out;
		if(!(in >> out))
			fail("a word is missing");
		return out;
	}

	template<typename T>
	T value()
	{
		T out{};
		if(!(in >> out))
			fail("a number is missing");
		return out;
	}

	bool flag()
	{
		return value<int>() != 0;
	}

	template<typename T>
	T after(const char * key, T fallback)
	{
		std::string more;
		if(!next(more))
			return fallback;
		if(more != key)
			fail(std::string("expected ") + key);
		return value<T>();
	}

	int64_t number(const std::string & token) const
	{
		int64_t out = 0;
		const char * end = token.data() + token.size();
		const auto parsed = std::from_chars(token.data(), end, out);
		if(parsed.ec != std::errc() || parsed.ptr != end)
			fail("not a number: " + token);
		return out;
	}

	Army armyOf(const std::string & token) const
	{
		if(token.find(':') == std::string::npos)
			return Army(number(token));
		Army out;
		size_t slot = 0;
		std::istringstream parts(token);
		for(std::string part; std::getline(parts, part, ','); ++slot)
		{
			const size_t colon = part.find(':');
			if(colon == std::string::npos || slot >= out.troops.size())
				fail("an army holds at most seven kind:strength");
			out.troops[slot] = Troop{static_cast<int>(number(part.substr(0, colon))), number(part.substr(colon + 1))};
		}
		return out;
	}

	Army army()
	{
		return armyOf(word());
	}

	std::vector<int> strides(std::string more = {})
	{
		std::vector<int> out;
		if(more.empty() && !next(more))
			return out;
		if(more != "strides")
			fail("expected strides");
		std::istringstream parts(word());
		for(std::string part; std::getline(parts, part, ',');)
			out.push_back(static_cast<int>(number(part)));
		return out;
	}

	std::vector<KnownSpell> spells()
	{
		std::vector<KnownSpell> out;
		std::istringstream parts(word());
		for(std::string part; std::getline(parts, part, ',');)
		{
			const size_t first = part.find('@');
			const size_t second = first == std::string::npos ? first : part.find('@', first + 1);
			if(second == std::string::npos)
				fail("a spell needs key@mana@mastery");
			out.push_back(KnownSpell{part.substr(0, first), static_cast<int>(number(part.substr(first + 1, second - first - 1))), static_cast<int>(number(part.substr(second + 1)))});
		}
		return out;
	}

	std::vector<std::string> names()
	{
		std::vector<std::string> out;
		std::istringstream parts(word());
		for(std::string part; std::getline(parts, part, ',');)
			out.push_back(part);
		return out;
	}

	std::vector<std::vector<std::string>> records(size_t size, const char * what)
	{
		std::vector<std::vector<std::string>> out;
		for(const std::string & part : names())
		{
			std::vector<std::string> fields;
			std::istringstream cut(part);
			for(std::string field; std::getline(cut, field, '@');)
				fields.push_back(field);
			if(fields.size() != size)
				fail(std::string("a ") + what);
			out.push_back(std::move(fields));
		}
		return out;
	}

	std::vector<Machine> machines()
	{
		std::vector<Machine> out;
		for(const auto & f : records(3, "machine needs key@cost@strength"))
			out.push_back(Machine{f[0], number(f[1]), std::stod(f[2])});
		return out;
	}

	std::vector<Offer> offers()
	{
		std::vector<Offer> out;
		for(const auto & f : records(3, "offer needs key@cost@might"))
			out.push_back(Offer{f[0], number(f[1]), std::stod(f[2])});
		return out;
	}

	std::vector<GuildSpell> guildSpells()
	{
		std::vector<GuildSpell> out;
		for(const auto & f : records(4, "guild spell needs key@level@combat@adventure"))
			out.push_back(GuildSpell{f[0], static_cast<int>(number(f[1])), number(f[2]) != 0, number(f[3]) != 0});
		return out;
	}

	std::vector<int64_t> byKind()
	{
		std::vector<int64_t> out;
		for(std::string part; next(part);)
		{
			const size_t colon = part.find(':');
			const int64_t kind = colon == std::string::npos ? -1 : number(part.substr(0, colon));
			if(kind < 0 || kind >= MostKinds)
				fail("expected kind:number");
			out.resize(std::max<size_t>(out.size(), kind + 1), 0);
			out[kind] = number(part.substr(colon + 1));
		}
		return out;
	}

	void expect(const char * key)
	{
		if(word() != key)
			fail(std::string("expected ") + key);
	}

	Tile tile()
	{
		Tile at;
		at.x = value<int>();
		at.y = value<int>();
		at.z = value<int>();
		return at;
	}

	Resources resources()
	{
		const std::string token = word();
		Resources out;
		if(token == "-")
			return out;
		std::istringstream parts(token);
		std::string part;
		while(std::getline(parts, part, ','))
		{
			const size_t colon = part.find(':');
			if(colon == std::string::npos)
				fail("a resource needs name:amount");
			const std::string name = part.substr(0, colon);
			int found = -1;
			for(int i = 0; i < ResCount; ++i)
				if(name == ResNames[i])
					found = i;
			if(found < 0)
				fail("unknown resource " + name);
			try
			{
				out.amount[found] = std::stoll(part.substr(colon + 1));
			}
			catch(const std::exception &)
			{
				fail("a resource amount is not a number");
			}
		}
		return out;
	}

	template<size_t N>
	int oneOf(const std::array<const char *, N> & names)
	{
		const std::string token = word();
		for(size_t i = 0; i < N; ++i)
			if(token == names[i])
				return static_cast<int>(i);
		fail("unknown word " + token);
	}

	template<typename T = int>
	std::vector<T> rest()
	{
		std::vector<T> out;
		T number{};
		while(in >> number)
			out.push_back(number);
		return out;
	}

	[[noreturn]] void fail(const std::string & why) const
	{
		throw BadStart("line " + std::to_string(row) + ": " + why);
	}

private:
	std::istringstream in;
	int row;
};

template<typename T, typename Set>
void readRows(std::istream & in, int & row, const Ground & ground, std::vector<T> & values, Set set)
{
	if(values.empty() && ground.size.x * ground.size.y * ground.size.z > 0)
		throw BadStart("line " + std::to_string(row) + ": rows came before the size");
	std::string content;
	for(int z = 0; z < ground.size.z; ++z)
	{
		for(int y = 0; y < ground.size.y; ++y)
		{
			++row;
			if(!std::getline(in, content) || static_cast<int>(content.size()) != ground.size.x)
				throw BadStart("line " + std::to_string(row) + ": a row does not match the width of the map");
			for(int x = 0; x < ground.size.x; ++x)
				values[ground.index({x, y, z})] = set(content[static_cast<size_t>(x)], row);
		}
	}
}

uint16_t costOf(const std::map<char, uint16_t> & letters, char letter, char none, int row)
{
	if(letter == none)
		return 0;
	const auto found = letters.find(letter);
	if(found == letters.end())
		throw BadStart("line " + std::to_string(row) + ": a letter is not in the legend");
	return found->second;
}

template<typename T>
T & byId(std::vector<T> & items, int id, Line & line)
{
	for(auto it = items.rbegin(); it != items.rend(); ++it)
		if(it->id == id)
			return *it;
	line.fail("no earlier line carries id " + std::to_string(id));
}

}

void write(const Start & start, std::ostream & out)
{
	const Ground & ground = start.ground;
	const size_t tiles = static_cast<size_t>(ground.size.x) * ground.size.y * ground.size.z;
	if(ground.step.size() != tiles || ground.road.size() != tiles || ground.seen.size() != tiles || ground.sides.size() != tiles)
		throw BadStart("the ground does not match its size");

	out << std::setprecision(17);
	out << "vanguard-start " << StartVersion << '\n';
	out << "day " << start.day << '\n';
	if(start.began != 0 || start.hired != 0)
		out << "hired " << start.hired << " since " << start.began << '\n';
	out << "seat " << start.seat << '\n';
	out << "purse " << text(start.purse) << '\n';
	out << "sight " << start.rules.sight << '\n';
	out << "levels";
	for(int64_t level : start.rules.levels)
		out << ' ' << level;
	out << '\n';
	out << "hire cost " << text(start.rules.hireCost) << " army " << start.rules.hireArmy << " might " << start.rules.hireMight << " gain " << start.rules.hireGain << " daily " << start.rules.hireDaily << " cap " << start.rules.heroCap << " token " << start.rules.hireToken << text(start.rules.hireStrides) << '\n';
	writeKinds(out, "heads", start.rules.heads);
	writeKinds(out, "speeds", start.rules.speeds);
	if(std::any_of(start.rules.alignments.begin(), start.rules.alignments.end(), [](int64_t v) { return v > 0; }))
		writeKinds(out, "alignments", start.rules.alignments);
	out << "tavern";
	for(const Army & army : start.rules.tavern)
		out << ' ' << text(army);
	out << '\n';
	if(start.rules.bookCost != 500)
		out << "bookcost " << start.rules.bookCost << '\n';
	if(start.rules.rivalry != Rivalry{})
		out << "rivalry " << rivalryText(start.rules.rivalry) << '\n';
	if(start.rules.portal != SpellCost{})
		out << "portal " << start.rules.portal.needed << ' ' << start.rules.portal.taken << '\n';
	if(start.rules.portalExpert != SpellCost{200, 200})
		out << "portalexpert " << start.rules.portalExpert.needed << ' ' << start.rules.portalExpert.taken << '\n';
	if(start.rules.door != SpellCost{0, 300})
		out << "door " << start.rules.door.needed << ' ' << start.rules.door.taken << '\n';
	if(start.rules.boats != 0)
		out << "boats " << start.rules.boats << '\n';
	if(start.rules.doorExpert != SpellCost{0, 200})
		out << "doorexpert " << start.rules.doorExpert.needed << ' ' << start.rules.doorExpert.taken << '\n';
	out << "growth " << start.rules.guardGrowth << '\n';
	if(start.rules.aliveRivals != 1)
		out << "rivals " << start.rules.aliveRivals << '\n';
	out << "sale " << text(start.rules.sale) << '\n';
	out << "price " << text(start.rules.price) << '\n';

	out << "size " << ground.size.x << ' ' << ground.size.y << ' ' << ground.size.z << '\n';
	const auto steps = legend(ground.step);
	const auto roads = legend(ground.road);
	for(const auto & [value, letter] : steps)
		out << "cost " << letter << ' ' << value << '\n';
	for(const auto & [value, letter] : roads)
		out << "road " << letter << ' ' << value << '\n';
	out << "terrain\n";
	writeRows(out, ground, ground.step, steps, '#');
	out << "roads\n";
	writeRows(out, ground, ground.road, roads, '.');
	out << "fog\n";
	for(int z = 0; z < ground.size.z; ++z)
	{
		for(int y = 0; y < ground.size.y; ++y)
		{
			std::string row(static_cast<size_t>(ground.size.x), '?');
			for(int x = 0; x < ground.size.x; ++x)
				if(ground.seen[ground.index({x, y, z})])
					row[static_cast<size_t>(x)] = '.';
			out << row << '\n';
		}
	}
	for(int z = 0; z < ground.size.z; ++z)
		for(int y = 0; y < ground.size.y; ++y)
			for(int x = 0; x < ground.size.x; ++x)
				if(ground.sides[ground.index({x, y, z})] != EverySide)
					out << "side " << x << ' ' << y << ' ' << z << ' ' << static_cast<int>(ground.sides[ground.index({x, y, z})]) << '\n';

	if(!ground.water.empty() && ground.water.size() != tiles)
		throw BadStart("the ground does not match its size");
	for(int z = 0; z < ground.size.z; ++z)
		for(int y = 0; y < ground.size.y; ++y)
			for(int x = 0; x < ground.size.x; ++x)
				if(ground.wet(ground.index({x, y, z})))
					out << "water " << x << ' ' << y << ' ' << z << '\n';

	for(const PortalLink & link : ground.portals)
		out << "gate " << link.from.x << ' ' << link.from.y << ' ' << link.from.z << ' '
			<< link.to.x << ' ' << link.to.y << ' ' << link.to.z << ' '
			<< (link.oneWay ? 1 : 0) << ' ' << link.cost << '\n';

	for(const PlaceSpec & place : start.places)
	{
		out << "place " << place.id << ' ' << place.tile.x << ' ' << place.tile.y << ' ' << place.tile.z << ' ' << word(place.kind)
			<< " owner " << OwnerNames[static_cast<size_t>(place.owner)]
			<< " seen " << (place.seen ? 1 : 0)
			<< " zone " << (place.zone ? 1 : 0)
			<< " guard " << place.guard << ' ' << place.guardExperience
			<< " renew " << RenewalNames[static_cast<size_t>(place.renewal)]
			<< " either " << (place.gift.either ? 1 : 0)
			<< " exp " << place.gift.experience
			<< " army " << text(place.gift.army)
			<< " might " << place.gift.might
			<< " once " << text(place.gift.once)
			<< " daily " << text(place.gift.daily);
		if(place.reach > 0)
			out << " reach " << place.reach;
		if(place.age > 0)
			out << " age " << place.age;
		if(place.player >= 0)
			out << " player " << place.player;
		if(place.inside)
			out << " inside 1";
		out << '\n';
		for(const Units & units : place.gift.units)
			out << "units " << place.id << ' ' << units.available << ' ' << units.growth << ' ' << units.unitStrength << ' ' << text(units.unitCost) << " kind " << units.kind << '\n';
		if(!place.offers.empty())
			out << "offers " << place.id << ' ' << text(place.offers) << '\n';
		if(place.spent || !place.usedBy.empty())
		{
			out << "used " << place.id;
			if(place.spent)
				out << " all";
			for(int hero : place.usedBy)
				out << ' ' << hero;
			out << '\n';
		}
	}

	for(const HeroSpec & hero : start.heroes)
	{
		out << "hero " << hero.id << ' ' << hero.tile.x << ' ' << hero.tile.y << ' ' << hero.tile.z
			<< " army " << text(hero.army)
			<< " might " << hero.might
			<< " gain " << hero.gain
			<< " level " << hero.level
			<< " exp " << hero.experience
			<< " points " << hero.points
			<< " daily " << hero.daily;
		if(hero.mana != 0 || hero.manaCap != 0 || hero.manaDaily != 0)
			out << " mana " << hero.mana << ' ' << hero.manaCap << ' ' << hero.manaDaily;
		if(hero.book)
			out << " book 1";
		if(hero.guildCap != 2)
			out << " guildcap " << hero.guildCap;
		if(hero.casts)
			out << " casts 1";
		if(hero.castMight != 1.0)
			out << " castmight " << hero.castMight;
		if(!hero.spells.empty())
			out << " spells " << text(hero.spells);
		if(!hero.machines.empty())
			out << " machines " << text(hero.machines);
		if(hero.faction >= 0)
			out << " faction " << hero.faction;
		if(hero.garrisoned)
			out << " garrisoned 1";
		out << text(hero.strides) << '\n';
	}

	for(const TownSpec & town : start.towns)
	{
		out << "town " << town.id << ' ' << town.tile.x << ' ' << town.tile.y << ' ' << town.tile.z
			<< " garrison " << text(town.garrison)
			<< " built-today " << (town.builtToday ? 1 : 0)
			<< " held " << (town.held ? 1 : 0);
		if(town.guild != 0)
			out << " guild " << town.guild;
		if(town.faction >= 0)
			out << " faction " << town.faction;
		if(town.tavernEmpty)
			out << " tavern-empty 1";
		out << '\n';
		if(!town.spells.empty())
			out << "spells " << town.id << ' ' << text(town.spells) << '\n';
		if(!town.machines.empty())
			out << "machines " << town.id << ' ' << text(town.machines) << '\n';
		for(const BuildingSpec & building : town.buildings)
		{
			out << "building " << town.id << ' ' << building.id << ' ' << word(building.name)
				<< " built " << (building.built ? 1 : 0)
				<< " cost " << text(building.cost)
				<< " daily " << text(building.daily)
				<< " replaces " << building.replaces
				<< " level " << building.level
				<< " growth " << building.growth
				<< " unit " << building.unitStrength << ' ' << text(building.unitCost)
				<< " kind " << building.kind
				<< " lone " << (building.lone ? 1 : 0)
				<< " fort " << building.fort
				<< " horde " << building.hordeLevel << ' ' << building.hordeGrowth;
			if(building.guild != 0)
				out << " guild " << building.guild;
			if(building.market)
				out << " market 1";
			out << " needs";
			for(int need : building.needs)
				out << ' ' << need;
			out << '\n';
		}
		out << "waiting " << town.id;
		for(int count : town.waiting)
			out << ' ' << count;
		out << '\n';
	}

	for(const FogPin & pin : start.fogPins)
		out << "fog_pin " << pin.tile.x << ' ' << pin.tile.y << ' ' << pin.tile.z << ' ' << word(pin.kind) << ' ' << pin.age << '\n';

	out << "end\n";
}

Start read(std::istream & in)
{
	Start start;
	std::map<char, uint16_t> steps;
	std::map<char, uint16_t> roads;
	std::string content;
	int row = 0;
	bool ended = false;
	bool offered = false;

	while(!ended && std::getline(in, content))
	{
		++row;
		Line line(content, row);
		std::string key;
		if(!line.next(key))
			continue;
		if(row == 1)
		{
			const int version = key == "vanguard-start" ? line.value<int>() : 0;
			if(version < 1 || version > StartVersion)
				line.fail("not a start of version 1 to " + std::to_string(StartVersion));
			continue;
		}

		if(key == "day")
			start.day = line.value<int>();
		else if(key == "hired")
		{
			start.hired = line.value<int>();
			start.began = line.after("since", 0);
		}
		else if(key == "seat")
			start.seat = line.value<int>();
		else if(key == "purse")
			start.purse = line.resources();
		else if(key == "sight")
			start.rules.sight = line.value<int>();
		else if(key == "levels")
		{
			start.rules.levels.clear();
			std::string token;
			while(line.next(token))
				start.rules.levels.push_back(std::stoll(token));
		}
		else if(key == "hire")
		{
			line.expect("cost");
			start.rules.hireCost = line.resources();
			line.expect("army");
			start.rules.hireArmy = line.value<int64_t>();
			line.expect("might");
			start.rules.hireMight = line.value<double>();
			line.expect("gain");
			start.rules.hireGain = line.value<double>();
			line.expect("daily");
			start.rules.hireDaily = line.value<int>();
			line.expect("cap");
			start.rules.heroCap = line.value<int>();
			std::string more;
			if(line.next(more) && more == "token")
			{
				start.rules.hireToken = line.value<int64_t>();
				more.clear();
			}
			start.rules.hireStrides = line.strides(more);
		}
		else if(key == "heads")
			start.rules.heads = line.byKind();
		else if(key == "speeds")
			start.rules.speeds = line.byKind();
		else if(key == "alignments")
			start.rules.alignments = line.byKind();
		else if(key == "bookcost")
			start.rules.bookCost = line.value<int64_t>();
		else if(key == "rivalry")
		{
			std::string pairs;
			for(std::string pair; line.next(pair);)
				pairs += pair + ' ';
			start.rules.rivalry = parseRivalry(pairs);
		}
		else if(key == "portal")
		{
			start.rules.portal.needed = line.value<int>();
			start.rules.portal.taken = line.value<int>();
		}
		else if(key == "door")
		{
			start.rules.door.needed = line.value<int>();
			start.rules.door.taken = line.value<int>();
		}
		else if(key == "boats")
			start.rules.boats = line.value<int>();
		else if(key == "water")
		{
			const Tile at = line.tile();
			if(!start.ground.holds(at))
				line.fail("a water tile is off the map");
			if(start.ground.water.empty())
				start.ground.water.assign(start.ground.step.size(), 0);
			start.ground.water[start.ground.index(at)] = 1;
		}
		else if(key == "gate")
		{
			PortalLink link;
			link.from = line.tile();
			link.to = line.tile();
			link.oneWay = line.value<int>() != 0;
			link.cost = line.value<int>();
			if(!start.ground.holds(link.from) || !start.ground.holds(link.to))
				line.fail("a gate tile is off the map");
			start.ground.portals.push_back(link);
		}
		else if(key == "fog_pin")
		{
			FogPin pin;
			pin.tile = line.tile();
			pin.kind = line.word();
			pin.age = line.value<int>();
			if(!start.ground.holds(pin.tile))
				line.fail("a fog pin tile is off the map");
			start.fogPins.push_back(std::move(pin));
		}
		else if(key == "doorexpert")
		{
			start.rules.doorExpert.needed = line.value<int>();
			start.rules.doorExpert.taken = line.value<int>();
		}
		else if(key == "portalexpert")
		{
			start.rules.portalExpert.needed = line.value<int>();
			start.rules.portalExpert.taken = line.value<int>();
		}
		else if(key == "growth")
			start.rules.guardGrowth = line.value<int>();
		else if(key == "rivals")
			start.rules.aliveRivals = line.value<int>();
		else if(key == "sale")
			start.rules.sale = line.resources();
		else if(key == "price")
			start.rules.price = line.resources();
		else if(key == "tavern")
		{
			offered = true;
			start.rules.tavern.clear();
			for(std::string offer; line.next(offer);)
				start.rules.tavern.push_back(line.armyOf(offer));
		}
		else if(key == "size")
		{
			Ground & ground = start.ground;
			ground.size = line.tile();
			if(ground.size.x < 0 || ground.size.y < 0 || ground.size.z < 0)
				line.fail("a size is negative");
			const size_t tiles = static_cast<size_t>(ground.size.x) * ground.size.y * ground.size.z;
			ground.step.assign(tiles, 0);
			ground.road.assign(tiles, 0);
			ground.seen.assign(tiles, 0);
			ground.sides.assign(tiles, EverySide);
		}
		else if(key == "cost")
		{
			const char letter = line.word()[0];
			steps[letter] = line.value<uint16_t>();
		}
		else if(key == "road")
		{
			const char letter = line.word()[0];
			roads[letter] = line.value<uint16_t>();
		}
		else if(key == "terrain")
			readRows(in, row, start.ground, start.ground.step, [&](char letter, int at) { return costOf(steps, letter, '#', at); });
		else if(key == "roads")
			readRows(in, row, start.ground, start.ground.road, [&](char letter, int at) { return costOf(roads, letter, '.', at); });
		else if(key == "fog")
			readRows(in, row, start.ground, start.ground.seen, [](char letter, int) { return static_cast<uint8_t>(letter == '.' ? 1 : 0); });
		else if(key == "side")
		{
			const Tile at = line.tile();
			if(!start.ground.holds(at) || start.ground.sides.empty())
				line.fail("a side is off the map");
			start.ground.sides[start.ground.index(at)] = static_cast<uint8_t>(line.value<int>());
		}
		else if(key == "place")
		{
			PlaceSpec place;
			place.id = line.value<int>();
			place.tile = line.tile();
			place.kind = line.word();
			line.expect("owner");
			place.owner = static_cast<Owner>(line.oneOf(OwnerNames));
			line.expect("seen");
			place.seen = line.flag();
			line.expect("zone");
			place.zone = line.flag();
			line.expect("guard");
			place.guard = line.value<int64_t>();
			place.guardExperience = line.value<int64_t>();
			line.expect("renew");
			place.renewal = static_cast<Renewal>(line.oneOf(RenewalNames));
			line.expect("either");
			place.gift.either = line.flag();
			line.expect("exp");
			place.gift.experience = line.value<int64_t>();
			line.expect("army");
			place.gift.army = line.army();
			line.expect("might");
			place.gift.might = line.value<double>();
			line.expect("once");
			place.gift.once = line.resources();
			line.expect("daily");
			place.gift.daily = line.resources();
			std::string more;
			while(line.next(more))
			{
				if(more == "reach")
					place.reach = line.value<int>();
				else if(more == "age")
					place.age = line.value<int>();
				else if(more == "player")
					place.player = line.value<int>();
				else if(more == "inside")
					place.inside = line.flag();
				else
					line.fail("unknown place field: " + more);
			}
			start.places.push_back(std::move(place));
		}
		else if(key == "units")
		{
			PlaceSpec & place = byId(start.places, line.value<int>(), line);
			Units units;
			units.available = line.value<int>();
			units.growth = line.value<int>();
			units.unitStrength = line.value<int64_t>();
			units.unitCost = line.resources();
			units.kind = line.after("kind", NoKind);
			place.gift.units.push_back(units);
		}
		else if(key == "offers")
		{
			PlaceSpec & place = byId(start.places, line.value<int>(), line);
			place.offers = line.offers();
		}
		else if(key == "used")
		{
			PlaceSpec & place = byId(start.places, line.value<int>(), line);
			std::string who;
			while(line.next(who))
			{
				if(who == "all")
				{
					place.spent = true;
					continue;
				}
				try
				{
					place.usedBy.push_back(std::stoi(who));
				}
				catch(const std::exception &)
				{
					line.fail("used needs all or a hero id");
				}
			}
		}
		else if(key == "hero")
		{
			HeroSpec hero;
			hero.id = line.value<int>();
			hero.tile = line.tile();
			line.expect("army");
			hero.army = line.army();
			line.expect("might");
			hero.might = line.value<double>();
			line.expect("gain");
			hero.gain = line.value<double>();
			line.expect("level");
			hero.level = line.value<int>();
			line.expect("exp");
			hero.experience = line.value<int64_t>();
			line.expect("points");
			hero.points = line.value<int>();
			line.expect("daily");
			hero.daily = line.value<int>();
			for(std::string more; line.next(more);)
			{
				if(more == "mana")
				{
					hero.mana = line.value<int>();
					hero.manaCap = line.value<int>();
					hero.manaDaily = line.value<int>();
				}
				else if(more == "book")
					hero.book = line.flag();
				else if(more == "guildcap")
					hero.guildCap = line.value<int>();
				else if(more == "casts")
					hero.casts = line.flag();
				else if(more == "castmight")
					hero.castMight = line.value<double>();
				else if(more == "spells")
					hero.spells = line.spells();
				else if(more == "machines")
					hero.machines = line.names();
				else if(more == "faction")
					hero.faction = line.value<int>();
				else if(more == "garrisoned")
					hero.garrisoned = line.flag();
				else if(more == "strides")
					hero.strides = line.strides(more);
				else
					line.fail("unknown hero field " + more);
			}
			start.heroes.push_back(hero);
		}
		else if(key == "town")
		{
			TownSpec town;
			town.id = line.value<int>();
			town.tile = line.tile();
			line.expect("garrison");
			town.garrison = line.army();
			line.expect("built-today");
			town.builtToday = line.flag();
			for(std::string more; line.next(more);)
			{
				if(more == "held")
					town.held = line.flag();
				else if(more == "guild")
					town.guild = line.value<int>();
				else if(more == "faction")
					town.faction = line.value<int>();
				else if(more == "tavern-empty")
					town.tavernEmpty = line.flag();
				else
					line.fail("unknown town field " + more);
			}
			start.towns.push_back(std::move(town));
		}
		else if(key == "spells")
		{
			TownSpec & town = byId(start.towns, line.value<int>(), line);
			town.spells = line.guildSpells();
		}
		else if(key == "machines")
		{
			TownSpec & town = byId(start.towns, line.value<int>(), line);
			town.machines = line.machines();
		}
		else if(key == "building")
		{
			TownSpec & town = byId(start.towns, line.value<int>(), line);
			BuildingSpec building;
			building.id = line.value<int>();
			building.name = line.word();
			line.expect("built");
			building.built = line.flag();
			line.expect("cost");
			building.cost = line.resources();
			line.expect("daily");
			building.daily = line.resources();
			line.expect("replaces");
			building.replaces = line.value<int>();
			line.expect("level");
			building.level = line.value<int>();
			line.expect("growth");
			building.growth = line.value<int>();
			line.expect("unit");
			building.unitStrength = line.value<int64_t>();
			building.unitCost = line.resources();
			std::string mark = line.word();
			if(mark == "kind")
			{
				building.kind = line.value<int>();
				mark = line.word();
			}
			if(mark == "lone")
			{
				building.lone = line.flag();
				mark = line.word();
			}
			if(mark != "fort")
				line.fail("expected fort");
			building.fort = line.value<int>();
			line.expect("horde");
			building.hordeLevel = line.value<int>();
			building.hordeGrowth = line.value<int>();
			std::string more = line.word();
			if(more == "guild")
			{
				building.guild = line.value<int>();
				more = line.word();
			}
			if(more == "market")
			{
				building.market = line.flag();
				more = line.word();
			}
			if(more != "needs")
				line.fail("expected needs");
			building.needs = line.rest();
			town.buildings.push_back(std::move(building));
		}
		else if(key == "waiting")
		{
			TownSpec & town = byId(start.towns, line.value<int>(), line);
			town.waiting = line.rest();
		}
		else if(key == "end")
			ended = true;
		else
			line.fail("unknown line " + key);
	}

	if(!ended)
		throw BadStart("the start has no end line");
	if(!offered)
		start.rules.tavern.assign(2, Army(start.rules.hireArmy));
	return start;
}

}
