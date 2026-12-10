#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import re
import statistics
import sys
from pathlib import Path

DAY = re.compile(r"day (\d+):")
BATTLE = re.compile(r"battle at (\d+,\d+,\d+): attacker army (\d+) hero (\d+), defender army (\d+), we are side (\d)")
OVER = re.compile(r"battle over: side (\d) won")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Print the medians of each arm of games at one day: army share, towns, hero fights and deaths as defender.")
    parser.add_argument("arms", type=Path, nargs="+", help="ladder output folders, one subfolder per game")
    parser.add_argument("--day", type=int, default=28, help="the day each game is read on")
    parser.add_argument("--ai", default="Vanguard", help="the AI the medians describe")
    return parser.parse_args()


def number(row: dict[str, str], column: str) -> int:
    return int(float(row[column]))


def rows_at(folder: Path, colours: dict[str, str], day: int) -> tuple[dict[str, dict[str, str]], bool]:
    last: dict[str, dict[str, str]] = {}
    with (folder / "stats.csv").open(newline="") as handle:
        for row in csv.DictReader(handle, delimiter=";"):
            colour = row["Player"]
            if colour in colours and int(row["Day"]) <= day:
                last[colour] = row
    reached = bool(last) and all(int(row["Day"]) >= day for row in last.values())
    return last, not reached


def defeats(folder: Path, colour: str, day: int) -> int:
    log = folder / "client.out"
    if not log.exists():
        return 0
    today = 0
    side = None
    fell = 0
    for line in log.read_text(errors="replace").splitlines():
        if f" {colour} " not in line:
            continue
        found = DAY.search(line)
        if found:
            today = int(found.group(1))
        if today > day:
            break
        found = BATTLE.search(line)
        if found:
            side = int(found.group(5))
            continue
        found = OVER.search(line)
        if found and side is not None:
            if side == 1 and found.group(1) == "0":
                fell += 1
            side = None
    return fell


def read_game(folder: Path, day: int, ai: str) -> dict[str, object] | None:
    result = folder / "result.json"
    if not result.exists() or not (folder / "stats.csv").exists():
        return None
    seats = json.loads(result.read_text()).get("seats", [])
    colours = {seat["player"]: seat["ai"] for seat in seats}
    ours = next((colour for colour, name in colours.items() if name == ai), None)
    if ours is None:
        return None
    rows, short = rows_at(folder, colours, day)
    theirs = next((colour for colour in colours if colour != ours), None)
    if ours not in rows or theirs not in rows:
        return None
    mine = rows[ours]
    other = rows[theirs]
    fought = number(mine, "NumBattlesPlayer")
    won = number(mine, "NumWinBattlesPlayer")
    other_army = number(other, "ArmyStrength")
    return {
        "game": folder.name,
        "short": short,
        "share": number(mine, "ArmyStrength") / other_army if other_army > 0 else None,
        "army": number(mine, "ArmyStrength"),
        "rival_army": other_army,
        "towns": number(mine, "NumberTowns"),
        "rival_towns": number(other, "NumberTowns"),
        "won": won,
        "lost": fought - won,
        "fell": defeats(folder, ours, day),
    }


def read_arm(folder: Path, day: int, ai: str) -> dict[str, object]:
    played = []
    for sub in sorted(folder.iterdir()):
        if sub.is_dir():
            game = read_game(sub, day, ai)
            if game:
                played.append(game)

    def median(key: str) -> float | None:
        values = [game[key] for game in played if game[key] is not None]
        return statistics.median(values) if values else None

    return {
        "arm": folder.name,
        "day": day,
        "games": len(played),
        "short": sum(1 for game in played if game["short"]),
        "share": median("share"),
        "army": median("army"),
        "rival_army": median("rival_army"),
        "towns": median("towns"),
        "rival_towns": median("rival_towns"),
        "won": median("won"),
        "lost": median("lost"),
        "fell": median("fell"),
        "played": played,
    }


def cell(value: object, spec: str = "g") -> str:
    return "-" if value is None else format(value, spec)


def header() -> str:
    return f"{'arm':<20} {'games':>5} {'short':>5} {'share':>6} {'army(k ours/theirs)':>19} {'towns(ours/theirs)':>18} {'won':>5} {'lost':>5} {'fell':>5}"


def line(arm: dict[str, object]) -> str:
    army = f"{cell(arm['army'] and arm['army'] / 1000, '.0f')}/{cell(arm['rival_army'] and arm['rival_army'] / 1000, '.0f')}"
    towns = f"{cell(arm['towns'])}/{cell(arm['rival_towns'])}"
    return f"{arm['arm']:<20} {arm['games']:>5} {arm['short']:>5} {cell(arm['share'], '.2f'):>6} {army:>19} {towns:>18} {cell(arm['won']):>5} {cell(arm['lost']):>5} {cell(arm['fell']):>5}"


def main() -> int:
    args = parse_args()
    print(f"medians on day {args.day} for {args.ai}")
    print(header())
    for folder in args.arms:
        print(line(read_arm(folder.resolve(), args.day, args.ai)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
