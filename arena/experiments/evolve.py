#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import math
import random
import statistics
import subprocess
import sys
from pathlib import Path

from arena.config import python_env
from arena.ladder import score as read_result
from arena.reading import read_arm

AI = "Vanguard"
RIVAL = "Nullkiller2"
DEFAULTS = {
    "heroes": 3,
    "perTown": 1,
    "heroCap": 8,
    "caution": 0.9,
    "strike": 0.985,
    "experience": 2.0,
    "claimAhead": 14,
    "lowDwellings": 4,
    "flagFloor": 1000.0,
}
INTEGER_FLOORS = {"heroes": 1, "perTown": 0, "heroCap": 1, "claimAhead": 0, "lowDwellings": 0}
UNIT = ("caution", "strike")
UNIT_LOW = 0.001
UNIT_HIGH = 0.999


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Search the chooser's settings vector: play a population around a mean pack against Nullkiller2 and keep the mean of the best half.")
    parser.add_argument("--pack", type=Path, default=None, help="the JSON mean vector the search starts from, by default the Bearing defaults")
    parser.add_argument("--maps", type=Path, nargs="+", required=True, help="the two-player maps every member plays")
    parser.add_argument("--population", type=int, default=8, help="the members of a generation, the mean included")
    parser.add_argument("--generations", type=int, default=1, help="the generations to run")
    parser.add_argument("--days", type=int, default=400, help="the day every game stops on, so a game plays to its end by default")
    parser.add_argument("--jobs", type=int, default=4, help="the games a member plays at the same time")
    parser.add_argument("--sigma", type=float, default=0.2, help="the relative size of a sampling step")
    parser.add_argument("--seed", type=int, default=None, help="the seed of the sampling")
    parser.add_argument("--out", type=Path, required=True, help="the folder the search writes to")
    return parser.parse_args()


def clean(vector: dict[str, float]) -> dict[str, float]:
    result: dict[str, float] = {}
    for key, value in vector.items():
        if key in INTEGER_FLOORS:
            result[key] = max(INTEGER_FLOORS[key], int(round(value)))
        elif key in UNIT:
            result[key] = min(UNIT_HIGH, max(UNIT_LOW, value))
        else:
            result[key] = max(0.0, value)
    return result


def load(path: Path | None) -> dict[str, float]:
    vector = dict(DEFAULTS)
    if path is not None:
        given = json.loads(path.read_text())
        unknown = sorted(set(given) - set(DEFAULTS))
        if unknown:
            raise SystemExit(f"unknown pack keys in {path}: {', '.join(unknown)}")
        vector.update(given)
    return clean(vector)


def sample(mean: dict[str, float], sigma: float, rng: random.Random) -> dict[str, float]:
    vector: dict[str, float] = {}
    for key, value in mean.items():
        step = rng.gauss(0.0, sigma)
        if key in UNIT:
            vector[key] = 1.0 - (1.0 - value) * math.exp(step)
        elif key in INTEGER_FLOORS:
            vector[key] = value + step * max(abs(value), 1.0)
        else:
            vector[key] = value * (1.0 + step)
    return clean(vector)


def centre(vectors: list[dict[str, float]]) -> dict[str, float]:
    return clean({key: sum(vector[key] for vector in vectors) / len(vectors) for key in vectors[0]})


def outcomes(folder: Path) -> list[dict[str, object]]:
    games = []
    for sub in sorted(folder.iterdir()):
        if sub.is_dir() and (sub / "result.json").exists():
            result = read_result(sub, sub.name, [])
            decided = result["ended"] not in ("broken", "day limit", "timeout") and not result["capped"]
            winner = result["winner"] if decided else ""
            games.append({"name": sub.name, "winner": winner, "days": result["day"], "decided": decided})
    return games


def fitness(arm: dict[str, object], games: list[dict[str, object]]) -> tuple[float, float, float]:
    share = arm["share"]
    wins = sum(1 for game in games if game["winner"] == AI)
    days = statistics.median(game["days"] for game in games) if games else 0.0
    return (float(wins), float(days), float(share) if share is not None else 0.0)


def play(args: argparse.Namespace, pack: Path, folder: Path) -> None:
    command = [
        sys.executable, "-m", "arena.ladder",
        "--maps", *(str(path) for path in args.maps),
        "--ai", AI, RIVAL,
        "--planner", "chooser",
        "--days", str(args.days),
        "--pack", str(pack),
        "--jobs", str(args.jobs),
        "--out", str(folder),
    ]
    with (folder.parent / f"{folder.name}.log").open("w") as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=False, env=python_env())


def main() -> int:
    args = parse_args()
    args.out = args.out.resolve()
    args.maps = [path.resolve() for path in args.maps]
    mean = load(args.pack)
    rng = random.Random(args.seed)
    for generation in range(args.generations):
        base = args.out / f"g{generation}"
        base.mkdir(parents=True, exist_ok=True)
        members = [mean] + [sample(mean, args.sigma, rng) for _ in range(max(0, args.population - 1))]
        scored = []
        for index, vector in enumerate(members):
            pack = base / f"member-{index}.json"
            pack.write_text(json.dumps(vector, indent=2) + "\n")
            folder = base / f"m{index}"
            folder.mkdir(exist_ok=True)
            play(args, pack, folder)
            arm = read_arm(folder, args.days, AI)
            games = outcomes(folder)
            score = fitness(arm, games)
            scored.append({
                "member": index,
                "vector": vector,
                "fitness": score[2],
                "tiebreak": score[1],
                "wins": int(score[0]),
                "decided": sum(1 for game in games if game["decided"]),
                "median_days": score[1],
                "played": [{"name": game["name"], "winner": game["winner"], "days": game["days"]} for game in games],
                "games": arm["games"],
                "short": arm["short"],
                "army": arm["army"],
                "rival_army": arm["rival_army"],
                "towns": arm["towns"],
                "rival_towns": arm["rival_towns"],
                "won": arm["won"],
                "lost": arm["lost"],
                "fell": arm["fell"],
            })
            print(f"g{generation} m{index}: wins {score[0]:.0f} days {score[1]:.1f} share {score[2]:.3f} games {arm['games']} {json.dumps(vector)}", flush=True)
        (base / "scores.json").write_text(json.dumps(scored, indent=2) + "\n")
        ranked = sorted(scored, key=lambda member: (member["wins"], member["median_days"], member["fitness"]), reverse=True)
        best = ranked[:max(1, len(ranked) // 2)]
        mean = centre([member["vector"] for member in best])
        text = json.dumps(mean, indent=2) + "\n"
        (args.out / f"pack-g{generation}.json").write_text(text)
        (args.out / "pack.json").write_text(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
