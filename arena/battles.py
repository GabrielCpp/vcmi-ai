#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import os
import re
import statistics
import struct
import sys
import zlib
from dataclasses import dataclass, field
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
GAME_HOME = Path(os.environ.get("VANGUARD_GAME_HOME") or Path.home() / ".var/app/eu.vcmi.VCMI")
LOG = Path("cache/vcmi/VCMI_Client_log.txt")
NEW_TURN = re.compile(r"Sending a pack of type 7NewTurn")
BATTLE_START = re.compile(r"Sending a pack of type 11BattleStart")
CASUALTIES = re.compile(r"Calculating casualties for (\w+) battle stack \[\d+\]: \d+ of (\S+) from slot (-?\d+) of armyobj=(\d+)")
COUNT = re.compile(r"Count: (\d+); base count: (\d+)")
COMMANDER = -2
WAR_MACHINE = -4
LOW_RATIO = 1.5
NEUTRAL = "neutral"
HEADER_ROWS = 2


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Print per-arm medians of guard fights read from each game's VCMI log: fights, losses, loss per value killed, fights below 1.5:1 and the top hero's share of kills.")
    parser.add_argument("arms", type=Path, nargs="+", help="ladder output folders, one subfolder per game")
    parser.add_argument("--day", type=int, default=28, help="the last day a fight is counted on")
    parser.add_argument("--game-data", type=Path, default=GAME_HOME / "data/vcmi", help="the folder with Data and Mods")
    parser.add_argument("--source", type=Path, default=REPO.parent / "vcmi", help="the VCMI source that holds config/creatures")
    return parser.parse_args()


def strip_json(text: str) -> str:
    out: list[str] = []
    i = 0
    quoted = False
    while i < len(text):
        char = text[i]
        if quoted:
            out.append(char)
            if char == "\\":
                out.append(text[i + 1 : i + 2])
                i += 1
            elif char == '"':
                quoted = False
        elif char == '"':
            quoted = True
            out.append(char)
        elif text.startswith("//", i):
            while i < len(text) and text[i] != "\n":
                i += 1
            continue
        elif text.startswith("/*", i):
            i = text.find("*/", i + 2)
            i = len(text) if i < 0 else i + 2
            continue
        else:
            out.append(char)
        i += 1
    return re.sub(r",(\s*[}\]])", r"\1", "".join(out))


def load_json(path: Path) -> object:
    try:
        return json.loads(strip_json(path.read_text(encoding="utf-8-sig", errors="replace")))
    except (OSError, ValueError):
        return None


def traits_table(data: Path) -> list[int]:
    for archive in sorted((data / "Data").glob("*.lod")):
        blob = archive.read_bytes()
        count = struct.unpack_from("<I", blob, 8)[0]
        for i in range(count):
            name, offset, size, _, packed = struct.unpack_from("<16sIIII", blob, 0x5C + 32 * i)
            if name.split(b"\0")[0].decode("latin1").upper() != "CRTRAITS.TXT":
                continue
            raw = blob[offset : offset + (packed or size)]
            text = (zlib.decompress(raw) if packed else raw).decode("latin1")
            values = []
            for row in text.split("\r\n")[HEADER_ROWS:]:
                cells = row.split("\t")
                if not cells[0].strip():
                    continue
                values.append(int(cells[10]) if len(cells) > 10 and cells[10].isdigit() else 0)
            return values
    return []


def core_values(source: Path, data: Path) -> dict[str, int]:
    table = traits_table(data)
    values: dict[str, int] = {}
    for path in sorted((source / "config/creatures").glob("*.json")):
        found = load_json(path)
        if not isinstance(found, dict):
            continue
        for name, body in found.items():
            if isinstance(body, dict) and isinstance(body.get("index"), int) and body["index"] < len(table):
                values[f"core:{name}"] = table[body["index"]]
    return values


def mod_values(data: Path) -> dict[str, int]:
    values: dict[str, int] = {}

    def walk(folder: Path, prefix: str) -> None:
        manifest = load_json(folder / "mod.json")
        ident = f"{prefix}.{folder.name}" if prefix else folder.name
        if isinstance(manifest, dict):
            listed = manifest.get("creatures", [])
            for entry in listed if isinstance(listed, list) else []:
                for root in (folder, folder / "content", folder / "Content"):
                    found = load_json(root / entry) if isinstance(entry, str) else None
                    if isinstance(found, dict):
                        for name, body in found.items():
                            if isinstance(body, dict) and isinstance(body.get("aiValue"), int):
                                values[f"{ident}:{name}"] = body["aiValue"]
                        break
        children = folder / "Mods"
        if children.is_dir():
            for child in sorted(children.iterdir()):
                if child.is_dir():
                    walk(child, ident)

    mods = data / "Mods"
    for mod in sorted(mods.iterdir()) if mods.is_dir() else []:
        if mod.is_dir():
            walk(mod, "")
    return values


@dataclass
class Stack:
    colour: str
    creature: str
    slot: int
    army: int
    base: int = 0
    count: int = 0


@dataclass
class Fight:
    day: int
    stacks: list[Stack] = field(default_factory=list)


def read_fights(log: Path, last_day: int) -> list[Fight]:
    fights: list[Fight] = []
    day = 0
    current: Fight | None = None
    pending: Stack | None = None
    with log.open(errors="replace") as handle:
        for line in handle:
            if NEW_TURN.search(line):
                day += 1
            elif BATTLE_START.search(line):
                current = Fight(day)
                fights.append(current)
                pending = None
            elif current is not None:
                found = CASUALTIES.search(line)
                if found:
                    pending = Stack(found.group(1), found.group(2), int(found.group(3)), int(found.group(4)))
                    current.stacks.append(pending)
                    continue
                found = COUNT.search(line)
                if found and pending is not None:
                    pending.count = int(found.group(1))
                    pending.base = int(found.group(2))
                    pending = None
    return [fight for fight in fights if fight.day <= last_day]


@dataclass
class Guarded:
    colour: str
    army: int
    brought: int
    lost: int
    guard: int
    killed: int


def guard_fights(fights: list[Fight], values: dict[str, int], missing: set[str]) -> list[Guarded]:
    found: list[Guarded] = []

    def value(stack: Stack, number: int) -> int:
        if stack.creature not in values:
            missing.add(stack.creature)
        return number * values.get(stack.creature, 0)

    for fight in fights:
        colours = {stack.colour for stack in fight.stacks}
        players = colours - {NEUTRAL}
        if NEUTRAL not in colours or len(players) != 1:
            continue
        hero = [stack for stack in fight.stacks if stack.colour != NEUTRAL and stack.slot not in (COMMANDER, WAR_MACHINE)]
        guard = [stack for stack in fight.stacks if stack.colour == NEUTRAL]
        armies = {stack.army for stack in fight.stacks if stack.colour != NEUTRAL}
        brought = sum(value(stack, stack.base) for stack in hero)
        guards = sum(value(stack, stack.base) for stack in guard)
        found.append(
            Guarded(
                players.pop(),
                min(armies),
                brought,
                sum(value(stack, stack.base - stack.count) for stack in hero),
                guards,
                sum(value(stack, stack.base - stack.count) for stack in guard),
            )
        )
    return found


def game_row(fights: list[Guarded], colour: str) -> dict[str, float] | None:
    mine = [fight for fight in fights if fight.colour == colour]
    killed = sum(fight.killed for fight in mine)
    if not mine or killed == 0:
        return None
    lost = sum(fight.lost for fight in mine)
    by_hero: dict[int, int] = {}
    for fight in mine:
        by_hero[fight.army] = by_hero.get(fight.army, 0) + fight.killed
    return {
        "fights": len(mine),
        "lost": lost,
        "killed": killed,
        "ratio": lost / killed,
        "low": sum(1 for fight in mine if fight.brought < LOW_RATIO * fight.guard) / len(mine),
        "top": max(by_hero.values()) / killed,
    }


def read_arm(folder: Path, values: dict[str, int], day: int, missing: set[str]) -> dict[str, list[dict[str, float]]]:
    rows: dict[str, list[dict[str, float]]] = {}
    for sub in sorted(folder.iterdir()):
        result = sub / "result.json"
        log = sub / LOG
        if not (sub.is_dir() and result.exists() and log.exists()):
            continue
        seats = json.loads(result.read_text()).get("seats", [])
        fights = guard_fights(read_fights(log, day), values, missing)
        for seat in seats:
            row = game_row(fights, seat["player"])
            if row:
                rows.setdefault(seat["ai"], []).append(row)
    return rows


def median(rows: list[dict[str, float]], key: str) -> float:
    return statistics.median(row[key] for row in rows)


def report(folder: Path, rows: dict[str, list[dict[str, float]]]) -> None:
    print(f"{folder.name}")
    print(f"  {'ai':<12} {'games':>5} {'fights':>6} {'lost(k)':>8} {'killed(k)':>9} {'loss/kill':>9} {'<1.5:1':>7} {'top share':>9}")
    for ai in sorted(rows):
        mine = rows[ai]
        print(
            f"  {ai:<12} {len(mine):>5} {median(mine, 'fights'):>6.1f} {median(mine, 'lost') / 1000:>8.1f} {median(mine, 'killed') / 1000:>9.1f}"
            f" {median(mine, 'ratio'):>9.2f} {median(mine, 'low'):>7.1%} {median(mine, 'top'):>9.2f}"
        )


def main() -> int:
    args = parse_args()
    values = {**core_values(args.source, args.game_data), **mod_values(args.game_data)}
    missing: set[str] = set()
    for folder in args.arms:
        report(folder, read_arm(folder, values, args.day, missing))
    if missing:
        print(f"no aiValue for {len(missing)} creatures, counted as 0: {', '.join(sorted(missing)[:10])}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
