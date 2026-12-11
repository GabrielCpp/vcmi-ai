#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import statistics
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

RUN = Path(__file__).resolve().parent / "run.py"
COLOURS = ("red", "blue", "tan", "green", "orange", "purple", "teal", "pink")
MEASURES = (
    ("ArmyStrength", "army"),
    ("Income", "income"),
    ("goldSpentResourcesForArmy", "troop gold"),
    ("goldSpentResourcesForBuildings", "building gold"),
    ("gold", "gold left"),
    ("NumberHeroes", "heroes"),
    ("NumberTowns", "towns"),
    ("NumWinBattlesNeutral", "guards beaten"),
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Play a series of AI-only games, each AI in each seat in turn, and score the AIs.")
    parser.add_argument("--map", type=Path, required=True, help="the .vmap or .h3m file to play")
    parser.add_argument("--ai", nargs="+", required=True, help="one adventure AI per seat, in player order for the first match")
    parser.add_argument("--days", type=int, default=28, help="the day each game stops on")
    parser.add_argument("--out", type=Path, required=True, help="the folder the series writes to, one subfolder per match")
    parser.add_argument("--planner", choices=["kingdom", "bred", "chooser"], default="kingdom", help="the planner every Vanguard seat uses")
    parser.add_argument("--months", type=int, default=0, help="the simulated months a bred turn may play, by default the plugin's own")
    parser.add_argument("--beyond", choices=["bare", "likeness", "truth"], default="bare", help="what a bred turn takes to lie past the fog")
    parser.add_argument("--worth", choices=["army", "lead"], default="army", help="what a bred turn judges a plan by: the sum of the hero armies, or the strongest hero")
    parser.add_argument("--rolling", action="store_true", help="let a bred turn look two weeks past today and not end on the last day")
    parser.add_argument("--build", type=Path, default=None, help="the build folder that holds the client and the plugin, by default the arena's own")
    parser.add_argument("--matches", type=int, default=0, help="the number of matches, by default one per seat")
    parser.add_argument("--jobs", type=int, default=2, help="the number of matches played at the same time")
    parser.add_argument("--timeout", type=int, default=900, help="seconds before one game is stopped")
    parser.add_argument("--report-days", type=int, nargs="+", default=[], help="the days to report, by default the middle and the last")
    return parser.parse_args()


def seating(ais: list[str], match: int) -> list[str]:
    shift = match % len(ais)
    return ais[-shift:] + ais[:-shift] if shift else list(ais)


def play(args: argparse.Namespace, match: int) -> tuple[int, list[str], int]:
    seats = seating(args.ai, match)
    command = [
        sys.executable, str(RUN),
        "--map", str(args.map),
        "--ai", *seats,
        "--days", str(args.days),
        "--out", str(args.out / f"m{match}"),
        "--timeout", str(args.timeout),
        "--planner", args.planner,
        "--months", str(args.months),
        "--beyond", args.beyond,
        "--worth", args.worth,
    ]
    if args.rolling:
        command.append("--rolling")
    if args.build:
        command += ["--build", str(args.build)]
    done = subprocess.run(command, capture_output=True, text=True, check=False)
    return match, seats, done.returncode


def read(stats: Path, seats: list[str], days: list[int]) -> list[dict[str, object]]:
    with stats.open(newline="") as handle:
        rows = list(csv.DictReader(handle, delimiter=";"))
    samples = []
    for row in rows:
        day = int(row["Day"])
        colour = row.get("Player", "").lower()
        if day not in days or colour not in COLOURS:
            continue
        seat = COLOURS.index(colour)
        if seat >= len(seats):
            continue
        sample: dict[str, object] = {"ai": seats[seat], "day": day}
        for column, label in MEASURES:
            sample[label] = float(row[column]) if row.get(column) else 0.0
        samples.append(sample)
    return samples


def summarise(samples: list[dict[str, object]], days: list[int]) -> list[list[str]]:
    table = [["day", "ai", "games", *(label for _, label in MEASURES), "army low", "army high"]]
    for day in days:
        for ai in sorted({str(s["ai"]) for s in samples}):
            chosen = [s for s in samples if s["ai"] == ai and s["day"] == day]
            if not chosen:
                continue
            line = [str(day), ai, str(len(chosen))]
            for _, label in MEASURES:
                line.append(f"{statistics.median(float(s[label]) for s in chosen):.0f}")
            armies = [float(s["army"]) for s in chosen]
            line += [f"{min(armies):.0f}", f"{max(armies):.0f}"]
            table.append(line)
    return table


def show(table: list[list[str]]) -> None:
    widths = [max(len(line[i]) for line in table) for i in range(len(table[0]))]
    for line in table:
        print("  ".join(cell.ljust(width) for cell, width in zip(line, widths)))


def main() -> int:
    args = parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    matches = args.matches or len(args.ai)
    days = args.report_days or sorted({args.days // 2, args.days})

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        played = list(pool.map(lambda match: play(args, match), range(matches)))

    samples: list[dict[str, object]] = []
    failed = 0
    for match, seats, code in played:
        stats = args.out / f"m{match}" / "stats.csv"
        if code != 0 or not stats.exists():
            failed += 1
            print(f"match {match} failed with exit {code}, seats {' '.join(seats)}")
            continue
        samples += read(stats, seats, days)

    table = summarise(samples, days)
    show(table)
    with (args.out / "series.csv").open("w", newline="") as handle:
        csv.writer(handle).writerows(table)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
