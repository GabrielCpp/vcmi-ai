#include "vanguard/bred/objective.h"

#include <algorithm>
#include <string>
#include <tuple>

namespace vanguard::sim
{

namespace
{

constexpr int Reach = 10;
constexpr int DeliveryReach = 4;
constexpr int DwellingReach = 5;
constexpr int SoonerBy = 2;
constexpr int Patience = 5;

struct Trial
{
	int tried = 0;
	int done = 0;
	int day = 0;

	bool sure() const { return tried > 0 && done * 8 >= tried * 7; }
	bool hopeful() const { return tried > 0 && done * 2 >= tried; }
};

struct Candidate
{
	Objective objective;
	Quest quest;
	int64_t strength = 0;
};

bool ours(const Rulebook & rulebook, const Position & position, Node node)
{
	const int seat = rulebook.atlas().seatAt(node);
	return seat >= 0 ? rulebook.holds(position, seat) : (position.marks[node] & (Ours | Taken)) != 0;
}

bool done(const Rulebook & rulebook, const Position & position, const Quest & quest)
{
	if(!quest.home)
		return ours(rulebook, position, quest.node);
	const int seat = rulebook.atlas().seatAt(quest.node);
	return rulebook.holds(position, seat) && !waits(position, quest.captain, seat);
}

int reachOf(Aspiration kind)
{
	switch(kind)
	{
	case Aspiration::Town:
		return Reach;
	case Aspiration::Delivery:
		return DeliveryReach;
	case Aspiration::Dwelling:
		return DwellingReach;
	}
	return Reach;
}

Trial attempt(const Season & season, const Plan & plan, const Quest & quest, int days)
{
	Trial trial;
	Plan bound = plan;
	bound.quest = quest;
	const int last = season.first.day + days - 1;
	for(const uint64_t seed : season.seeds)
	{
		++trial.tried;
		Position position = season.first;
		position.random = seed;
		int day = 0;
		bool fell = false;
		play(season.rulebook, std::move(position), bound, last, Evening([&](const Position & evening)
		{
			if(day > 0 || fell)
				return;
			fell = !evening.captains[quest.captain].alive;
			if(!fell && done(season.rulebook, evening, quest))
				day = evening.day;
		}));
		if(day <= 0)
			continue;
		++trial.done;
		trial.day = std::max(trial.day, day);
	}
	return trial;
}

bool near(const Season & season, int captain, Node node, Aspiration kind)
{
	const Captain & hero = season.first.captains[captain];
	if(!hero.alive)
		return false;
	const int walk = season.rulebook.atlas().far(hero.at, node);
	return hero.at == node || (walk >= 0 && walk <= hero.points + static_cast<int64_t>(hero.daily) * (reachOf(kind) - 1));
}

bool strong(const Season & season, int captain, Node node)
{
	const PlaceSpec * place = season.rulebook.atlas().place(node);
	if(!place || place->guard <= 0 || (season.first.marks[node] & Fallen))
		return true;
	const int64_t force = static_cast<int64_t>(season.first.captains[captain].force());
	return season.rulebook.meeting().chance(force, season.rulebook.guardAt(season.first, node)) >= QuestCaution;
}

std::vector<Candidate> candidates(const Season & season, Aspiration kind, std::optional<int> only = {})
{
	std::vector<Candidate> found;
	const Atlas & atlas = season.rulebook.atlas();
	const Start & start = atlas.start();
	const int captains = static_cast<int>(std::min(start.heroes.size(), season.first.captains.size()));
	const int today = season.first.day;
	if(kind == Aspiration::Delivery)
	{
		const int chief = general(season.first);
		if(chief < 0 || chief >= captains)
			return found;
		for(int seat = 0; seat < static_cast<int>(start.towns.size()); ++seat)
		{
			const Node node = atlas.seatNode(seat);
			if((only && start.towns[seat].id != *only) || !season.rulebook.holds(season.first, seat))
				continue;
			if(season.first.captains[chief].at == node || !waits(season.first, chief, seat) || !near(season, chief, node, kind))
				continue;
			found.push_back({Objective{kind, start.towns[seat].id, atlas.node(node).tile, start.heroes[chief].id, today, 0}, Quest{chief, node, true}, 0});
		}
		return found;
	}
	const std::string wanted = kind == Aspiration::Town ? "town" : "dwelling";
	for(int index = 0; index < static_cast<int>(start.places.size()); ++index)
	{
		const PlaceSpec & place = start.places[index];
		const Node node = atlas.placeNode(index);
		if((only && place.id != *only) || place.kind != wanted || place.owner != Owner::None || !(season.first.marks[node] & Known) || ours(season.rulebook, season.first, node))
			continue;
		int64_t strength = 0;
		if(kind == Aspiration::Dwelling)
			for(const Units & units : place.gift.units)
				strength += units.growth * units.unitStrength;
		if(kind == Aspiration::Dwelling && (strength <= 0 || place.renewal != Renewal::Weekly))
			continue;
		for(int captain = 0; captain < captains; ++captain)
			if(near(season, captain, node, kind) && strong(season, captain, node))
				found.push_back({Objective{kind, place.id, place.tile, start.heroes[captain].id, today, 0}, Quest{captain, node, false}, strength});
	}
	return found;
}

std::optional<Candidate> soonest(const Season & season, const Plan & plan, std::vector<Candidate> field)
{
	std::optional<Candidate> best;
	const auto rank = [&](const Candidate & each) { return std::tuple(-each.strength, each.objective.due, season.first.captains[each.quest.captain].force()); };
	for(Candidate & each : field)
	{
		const Trial trial = attempt(season, plan, each.quest, reachOf(each.objective.kind));
		if(!trial.sure())
			continue;
		each.objective.due = trial.day;
		if(!best || rank(each) < rank(*best))
			best = std::move(each);
	}
	return best;
}

Quest questOf(const Season & season, const Objective & objective)
{
	const Atlas & atlas = season.rulebook.atlas();
	const Start & start = atlas.start();
	Quest quest;
	for(size_t captain = 0; captain < start.heroes.size() && captain < season.first.captains.size(); ++captain)
		if(start.heroes[captain].id == objective.hero && season.first.captains[captain].alive)
			quest.captain = static_cast<int>(captain);
	quest.home = objective.kind == Aspiration::Delivery;
	for(int seat = 0; seat < static_cast<int>(start.towns.size()); ++seat)
		if(objective.kind != Aspiration::Dwelling && start.towns[seat].id == objective.id)
			quest.node = atlas.seatNode(seat);
	for(int index = 0; quest.node == NoNode && index < static_cast<int>(start.places.size()); ++index)
		if(start.places[index].id == objective.id)
			quest.node = atlas.placeNode(index);
	return quest;
}

bool gone(const Season & season, const Quest & quest)
{
	if(quest.node == NoNode)
		return true;
	const Atlas & atlas = season.rulebook.atlas();
	if(quest.home)
		return !season.rulebook.holds(season.first, atlas.seatAt(quest.node));
	const PlaceSpec * place = atlas.place(quest.node);
	return !place || place->owner == Owner::Other;
}

}

const char * name(Aspiration kind)
{
	switch(kind)
	{
	case Aspiration::Town:
		return "town";
	case Aspiration::Delivery:
		return "delivery";
	case Aspiration::Dwelling:
		return "dwelling";
	}
	return "?";
}

const char * name(Verdict verdict)
{
	switch(verdict)
	{
	case Verdict::Opened:
		return "opened";
	case Verdict::Held:
		return "held";
	case Verdict::Done:
		return "done";
	case Verdict::Lost:
		return "lost";
	case Verdict::Dangerous:
		return "dangerous";
	case Verdict::Beaten:
		return "beaten";
	}
	return "?";
}

Quest Purpose::review(const Season & season, const Plan & plan, std::vector<Ruling> & rulings)
{
	const auto close = [&](Verdict verdict)
	{
		rulings.push_back({verdict, *held});
		held.reset();
	};
	Quest quest;
	if(held)
	{
		quest = questOf(season, *held);
		if(quest.node != NoNode && !quest.home && ours(season.rulebook, season.first, quest.node))
			close(Verdict::Done);
		else if(gone(season, quest))
			close(Verdict::Lost);
		else if(quest.home && quest.captain >= 0 && done(season.rulebook, season.first, quest))
			close(Verdict::Done);
	}
	if(held)
	{
		const Trial trial = quest.captain >= 0 ? attempt(season, plan, quest, reachOf(held->kind) + Patience) : Trial{};
		if(trial.hopeful())
			held->due = trial.day;
		else if(const std::optional<Candidate> relief = soonest(season, plan, candidates(season, held->kind, held->id)))
		{
			held->hero = relief->objective.hero;
			held->due = relief->objective.due;
			quest = relief->quest;
		}
		else
			close(Verdict::Dangerous);
	}
	if(!held || held->kind != Aspiration::Town || held->due > season.first.day + SoonerBy)
		if(const std::optional<Candidate> town = soonest(season, plan, candidates(season, Aspiration::Town)); town && (!held || town->objective.id != held->id))
		{
			const int today = season.first.day;
			const bool beats = held && (held->kind != Aspiration::Town || (held->due - town->objective.due >= SoonerBy && (town->objective.due - today + 1) * 2 <= held->due - today + 1));
			if(beats)
				close(Verdict::Beaten);
			if(!held)
			{
				held = town->objective;
				quest = town->quest;
				rulings.push_back({Verdict::Opened, *held});
				return quest;
			}
		}
	for(const Aspiration kind : {Aspiration::Delivery, Aspiration::Dwelling})
	{
		if(held && held->kind <= kind)
			break;
		if(const std::optional<Candidate> next = soonest(season, plan, candidates(season, kind)))
		{
			if(held)
				close(Verdict::Beaten);
			held = next->objective;
			quest = next->quest;
			rulings.push_back({Verdict::Opened, *held});
			return quest;
		}
	}
	if(!held)
		return Quest{};
	rulings.push_back({Verdict::Held, *held});
	return quest;
}

const std::optional<Objective> & Purpose::objective() const
{
	return held;
}

}
