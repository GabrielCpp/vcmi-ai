#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ANSI = re.compile(r"\x1b\[[0-9;]*m")
AHEAD = re.compile(r"Vanguard (\w+) day (\d+): ahead (\d+) day (\d+) army (\d+)")
HOLDS = re.compile(r"Vanguard (\w+) day (\d+): holds army (\d+)")
DAY = re.compile(r"day (\d+):")
BATTLE = re.compile(r"battle at (\d+,\d+,\d+): attacker army (\d+) hero (\d+), defender army (\d+), we are side (\d)")
HERO = re.compile(r"battle hero \d+ of (\w+):")
OVER = re.compile(r"battle over: side (\d) won")
CAUSES = ("catch", "neutral", "other")
RANK = {cause: index for index, cause in enumerate(CAUSES)}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Split the miss of each bred forecast by what happened in its window: a catch, a neutral fight or nothing.")
    parser.add_argument("runs", type=Path, nargs="+", help="game folders, or folders with one game per subfolder")
    parser.add_argument("--replay", metavar="LABEL", help="read the ahead and holds lines from misses-LABEL.txt in each game")
    return parser.parse_args()


def lines_of(path: Path) -> list[str]:
    return [ANSI.sub("", line) for line in path.read_text(errors="replace").splitlines()]


def vanguard_colours(folder: Path) -> list[str]:
    seats = json.loads((folder / "result.json").read_text()).get("seats", [])
    return [seat["player"] for seat in seats if seat["ai"] == "Vanguard"]


def battles_by_day(lines: list[str], colour: str) -> dict[int, set[str]]:
    kinds: dict[int, set[str]] = {}
    today = 0
    side = None
    caught = False
    for line in lines:
        if f" {colour} " not in line:
            continue
        found = DAY.search(line)
        if found:
            today = int(found.group(1))
        found = BATTLE.search(line)
        if found:
            side = int(found.group(5))
            caught = False
            continue
        found = HERO.search(line)
        if found and found.group(1) != colour:
            caught = True
            continue
        found = OVER.search(line)
        if found and side is not None:
            lost = int(found.group(1)) != side
            kinds.setdefault(today, set()).add("catch" if caught and lost else "neutral")
            side = None
    return kinds


def forecasts(lines: list[str], colour: str) -> tuple[list[tuple[int, int, int]], dict[int, int]]:
    ahead = []
    holds: dict[int, int] = {}
    for line in lines:
        found = AHEAD.search(line)
        if found and found.group(1) == colour:
            ahead.append((int(found.group(2)), int(found.group(3)), int(found.group(5))))
            continue
        found = HOLDS.search(line)
        if found and found.group(1) == colour:
            holds[int(found.group(2))] = int(found.group(3))
    return ahead, holds


def misses_of(folder: Path, colour: str, label: str | None) -> list[tuple[int, int, str]]:
    log = lines_of(folder / "client.out")
    source = lines_of(folder / f"misses-{label}.txt") if label else log
    ahead, holds = forecasts(source, colour)
    kinds = battles_by_day(log, colour)
    found = []
    for day, horizon, army in ahead:
        if day + horizon not in holds:
            continue
        events = set().union(*(kinds.get(d, set()) for d in range(day, day + horizon)))
        cause = min(events, key=RANK.__getitem__) if events else "other"
        found.append((horizon, army - holds[day + horizon], cause))
    return found


def games_in(folder: Path) -> list[Path]:
    if (folder / "result.json").exists():
        return [folder]
    return [sub for sub in sorted(folder.iterdir()) if sub.is_dir() and (sub / "result.json").exists()]


def tables(misses: list[tuple[int, int, str]]) -> list[str]:
    out = []
    for horizon in sorted({miss[0] for miss in misses}):
        mine = [miss for miss in misses if miss[0] == horizon]
        total = sum(abs(miss[1]) for miss in mine)
        out.append(f"horizon {horizon} days, {len(mine)} forecasts")
        out.append(f"{'cause':<8} {'count':>6} {'sum|miss|':>10} {'share':>6} {'mean miss':>10}")
        for cause in CAUSES:
            rows = [miss[1] for miss in mine if miss[2] == cause]
            spent = sum(abs(value) for value in rows)
            share = f"{spent / total:.2f}" if total else "-"
            mean = f"{sum(rows) / len(rows):.0f}" if rows else "-"
            out.append(f"{cause:<8} {len(rows):>6} {spent:>10} {share:>6} {mean:>10}")
        out.append("")
    return out


def main() -> int:
    args = parse_args()
    misses: list[tuple[int, int, str]] = []
    for folder in args.runs:
        for game in games_in(folder.resolve()):
            found = []
            for colour in vanguard_colours(game):
                if not (game / "client.out").exists() or (args.replay and not (game / f"misses-{args.replay}.txt").exists()):
                    continue
                found += misses_of(game, colour, args.replay)
            if not found:
                print(f"skipped {game.name}: no ahead lines", file=sys.stderr)
            misses += found
    print("\n".join(tables(misses)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
