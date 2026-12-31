#include "StdInc.h"
#include "VanguardAI.h"

#include "BattleLog.h"
#include "Config.h"
#include "Keepsake.h"
#include "Mechanics.h"
#include "Outfit.h"
#include "Survey.h"
#include "Troops.h"
#include "VcmiGame.h"

#include "lib/AsyncRunner.h"
#include "lib/CConfigHandler.h"
#include "lib/CPlayerState.h"
#include "lib/CSkillHandler.h"
#include "lib/UnlockGuard.h"
#include "lib/battle/BattleAction.h"
#include "lib/battle/BattleStateInfoForRetreat.h"
#include "lib/battle/CPlayerBattleCallback.h"
#include "lib/entities/hero/CHeroClass.h"
#include "lib/entities/artifact/CArtifact.h"
#include "lib/entities/artifact/CArtifactInstance.h"
#include "lib/callback/CCallback.h"
#include "lib/gameState/CGameState.h"
#include "lib/mapObjects/CGDwelling.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/mapObjects/CRewardableObject.h"
#include "lib/mapping/TerrainTile.h"
#include "lib/spells/ViewSpellInt.h"
#include "lib/networkPacks/Component.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/networkPacks/PacksForClientBattle.h"
#include "lib/networkPacks/PacksForServer.h"
#include "lib/serializer/CTypeList.h"
#include "lib/spells/CSpellHandler.h"

#include "vanguard/retreat.h"
#include "vanguard/skill.h"
#include "vanguard/kingdom/foresight.h"
#include "vanguard/kingdom/kingdom.h"
#include "vanguard/bred/campaigner.h"
#include "vanguard/chooser/chooser.h"
#include "vanguard/marshal/marshal.h"
#include "vanguard/wave/wave.h"
#include "vanguard/random/random.h"
#include "vanguard/utility/utility.h"
#include "vanguard/rhea/rhea.h"
#include "vanguard/htn/htn.h"
#include "vanguard/flow/flow.h"
#include "vanguard/mcts/mcts.h"
#include "vanguard/sim/loan.h"
#include "vanguard/sim/sightings.h"
#include "vanguard/sim/start.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>

namespace
{

constexpr int BredMonths = 12000;
constexpr std::chrono::milliseconds BredTime{6000};
constexpr double BredStretch = 5.0;
constexpr double BredReveal = 25.0;

class Truth : public vanguard::sim::Beyond
{
public:
	explicit Truth(std::function<vanguard::sim::Start()> whole)
		: whole(std::move(whole))
	{
	}

	std::vector<vanguard::sim::Start> lands(const vanguard::sim::Start &, int) const override
	{
		std::vector<vanguard::sim::Start> lands;
		lands.push_back(whole());
		return lands;
	}

private:
	std::function<vanguard::sim::Start()> whole;
};

void saveBelief(const vanguard::sim::Start & start, PlayerColor player)
{
	const auto folder = PluginConfig::load().text("start_dir");
	if(!folder)
		return;
	const std::string file = "belief-" + std::to_string(player.getNum()) + "-" + std::to_string(start.day) + ".txt";
	std::ofstream out(std::filesystem::path(*folder) / file);
	vanguard::sim::write(start, out);
}

void saveBrief(const vanguard::sim::Outlook & outlook, int day, PlayerColor player)
{
	const auto folder = PluginConfig::load().text("start_dir");
	if(!folder)
		return;
	const std::string file = "brief-" + std::to_string(player.getNum()) + "-" + std::to_string(day) + ".txt";
	std::ofstream out(std::filesystem::path(*folder) / file);
	out << "months " << outlook.months << "\n";
	vanguard::sim::write(outlook.carried, out);
}

const char * name(vanguard::AimKind kind)
{
	switch(kind)
	{
	case vanguard::AimKind::Collect:
		return "collect";
	case vanguard::AimKind::Open:
		return "open";
	case vanguard::AimKind::Gather:
		return "gather";
	case vanguard::AimKind::Enlist:
		return "enlist";
	case vanguard::AimKind::Explore:
		return "explore";
	case vanguard::AimKind::Carry:
		return "carry";
	}
	return "?";
}

const char * name(vanguard::MoveResult result)
{
	switch(result)
	{
	case vanguard::MoveResult::Arrived:
		return "arrived";
	case vanguard::MoveResult::OnTheWay:
		return "on the way";
	case vanguard::MoveResult::Stuck:
		return "stuck";
	case vanguard::MoveResult::Halted:
		return "halted by a guard";
	case vanguard::MoveResult::HeroLost:
		return "hero lost";
	}
	return "?";
}

}

VanguardAI::VanguardAI()
	: tasks(std::make_unique<AsyncRunner>())
{
}

VanguardAI::~VanguardAI()
{
	finish();
}

std::string VanguardAI::getBattleAIName() const
{
	if(settings["ai"]["combatEnemyAI"].getType() == JsonNode::JsonType::DATA_STRING)
		return settings["ai"]["combatEnemyAI"].String();
	return "BattleAI";
}

void VanguardAI::initGameInterface(std::shared_ptr<Environment> environment, std::shared_ptr<CCallback> callback)
{
	env = environment;
	cb = callback;
	cbc = callback;
	playerID = *cb->getPlayerID();
	cb->waitTillRealize = true;
	foes.load();
	choosePlanner();
}

vanguard::sim::Campaigner::Scout VanguardAI::makeScout()
{
	return [this, saved = 0, sightings = vanguard::sim::Sightings(), owned = std::set<int>(), first = std::optional<size_t>()]() mutable
	{
		std::vector<WorldViewPing> pings;
		{
			std::lock_guard lock(worldViewMx);
			pings = worldViewPings;
		}
		vanguard::sim::Start start = survey(*cb, playerID, foes, false, pings);
		start.rules.rivalry = rivalry;
		for(const vanguard::sim::HeroSpec & hero : start.heroes)
			owned.insert(hero.id);
		if(!first)
			first = owned.size();
		start.began = 1;
		start.hired = static_cast<int>(owned.size() - *first);
		sightings.recall(start);
		if(start.day != saved)
			saveBelief(start, playerID);
		saved = start.day;
		return start;
	};
}

void VanguardAI::choosePlanner()
{
	const PluginConfig config = PluginConfig::load();
	if(const auto given = config.text("rivalry"))
	{
		try
		{
			rivalry = vanguard::sim::parseRivalry(*given);
		}
		catch(const std::exception & error)
		{
			logAi->error("Vanguard %s: VANGUARD_RIVALRY is ignored: %s", playerID.toString(), error.what());
		}
	}
	const std::string choice = config.text("planner", "kingdom");
	if(choice == "random")
	{
		vanguard::RandomOptions opts;
		if(const auto seed = config.integer("seed"))
			opts.seed = static_cast<uint64_t>(*seed);
		if(const auto econ = config.integer("max_economy_actions"))
			opts.maxEconomyActions = std::max(0, *econ);
		if(const auto moves = config.integer("max_move_attempts"))
			opts.maxMoveAttemptsPerHero = std::max(0, *moves);
		planner = std::make_unique<vanguard::RandomPlanner>(opts);
		logAi->info("Vanguard %s: random planner, seed %llu", playerID.toString(), static_cast<unsigned long long>(opts.seed));
		return;
	}
	if(choice == "htn")
	{
		vanguard::sim::HtnOptions opts;
		if(const auto rounds = config.integer("rounds"))
			opts.rounds = std::max(1, *rounds);
		if(const auto time = config.integer("turn_ms"))
			opts.turnBudgetMs = std::max(100, *time);
		if(const auto caution = config.real("caution"))
			opts.caution = std::clamp(*caution, 0.35, 0.99);
		if(const auto strike = config.real("strike"))
			opts.strikeBar = std::clamp(*strike, 0.50, 1.0);
		planner = std::make_unique<vanguard::sim::HtnPlanner>(makeScout(), std::make_shared<vanguard::sim::RatioOdds>(), opts);
		logAi->info("Vanguard %s: htn planner, %d rounds, maxDepth %d, maxNodes %d, budget %d ms", playerID.toString(), opts.rounds, opts.maxDepth, opts.maxNodes, opts.turnBudgetMs);
		return;
	}
	if(choice == "flow")
	{
		vanguard::sim::FlowOptions opts;
		if(const auto r = config.integer("rounds"))
			opts.rounds = std::clamp(*r, 1, 16);
		if(const auto h = config.integer("flow_horizon"))
			opts.flowHorizon = std::clamp(*h, 1, 14);
		if(const auto b = config.integer("turn_ms"))
			opts.turnBudgetMs = std::clamp(*b, 100, 12000);
		if(const auto caution = config.real("caution"))
			opts.caution = std::clamp(*caution, 0.35, 0.99);
		if(const auto strike = config.real("strike"))
			opts.strikeBar = std::clamp(*strike, 0.50, 1.0);
		if(const auto maxLoss = config.real("max_loss"))
			opts.maxArmyLossRatio = std::clamp(*maxLoss, 0.05, 1.0);
		double safeAttackRatio = vanguard::sim::VcmiSafeAttackRatio;
		if(const auto ratio = config.real("safe_attack_ratio"))
			safeAttackRatio = std::clamp(*ratio, 1.0, 3.0);
		planner = std::make_unique<vanguard::sim::FlowPlanner>(makeScout(), std::make_shared<vanguard::sim::VcmiOdds>(safeAttackRatio), opts);
		logAi->info("Vanguard %s: flow planner, %d rounds, horizon %d, budget %d ms, vcmi safeRatio %.2f, maxLoss %.2f", playerID.toString(), opts.rounds, opts.flowHorizon, opts.turnBudgetMs, safeAttackRatio, opts.maxArmyLossRatio);
		return;
	}
	if(choice == "mcts")
	{
		vanguard::sim::MctsOptions opts;
		if(const auto r = config.integer("rounds"))
			opts.rounds = std::clamp(*r, 1, 16);
		if(const auto it = config.integer("mcts_iterations"))
			opts.maxIterations = std::clamp(*it, 16, 4000);
		if(const auto d = config.integer("rollout_depth"))
			opts.rolloutDepth = std::clamp(*d, 1, 12);
		if(const auto b = config.integer("turn_ms"))
			opts.turnBudgetMs = std::clamp(*b, 100, 12000);
		if(const auto c = config.real("exploration_c"))
			opts.explorationC = std::max(0.05, *c);
		if(const auto caution = config.real("caution"))
			opts.caution = std::clamp(*caution, 0.35, 0.99);
		if(const auto strike = config.real("strike"))
			opts.strikeBar = std::clamp(*strike, 0.50, 1.0);
		if(const auto seed = config.integer("seed"))
			opts.seed = static_cast<uint64_t>(*seed);
		planner = std::make_unique<vanguard::sim::MctsPlanner>(makeScout(), std::make_shared<vanguard::sim::RatioOdds>(), opts);
		logAi->info("Vanguard %s: mcts planner, %d rounds, iters %d, depth %d, budget %d ms", playerID.toString(), opts.rounds, opts.maxIterations, opts.rolloutDepth, opts.turnBudgetMs);
		return;
	}
	if(choice == "rhea")
	{
		vanguard::sim::RheaOptions opts;
		if(const auto rounds = config.integer("rounds"))
			opts.rounds = std::max(1, *rounds);
		if(const auto time = config.integer("turn_ms"))
			opts.turnDeadlineMs = std::max(100, *time);
		if(const auto caution = config.real("caution"))
			opts.caution = std::clamp(*caution, 0.35, 0.99);
		if(const auto strike = config.real("strike"))
			opts.strikeBar = std::clamp(*strike, 0.50, 1.0);
		planner = std::make_unique<vanguard::sim::RheaPlanner>(makeScout(), std::make_shared<vanguard::sim::RatioOdds>(), opts);
		logAi->info("Vanguard %s: rhea planner, %d rounds, pop %d, horizon %d, deadline %d ms", playerID.toString(), opts.rounds, opts.population, opts.horizon, opts.turnDeadlineMs);
		return;
	}
	if(choice == "utility")
	{
		vanguard::sim::UtilityOptions opts;
		if(const auto rounds = config.integer("rounds"))
			opts.rounds = std::max(1, *rounds);
		if(const auto caution = config.real("caution"))
			opts.caution = std::clamp(*caution, 0.1, 0.99);
		if(const auto strike = config.real("strike"))
			opts.strikeBar = std::clamp(*strike, 0.1, 1.0);
		if(const auto slope = config.real("curve_slope"))
			opts.curveSlope = std::max(0.2, *slope);
		if(const auto urgency = config.real("urgency"))
			opts.urgencyWeight = std::max(0.1, *urgency);
		if(const auto inertia = config.real("inertia"))
			opts.inertiaWeight = std::max(0.0, *inertia);
		planner = std::make_unique<vanguard::sim::UtilityPlanner>(makeScout(), std::make_shared<vanguard::sim::RatioOdds>(), opts);
		logAi->info("Vanguard %s: utility planner, %d rounds a turn, caution %.3f, strike %.3f", playerID.toString(), opts.rounds, opts.caution, opts.strikeBar);
		return;
	}
	if(choice == "wave")
	{
		vanguard::sim::WaveOptions opts;
		if(const auto rounds = config.integer("rounds"))
			opts.rounds = std::max(1, *rounds);
		if(const auto caution = config.real("caution"))
			opts.caution = std::clamp(*caution, 0.35, 0.99);
		if(const auto strike = config.real("strike"))
			opts.strikeBar = std::clamp(*strike, 0.50, 1.0);
		planner = std::make_unique<vanguard::sim::WavePlanner>(makeScout(), std::make_shared<vanguard::sim::RatioOdds>(), opts);
		logAi->info("Vanguard %s: wave planner, %d rounds a turn, caution %.3f", playerID.toString(), opts.rounds, opts.caution);
		return;
	}
	if(choice == "marshal")
	{
		vanguard::sim::MarshalOptions opts;
		if(const auto rounds = config.integer("rounds"))
			opts.rounds = std::max(1, *rounds);
		planner = std::make_unique<vanguard::sim::Marshal>(makeScout(), std::make_shared<vanguard::sim::RatioOdds>(), opts);
		logAi->info("Vanguard %s: marshal planner, %d rounds a turn", playerID.toString(), opts.rounds);
		return;
	}
	if(choice == "chooser")
	{
		vanguard::sim::Bearing bearing;
		if(const auto time = config.integer("turn_ms"))
			bearing.time = std::chrono::milliseconds(std::max(1, *time));
		if(const auto rounds = config.integer("rounds"))
			bearing.rounds = std::max(1, *rounds);
		if(const auto heroes = config.integer("heroes"))
			bearing.heroes = std::max(1, *heroes);
		if(const auto caution = config.real("caution"))
			bearing.caution = std::clamp(*caution, 0.0, 1.0);
		if(const auto strike = config.real("strike"))
			bearing.strikeBar = std::clamp(*strike, 0.0, 1.0);
		if(const auto experience = config.real("experience"))
			bearing.experienceGold = std::max(0.0, *experience);
		if(const auto perTown = config.integer("per_town"))
			bearing.perTown = std::max(0, *perTown);
		if(const auto heroCap = config.integer("hero_cap"))
			bearing.heroCap = std::max(1, *heroCap);
		if(const auto claimAhead = config.integer("claim_ahead"))
			bearing.claimAhead = std::max(0, *claimAhead);
		if(const auto lowDwellings = config.integer("low_dwellings"))
			bearing.lowDwellings = std::max(0, *lowDwellings);
		if(const auto flagFloor = config.real("flag_floor"))
			bearing.flagFloor = std::max(0.0, *flagFloor);
		if(const auto horizon = config.integer("horizon"))
			bearing.horizon = std::max(0, *horizon);
		if(const auto dayFloor = config.real("day_floor"))
			bearing.dayFloor = std::clamp(*dayFloor, 0.01, 1.0);
		if(const auto courierShare = config.real("courier_share"))
			bearing.courierShare = std::clamp(*courierShare, 0.0, 1.0);
		if(const auto collectorShare = config.real("collector_share"))
			bearing.collectorShare = std::clamp(*collectorShare, 0.0, 1.0);
		if(const auto couriers = config.integer("couriers"))
			bearing.couriers = *couriers != 0;
		if(const auto margin = config.integer("margin"))
			bearing.margin = *margin != 0;
		if(const auto given = config.text("hazard"))
		{
			try
			{
				bearing.hazard = vanguard::sim::parseHazard(*given);
			}
			catch(const std::exception & error)
			{
				logAi->error("Vanguard %s: VANGUARD_HAZARD is ignored: %s", playerID.toString(), error.what());
			}
		}
		if(const auto given = config.text("scorer"))
		{
			try
			{
				bearing.scorer = vanguard::sim::parseScorer(*given);
			}
			catch(const std::exception & error)
			{
				logAi->error("Vanguard %s: VANGUARD_SCORER is ignored: %s", playerID.toString(), error.what());
			}
		}
		auto chosen = std::make_unique<vanguard::sim::Chooser>(makeScout(), std::make_shared<vanguard::sim::RatioOdds>(), bearing);
		chooser = chosen.get();
		planner = std::move(chosen);
		logAi->info("Vanguard %s: chooser planner, %d rounds or %d ms a turn, heroes %d, perTown %d, heroCap %d, caution %.3f, strike %.3f, experienceGold %.3f, claimAhead %d, lowDwellings %d, flagFloor %.3f, horizon %d, dayFloor %.3f, courierShare %.3f, collectorShare %.3f, couriers %d, margin %d, hazard %s, scorer %s", playerID.toString(), bearing.rounds, static_cast<int>(bearing.time->count()), bearing.heroes, bearing.perTown, bearing.heroCap, bearing.caution, bearing.strikeBar, bearing.experienceGold, bearing.claimAhead, bearing.lowDwellings, bearing.flagFloor, bearing.horizon, bearing.dayFloor, bearing.courierShare, bearing.collectorShare, bearing.couriers ? 1 : 0, bearing.margin ? 1 : 0, bearing.hazard ? vanguard::sim::hazardText(*bearing.hazard) : std::string("none"), bearing.scorer ? vanguard::sim::scorerText(*bearing.scorer) : std::string("none"));
		return;
	}
	if(choice != "bred")
	{
		planner = std::make_unique<vanguard::Kingdom>(vanguard::makeKingdom());
		return;
	}

	vanguard::sim::Drill drill;
	drill.months = BredMonths;
	drill.time = BredTime;
	if(const auto months = config.integer("months"))
		drill.months = std::max(1, *months);
	if(const auto time = config.integer("turn_ms"))
		drill.time = std::chrono::milliseconds(std::max(1, *time));
	if(const auto rounds = config.integer("rounds"))
		drill.rounds = std::max(1, *rounds);
	if(const auto judged = config.integer("judged_day"))
		drill.judged = std::max(1, *judged);
	const std::string past = config.text("beyond", "bare");
	std::shared_ptr<const vanguard::sim::Beyond> beyond = std::make_shared<vanguard::sim::Bare>();
	if(past == "likeness")
		beyond = std::make_shared<vanguard::sim::Likeness>();
	else if(past == "truth")
		beyond = std::make_shared<Truth>([this]() { return survey(*cb, playerID, foes, true); });
	drill.strongestLeads = config.text("general", "strongest") != "bred";
	drill.buyAll = config.flag("buy_all");
	drill.itinerary = config.flag("itinerary");
	drill.objective = config.flag("objective");
	const std::string scored = config.text("worth", "army");
	int alone = drill.ahead;
	if(const auto given = config.integer("alone"))
		alone = std::max(0, *given);
	std::shared_ptr<const vanguard::sim::Worth> worth = std::make_shared<vanguard::sim::ArmyWorth>();
	if(scored == "lead")
		worth = std::make_shared<vanguard::sim::LeadWorth>();
	else if(scored == "prospect")
		worth = std::make_shared<vanguard::sim::ProspectWorth>(drill.ahead);
	else if(scored == "muster")
		worth = std::make_shared<vanguard::sim::MusterWorth>(drill.ahead);
	else if(scored == "output")
		worth = std::make_shared<vanguard::sim::OutputWorth>(alone);
	else if(scored == "potential")
	{
		const double home = std::max(0.0, config.real("home").value_or(1.0));
		worth = std::make_shared<vanguard::sim::PotentialWorth>(alone, vanguard::sim::PotentialWeeks, home, config.flag("alone_dwellings"));
	}
	else if(scored == "war")
	{
		const double home = std::max(0.0, config.real("home").value_or(vanguard::sim::WarHome));
		worth = std::make_shared<vanguard::sim::WarWorth>(alone, vanguard::sim::WarWeeks, home, true);
		drill.couriers = true;
		drill.courierShare = 0.12;
		drill.courierFloor = 2500.0;
		drill.strikeFloor = 0.90;
	}
	else if(scored == "tail")
	{
		const double stretch = std::max(0.0, config.real("stretch").value_or(BredStretch));
		worth = std::make_shared<vanguard::sim::TailWorth>(std::make_shared<vanguard::sim::OutputWorth>(alone), stretch, drill.ahead);
	}
	const double reveal = std::max(0.0, config.real("reveal").value_or(BredReveal));
	if(reveal > 0.0)
		worth = std::make_shared<vanguard::sim::RevealWorth>(worth, reveal);
	if(const auto loanPath = config.text("loan_plan"))
	{
		std::ifstream in(*loanPath);
		if(in)
		{
			drill.loan = vanguard::sim::readLoan(in);
			if(!drill.loan.empty())
			{
				worth = std::make_shared<vanguard::sim::LoanWorth>(worth, drill.loan);
				logAi->info("Vanguard %s: loaded %zu loan milestones from %s", playerID.toString(), drill.loan.milestones.size(), *loanPath);
			}
		}
		else
			logAi->error("Vanguard %s: loan_plan not readable: %s", playerID.toString(), *loanPath);
	}
	std::shared_ptr<const vanguard::sim::Reckoning> reckoning = std::make_shared<vanguard::sim::LastEvening>();
	if(!drill.judged)
		reckoning = std::make_shared<vanguard::sim::EveryEvening>();
	const std::string breederName = config.text("breeder", "neighbourhood");
	auto bred = std::make_unique<vanguard::sim::Campaigner>(
		makeScout(),
		std::make_shared<vanguard::sim::Neighbourhood>(10, std::vector<vanguard::sim::Opening>{}, breederName == "flow", breederName == "sweep"), std::make_shared<vanguard::sim::RatioOdds>(), drill, beyond, worth, reckoning);
	campaigner = bred.get();
	planner = std::move(bred);
	logAi->info("Vanguard %s: bred planner, %s breeder, %d months or %d ms a turn, %s beyond the fog, judged on day %d by %s worth%s, reveal price %.1f, rivalry keep %d inside %d rate %.4f lead %d pace %d", playerID.toString(), breederName, drill.months, static_cast<int>(drill.time->count()), past, drill.judged.value_or(0), scored, drill.judged ? "" : " of every evening", reveal, rivalry.keep, rivalry.inside ? 1 : 0, rivalry.rate, static_cast<int>(rivalry.lead), rivalry.pace);
}

void VanguardAI::yourTurn(QueryID queryID)
{
	keepMorning(*cb);
	busy.queryOpened(queryID);
	answerLater("yourTurn", queryID, 0);
	busy.turnStarted();
	tasks->run([this]()
	{
		takeTurn();
	});
}

void VanguardAI::finish()
{
	busy.stop();
	if(tasks)
		tasks->wait();
}

void VanguardAI::saveStart()
{
	const auto folder = PluginConfig::load().text("start_dir");
	if(!folder || started)
		return;
	started = true;

	try
	{
		const vanguard::sim::Start start = survey(*cb, playerID, foes, true);
		const std::filesystem::path path = std::filesystem::path(*folder) / ("start-" + std::to_string(playerID.getNum()) + ".txt");
		std::ofstream out(path);
		vanguard::sim::write(start, out);
		out.close();
		if(!out)
			throw std::runtime_error("the file could not be written");

		size_t seen = 0;
		for(const uint8_t mark : start.ground.seen)
			seen += mark;
		logAi->info("Vanguard %s: start written to %s: %d places, %d heroes, %d towns, %d of %d tiles seen", playerID.toString(), path.string(),
			static_cast<int>(start.places.size()), static_cast<int>(start.heroes.size()), static_cast<int>(start.towns.size()),
			static_cast<int>(seen), static_cast<int>(start.ground.seen.size()));
	}
	catch(const std::exception & e)
	{
		logAi->error("Vanguard %s: saving the start failed: %s", playerID.toString(), e.what());
	}
}

void VanguardAI::takeTurn()
{
	try
	{
		busy.waitTillFree();
	}
	catch(const TurnStopped &)
	{
		return;
	}

	std::shared_lock gsLock(CGameState::mutex);
	const int day = cb->getDate(Date::DAY);
	saveStart();
	try
	{
		for(const CGHeroInstance * hero : cb->getHeroesInfo())
		{
			dress(*cb, *hero, nullptr);
			int worn = 0;
			for(const auto & slot : hero->artifactsWorn)
				worn += slot.second.getArt() && !slot.second.locked ? 1 : 0;
			logAi->info("Vanguard %s day %d: hero %d level %d attack %d defence %d power %d knowledge %d wears %d carries %d", playerID.toString(), day, hero->id.getNum(), static_cast<int>(hero->level),
				hero->getPrimSkillLevel(PrimarySkill::ATTACK), hero->getPrimSkillLevel(PrimarySkill::DEFENSE), hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER), hero->getPrimSkillLevel(PrimarySkill::KNOWLEDGE),
				worn, static_cast<int>(hero->artifactsInBackpack.size()));
		}
		for(const CGHeroInstance * hero : cb->getHeroesInfo())
		{
			std::string known;
			if(hero->hasSpellbook())
				for(const SpellID & id : hero->getSpellsInSpellbook())
					if(id.toSpell()->isAdventure())
						known += (known.empty() ? "" : ",") + id.toSpell()->getJsonKey();
			if(!known.empty())
				logAi->info("Vanguard %s day %d: hero %d knows %s", playerID.toString(), day, hero->id.getNum(), known);
		}
		VcmiGame game(*cb, playerID, busy, foes, handover, seen());
		const auto began = std::chrono::steady_clock::now();
		const vanguard::TurnReport report = planner->takeTurn(game);
		const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();

		size_t roundIndex = 0;
		for(size_t index = 0; index < report.events.size(); ++index)
		{
			while(roundIndex < report.roundEnds.size() && report.roundEnds[roundIndex] <= index)
			{
				++roundIndex;
				logAi->info("Vanguard %s day %d: round %d begins", playerID.toString(), day, static_cast<int>(roundIndex) + 1);
			}
			const vanguard::Event & event = report.events[index];
			if(const auto * step = std::get_if<vanguard::Step>(&event))
			{
				logAi->info("Vanguard %s day %d: hero %d %s %d at %d,%d,%d worth %d in %.2f days: %s",
					playerID.toString(), day, step->aim.hero, name(step->aim.kind), step->aim.target,
					step->aim.tile.x, step->aim.tile.y, step->aim.tile.z,
					static_cast<int>(step->aim.worth), step->aim.days, name(step->result));
			}
			else if(const auto * sold = std::get_if<vanguard::Sold>(&event))
			{
				logAi->info("Vanguard %s day %d: sells %d of resource %d: %d", playerID.toString(), day,
					static_cast<int>(sold->sale.amount), static_cast<int>(sold->sale.resource), sold->done ? 1 : 0);
			}
			else if(const auto * bought = std::get_if<vanguard::Bought>(&event))
			{
				logAi->info("Vanguard %s day %d: buys %d of resource %d: %d", playerID.toString(), day,
					static_cast<int>(bought->sale.amount), static_cast<int>(bought->sale.resource), bought->done ? 1 : 0);
			}
			else
			{
				const auto & spent = std::get<vanguard::Spent>(event);
				if(const auto * build = std::get_if<vanguard::Build>(&spent.purchase))
					logAi->info("Vanguard %s day %d: town %d builds %d: %d", playerID.toString(), day, build->town, build->building, spent.done);
				else if(const auto * hire = std::get_if<vanguard::Hire>(&spent.purchase))
					logAi->info("Vanguard %s day %d: town %d hires a hero: %d", playerID.toString(), day, hire->town, spent.done);
				else if(const auto * upgrade = std::get_if<vanguard::Upgrade>(&spent.purchase))
					logAi->info("Vanguard %s day %d: town %d upgrades slot %d of holder %d: %d", playerID.toString(), day, upgrade->town, upgrade->slot, upgrade->holder, spent.done);
				else if(const auto * study = std::get_if<vanguard::Study>(&spent.purchase))
					logAi->info("Vanguard %s day %d: hero %d buys a spellbook: %d", playerID.toString(), day, study->hero, spent.done);
				else if(const auto * forge = std::get_if<vanguard::Forge>(&spent.purchase))
					logAi->info("Vanguard %s day %d: hero %d buys war machine %s: %d", playerID.toString(), day, forge->hero, forge->machine, spent.done);
				else if(const auto * cast = std::get_if<vanguard::Cast>(&spent.purchase))
					logAi->info("Vanguard %s day %d: hero %d casts %s at %d %d %d: %d", playerID.toString(), day, cast->hero, cast->spell, cast->target.x, cast->target.y, cast->target.z, spent.done);
				else if(const auto * shop = std::get_if<vanguard::Shop>(&spent.purchase))
					logAi->info("Vanguard %s day %d: hero %d shops %s at %d: %d", playerID.toString(), day, shop->hero, shop->artifact, shop->market, spent.done);
				else
				{
					const auto & recruit = std::get<vanguard::Recruit>(spent.purchase);
					logAi->info("Vanguard %s day %d: town %d recruits %d of level %d: %d", playerID.toString(), day, recruit.town, recruit.count, recruit.level, spent.done);
				}
			}
		}
		if(campaigner)
		{
			const vanguard::sim::Bred & bred = campaigner->bred();
			logAi->info("Vanguard %s day %d: bred %d months, worth %d, %d kinds, %d kept, general %d", playerID.toString(), day, bred.months, static_cast<int>(bred.worth), bred.kinds, bred.kept, campaigner->outlook().general);
			const vanguard::sim::Outlook & outlook = campaigner->outlook();
			saveBrief(outlook, day, playerID);
			const vanguard::sim::DayRow & holds = outlook.morning;
			const vanguard::sim::DayRow & expects = outlook.evening;
			logAi->info("Vanguard %s day %d: holds army %d garrison %d gold %d heroes %d taken %d", playerID.toString(), day, static_cast<int>(holds.army), static_cast<int>(holds.garrison), static_cast<int>(holds.gold), holds.heroes, holds.taken);
			logAi->info("Vanguard %s day %d: expects army %d garrison %d gold %d heroes %d taken %d troops %d builds %d hires %d found %d won %d lost %d", playerID.toString(), day, static_cast<int>(expects.army), static_cast<int>(expects.garrison), static_cast<int>(expects.gold), expects.heroes, expects.taken, static_cast<int>(expects.tally.troopGold), static_cast<int>(expects.tally.buildGold), static_cast<int>(expects.tally.hireGold), static_cast<int>(expects.tally.foundGold), expects.won, expects.lost);
			for(const vanguard::sim::DayRow & row : outlook.ahead)
				logAi->info("Vanguard %s day %d: ahead %d day %d army %d garrison %d gold %d heroes %d taken %d won %d lost %d", playerID.toString(), day, row.day - day, row.day, static_cast<int>(row.army), static_cast<int>(row.garrison), static_cast<int>(row.gold), row.heroes, row.taken, row.won, row.lost);
			for(const vanguard::sim::Ruling & ruling : outlook.rulings)
			{
				const vanguard::sim::Objective & aim = ruling.objective;
				logAi->info("Vanguard %s day %d: objective %s %s %d at %d,%d,%d by hero %d opened day %d due day %d", playerID.toString(), day, vanguard::sim::name(ruling.verdict), vanguard::sim::name(aim.kind), aim.id, aim.tile.x, aim.tile.y, aim.tile.z, aim.hero, aim.opened, aim.due);
			}
			for(const auto & [hero, ids] : outlook.legs)
			{
				std::string line;
				for(int id : ids)
					line += " " + std::to_string(id);
				logAi->info("Vanguard %s day %d: plans legs %d:%s", playerID.toString(), day, hero, line);
			}
			const std::pair<vanguard::sim::Pledge, const char *> pledges[] = {{vanguard::sim::Pledge::Fell, "fights"}, {vanguard::sim::Pledge::Owned, "owns"}, {vanguard::sim::Pledge::Taken, "takes"}, {vanguard::sim::Pledge::Built, "builds"}, {vanguard::sim::Pledge::Levy, "levies"}};
			for(const auto & [kind, word] : pledges)
			{
				std::string line;
				for(const vanguard::sim::Promise & promise : outlook.promised)
					if(promise.kind == kind)
						line += " " + std::to_string(promise.day) + ":" + (kind == vanguard::sim::Pledge::Levy ? std::to_string(promise.gold) : std::to_string(promise.id) + ":" + std::to_string(promise.by));
				logAi->info("Vanguard %s day %d: plans %s%s", playerID.toString(), day, word, line);
			}
			for(const vanguard::sim::PlaceSpec & rival : outlook.rivals)
				logAi->info("Vanguard %s day %d: sees rival %d player %s at %d,%d,%d strength %d seen %d inside %d reach %d", playerID.toString(), day, rival.id, PlayerColor(rival.player).toString(), rival.tile.x, rival.tile.y, rival.tile.z, static_cast<int>(rival.guard), day - rival.age, rival.inside ? 1 : 0, rival.reach);
		}
		if(chooser)
		{
			const vanguard::sim::Plan & made = chooser->lastPlan();
			logAi->info("Vanguard %s day %d: chooser lead %d, first build %d, targets %d", playerID.toString(), day, made.lead, made.builds.empty() || made.builds[0].empty() ? -1 : made.builds[0][0], static_cast<int>(made.targets.size()));
		}
		if(campaigner)
		{
			const vanguard::sim::Outlook & phases = campaigner->outlook();
			logAi->info("Vanguard %s day %d: phases scout %d ms, breed %d ms, herald %d ms", playerID.toString(), day, static_cast<int>(phases.scout.count()), static_cast<int>(phases.breed.count()), static_cast<int>(phases.herald.count()));
		}
		int guild = 0;
		for(const CGTownInstance * town : cb->getTownsInfo())
			guild = std::max(guild, static_cast<int>(town->mageGuildLevel()));
		logAi->info("Vanguard %s day %d: mage guild %d", playerID.toString(), day, guild);
		logAi->info("Vanguard %s day %d: turn done in %d rounds, %d ms", playerID.toString(), day, report.rounds, static_cast<int>(spent));
		endTurn();
	}
	catch(const TurnStopped &)
	{
		logAi->info("Vanguard %s day %d: turn stopped", playerID.toString(), day);
	}
	catch(const std::exception & e)
	{
		logAi->error("Vanguard %s day %d: turn failed: %s", playerID.toString(), day, e.what());
		try
		{
			endTurn();
		}
		catch(const std::exception &)
		{
		}
	}
}

void VanguardAI::endTurn()
{
	do
	{
		{
			auto unlock = vstd::makeUnlockSharedGuard(CGameState::mutex);
			busy.waitTillFree();
		}
		if(cb->getPlayerStatus(playerID) != EPlayerStatus::INGAME)
			return;
		cb->endTurn();
	}
	while(busy.haveTurn());
}

void VanguardAI::later(const std::string & what, std::function<void()> task)
{
	tasks->run([what, task = std::move(task)]() noexcept
	{
		std::shared_lock gsLock(CGameState::mutex);
		try
		{
			task();
		}
		catch(const std::exception & e)
		{
			logAi->error("Vanguard: %s failed: %s", what, e.what());
		}
	});
}

void VanguardAI::answerLater(const std::string & what, QueryID query, int selection)
{
	later(what, [this, query, selection]()
	{
		answer(query, selection);
	});
}

void VanguardAI::answer(QueryID query, int selection)
{
	if(query != QueryID::NONE)
		cb->selectionMade(selection, query);
}

void VanguardAI::heroGotLevel(const CGHeroInstance * hero, PrimarySkill pskill, std::vector<SecondarySkill> & skills, QueryID queryID)
{
	busy.queryOpened(queryID);
	later("heroGotLevel", [this, heroId = hero->id, skills, queryID]()
	{
		int pick = 0;
		try
		{
			pick = pickSkill(heroId, skills);
		}
		catch(const std::exception & e)
		{
			logAi->error("Vanguard: choosing a skill failed: %s", e.what());
		}
		answer(queryID, pick);
	});
}

std::function<bool(ObjectInstanceID)> VanguardAI::seen()
{
	return [this](ObjectInstanceID id)
	{
		std::lock_guard lock(visitedMx);
		return visited.count(id) > 0;
	};
}

int VanguardAI::pickSkill(ObjectInstanceID heroId, const std::vector<SecondarySkill> & skills)
{
	const CGHeroInstance * hero = cb->getHero(heroId);
	if(!hero || skills.size() < 2)
		return 0;

	const auto started = std::chrono::steady_clock::now();
	vanguard::SkillContext ctx;
	const std::vector<const CGHeroInstance *> allHeroes = cb->getHeroesInfo();
	const CGHeroInstance * strongest = hero;
	for(const CGHeroInstance * other : allHeroes)
		if(other && (strengthOf(*other) > strengthOf(*strongest) || (strengthOf(*other) == strengthOf(*strongest) && other->level > strongest->level)))
			strongest = other;
	ctx.isGeneral = allHeroes.size() <= 1 || strongest == hero;
	ctx.magicClass = hero->getHeroClass() && hero->getHeroClass()->isMagicHero();
	ctx.undead = hero->getHeroClass() && hero->getHeroClass()->faction == FactionID::NECROPOLIS;
	ctx.shooterShare = shooterShareOf(*hero);
	ctx.heroLevel = static_cast<int>(hero->level);
	ctx.knownSkills = static_cast<int>(hero->secSkills.size());

	const int3 mapSize = cb->getMapSize();
	for(int z = 0; z < mapSize.z && !ctx.hasWater; ++z)
		for(int y = 0; y < mapSize.y && !ctx.hasWater; y += 3)
			for(int x = 0; x < mapSize.x && !ctx.hasWater; x += 3)
			{
				const TerrainTile * tile = cb->getTile(int3(x, y, z), false);
				if(tile && tile->isWater())
					ctx.hasWater = true;
			}

	std::vector<vanguard::SkillOffer> offers;
	offers.reserve(skills.size());
	for(const SecondarySkill & skill : skills)
		offers.push_back({skill.toSkill()->getJsonKey(), static_cast<int>(hero->getSecSkillLevel(skill))});

	const size_t pick = vanguard::pickBestSkill(ctx, offers);
	const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();

	for(size_t i = 0; i < skills.size(); ++i)
		logAi->info("Vanguard %s: hero %d is offered %s, pace 1.00 might 1.00 gold 0, worth %.0f%s", playerID.toString(), heroId.getNum(),
			skills[i].toSkill()->getJsonKey(), vanguard::scoreSkill(ctx, offers[i]),
			i == pick ? ", taken" : "");
	logAi->info("Vanguard %s: skill choice for hero %d took %d ms", playerID.toString(), heroId.getNum(), static_cast<int>(spent));
	return static_cast<int>(pick);
}

void VanguardAI::commanderGotLevel(const CCommanderInstance * commander, std::vector<ui32> skills, QueryID queryID)
{
	busy.queryOpened(queryID);
	answerLater("commanderGotLevel", queryID, 0);
}

void VanguardAI::showBlockingDialog(const std::string & text, const std::vector<Component> & components, QueryID askID, const int soundID, bool selection, bool cancel, bool safeToAutoaccept)
{
	busy.queryOpened(askID);
	const bool goldOrExperience = selection && components.size() == 2 && components.front().type == ComponentType::RESOURCE;
	if(goldOrExperience)
	{
		ObjectInstanceID visitorId;
		{
			std::lock_guard lock(visitedMx);
			visitorId = activeVisitor;
		}
		later("showBlockingDialog", [this, visitorId, askID]()
		{
			int choice = 1;
			try
			{
				const CGHeroInstance * hero = visitorId.hasValue() ? cb->getHero(visitorId) : nullptr;
				if(hero && hero->getOwner() == playerID)
				{
					const int day = cb->getDate(Date::DAY);
					const int64_t gold = cb->getResourceAmount(EGameResID::GOLD);
					const std::vector<const CGHeroInstance *> allHeroes = cb->getHeroesInfo();
					const auto scoreHero = [](const CGHeroInstance & h)
					{
						return static_cast<double>(strengthOf(h)) * (1.0 + 0.15 * std::max<int>(0, static_cast<int>(h.level) - 1))
							+ 18000.0 * static_cast<double>(h.level);
					};
					const CGHeroInstance * strongest = hero;
					for(const CGHeroInstance * other : allHeroes)
						if(other && scoreHero(*other) > scoreHero(*strongest))
							strongest = other;
					const bool isGeneral = allHeroes.size() <= 1 || strongest == hero;
					if(isGeneral && (day >= 15 || (day >= 8 && gold >= 5000)))
						choice = 2;
					logAi->info("Vanguard %s: hero %d picks %s from chest", playerID.toString(), hero->id.getNum(), choice == 2 ? "experience" : "gold");
				}
			}
			catch(const std::exception & e)
			{
				logAi->error("Vanguard: choosing chest reward failed: %s", e.what());
			}
			answer(askID, choice);
		});
		return;
	}

	const bool primaryChoice = selection && components.size() == 2
		&& components[0].type == ComponentType::PRIM_SKILL
		&& components[1].type == ComponentType::PRIM_SKILL;
	if(primaryChoice)
	{
		ObjectInstanceID visitorId;
		{
			std::lock_guard lock(visitedMx);
			visitorId = activeVisitor;
		}
		const PrimarySkill skill0 = components[0].subType.as<PrimarySkill>();
		const PrimarySkill skill1 = components[1].subType.as<PrimarySkill>();
		later("showBlockingDialog", [this, visitorId, askID, skill0, skill1]()
		{
			int choice = 1;
			try
			{
				const CGHeroInstance * hero = visitorId.hasValue() ? cb->getHero(visitorId) : nullptr;
				if(hero && hero->getOwner() == playerID && skill0 != PrimarySkill::NONE && skill1 != PrimarySkill::NONE)
				{
					const int val0 = hero->getPrimSkillLevel(skill0);
					const int val1 = hero->getPrimSkillLevel(skill1);
					const int bias = skill0 == PrimarySkill::ATTACK ? 2 : 0;
					choice = val0 <= val1 + bias ? 1 : 2;
				}
			}
			catch(const std::exception & e)
			{
				logAi->error("Vanguard: choosing primary skill failed: %s", e.what());
			}
			answer(askID, choice);
		});
		return;
	}

	int choice = 0;
	if(selection)
		choice = static_cast<int>(components.size());
	else if(cancel)
		choice = 1;

	answerLater("showBlockingDialog", askID, choice);
}

void VanguardAI::showGarrisonDialog(const CArmedInstance * up, const CGHeroInstance * down, bool removableUnits, QueryID queryID, const MetaString & customTitle)
{
	busy.queryOpened(queryID);
	const ObjectInstanceID upId = up ? up->id : ObjectInstanceID();
	const ObjectInstanceID downId = down ? down->id : ObjectInstanceID();
	later("showGarrisonDialog", [this, upId, downId, removableUnits, queryID]()
	{
		try
		{
			const auto * src = upId.hasValue() ? dynamic_cast<const CArmedInstance *>(cb->getObj(upId)) : nullptr;
			const CGHeroInstance * dst = downId.hasValue() ? cb->getHero(downId) : nullptr;
			if(removableUnits && src && dst && dst->getOwner() == playerID && (src->getOwner() == playerID || dynamic_cast<const CRewardableObject *>(src) != nullptr))
				regroup(*cb, *src, *dst, SlotID(), []() {});
		}
		catch(const std::exception & e)
		{
			logAi->error("Vanguard: garrison dialog failed: %s", e.what());
		}
		answer(queryID, 0);
	});
}

void VanguardAI::showTeleportDialog(const CGHeroInstance * hero, TeleportChannelID channel, TTeleportExitsList exits, bool impassable, QueryID askID)
{
	busy.queryOpened(askID);
	int choice = -1;
	if(!impassable && !exits.empty())
	{
		if(const std::optional<int> planned = handover.claimTeleport(exits))
			choice = *planned;
		else if(exits.size() == 1)
			choice = 0;
	}
	answerLater("showTeleportDialog", askID, choice);
}

void VanguardAI::showWorldViewEx(const std::vector<ObjectPosInfo> & objectPositions, bool showTerrain)
{
	const int day = cb ? cb->getDate(Date::DAY) : 0;
	bool hasHero = false;
	bool hasTown = false;
	bool hasArtifact = false;
	bool hasMine = false;
	for(const ObjectPosInfo & info : objectPositions)
	{
		if(info.id == Obj::HERO)
			hasHero = true;
		else if(info.id == Obj::TOWN)
			hasTown = true;
		else if(info.id == Obj::ARTIFACT)
			hasArtifact = true;
		else if(info.id == Obj::MINE || info.id == Obj::ABANDONED_MINE)
			hasMine = true;
	}
	std::lock_guard lock(worldViewMx);
	std::erase_if(worldViewPings, [&](const WorldViewPing & ping)
	{
		if(day - ping.day > 7)
			return true;
		if(hasHero && ping.id == Obj::HERO)
			return true;
		if(hasTown && ping.id == Obj::TOWN)
			return true;
		if(hasArtifact && ping.id == Obj::ARTIFACT)
			return true;
		if((hasMine || showTerrain) && (ping.id == Obj::MINE || ping.id == Obj::ABANDONED_MINE))
			return true;
		return false;
	});
	for(const ObjectPosInfo & info : objectPositions)
	{
		if(info.id != Obj::HERO && info.id != Obj::TOWN && info.id != Obj::MINE && info.id != Obj::ABANDONED_MINE && info.id != Obj::ARTIFACT)
			continue;
		worldViewPings.push_back(WorldViewPing{day, info.pos, info.id, info.subId, info.owner});
	}
}

void VanguardAI::showMapObjectSelectDialog(QueryID askID, const Component & icon, const MetaString & title, const MetaString & description, const std::vector<ObjectInstanceID> & objects)
{
	busy.queryOpened(askID);
	const std::optional<ObjectInstanceID> chosen = handover.claimPortal(objects);
	const int reply = chosen ? chosen->getNum() : (objects.empty() ? 0 : objects.front().getNum());
	answerLater("showMapObjectSelectDialog", askID, reply);
}

std::optional<BattleAction> VanguardAI::makeSurrenderRetreatDecision(const BattleID & battleID, const BattleStateInfoForRetreat & battleState)
{
	if(!battleState.ourHero || battleState.ourHero->patrol.patrolling)
		return std::nullopt;
	vanguard::BattleSituation situation;
	situation.ourStrength = static_cast<int64_t>(battleState.getOurStrength());
	situation.enemyStrength = static_cast<int64_t>(battleState.getEnemyStrength());
	situation.heroLevel = static_cast<int>(battleState.ourHero->level);
	situation.artifacts = static_cast<int>(battleState.ourHero->artifactsWorn.size());
	situation.hasEnemyHero = battleState.enemyHero != nullptr;
	situation.canRetreat = battleState.canFlee;
	situation.canSurrender = battleState.canSurrender;
	if(situation.canSurrender && cb->getBattle(battleID))
		situation.surrenderCost = cb->getBattle(battleID)->battleGetSurrenderCost();
	situation.gold = cb->getResourceAmount(EGameResID::GOLD);

	const vanguard::RetreatVerdict verdict = vanguard::decideRetreat(situation);
	if(verdict == vanguard::RetreatVerdict::Surrender)
	{
		logAi->info("Vanguard %s surrenders hero %d (%d vs %d) for %d gold", playerID.toString(), battleState.ourHero->id.getNum(), static_cast<int>(situation.ourStrength), static_cast<int>(situation.enemyStrength), static_cast<int>(situation.surrenderCost));
		return BattleAction::makeSurrender(battleState.ourSide);
	}
	if(verdict == vanguard::RetreatVerdict::Retreat)
	{
		logAi->info("Vanguard %s retreats hero %d (%d vs %d)", playerID.toString(), battleState.ourHero->id.getNum(), static_cast<int>(situation.ourStrength), static_cast<int>(situation.enemyStrength));
		return BattleAction::makeRetreat(battleState.ourSide);
	}
	return std::nullopt;
}

void VanguardAI::showRecruitmentDialog(const CGDwelling * dwelling, const CArmedInstance * dst, int level, QueryID queryID)
{
	busy.queryOpened(queryID);
	later("showRecruitmentDialog", [this, dwelling, dst, queryID]()
	{
		try
		{
			for(const vanguard::Recruit & recruit : purchasesAt(*dwelling, cb->getResourceAmount()))
			{
				const CreatureID creature = dwelling->creatures[recruit.level].second.back();
				if(!dst->getSlotFor(creature).validSlot())
					continue;
				cb->recruitCreatures(dwelling, dst, creature, recruit.count, recruit.level);
				logAi->info("Vanguard %s: dwelling %d sells %d of level %d", playerID.toString(), dwelling->id.getNum(), recruit.count, recruit.level);
			}
		}
		catch(const std::exception & e)
		{
			logAi->error("Vanguard: recruiting at a dwelling failed: %s", e.what());
		}
		answer(queryID, 0);
	});
}

void VanguardAI::showTavernWindow(const CGObjectInstance * object, const CGHeroInstance * visitor, QueryID queryID)
{
	busy.queryOpened(queryID);
	answerLater("showTavernWindow", queryID, 0);
}

void VanguardAI::showMarketWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID)
{
	busy.queryOpened(queryID);
	answerLater("showMarketWindow", queryID, 0);
}

void VanguardAI::showUniversityWindow(const IMarket * market, const CGHeroInstance * visitor, QueryID queryID)
{
	busy.queryOpened(queryID);
	answerLater("showUniversityWindow", queryID, 0);
}

void VanguardAI::heroExchangeStarted(ObjectInstanceID hero1, ObjectInstanceID hero2, QueryID queryID)
{
	busy.queryOpened(queryID);
	later("heroExchangeStarted", [this, hero1, hero2, queryID]()
	{
		try
		{
			if(const std::optional<Transfer> transfer = handover.claim(hero1, hero2))
			{
				const CGHeroInstance * from = cb->getHero(transfer->from);
				const CGHeroInstance * to = cb->getHero(transfer->to);
				if(from && to)
				{
					regroup(*cb, *from, *to, transfer->keep, []() {});
					dress(*cb, *to, from);
				}
			}
		}
		catch(const std::exception & e)
		{
			logAi->error("Vanguard: passing troops between two heroes failed: %s", e.what());
		}
		answer(queryID, 0);
	});
}

namespace
{

int64_t fallenIn(const std::map<CreatureID, si32> & casualties)
{
	int64_t total = 0;
	for(const auto & [creature, count] : casualties)
		total += static_cast<int64_t>(creature.toCreature()->getAIValue()) * count;
	return total;
}

}

void VanguardAI::battleStart(const BattleID & battleID, const CCreatureSet * army1, const CCreatureSet * army2, int3 tile, const CGHeroInstance * hero1, const CGHeroInstance * hero2, BattleSide side, bool replayAllowed)
{
	busy.battleOngoing();
	logAi->info("Vanguard %s battle at %d,%d,%d: attacker army %d hero %d, defender army %d, we are side %d",
		playerID.toString(), tile.x, tile.y, tile.z,
		army1->getArmyStrength(), hero1 ? hero1->getTotalStrength() : 0, army2->getArmyStrength(), static_cast<int>(side));
	logBattleHeroes(playerID, hero1, hero2);
	attack.reset();
	fighting = side;
	if(side == BattleSide::ATTACKER && hero1 && !hero2)
		attack = Attack{strengthOf(*hero1), Foes::troops(*army2)};
	CAdventureAI::battleStart(battleID, army1, army2, tile, hero1, hero2, side, replayAllowed);
}

void VanguardAI::battleEnd(const BattleID & battleID, const BattleResult * br, QueryID queryID)
{
	busy.battleEnding();
	logAi->info("Vanguard %s battle over: side %d won", playerID.toString(), static_cast<int>(br->winner));
	const BattleSide facing = fighting == BattleSide::ATTACKER ? BattleSide::DEFENDER : BattleSide::ATTACKER;
	logAi->info("Vanguard %s battle cost: ours %d, theirs %d", playerID.toString(),
		static_cast<int>(fallenIn(br->casualties.at(fighting))), static_cast<int>(fallenIn(br->casualties.at(facing))));
	if(attack && br->winner == BattleSide::DEFENDER)
	{
		const double factor = foes.defeat(attack->ours, attack->theirs);
		logAi->info("Vanguard %s lost an attack it brought %d to: the victors now count %.2f times more",
			playerID.toString(), static_cast<int>(attack->ours), factor);
	}
	attack.reset();
	CAdventureAI::battleEnd(battleID, br, queryID);

	if(queryID != QueryID::NONE && cb->getPlayerState(playerID)->isHuman())
	{
		busy.queryOpened(queryID);
		answerLater("battleEnd", queryID, 0);
	}
}

void VanguardAI::battleEnded()
{
	busy.battleOver();
}

void VanguardAI::playerBlocked(int reason, bool start)
{
	if(start && reason == PlayerBlocked::UPCOMING_BATTLE)
		busy.battleUpcoming();

	if(reason == PlayerBlocked::ONGOING_MOVEMENT)
		busy.moving(start);
}

void VanguardAI::heroVisit(const CGHeroInstance * visitor, const CGObjectInstance * visitedObj, bool start)
{
	busy.visit(start);
	if(start)
		logVisit(playerID, visitor, visitedObj);
	if(visitor && visitor->getOwner() == playerID)
	{
		std::lock_guard lock(visitedMx);
		if(start)
		{
			activeVisitor = visitor->id;
			if(visitedObj)
				visited.insert(visitedObj->id);
		}
		else if(activeVisitor == visitor->id)
			activeVisitor = ObjectInstanceID();
	}
}

void VanguardAI::requestSent(const CPackForServer * pack, int requestID)
{
	if(const auto * reply = dynamic_cast<const QueryReply *>(pack))
		busy.replySent(reply->qid, requestID);
}

void VanguardAI::requestRealized(PackageApplied * pa)
{
	if(busy.haveTurn() && pa->packType == CTypeList::getInstance().getTypeID<EndTurn>(nullptr) && pa->result)
		busy.turnEnded();

	if(pa->packType == CTypeList::getInstance().getTypeID<QueryReply>(nullptr))
		busy.replyConfirmed(pa->requestID, pa->result);
}

void VanguardAI::gameOver(PlayerColor player, const EVictoryLossCheckResult & victoryLossCheckResult)
{
	if(player == playerID)
		busy.stop();
}
