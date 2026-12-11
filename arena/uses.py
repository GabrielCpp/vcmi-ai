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
    colour = ""
    with log.open(errors="replace") as handle:
        for line in handle:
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
