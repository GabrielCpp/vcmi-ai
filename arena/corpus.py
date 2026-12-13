"""File a game the operator played into corpora/ and read their kingdom day by day."""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
CORPORA = REPO / "corpora"


def parse() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--saves", type=Path, required=True, help="the game's autosave folder")
    parser.add_argument("--map", type=Path, required=True, help="the map the game was played on")
    parser.add_argument("--seat", type=int, default=0, help="the operator's seat, red being 0")
    return parser.parse_args()


def day_of(save: Path) -> int:
    return int(save.stem)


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


def read_day(entry: Path, save: Path, seat: int) -> Path | None:
    day = day_of(save)
    run = REPO / "runs/corpus" / entry.name / f"day-{day}"
    subprocess.run(
        [sys.executable, str(REPO / "arena/run.py"), "--map", str(save), "--ai", "Vanguard", "--planner", "chooser",
         "--days", str(day + 1), "--starts", "--timeout", "120", "--out", str(run)],
        check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    views = sorted((run / "starts").glob(f"belief-{seat}-*.txt"), key=lambda path: int(path.stem.split("-")[2]))
    if not views:
        return None
    kept = entry / "views" / f"day-{day}.txt"
    shutil.copy(views[0], kept)
    return kept


def main() -> int:
    args = parse()
    entry = CORPORA / args.saves.name
    (entry / "saves").mkdir(parents=True, exist_ok=True)
    (entry / "views").mkdir(exist_ok=True)
    shutil.copy(args.map, entry / args.map.name)
    saves = sorted(args.saves.glob("*.vsgm1"), key=day_of)
    for save in saves:
        shutil.copy(save, entry / "saves" / save.name)
    lines = ["day\theroes\tlevels\tarmies\ttowns\tdwellings\tmines\tgold"]
    for save in saves:
        view = read_day(entry, entry / "saves" / save.name, args.seat)
        if view is None:
            print(f"day {day_of(save)}: no view", file=sys.stderr)
            continue
        lines.append(curve_line(view, day_of(save)))
    (entry / "curve.tsv").write_text("\n".join(lines) + "\n")
    print(f"{len(lines) - 1} of {len(saves)} days read into {entry}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
