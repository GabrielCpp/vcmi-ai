#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
IMAGE = "vcmi-ai-build"
GAME_HOME = Path(os.environ.get("VANGUARD_GAME_HOME") or Path.home() / ".var/app/eu.vcmi.VCMI")
GAME_FOLDERS = ("Data", "Mods", "Mp3")
CONFIG_FILES = ("settings.json", "modSettings.json")
COLOURS = ("red", "blue", "tan", "green", "orange", "purple", "teal", "pink")
COLUMNS = (
    ("NumberHeroes", "heroes"),
    ("NumberTowns", "towns"),
    ("ArmyStrength", "army"),
    ("Income", "income"),
    ("MapExploredRatio", "explored"),
    ("MovementPointsUsed", "walked"),
    ("NumWinBattlesNeutral", "guards beaten"),
    ("Status", "status"),
)
LOSER = "1"
DEPS = REPO / "deps"
PACK_KEYS = {
    "heroes": "VANGUARD_HEROES",
    "perTown": "VANGUARD_PER_TOWN",
    "heroCap": "VANGUARD_HERO_CAP",
    "caution": "VANGUARD_CAUTION",
    "strike": "VANGUARD_STRIKE",
    "experience": "VANGUARD_EXPERIENCE",
    "claimAhead": "VANGUARD_CLAIM_AHEAD",
    "lowDwellings": "VANGUARD_LOW_DWELLINGS",
    "flagFloor": "VANGUARD_FLAG_FLOOR",
    "horizon": "VANGUARD_HORIZON",
    "margin": "VANGUARD_MARGIN",
    "dayFloor": "VANGUARD_DAY_FLOOR",
    "courierShare": "VANGUARD_COURIER_SHARE",
    "collectorShare": "VANGUARD_COLLECTOR_SHARE",
    "couriers": "VANGUARD_COURIERS",
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Play one AI-only VCMI game without a window and score it.")
    parser.add_argument("--map", type=Path, required=True, help="the .vmap or .h3m file to play, or a .vsgm1 save to play on from")
    parser.add_argument("--ai", nargs="+", required=True, help="one adventure AI per seat, in player order")
    parser.add_argument("--days", type=int, default=28, help="the day the game stops on")
    parser.add_argument("--out", type=Path, required=True, help="the folder this run writes to")
    parser.add_argument("--game-data", type=Path, default=GAME_HOME / "data/vcmi", help="the folder with Data, Mods and Mp3")
    parser.add_argument("--game-config", type=Path, default=GAME_HOME / "config/vcmi", help="the folder with settings.json")
    parser.add_argument("--source", type=Path, default=REPO.parent / "vcmi", help="the VCMI source the build links its config to")
    parser.add_argument("--debug", action="store_true", help="run under gdb and print the stack when the game crashes")
    parser.add_argument("--gdb", nargs="+", default=["run", "thread apply all bt 18"], help="the gdb commands a --debug run executes")
    parser.add_argument("--starts", action="store_true", help="make Vanguard write a full start file per seat to <run>/starts")
    parser.add_argument("--save-days", type=int, nargs="+", default=[], help="the days whose morning every Vanguard seat saves as day<N>.vsgm1 under the run's data/vcmi/Saves")
    parser.add_argument("--mod", type=Path, action="append", default=[], help="a mod folder the game loads and enables beside the installed mods, such as deps/mods/mmai")
    parser.add_argument("--battle-ai", default=None, help="the battle AI a nullkiller seat fights with, such as BattleAI, StupidAI or MMAI")
    parser.add_argument("--surrender", type=float, default=None, help="the strength ratio below which a nullkiller seat's hero surrenders to an enemy hero")
    parser.add_argument("--tune", default=None, help="Nullkiller2 settings a nullkiller seat overrides, as key=value pairs split by commas")
    parser.add_argument("--profile", choices=["pawn", "knight", "rook", "queen", "king"], default=None, help="the Nullkiller2 settings profile a nullkiller seat plays with, in place of the game's difficulty")
    parser.add_argument("--planner", choices=["kingdom", "bred", "chooser", "nullkiller"], default="kingdom", help="the planner every Vanguard seat uses, where nullkiller runs Nullkiller2's own code as the base")
    parser.add_argument("--months", type=int, default=0, help="the simulated months a bred turn may play, by default the plugin's own")
    parser.add_argument("--turn-ms", type=int, default=0, help="the milliseconds a bred turn may plan for, by default the plugin's own")
    parser.add_argument("--rounds", type=int, default=0, help="the most times a bred turn may look and plan again in one day, by default the plugin's own")
    parser.add_argument("--cpu-shares", type=int, default=0, help="the docker CPU weight of the game, by default docker's own 1024")
    parser.add_argument("--beyond", choices=["bare", "likeness", "truth"], default="bare", help="what a bred turn takes to lie past the fog: nothing, land like the land it has seen, or the true land")
    parser.add_argument("--worth", choices=["army", "lead", "prospect", "muster", "output", "potential", "tail"], default="army", help="what a bred turn judges a plan by: the sum of the hero armies, the strongest hero, the strongest hero plus what a fortnight of income buys, every hero and garrison plus that income, every hero and garrison after the towns build and buy alone for a fortnight, that plus ten weeks of the troops a week of growth then adds, or that with every level a hero gains counted for its troops past the fortnight")
    parser.add_argument("--reveal", type=float, default=None, help="the gold a bred seat's plan earns per unseen tile it brings into sight, by default the plugin's own")
    parser.add_argument("--stretch", type=float, default=None, help="the weight the tail worth gives a hero's troops times the might its levels added, by default the plugin's own")
    parser.add_argument("--alone", type=int, default=None, help="the days the output and tail worths let the towns build and buy alone, by default the plugin's look-ahead")
    parser.add_argument("--breeder", choices=["neighbourhood", "flow", "sweep"], default=None, help="the breeder a bred seat plans with, the neighbourhood by default")
    parser.add_argument("--alone-dwellings", action="store_true", help="make a bred seat's judge, under --worth potential, sell each held dwelling's weekly stock to the nearest town in the weeks it plays alone")
    parser.add_argument("--buy-all", action="store_true", help="make a bred seat buy every troop its towns can pay for each day, and plan with that")
    parser.add_argument("--itinerary", action="store_true", help="make a bred seat carry each hero's places from its plan's five-day play-out into the next morning")
    parser.add_argument("--objective", action="store_true", help="make a bred seat hold one objective, a free town, a troop delivery or a dwelling, until it is done, lost, too dangerous or beaten")
    parser.add_argument("--home", type=float, default=None, help="the share of its strength the potential worth counts for a troop left in a town, 1 by default")
    parser.add_argument("--general", choices=["strongest", "bred"], default=None, help="who leads a bred plan: the strongest hero, or the hero the breeder names, by default the plugin's own")
    parser.add_argument("--rolling", action="store_true", help="let a bred turn look two weeks past today and not end on the last day")
    parser.add_argument("--pack", type=Path, default=None, help="a JSON file of chooser settings: " + ", ".join(PACK_KEYS))
    parser.add_argument("--difficulty", type=int, choices=range(5), default=None, help="the game difficulty, 0 pawn to 4 emperor, by default the copied settings' own")
    parser.add_argument("--rivalry", type=Path, default=None, help="a file of key=value lines (keep, inside, rate, lead, pace) that sets how a bred or chooser seat models enemy heroes, by default the plugin's own")
    parser.add_argument("--hazard", type=Path, default=None, help="a file of key=value lines (bias, distance, odds, age, alone) that sets how a chooser seat reads the chance a held place is lost, by default none")
    parser.add_argument("--scorer", type=Path, default=None, help="a file of key=value weights that sets how a chooser seat scores a plan, by default none")
    parser.add_argument("--build", type=Path, default=REPO / "build", help="the build folder that holds the client and the plugin")
    parser.add_argument("--timeout", type=int, default=3600, help="seconds before the game is stopped")
    return parser.parse_args()


def prepare(args: argparse.Namespace) -> tuple[Path, str]:
    run = args.out.resolve()
    if run.exists():
        shutil.rmtree(run)
    data = run / "data/vcmi"
    for folder in (*GAME_FOLDERS, "Maps/arena", "Saves"):
        (data / folder).mkdir(parents=True)
    (run / "cache").mkdir()
    if args.starts:
        (run / "starts").mkdir()
    config = run / "config/vcmi"
    config.mkdir(parents=True)
    for name in CONFIG_FILES:
        source = args.game_config / name
        if source.exists():
            shutil.copy(source, config / name)
    hide_window(config / "settings.json", args.difficulty)
    enable_mods(config / "modSettings.json", [mod.name for mod in args.mod])
    if args.map.suffix == ".vsgm1":
        (data / "Saves/arena").mkdir()
        (data / "Saves/arena" / args.map.name).write_bytes(seat_a_person(args.map.read_bytes()))
        return run, f"Saves/arena/{args.map.stem}"
    shutil.copy(args.map, data / "Maps/arena" / args.map.name)
    return run, f"Maps/arena/{args.map.stem}"


def seat_a_person(save: bytes) -> bytes:
    return save.replace(b"\x08Computer\x00\x00", b"\x08Computer\x01\x01\x00", 1)


def enable_mods(path: Path, names: list[str]) -> None:
    if not names:
        return
    settings = json.loads(path.read_text())
    preset = settings["presets"][settings["activePreset"]]
    preset["mods"] = [*preset["mods"], *(name for name in names if name not in preset["mods"])]
    path.write_text(json.dumps(settings, indent=2) + "\n")


def hide_window(path: Path, difficulty: int | None = None) -> None:
    try:
        settings = json.loads(path.read_text())
    except (OSError, ValueError):
        settings = {}
    video = settings.setdefault("video", {})
    video.update({"driver": "software", "fullscreen": False, "realFullscreen": False, "vsync": False})
    general = settings.setdefault("general", {})
    general.update({"music": 0, "sound": 0})
    if difficulty is not None:
        general["lastDifficulty"] = difficulty
    path.write_text(json.dumps(settings, indent=2) + "\n")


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


def container_name(run: Path) -> str:
    return f"vcmi-arena-{run.parent.name}-{run.name}"


def command(args: argparse.Namespace, run: Path, map_name: str) -> list[str]:
    docker = [
        "docker", "run", "--rm",
        "--name", container_name(run),
        *(["--cpu-shares", str(args.cpu_shares)] if args.cpu_shares else []),
        "-u", f"{os.getuid()}:{os.getgid()}",
        "-e", "HOME=/tmp",
        "-e", "XDG_DATA_HOME=/arena/data",
        "-e", "XDG_CONFIG_HOME=/arena/config",
        "-e", "XDG_CACHE_HOME=/arena/cache",
        "-e", "SDL_VIDEODRIVER=dummy",
        "-e", "SDL_AUDIODRIVER=dummy",
        "-v", f"{args.build.resolve()}:/work/build:ro",
        "-v", f"{args.source.resolve()}:/vcmi:ro",
        "-v", f"{run}:/arena",
    ]
    if args.starts:
        docker += ["-e", "VANGUARD_START_DIR=/arena/starts"]
    if args.save_days:
        docker += ["-e", f"VANGUARD_SAVE_DAYS={','.join(map(str, args.save_days))}"]
    docker += ["-e", f"VANGUARD_PLANNER={args.planner}"]
    for key, value in read_pack(args.pack).items():
        docker += ["-e", f"{PACK_KEYS[key]}={value}"]
    if args.rivalry:
        docker += ["-e", f"VANGUARD_RIVALRY={read_pairs(args.rivalry)}"]
    if args.hazard:
        docker += ["-e", f"VANGUARD_HAZARD={read_pairs(args.hazard)}"]
    if args.scorer:
        docker += ["-e", f"VANGUARD_SCORER={read_pairs(args.scorer)}"]
    if args.profile:
        docker += ["-e", f"VANGUARD_PROFILE={args.profile}"]
    if args.tune:
        docker += ["-e", f"VANGUARD_TUNE={args.tune}"]
    if args.surrender:
        docker += ["-e", f"VANGUARD_SURRENDER={args.surrender}"]
    if args.battle_ai:
        docker += ["-e", f"VANGUARD_BATTLE_AI={args.battle_ai}"]
    if args.months:
        docker += ["-e", f"VANGUARD_MONTHS={args.months}"]
    if args.turn_ms:
        docker += ["-e", f"VANGUARD_TURN_MS={args.turn_ms}"]
    if args.rounds:
        docker += ["-e", f"VANGUARD_ROUNDS={args.rounds}"]
    if args.planner == "bred":
        docker += ["-e", f"VANGUARD_BEYOND={args.beyond}"]
        docker += ["-e", f"VANGUARD_WORTH={args.worth}"]
        if args.stretch is not None:
            docker += ["-e", f"VANGUARD_STRETCH={args.stretch}"]
        if args.reveal is not None:
            docker += ["-e", f"VANGUARD_REVEAL={args.reveal}"]
        if args.alone is not None:
            docker += ["-e", f"VANGUARD_ALONE={args.alone}"]
        if args.home is not None:
            docker += ["-e", f"VANGUARD_HOME={args.home}"]
        if args.buy_all:
            docker += ["-e", "VANGUARD_BUY_ALL=1"]
        if args.alone_dwellings:
            docker += ["-e", "VANGUARD_ALONE_DWELLINGS=1"]
        if args.itinerary:
            docker += ["-e", "VANGUARD_ITINERARY=1"]
        if args.objective:
            docker += ["-e", "VANGUARD_OBJECTIVE=1"]
        if args.breeder is not None:
            docker += ["-e", f"VANGUARD_BREEDER={args.breeder}"]
        if args.general is not None:
            docker += ["-e", f"VANGUARD_GENERAL={args.general}"]
        if not args.rolling:
            docker += ["-e", f"VANGUARD_JUDGED_DAY={args.days}"]
    for folder in GAME_FOLDERS:
        if folder == "Mods" and args.mod:
            continue
        docker += ["-v", f"{args.game_data / folder}:/arena/data/vcmi/{folder}:ro"]
    if args.mod:
        installed = sorted(path for path in (args.game_data / "Mods").iterdir() if path.is_dir())
        for mod in [*installed, *(path.resolve() for path in args.mod)]:
            docker += ["-v", f"{mod}:/arena/data/vcmi/Mods/{mod.name}:ro"]
    if DEPS.exists():
        docker += ["-v", f"{DEPS}:/work/deps:ro"]
    docker += ["-w", "/work/build/bin", IMAGE]

    start = "--testsave" if map_name.startswith("Saves/") else "--testmap"
    client = ["./vcmiclient", "--headless", "--nointro", start, map_name]
    for name in args.ai:
        client += ["--ai", name]
    client += ["--arena-days", str(args.days), "--arena-out", "/arena/stats.csv"]
    if args.debug:
        steps = [part for step in args.gdb for part in ("-ex", step)]
        client = ["gdb", "-batch", *steps, "--args", *client]
    return docker + client


def read_rows(stats: Path) -> list[dict[str, str]]:
    with stats.open(newline="") as handle:
        return list(csv.DictReader(handle, delimiter=";"))


def last_day(rows: list[dict[str, str]]) -> list[dict[str, str]]:
    if not rows:
        return []
    final = max(int(row["Day"]) for row in rows)
    latest: dict[str, dict[str, str]] = {}
    for row in rows:
        if int(row["Day"]) == final:
            latest[row.get("Player", "")] = row
    return list(latest.values())


def fallen(rows: list[dict[str, str]]) -> dict[str, int]:
    days: dict[str, int] = {}
    for row in rows:
        if row.get("Status") == LOSER:
            player = row.get("Player", "")
            days[player] = min(days.get(player, int(row["Day"])), int(row["Day"]))
    return days


def ending(output: Path) -> str:
    text = output.read_text(errors="replace") if output.exists() else ""
    for reason, label in (("Arena: a player won", "won"), ("Arena: day limit reached", "day limit")):
        if reason in text:
            return label
    return "broken"


def colour_rank(row: dict[str, str]) -> int:
    colour = row.get("Player", "").lower()
    return COLOURS.index(colour) if colour in COLOURS else len(COLOURS)


def report(args: argparse.Namespace, rows: list[dict[str, str]]) -> list[dict[str, str]]:
    seats = []
    for seat, row in enumerate(sorted(rows, key=colour_rank)):
        entry = {"seat": str(seat), "player": row.get("Player", ""), "ai": args.ai[seat] if seat < len(args.ai) else "default"}
        for column, label in COLUMNS:
            if column in row:
                entry[label] = row[column]
        seats.append(entry)
    return seats


def show(seats: list[dict[str, str]]) -> None:
    if not seats:
        return
    labels = list(seats[0])
    widths = [max(len(label), *(len(seat.get(label, "")) for seat in seats)) for label in labels]
    print("  ".join(label.ljust(width) for label, width in zip(labels, widths)))
    for seat in seats:
        print("  ".join(seat.get(label, "").ljust(width) for label, width in zip(labels, widths)))


def main() -> int:
    args = parse_args()
    read_pack(args.pack)
    run, map_name = prepare(args)
    started = time.monotonic()
    container = container_name(run)
    with (run / "client.out").open("w") as output:
        game = subprocess.Popen(command(args, run, map_name), stdout=output, stderr=subprocess.STDOUT)
        try:
            code = game.wait(timeout=args.timeout)
        except subprocess.TimeoutExpired:
            code = -1
            if args.debug:
                subprocess.run(["docker", "exec", container, "pkill", "-INT", "vcmiclient"], capture_output=True, check=False)
                try:
                    game.wait(timeout=60)
                except subprocess.TimeoutExpired:
                    pass
            subprocess.run(["docker", "stop", "-t", "2", container], capture_output=True, check=False)
            game.wait()
    seconds = round(time.monotonic() - started)

    stats = run / "stats.csv"
    every = read_rows(stats) if stats.exists() else []
    rows = last_day(every)
    seats = report(args, rows)
    out_on = fallen(every)
    for seat in seats:
        if seat["player"] in out_on:
            seat["fell on day"] = str(out_on[seat["player"]])
    ended = ending(run / "client.out") if code == 0 else "broken"
    standing = [seat for seat in seats if seat.get("status") != LOSER]
    result = {
        "map": str(args.map),
        "ai": args.ai,
        "days": args.days,
        "exit": code,
        "seconds": seconds,
        "lastDay": int(rows[0]["Day"]) if rows else 0,
        "ended": ended,
        "winner": standing[0]["player"] if ended == "won" and len(standing) == 1 else "",
        "winnerAi": standing[0]["ai"] if ended == "won" and len(standing) == 1 else "",
        "seats": seats,
    }
    (run / "result.json").write_text(json.dumps(result, indent=2) + "\n")

    print(f"exit {code} after {seconds} s, last day {result['lastDay']}, {ended}, run folder {run}")
    if result["winner"]:
        print(f"winner {result['winner']} ({result['winnerAi']})")
    show(seats)
    return 0 if rows and (ended == "won" or result["lastDay"] >= args.days) else 1


if __name__ == "__main__":
    sys.exit(main())
