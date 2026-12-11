#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import re
import statistics
from pathlib import Path

LOG = Path("cache/vcmi/VCMI_Client_log.txt")
ANSI = re.compile(r"\x1b\[[0-9;]*m")
ACTIVE = re.compile(r"Entering .*activeStack.*stack: (\w+) battle stack")
CAST = re.compile(r"Making action: \{BattleAction: side '\d', stackNumber '4294967295', actionType '4'")
HERO = re.compile(r"Vanguard (\w+) battle hero (\d+) of (\w+): .*? book (\d) spells (\d+)")
WEARS = re.compile(r"Vanguard (\w+) battle hero (\d+) wears([^;]*);")
MACHINES = ("ballista", "ammoCart", "firstAidTent")
BOUGHT_BOOK = re.compile(r"Vanguard (\w+) day \d+: hero \d+ buys a spellbook: 1")
BOUGHT_MACHINE = re.compile(r"Vanguard (\w+) day \d+: hero \d+ buys war machine \S+: 1")
GUILD = re.compile(r"Vanguard (\w+) day \d+: mage guild (\d)")
SPELLS = ("townPortal", "dimensionDoor", "fly", "viewAir", "viewEarth", "waterWalk", "summonBoat")
SHOPS = re.compile(r"Vanguard (\w+) day \d+: hero \d+ shops \S+ at \d+: 1")
CASTS = re.compile(r"Vanguard (\w+) day \d+: hero \d+ casts (\w+) at -?\d+ -?\d+ -?\d+: 1")
KNOWS = re.compile(r"Vanguard (\w+) day \d+: hero (\d+) knows (\S+)")
PACK = re.compile(r"\[([^\]]+)\] network - Sending a pack of type \d*CastAdvSpell")
NAMED = {"water walk": "waterWalk", "fly": "fly", "dimension door": "dimensionDoor", "town portal": "townPortal", "view air": "viewAir", "view earth": "viewEarth", "summon boat": "summonBoat"}
NAMED_CAST = re.compile(r"Casting ([a-z ]+) while moving|Decomposing adventure spell cast of (\w+)")
KEYS = ("books", "learned", "casts", "machines", "guild")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Print per-game and total counts of spellbooks, spells learned, hero casts, war machines and the mage guild level for each AI.")
    parser.add_argument("arms", type=Path, nargs="+", help="ladder output folders, one subfolder per game")
    parser.add_argument("--verbose", action="store_true", help="print one row per game")
    return parser.parse_args()


def read_game(sub: Path) -> dict[str, dict[str, int]] | None:
    result = sub / "result.json"
    log = sub / LOG
    out_file = sub / "client.out"
    if not result.exists() or not log.exists():
        return None
    seats = json.loads(result.read_text()).get("seats", [])
    ai_of = {seat["player"]: seat["ai"] for seat in seats}
    rows = {ai: dict.fromkeys(KEYS, 0) for ai in set(ai_of.values())}
    casts = {ai: 0 for ai in rows}
    nk_adv = dict.fromkeys(("adv_casts",) + tuple(f"cast_{name}" for name in SPELLS), 0)
    colour = ""
    adventure = dict.fromkeys(("shops", "adv_casts") + tuple(f"cast_{name}" for name in SPELLS), 0)
    with log.open(errors="replace") as handle:
        for line in handle:
            if "CastAdvSpell" in line:
                pack = PACK.search(line)
                if pack and pack.group(1).startswith("NK2AI"):
                    nk_adv["adv_casts"] += 1
                continue
            if "Casting " in line or "Decomposing adventure spell cast" in line:
                named = NAMED_CAST.search(line)
                if named:
                    key = NAMED.get(named.group(1) or "", named.group(2))
                    if key in SPELLS:
                        nk_adv[f"cast_{key}"] += 1
                continue
            if "activeStack" in line:
                found = ACTIVE.search(line)
                if found:
                    colour = found.group(1)
            elif "actionType '4'" in line and CAST.search(line):
                ai = ai_of.get(colour)
                if ai in casts:
                    casts[ai] += 1
    seen: dict[tuple[str, int], list[int]] = {}
    books: dict[str, set[int]] = {ai: set() for ai in rows}
    worn: dict[str, set[tuple[int, str]]] = {ai: set() for ai in rows}
    guild = 0
    known: dict[str, set[int]] = {}
    bought_books = 0
    bought_machines = 0
    if out_file.exists():
        for raw in out_file.open(errors="replace"):
            line = ANSI.sub("", raw)
            hero = HERO.search(line)
            if hero:
                owner = hero.group(3)
                ai = ai_of.get(owner)
                if ai in rows:
                    seen.setdefault((owner, int(hero.group(2))), []).append(int(hero.group(5)))
                    if hero.group(4) == "1":
                        books[ai].add(int(hero.group(2)))
                continue
            wears = WEARS.search(line)
            if wears:
                ai = ai_of.get(wears.group(1))
                if ai in rows:
                    for machine in MACHINES:
                        if f"core:{machine}" in wears.group(3):
                            worn[ai].add((int(wears.group(2)), machine))
                continue
            if SHOPS.search(line):
                adventure["shops"] += 1
                continue
            cast = CASTS.search(line)
            if cast:
                adventure["adv_casts"] += 1
                if cast.group(2) in SPELLS:
                    adventure[f"cast_{cast.group(2)}"] += 1
                continue
            knows = KNOWS.search(line)
            if knows:
                for name in knows.group(3).replace("core:", "").split(","):
                    if name in SPELLS:
                        known.setdefault(name, set()).add(int(knows.group(2)))
                continue
            if BOUGHT_BOOK.search(line):
                bought_books += 1
            elif BOUGHT_MACHINE.search(line):
                bought_machines += 1
            else:
                level = GUILD.search(line)
                if level:
                    guild = max(guild, int(level.group(2)))
    for (owner, _), counts in seen.items():
        ai = ai_of[owner]
        rows[ai]["learned"] += max(counts) - min(counts)
    for ai in rows:
        rows[ai]["casts"] = casts[ai]
        rows[ai]["books"] = len(books[ai])
        rows[ai]["machines"] = len(worn[ai])
    if "Vanguard" in rows:
        rows["Vanguard"]["bought_books"] = bought_books
        rows["Vanguard"]["bought_machines"] = bought_machines
        rows["Vanguard"]["guild"] = guild
        rows["Vanguard"].update(adventure)
        for name in SPELLS:
            rows["Vanguard"][f"known_{name}"] = len(known.get(name, ()))
    if "Nullkiller2" in rows:
        rows["Nullkiller2"]["shops"] = 0
        rows["Nullkiller2"].update(nk_adv)
    return rows


def main() -> int:
    args = parse_args()
    for arm in args.arms:
        per_ai: dict[str, list[dict[str, int]]] = {}
        games = 0
        for sub in sorted(path for path in arm.iterdir() if path.is_dir()):
            rows = read_game(sub)
            if rows is None:
                continue
            games += 1
            for ai, row in rows.items():
                per_ai.setdefault(ai, []).append(row)
                if args.verbose:
                    print(f"{sub.name} {ai} {row}")
        print(f"{arm} ({games} games)")
        for ai, rows in sorted(per_ai.items()):
            keys = sorted({key for row in rows for key in row})
            cells = []
            for key in keys:
                values = [row.get(key, 0) for row in rows]
                cells.append(f"{key} median {statistics.median(values):g} total {sum(values)} games>0 {sum(1 for v in values if v > 0)}")
            print(f"  {ai}: " + "; ".join(cells))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
