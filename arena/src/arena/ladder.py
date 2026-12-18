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

from arena.config import add_planner_args, planner_cli_args, python_env
from arena.reading import header, line, read_arm


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Play two AIs to the end on every map, each in both seats, and print the win rate.")
    parser.add_argument("--maps", type=Path, nargs="+", required=True, help="the two-player maps to play")
    parser.add_argument("--ai", nargs=2, required=True, help="the AI scored and its opponent")
    parser.add_argument("--out", type=Path, required=True, help="the folder the ladder writes to, one subfolder per game")
    parser.add_argument("--days", type=int, default=400, help="the day a game stops on when nobody has won")
    parser.add_argument("--jobs", type=int, default=2, help="the number of games played at the same time")
    parser.add_argument("--timeout", type=int, default=14400, help="seconds before one game is stopped")
    parser.add_argument("--cpu-shares", type=int, default=0, help="the docker CPU weight of each game")
    parser.add_argument("--saves", type=Path, default=None, help="a ladder folder played with --save-days, whose saved mornings the games play on from")
    parser.add_argument("--save-day", type=int, default=0, help="the saved morning --saves plays on from")
    add_planner_args(
        parser,
        default_planner="bred",
        default_worth="potential",
        default_beyond="likeness",
        include_rolling=False,
    )
    parser.add_argument("--order", choices=["a", "b", "both"], default="both", help="the seat orders played: a, b or both")
    parser.add_argument("--loan-dir", type=Path, default=None, help="measurement-only folder holding <game>.txt milestone plans")
    parser.add_argument("--build", type=Path, default=None, help="the build folder that holds the client and the plugins")
    return parser.parse_args(argv)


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
        sys.executable, "-m", "arena.run",
        "--map", str(game_map),
        "--ai", *seats,
        "--days", str(args.days),
        "--out", str(folder),
        "--timeout", str(args.timeout),
        "--cpu-shares", str(args.cpu_shares),
        *planner_cli_args(args, force_rolling=True),
    ]
    if args.loan_dir:
        loan_file = args.loan_dir.resolve() / f"{name}.txt"
        if loan_file.exists():
            command += ["--loan-plan", str(loan_file)]
    if args.build:
        command += ["--build", str(args.build)]
    with (args.out / f"{name}.log").open("w") as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=False, env=python_env())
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


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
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
