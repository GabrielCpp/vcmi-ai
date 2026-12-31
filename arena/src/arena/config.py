from __future__ import annotations

import argparse
import json
import os
from pathlib import Path

PACK_KEYS: dict[str, str] = {
    "heroes": "heroes",
    "perTown": "per_town",
    "heroCap": "hero_cap",
    "caution": "caution",
    "strike": "strike",
    "experience": "experience",
    "claimAhead": "claim_ahead",
    "lowDwellings": "low_dwellings",
    "flagFloor": "flag_floor",
    "horizon": "horizon",
    "margin": "margin",
    "dayFloor": "day_floor",
    "courierShare": "courier_share",
    "collectorShare": "collector_share",
    "couriers": "couriers",
}

WORTH_CHOICES = ("army", "lead", "prospect", "muster", "output", "potential", "tail", "war")
BEYOND_CHOICES = ("bare", "likeness", "truth")
BREEDER_CHOICES = ("neighbourhood", "flow", "sweep")
PLANNER_CHOICES = ("kingdom", "bred", "chooser", "marshal", "wave", "utility", "rhea", "htn", "flow", "mcts", "random", "nullkiller")
PROFILE_CHOICES = ("pawn", "knight", "rook", "queen", "king")


def python_env() -> dict[str, str]:
    src = str(Path(__file__).resolve().parents[1])
    env = dict(os.environ)
    existing = env.get("PYTHONPATH", "")
    env["PYTHONPATH"] = f"{src}{os.pathsep}{existing}" if existing else src
    return env


def read_pack(path: Path | None) -> dict[str, object]:
    if path is None:
        return {}
    pack = json.loads(path.read_text())
    unknown = sorted(set(pack) - set(PACK_KEYS))
    if unknown:
        raise SystemExit(f"unknown pack keys in {path}: {', '.join(unknown)}")
    return pack


def read_pairs(path: Path) -> str:
    pairs = [line.strip() for line in path.read_text().splitlines() if line.strip()]
    return ",".join(pairs)


def add_planner_args(
    parser: argparse.ArgumentParser,
    *,
    default_planner: str = "kingdom",
    default_worth: str = "army",
    default_beyond: str = "bare",
    include_rolling: bool = True,
) -> None:
    parser.add_argument(
        "--planner",
        choices=PLANNER_CHOICES,
        default=default_planner,
        help="the planner every Vanguard seat uses, where nullkiller runs NullkillerBench",
    )
    parser.add_argument("--starts", action="store_true", help="save each bred or chooser seat's mornings")
    parser.add_argument("--save-days", type=int, nargs="+", default=[], help="the days whose morning every Vanguard seat saves")
    parser.add_argument("--mod", type=Path, action="append", default=[], help="a mod folder loaded beside the installed mods")
    parser.add_argument("--battle-ai", default=None, help="the battle AI a nullkiller seat fights with")
    parser.add_argument("--surrender", type=float, default=None, help="the strength ratio below which a nullkiller seat surrenders")
    parser.add_argument("--tune", default=None, help="Nullkiller2 settings overrides as comma-separated key=value pairs")
    parser.add_argument("--profile", choices=PROFILE_CHOICES, default=None, help="the Nullkiller2 difficulty settings profile")
    parser.add_argument("--months", type=int, default=0, help="the simulated months a bred turn may play")
    parser.add_argument("--turn-ms", type=int, default=0, help="the milliseconds a turn may plan for")
    parser.add_argument("--rounds", type=int, default=0, help="the most times a turn may replan in one day")
    parser.add_argument("--beyond", choices=BEYOND_CHOICES, default=default_beyond, help="what a bred turn assumes past the fog")
    parser.add_argument("--worth", choices=WORTH_CHOICES, default=default_worth, help="what a bred turn judges a plan by")
    parser.add_argument("--reveal", type=float, default=None, help="gold a bred plan earns per unseen tile revealed")
    parser.add_argument("--stretch", type=float, default=None, help="weight the tail worth gives hero level might")
    parser.add_argument("--alone", type=int, default=None, help="days the output and tail worths let towns build alone")
    parser.add_argument("--breeder", choices=BREEDER_CHOICES, default=None, help="the breeder a bred seat plans with")
    parser.add_argument("--alone-dwellings", action="store_true", help="sell held dwelling stock while towns play alone")
    parser.add_argument("--buy-all", action="store_true", help="buy all affordable troops before building each day")
    parser.add_argument("--itinerary", action="store_true", help="carry hero destinations into the next morning")
    parser.add_argument("--objective", action="store_true", help="hold one objective across days")
    parser.add_argument("--home", type=float, default=None, help="strength share counted for garrisoned troops under potential worth")
    parser.add_argument("--general", choices=("strongest", "bred"), default=None, help="who leads a bred plan")
    if include_rolling:
        parser.add_argument("--rolling", action="store_true", help="use a two-week rolling horizon instead of stopping on --days")
    parser.add_argument("--pack", type=Path, default=None, help="JSON file of chooser settings")
    parser.add_argument("--difficulty", type=int, choices=range(5), default=None, help="game difficulty, 0 pawn to 4 emperor")
    parser.add_argument("--rivalry", type=Path, default=None, help="key=value file setting enemy hero model")
    parser.add_argument("--hazard", type=Path, default=None, help="key=value file setting chooser holding-loss hazard")
    parser.add_argument("--scorer", type=Path, default=None, help="key=value file setting chooser scorer weights")
    parser.add_argument("--loan-plan", type=Path, default=None, help="measurement-only milestone file lending Vanguard a long-term holding plan")


def planner_cli_args(args: argparse.Namespace, *, force_rolling: bool = False) -> list[str]:
    cli: list[str] = [
        "--planner", args.planner,
        "--worth", args.worth,
        "--beyond", args.beyond,
    ]
    if force_rolling or getattr(args, "rolling", False):
        cli.append("--rolling")
    if args.stretch is not None:
        cli += ["--stretch", str(args.stretch)]
    if args.reveal is not None:
        cli += ["--reveal", str(args.reveal)]
    if args.alone is not None:
        cli += ["--alone", str(args.alone)]
    if args.home is not None:
        cli += ["--home", str(args.home)]
    if args.buy_all:
        cli.append("--buy-all")
    if args.alone_dwellings:
        cli.append("--alone-dwellings")
    if args.itinerary:
        cli.append("--itinerary")
    if args.objective:
        cli.append("--objective")
    if args.breeder is not None:
        cli += ["--breeder", args.breeder]
    if args.turn_ms:
        cli += ["--turn-ms", str(args.turn_ms)]
    if args.rounds:
        cli += ["--rounds", str(args.rounds)]
    if args.months:
        cli += ["--months", str(args.months)]
    if args.general is not None:
        cli += ["--general", args.general]
    if args.profile:
        cli += ["--profile", args.profile]
    if args.tune:
        cli += ["--tune", args.tune]
    if args.surrender is not None:
        cli += ["--surrender", str(args.surrender)]
    if args.battle_ai:
        cli += ["--battle-ai", args.battle_ai]
    for mod in args.mod:
        cli += ["--mod", str(mod)]
    if args.save_days:
        cli += ["--save-days", *map(str, args.save_days)]
    if args.starts:
        cli.append("--starts")
    if args.pack:
        cli += ["--pack", str(args.pack.resolve())]
    if args.difficulty is not None:
        cli += ["--difficulty", str(args.difficulty)]
    if args.rivalry:
        cli += ["--rivalry", str(args.rivalry.resolve())]
    if args.hazard:
        cli += ["--hazard", str(args.hazard.resolve())]
    if args.scorer:
        cli += ["--scorer", str(args.scorer.resolve())]
    if getattr(args, "loan_plan", None):
        cli += ["--loan-plan", str(args.loan_plan.resolve())]
    return cli


def vanguard_config_entries(args: argparse.Namespace) -> dict[str, str]:
    entries: dict[str, str] = {"planner": args.planner}
    if args.starts:
        entries["start_dir"] = "/arena/starts"
    if args.save_days:
        entries["save_days"] = ",".join(map(str, args.save_days))
    for key, value in read_pack(args.pack).items():
        entries[PACK_KEYS[key]] = str(value)
    if args.rivalry:
        entries["rivalry"] = read_pairs(args.rivalry)
    if args.hazard:
        entries["hazard"] = read_pairs(args.hazard)
    if args.scorer:
        entries["scorer"] = read_pairs(args.scorer)
    if getattr(args, "loan_plan", None):
        entries["loan_plan"] = "/arena/loan.txt"
    if args.profile:
        entries["profile"] = args.profile
    if args.tune:
        entries["tune"] = args.tune
    if args.surrender is not None:
        entries["surrender"] = str(args.surrender)
    if args.battle_ai:
        entries["battle_ai"] = args.battle_ai
    if args.months:
        entries["months"] = str(args.months)
    if args.turn_ms:
        entries["turn_ms"] = str(args.turn_ms)
    if args.rounds:
        entries["rounds"] = str(args.rounds)
    if args.planner == "bred":
        entries["beyond"] = args.beyond
        entries["worth"] = args.worth
        if args.stretch is not None:
            entries["stretch"] = str(args.stretch)
        if args.reveal is not None:
            entries["reveal"] = str(args.reveal)
        if args.alone is not None:
            entries["alone"] = str(args.alone)
        if args.home is not None:
            entries["home"] = str(args.home)
        if args.buy_all:
            entries["buy_all"] = "1"
        if args.alone_dwellings:
            entries["alone_dwellings"] = "1"
        if args.itinerary:
            entries["itinerary"] = "1"
        if args.objective:
            entries["objective"] = "1"
        if args.breeder is not None:
            entries["breeder"] = args.breeder
        if args.general is not None:
            entries["general"] = args.general
        if not getattr(args, "rolling", False):
            entries["judged_day"] = str(args.days)
    return entries


def write_vanguard_config(path: Path, entries: dict[str, str]) -> None:
    lines = [f"{key}={value}" for key, value in entries.items()]
    path.write_text("\n".join(lines) + "\n")


def effective_ai_seats(ais: list[str], planner: str) -> list[str]:
    if planner != "nullkiller":
        return list(ais)
    return ["NullkillerBench" if name == "Vanguard" else name for name in ais]
