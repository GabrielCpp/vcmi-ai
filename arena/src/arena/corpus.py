"""File a game the operator played into corpora/ and read their kingdom day by day."""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

from arena.config import python_env
from arena.paths import CORPORA, RUNS


def parse() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--saves", type=Path, required=True, help="the game's autosave folder")
    parser.add_argument("--map", type=Path, required=True, help="the map the game was played on")
    parser.add_argument("--seat", type=int, default=0, help="the operator's seat, red being 0")
    parser.add_argument("--cpu-shares", type=int, default=0, help="the docker CPU weight of the game that reads each save")
    return parser.parse_args()


def number_of(save: Path) -> int:
    return int(save.stem)


def day_of(view: Path) -> int:
    return int(view.stem.split("-")[2])


def army(spec: str) -> int:
    return sum(int(part.split(":")[1]) for part in spec.split(",") if ":" in part)


def after(words: list[str], key: str) -> str:
    return words[words.index(key) + 1]


def curve_line(view: Path, day: int) -> str:
    heroes: list[tuple[int, int]] = []
    towns = dwellings = mines = gold = 0
    for line in view.open(errors="replace"):
        words = line.split()
        if not words:
            continue
        if words[0] == "hero":
            heroes.append((int(after(words, "level")), army(after(words, "army"))))
        elif words[0] == "town" and "held" in words and after(words, "held") == "1":
            towns += 1
        elif words[0] == "place" and words[7] == "us":
            dwellings += words[5] == "dwelling"
            mines += words[5] == "mine"
        elif words[0] == "purse":
            gold = int(words[1].split("gold:")[1].split(",")[0])
    heroes.sort(reverse=True)
    levels = "/".join(str(level) for level, _ in heroes)
    armies = "/".join(str(strength) for _, strength in heroes)
    return f"{day}\t{len(heroes)}\t{levels}\t{armies}\t{towns}\t{dwellings}\t{mines}\t{gold}"


def read_day(entry: Path, save: Path, seat: int, cpu_shares: int) -> tuple[int, Path] | None:
    run = RUNS / "corpus" / entry.name / f"save-{number_of(save)}"
    if not any((run / "starts").glob(f"belief-{seat}-*.txt")):
        subprocess.run(
            [sys.executable, "-m", "arena.run", "--map", str(save), "--ai", "Vanguard", "--planner", "chooser",
             "--days", "2", "--starts", "--timeout", "120", "--cpu-shares", str(cpu_shares), "--out", str(run)],
            check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=python_env(),
        )
    views = sorted((run / "starts").glob(f"belief-{seat}-*.txt"), key=day_of)
    if not views:
        return None
    day = day_of(views[0])
    kept = entry / "views" / f"day-{day}.txt"
    shutil.copy(views[0], kept)
    return day, kept


def main() -> int:
    args = parse()
    entry = CORPORA / args.saves.name
    (entry / "saves").mkdir(parents=True, exist_ok=True)
    (entry / "views").mkdir(exist_ok=True)
    shutil.copy(args.map, entry / args.map.name)
    saves = sorted(args.saves.glob("*.vsgm1"), key=number_of)
    for save in saves:
        shutil.copy(save, entry / "saves" / save.name)
    days: dict[int, Path] = {}
    for save in saves:
        read = read_day(entry, entry / "saves" / save.name, args.seat, args.cpu_shares)
        if read is None:
            print(f"save {number_of(save)}: no view", file=sys.stderr)
            continue
        days[read[0]] = read[1]
    lines = ["day\theroes\tlevels\tarmies\ttowns\tdwellings\tmines\tgold"]
    lines += [curve_line(days[day], day) for day in sorted(days)]
    (entry / "curve.tsv").write_text("\n".join(lines) + "\n")
    print(f"{len(days)} days from {len(saves)} saves read into {entry}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
