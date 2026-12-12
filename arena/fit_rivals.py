#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import math
import re
import statistics
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from gamelog import BATTLE, DAY, HERO, OVER, games_in, lines_of, vanguard_colours  # noqa: E402

SEES = re.compile(r"Vanguard (\w+) day (\d+): sees rival (\d+) player (\w+) at \d+,\d+,\d+ strength (\d+) seen (\d+) inside (\d) reach (\d+)")
DEFAULTS = {"keep": 7, "inside": 0, "rate": 0, "lead": 0, "pace": 0}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Fit the simulator's model of enemy heroes from finished games.")
    parser.add_argument("runs", type=Path, nargs="+", help="game folders, or folders with one game per subfolder")
    parser.add_argument("--out", type=Path, required=True, help="file for the key=value lines")
    return parser.parse_args()


def percentile(values: list[float], share: float) -> float:
    ordered = sorted(values)
    return ordered[max(math.ceil(share * len(ordered)) - 1, 0)]


def strengths_of(folder: Path, ours: list[str]) -> dict[str, dict[int, int]]:
    found: dict[str, dict[int, int]] = {}
    with (folder / "stats.csv").open(newline="") as handle:
        for row in csv.DictReader(handle, delimiter=";"):
            if row["Player"] not in ours:
                found.setdefault(row["Player"], {})[int(row["Day"])] = int(row["ArmyStrength"])
    return found


def curve_of(strengths: dict[str, dict[int, int]]) -> tuple[float, float] | None:
    points = [(day - 1, math.log(value)) for days in strengths.values() for day, value in days.items() if value > 0]
    if len(points) < 2:
        return None
    mean_x = sum(x for x, _ in points) / len(points)
    mean_y = sum(y for _, y in points) / len(points)
    spread = sum((x - mean_x) ** 2 for x, _ in points)
    if spread == 0:
        return None
    slope = sum((x - mean_x) * (y - mean_y) for x, y in points) / spread
    return slope, mean_y - slope * mean_x


def sightings(lines: list[str], colour: str) -> list[tuple[int, int, str, int, int, int, int]]:
    found = []
    for line in lines:
        match = SEES.search(line)
        if match and match.group(1) == colour:
            day, hero, strength, seen, inside, reach = (int(match.group(i)) for i in (2, 3, 5, 6, 7, 8))
            found.append((day, hero, match.group(4), strength, seen, inside, reach))
    return found


def catches(lines: list[str], colour: str) -> list[tuple[int, int]]:
    found = []
    today = 0
    side = None
    heroes: list[int] = []
    for line in lines:
        if f" {colour} " not in line:
            continue
        match = DAY.search(line)
        if match:
            today = int(match.group(1))
        match = BATTLE.search(line)
        if match:
            side = int(match.group(5))
            heroes = []
            continue
        match = HERO.search(line)
        if match and match.group(2) != colour:
            heroes.append(int(match.group(1)))
            continue
        match = OVER.search(line)
        if match and side is not None:
            if int(match.group(1)) != side:
                found += [(today, hero) for hero in heroes]
            side = None
    return found


def main() -> int:
    args = parse_args()
    slopes: list[float] = []
    intercepts: list[float] = []
    ratios: list[float] = []
    gaps: list[int] = []
    insides: list[int] = []
    reaches: list[int] = []
    for folder in args.runs:
        for game in games_in(folder.resolve()):
            if not (game / "client.out").exists() or not (game / "stats.csv").exists():
                print(f"skipped {game.name}: no client.out or stats.csv", file=sys.stderr)
                continue
            ours = vanguard_colours(game)
            strengths = strengths_of(game, ours)
            fitted_curve = curve_of(strengths)
            if fitted_curve:
                slopes.append(fitted_curve[0])
                intercepts.append(fitted_curve[1])
            log = lines_of(game / "client.out")
            for colour in ours:
                seen_lines = sightings(log, colour)
                reaches += [row[6] for row in seen_lines]
                best: dict[tuple[int, str], int] = {}
                for day, _, player, strength, _, _, _ in seen_lines:
                    best[(day, player)] = max(best.get((day, player), 0), strength)
                for (day, player), strength in best.items():
                    own = strengths.get(player, {}).get(day, 0)
                    if own > 0:
                        ratios.append(strength / own)
                for day, hero in catches(log, colour):
                    before = [row for row in seen_lines if row[1] == hero and row[0] <= day]
                    if before:
                        last = max(before, key=lambda row: (row[4], row[0]))
                        gaps.append(day - last[4])
                        insides.append(last[5])

    fitted: dict[str, float | int] = dict(DEFAULTS)
    samples = {"keep": len(gaps), "inside": len(insides), "rate": len(slopes), "lead": len(ratios), "pace": len(reaches)}
    if gaps:
        fitted["keep"] = max(7, math.ceil(percentile(gaps, 0.9)))
    if insides:
        fitted["inside"] = 1 if sum(insides) / len(insides) >= 0.1 else 0
    if slopes:
        fitted["rate"] = round(statistics.median(slopes), 6)
    if ratios and intercepts:
        fitted["lead"] = round(percentile(ratios, 0.9) * math.exp(statistics.median(intercepts)), 3)
    if reaches:
        fitted["pace"] = int(statistics.median(reaches))

    args.out.write_text("".join(f"{key}={fitted[key]}\n" for key in DEFAULTS))
    for key in DEFAULTS:
        note = f"{samples[key]} samples" if samples[key] else "no samples, default"
        print(f"{key}={fitted[key]}  ({note})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
