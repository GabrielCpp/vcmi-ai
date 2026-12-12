#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import random
import subprocess
import sys
from pathlib import Path

from gamelog import vanguard_colours
from reading import number, rows_at

ROOT = Path(__file__).resolve().parent.parent
LADDER = Path(__file__).resolve().parent / "ladder.py"
KEYS = ["worth", "days", "odds", "win", "risky", "mine", "dwelling", "neutralTown", "enemyTown", "rival", "guard", "home", "prize", "explore", "lead", "share", "hazard", "threat", "experience", "bias"]
WIDE = ["lead", "risky", "guard"]
WON = 1.5
INCOME = 0.5
KEEP = 4


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Search the chooser's scorer weights with a (mu, lambda) evolution strategy, scoring each member on games against Nullkiller2.")
    parser.add_argument("--start", type=Path, default=ROOT / "arena" / "scorers" / "today.txt", help="the key=value file the first mean is read from")
    parser.add_argument("--out", type=Path, help="the folder the search writes to")
    parser.add_argument("--population", type=int, default=8, help="the members of each generation, the mean included")
    parser.add_argument("--generations", type=int, default=3, help="the generations to run")
    parser.add_argument("--days", type=int, default=84, help="the day each game stops on and is read on")
    parser.add_argument("--difficulty", type=int, default=0, help="the game difficulty, 0 pawn to 4 emperor")
    parser.add_argument("--jobs", type=int, default=4, help="the games each member plays at the same time")
    parser.add_argument("--timeout", type=int, default=600, help="seconds before one game is stopped")
    parser.add_argument("--maps", type=Path, nargs="+", default=sorted((ROOT / "runs" / "maps" / "duel").glob("ppmap_s2*_72.vmap")), help="the two-player maps every member plays")
    parser.add_argument("--sigma", type=float, default=0.5, help="the standard deviation of a step on most keys")
    parser.add_argument("--wide-sigma", type=float, default=3.0, help="the standard deviation of a step on lead, risky and guard")
    parser.add_argument("--decay", type=float, default=0.85, help="the factor the deviations shrink by each generation")
    parser.add_argument("--seed", type=int, default=None, help="the seed of the steps")
    parser.add_argument("--score-only", type=Path, default=None, help="print the fitness of this ladder folder and stop")
    return parser.parse_args()


def read_vector(path: Path) -> dict[str, float]:
    vector = {key: 0.0 for key in KEYS}
    for line in path.read_text().splitlines():
        if line.strip():
            key, value = line.strip().split("=")
            if key not in vector:
                raise SystemExit(f"unknown scorer key {key} in {path}")
            vector[key] = float(value)
    return vector


def write_vector(path: Path, vector: dict[str, float]) -> None:
    path.write_text("".join(f"{key}={vector[key]:.4g}\n" for key in KEYS))


def game_fitness(folder: Path, days: int) -> float | None:
    result = folder / "result.json"
    if not result.exists() or not (folder / "stats.csv").exists():
        return None
    record = json.loads(result.read_text())
    if record.get("ended", "broken") == "broken":
        return None
    ours = vanguard_colours(folder)
    if not ours:
        return None
    if record["ended"] == "won" and record.get("lastDay", 0) <= days:
        return WON if record.get("winnerAi") == "Vanguard" else 0.0
    colours = {seat["player"]: seat["ai"] for seat in record["seats"]}
    rows, _ = rows_at(folder, colours, days)
    theirs = next((colour for colour in colours if colour != ours[0]), None)
    if ours[0] not in rows or theirs not in rows:
        return None

    def share(column: str) -> float:
        mine = number(rows[ours[0]], column)
        other = number(rows[theirs], column)
        return mine / (mine + other) if mine + other > 0 else 0.5

    return share("ArmyStrength") + INCOME * share("Income")


def score_folder(folder: Path, days: int, expected: int | None = None) -> tuple[float, int, int]:
    scores = []
    broken = 0
    games = sorted(sub for sub in folder.iterdir() if sub.is_dir()) if folder.exists() else []
    for sub in games:
        value = game_fitness(sub, days)
        if value is None:
            broken += 1
        else:
            scores.append(value)
    if expected is not None:
        broken += max(0, expected - len(games))
    return (sum(scores) / len(scores) if scores else 0.0), len(scores), broken


def play_member(args: argparse.Namespace, generation: int, index: int, folder: Path, scorer: Path) -> None:
    command = [
        sys.executable, str(LADDER),
        "--maps", *[str(path) for path in args.maps],
        "--ai", "Vanguard", "Nullkiller2",
        "--planner", "chooser",
        "--difficulty", str(args.difficulty),
        "--days", str(args.days),
        "--jobs", str(args.jobs),
        "--timeout", str(args.timeout),
        "--order", "a" if generation % 2 == 0 else "b",
        "--scorer", str(scorer),
        "--out", str(folder),
    ]
    folder.parent.mkdir(parents=True, exist_ok=True)
    with (folder.parent / f"member-{index}.log").open("w") as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=False)


def step(args: argparse.Namespace, mean: dict[str, float], generation: int, rng: random.Random) -> dict[str, float]:
    shrink = args.decay ** generation
    return {key: mean[key] + rng.gauss(0, (args.wide_sigma if key in WIDE else args.sigma) * shrink) for key in KEYS}


def main() -> int:
    args = parse_args()
    if args.score_only:
        fitness, games, broken = score_folder(args.score_only.resolve(), args.days)
        print(f"{args.score_only}: fitness {fitness:.4f} over {games} games, broken {broken}")
        return 0
    if args.out is None:
        raise SystemExit("--out is required")
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    rng = random.Random(args.seed)
    mean = read_vector(args.start)
    for generation in range(args.generations):
        folder = args.out / f"g{generation}"
        folder.mkdir(exist_ok=True)
        members = [mean] + [step(args, mean, generation, rng) for _ in range(args.population - 1)]
        scored = []
        for index, vector in enumerate(members):
            file = folder / f"member-{index}.txt"
            if file.exists():
                vector = read_vector(file)
            else:
                write_vector(file, vector)
            play_member(args, generation, index, folder / f"member-{index}", file)
            fitness, games, broken = score_folder(folder / f"member-{index}", args.days, len(args.maps))
            scored.append({"member": index, "fitness": fitness, "games": games, "broken": broken, "vector": vector})
            print(f"g{generation} member {index}: fitness {fitness:.4f} over {games} games, broken {broken}", flush=True)
        (folder / "scores.json").write_text(json.dumps(scored, indent=2))
        best = sorted(scored, key=lambda member: member["fitness"], reverse=True)[:KEEP]
        mean = {key: sum(member["vector"][key] for member in best) / len(best) for key in KEYS}
        write_vector(args.out / f"scorer-g{generation}.txt", mean)
        print(f"g{generation}: best {best[0]['fitness']:.4f} member {best[0]['member']}, the old mean scored {scored[0]['fitness']:.4f}, new mean in scorer-g{generation}.txt", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
