#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import re
import statistics
import subprocess
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

KINDS = ("dwelling", "mine", "town")
BUCKETS = ("held", "ordered", "never", "out of reach", "scored below")
ANSI = re.compile(r"\x1b\[[0-9;]*m")
ORDER = re.compile(r"Vanguard (\w+) day (\d+): hero \d+ \w+ (\d+) at ")
PLACE = re.compile(r"^place (\d+) (\d+) (\d+) \d+ (\w+) owner (\w+) seen (\d)")
TOWN = re.compile(r"^town (\d+) (\d+) (\d+) ")
REACH = re.compile(r"^reach (\d+) (\w+) \w+ reached (\d) days ([\d.]+) chance ([\d.]+)")
COLOURS = ("red", "blue", "tan", "green", "orange", "purple", "teal", "pink")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Sort the dwellings, mines and towns on a Vanguard seat's half of the map into held, ordered, never seen, out of reach and scored below.")
    parser.add_argument("folders", type=Path, nargs="+", help="ladder folders or game folders")
    parser.add_argument("--days", type=float, default=7.0, help="the most days a holding may lie from the strongest hero to count as in reach")
    parser.add_argument("--sim", type=Path, default=Path(__file__).resolve().parent.parent / "build-core-release" / "vanguard_sim", help="the simulator that prints the reach")
    parser.add_argument("--settle", type=int, default=7, help="the last days of a game whose orders do not count, because a hero has no time left to take the place")
    parser.add_argument("--every", type=int, default=1, help="read every Nth morning")
    return parser.parse_args()


def game_folders(folders: list[Path]) -> list[Path]:
    found: list[Path] = []
    for folder in folders:
        if (folder / "result.json").exists():
            found.append(folder)
        else:
            found.extend(sorted(path.parent for path in folder.glob("*/result.json")))
    return found


@dataclass
class Holding:
    id: int
    kind: str
    x: int
    y: int
    owner: str


def read_places(path: Path) -> tuple[list[Holding], list[tuple[int, int, int]]]:
    places: list[Holding] = []
    towns: list[tuple[int, int, int]] = []
    for line in path.read_text(errors="replace").splitlines():
        found = PLACE.match(line)
        if found and found.group(4) in KINDS:
            places.append(Holding(int(found.group(1)), found.group(4), int(found.group(2)), int(found.group(3)), found.group(5)))
            continue
        found = TOWN.match(line)
        if found:
            towns.append((int(found.group(1)), int(found.group(2)), int(found.group(3))))
    return places, towns


def beliefs_of(folder: Path, seat: int) -> list[tuple[int, Path]]:
    found = []
    for path in (folder / "starts").glob(f"belief-{seat}-*.txt"):
        found.append((int(path.stem.rsplit("-", 1)[1]), path))
    return sorted(found)


def orders_of(folder: Path, colour: str, until: int) -> set[int]:
    log = folder / "client.out"
    ordered: set[int] = set()
    if not log.exists():
        return ordered
    for line in ANSI.sub("", log.read_text(errors="replace")).splitlines():
        found = ORDER.search(line)
        if found and found.group(1) == colour and int(found.group(2)) <= until:
            ordered.add(int(found.group(3)))
    return ordered


def reach_of(sim: Path, belief: Path) -> dict[int, tuple[bool, float, float]]:
    done = subprocess.run([str(sim), "reach", str(belief)], capture_output=True, text=True, check=False)
    reach = {}
    for line in done.stdout.splitlines():
        found = REACH.match(line)
        if found:
            reach[int(found.group(1))] = (found.group(3) == "1", float(found.group(4)), float(found.group(5)))
    return reach


def read_game(args: argparse.Namespace, folder: Path) -> dict[str, Counter[str]] | None:
    result = json.loads((folder / "result.json").read_text())
    seat = next((int(row["seat"]) for row in result["seats"] if row["ai"] == "Vanguard"), None)
    if seat is None:
        return None
    colour = COLOURS[seat]
    start = folder / "starts" / f"start-{seat}.txt"
    beliefs = beliefs_of(folder, seat)
    if not start.exists() or not beliefs:
        return None
    truth, ours = read_places(start)
    rivals = [(place.x, place.y) for place in truth if place.kind == "town" and place.owner == "other"]
    home = {town_id for town_id, _, _ in ours}
    mine = [place for place in truth if place.id not in home and place.owner == "none" and place.kind in KINDS and closer(place, ours, rivals)]
    last_places, last_towns = read_places(beliefs[-1][1])
    held = {place.id for place in last_places if place.owner == "us"} | {town_id for town_id, _, _ in last_towns} - home
    seen_on: dict[int, int] = {}
    for day, path in beliefs:
        for place in read_places(path)[0]:
            seen_on.setdefault(place.id, day)
    ordered = orders_of(folder, colour, beliefs[-1][0] - args.settle)
    reaches = {day: reach_of(args.sim, path) for index, (day, path) in enumerate(beliefs) if index % args.every == 0}
    counts: dict[str, Counter[str]] = {kind: Counter() for kind in KINDS}
    for place in mine:
        if place.id in held:
            bucket = "held"
        elif place.id in ordered:
            bucket = "ordered"
        elif place.id not in seen_on:
            bucket = "never"
        elif any(day >= seen_on[place.id] and place.id in reach and reach[place.id][0] and reach[place.id][1] <= args.days and reach[place.id][2] >= 0.9 for day, reach in reaches.items()):
            bucket = "scored below"
        else:
            bucket = "out of reach"
        counts[place.kind][bucket] += 1
    return counts


def closer(place: Holding, ours: list[tuple[int, int, int]], rivals: list[tuple[int, int]]) -> bool:
    near = min((abs(place.x - x) + abs(place.y - y) for _, x, y in ours), default=0)
    far = min((abs(place.x - x) + abs(place.y - y) for x, y in rivals), default=near + 1)
    return near <= far


def main() -> int:
    args = parse_args()
    games = game_folders(args.folders)
    rows: list[tuple[str, dict[str, Counter[str]]]] = []
    for folder in games:
        counts = read_game(args, folder)
        if counts is None:
            print(f"skipped {folder}", file=sys.stderr)
            continue
        rows.append((folder.name, counts))
        for kind in KINDS:
            held = counts[kind]
            print(f"{folder.name} {kind}: " + ", ".join(f"{bucket} {held[bucket]}" for bucket in BUCKETS) + f", total {sum(held.values())}")
    for kind in KINDS:
        totals = {bucket: sum(counts[kind][bucket] for _, counts in rows) for bucket in BUCKETS}
        medians = {bucket: statistics.median([counts[kind][bucket] for _, counts in rows]) if rows else 0 for bucket in BUCKETS}
        print(f"total {kind}: " + ", ".join(f"{bucket} {totals[bucket]}" for bucket in BUCKETS) + f", all {sum(totals.values())}")
        print(f"median {kind}: " + ", ".join(f"{bucket} {medians[bucket]}" for bucket in BUCKETS))
    return 0


if __name__ == "__main__":
    sys.exit(main())
