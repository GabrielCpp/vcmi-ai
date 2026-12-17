#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import statistics
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from reading import header, line, read_arm

RUN = Path(__file__).resolve().parent / "run.py"
BRED = ["--rolling"]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Play two AIs to the end on every map, each in both seats, and print the win rate.")
    parser.add_argument("--maps", type=Path, nargs="+", required=True, help="the two-player maps to play")
    parser.add_argument("--ai", nargs=2, required=True, help="the AI scored and its opponent")
    parser.add_argument("--out", type=Path, required=True, help="the folder the ladder writes to, one subfolder per game")
    parser.add_argument("--days", type=int, default=400, help="the day a game stops on when nobody has won")
    parser.add_argument("--jobs", type=int, default=2, help="the number of games played at the same time")
    parser.add_argument("--timeout", type=int, default=14400, help="seconds before one game is stopped")
    parser.add_argument("--cpu-shares", type=int, default=0, help="the docker CPU weight of each game")
    parser.add_argument("--starts", action="store_true", help="save each bred or chooser seat's mornings")
    parser.add_argument("--beyond", choices=["bare", "likeness", "truth"], default="likeness", help="what a bred turn takes to lie past the fog, where truth is for measurement only")
    parser.add_argument("--save-days", type=int, nargs="+", default=[], help="the days whose morning every Vanguard seat saves")
    parser.add_argument("--saves", type=Path, default=None, help="a ladder folder played with --save-days, whose saved mornings the games play on from")
    parser.add_argument("--save-day", type=int, default=0, help="the saved morning --saves plays on from")
    parser.add_argument("--planner", choices=["bred", "chooser", "nullkiller"], default="bred", help="the planner every Vanguard seat uses")
    parser.add_argument("--mod", type=Path, action="append", default=[], help="a mod folder every game loads and enables beside the installed mods")
    parser.add_argument("--battle-ai", default=None, help="the battle AI a nullkiller seat fights with, such as BattleAI, StupidAI or MMAI")
    parser.add_argument("--surrender", type=float, default=None, help="the strength ratio below which a nullkiller seat's hero surrenders to an enemy hero")
    parser.add_argument("--tune", default=None, help="Nullkiller2 settings a nullkiller seat overrides, as key=value pairs split by commas")
    parser.add_argument("--profile", default=None, help="the Nullkiller2 settings profile a nullkiller seat plays with")
    parser.add_argument("--worth", choices=["army", "lead", "prospect", "muster", "output", "potential", "tail"], default="potential", help="what a bred seat judges a plan by")
    parser.add_argument("--reveal", type=float, default=None, help="the gold a bred seat's plan earns per unseen tile it brings into sight, by default the plugin's own")
    parser.add_argument("--stretch", type=float, default=None, help="the weight the tail worth gives the might a hero's levels added, by default the plugin's own")
    parser.add_argument("--alone", type=int, default=None, help="the days the output and tail worths let the towns build and buy alone, by default the plugin's own")
    parser.add_argument("--breeder", choices=["neighbourhood", "flow", "sweep"], default=None, help="the breeder a bred seat plans with, the neighbourhood by default")
    parser.add_argument("--alone-dwellings", action="store_true", help="make every bred seat's judge, under --worth potential, sell each held dwelling's weekly stock to the nearest town in the weeks it plays alone")
    parser.add_argument("--buy-all", action="store_true", help="make every bred seat buy every troop its towns can pay for each day, and plan with that")
    parser.add_argument("--itinerary", action="store_true", help="make every bred seat carry each hero's places from its plan's five-day play-out into the next morning")
    parser.add_argument("--objective", action="store_true", help="make every bred seat hold one objective, a free town, a troop delivery or a dwelling, until it is done, lost, too dangerous or beaten")
    parser.add_argument("--home", type=float, default=None, help="the share of its strength the potential worth counts for a troop left in a town, 1 by default")
    parser.add_argument("--general", choices=["strongest", "bred"], default=None, help="who leads a bred plan: the strongest hero, or the hero the breeder names, by default the plugin's own")
    parser.add_argument("--pack", type=Path, default=None, help="a JSON file of chooser settings every game plays with")
    parser.add_argument("--difficulty", type=int, choices=range(5), default=None, help="the game difficulty every game plays at, 0 pawn to 4 emperor")
    parser.add_argument("--rivalry", type=Path, default=None, help="a file of key=value lines that sets how a bred or chooser seat models enemy heroes")
    parser.add_argument("--hazard", type=Path, default=None, help="a file of key=value lines that sets how a chooser seat reads the chance a held place is lost")
    parser.add_argument("--scorer", type=Path, default=None, help="a file of key=value weights that sets how a chooser seat scores a plan")
    parser.add_argument("--order", choices=["a", "b", "both"], default="both", help="the seat orders played: a, b or both")
    parser.add_argument("--turn-ms", type=int, default=0, help="the milliseconds a bred turn may plan for, by default the plugin's own")
    parser.add_argument("--rounds", type=int, default=0, help="the most times a bred turn may look and plan again in one day, by default the plugin's own")
    parser.add_argument("--months", type=int, default=0, help="the simulated months a bred turn may play, by default the plugin's own")
    parser.add_argument("--build", type=Path, default=None, help="the build folder that holds the client and the plugin")
    return parser.parse_args()


def games(args: argparse.Namespace) -> list[tuple[Path, list[str], str]]:
    chosen = []
    for game_map in args.maps:
        for order, seats in (("a", list(args.ai)), ("b", list(reversed(args.ai)))):
            if args.order not in (order, "both"):
                continue
            chosen.append((game_map, seats, f"{game_map.stem}-{order}"))
    return chosen


def finished(folder: Path, days: int) -> bool:
    result = folder / "result.json"
    if not result.exists():
        return False
    record = json.loads(result.read_text())
    return record.get("ended", "broken") != "broken" and record.get("days") == days


def play(args: argparse.Namespace, game: tuple[Path, list[str], str]) -> dict[str, object]:
    game_map, seats, name = game
    folder = args.out / name
    if finished(folder, args.days):
        return score(folder, name, seats)
    if args.saves:
        game_map = args.saves.resolve() / name / f"data/vcmi/Saves/day{args.save_day}.vsgm1"
    command = [
        sys.executable, str(RUN),
        "--map", str(game_map),
        "--ai", *seats,
        "--days", str(args.days),
        "--out", str(folder),
        "--timeout", str(args.timeout),
        "--cpu-shares", str(args.cpu_shares),
        "--planner",
        args.planner,
        "--worth",
        args.worth,
        *BRED,
        "--beyond",
        args.beyond,
    ]
    if args.stretch is not None:
        command += ["--stretch", str(args.stretch)]
    if args.reveal is not None:
        command += ["--reveal", str(args.reveal)]
    if args.alone is not None:
        command += ["--alone", str(args.alone)]
    if args.home is not None:
        command += ["--home", str(args.home)]
    if args.buy_all:
        command += ["--buy-all"]
    if args.alone_dwellings:
        command += ["--alone-dwellings"]
    if args.itinerary:
        command += ["--itinerary"]
    if args.objective:
        command += ["--objective"]
    if args.breeder is not None:
        command += ["--breeder", args.breeder]
    if args.turn_ms:
        command += ["--turn-ms", str(args.turn_ms)]
    if args.rounds:
        command += ["--rounds", str(args.rounds)]
    if args.months:
        command += ["--months", str(args.months)]
    if args.general is not None:
        command += ["--general", args.general]
    if args.profile:
        command += ["--profile", args.profile]
    if args.tune:
        command += ["--tune", args.tune]
    if args.surrender:
        command += ["--surrender", str(args.surrender)]
    if args.battle_ai:
        command += ["--battle-ai", args.battle_ai]
    for mod in args.mod:
        command += ["--mod", str(mod)]
    if args.save_days:
        command += ["--save-days", *map(str, args.save_days)]
    if args.starts:
        command.append("--starts")
    if args.pack:
        command += ["--pack", str(args.pack.resolve())]
    if args.difficulty is not None:
        command += ["--difficulty", str(args.difficulty)]
    if args.rivalry:
        command += ["--rivalry", str(args.rivalry.resolve())]
    if args.hazard:
        command += ["--hazard", str(args.hazard.resolve())]
    if args.scorer:
        command += ["--scorer", str(args.scorer.resolve())]
    if args.build:
        command += ["--build", str(args.build)]
    with (args.out / f"{name}.log").open("w") as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=False)
    return score(folder, name, seats)


def score(folder: Path, name: str, seats: list[str]) -> dict[str, object]:
    result = folder / "result.json"
    if not result.exists():
        return {"game": name, "seats": seats, "ended": "broken", "winner": "", "day": 0, "minutes": 0.0, "capped": False}
    record = json.loads(result.read_text())
    ended = record.get("ended", "broken")
    last = record.get("lastDay", 0)
    return {
        "game": name,
        "seats": seats,
        "ended": ended,
        "winner": record.get("winnerAi", ""),
        "day": last,
        "capped": ended == "day limit" and last >= record.get("days", 0),
        "minutes": record.get("seconds", 0) / 60,
    }


def main() -> int:
    args = parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    scored = args.ai[0]

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        played = list(pool.map(lambda game: play(args, game), games(args)))

    with (args.out / "ladder.csv").open("w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["game", "red", "blue", "ended", "winner", "day", "minutes", "capped"])
        for game in played:
            seats = game["seats"]
            writer.writerow([game["game"], seats[0], seats[1], game["ended"], game["winner"], game["day"], f"{game['minutes']:.1f}", 1 if game["capped"] else 0])
            print(f"{game['game']}: {' vs '.join(seats)} {game['ended']} {game['winner']} day {game['day']} in {game['minutes']:.0f} min")

    decided = [game for game in played if game["ended"] == "won"]
    wins = sum(1 for game in decided if game["winner"] == scored)
    capped = sum(1 for game in played if game["capped"])
    broken = sum(1 for game in played if game["ended"] == "broken")
    losses = len(decided) - wins
    print(f"{scored} won {wins}, lost {losses}, capped {capped} at day {args.days}, broken {broken} of {len(played)}")
    if decided:
        days = [int(game["day"]) for game in decided]
        print(f"a decided game lasts {statistics.median(days):.0f} days at the median, from {min(days)} to {max(days)}")
    minutes = [float(game["minutes"]) for game in played if game["ended"] != "broken"]
    if minutes:
        print(f"a game takes {statistics.median(minutes):.0f} minutes at the median, {sum(minutes):.0f} in all")
    if args.days <= 60:
        print(header())
        print(line(read_arm(args.out, args.days, scored)))
    return 0 if broken == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
