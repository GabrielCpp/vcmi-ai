#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import os
import re
import subprocess
import sys
from pathlib import Path

from arena.paths import DEFAULT_SIM, REPO

IMAGE = "vcmi-ai-build"
TOOL = "/" + str(Path("work") / DEFAULT_SIM.relative_to(REPO))
COLOURS = ("red", "blue", "tan", "green", "orange", "purple", "teal", "pink")
RESOURCES = ("wood", "mercury", "ore", "sulfur", "crystal", "gems", "gold")
ANSI = re.compile(r"\x1b\[[0-9;]*m")
HERO = re.compile(r"day (\d+): hero (\d+) (?:collect|open|enlist|gather|explore) (-?\d+) at (\d+),(\d+),(\d+) worth .*?: (.*)$")
BUILDS = re.compile(r"day (\d+): town (\d+) builds (\d+): (\d+)$")
HIRES = re.compile(r"day (\d+): town (\d+) hires a hero: (\d+)$")
RECRUITS = re.compile(r"day (\d+): town (\d+) recruits (\d+) of level (\d+): (\d+)$")
SELLS = re.compile(r"day (\d+): sells (\d+) of resource (\d+): (\d+)$")
BATTLE = re.compile(r"battle at (\d+,\d+,\d+): attacker army (\d+) hero (\d+), defender army (\d+), we are side (\d)")
OVER = re.compile(r"battle over: side (\d) won")
COST = re.compile(r"battle cost: ours (\d+), theirs (\d+)")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Replay the choices of a real game in the month simulator and print both months side by side.")
    parser.add_argument("--run", type=Path, required=True, help="the run folder with client.out, stats.csv and starts/")
    parser.add_argument("--seat", type=int, default=0, help="the seat whose start and log are replayed")
    parser.add_argument("--days", type=int, default=28, help="the days to replay")
    parser.add_argument("--odds", choices=["ratio", "fixed"], default="ratio", help="how the replay settles a fight")
    parser.add_argument("--margin", type=float, default=1.0, help="with fixed odds, the might over the guard that wins")
    parser.add_argument("--toll", type=float, default=1.55, help="how many times the loss curve a won fight costs")
    parser.add_argument("--seed", type=int, default=1, help="the seed of the fight draws")
    return parser.parse_args()


def read_start(path: Path) -> dict:
    heroes = []
    day = 1
    seat = 0
    with path.open() as handle:
        for line in handle:
            words = line.split()
            if not words:
                continue
            if words[0] == "day" and len(words) == 2:
                day = int(words[1])
            elif words[0] == "seat" and len(words) == 2:
                seat = int(words[1])
            elif words[0] == "hero":
                heroes.append(int(words[1]))
    return {"day": day, "seat": seat, "heroes": heroes}


def vanguard_lines(log: Path, colour: str) -> list[str]:
    marker = f"Vanguard {colour}"
    lines = []
    with log.open(errors="replace") as handle:
        for raw in handle:
            clean = ANSI.sub("", raw).rstrip("\n")
            if marker in clean:
                lines.append(clean[clean.index(marker) + len(marker):].strip())
    return lines


def parse_log(lines: list[str], heroes: list[int]) -> dict:
    events = []
    fights = []
    sold = {name: 0 for name in RESOURCES}
    for line in lines:
        found = HERO.search(line)
        if found:
            day, hero, target, x, y, z, status = found.groups()
            events.append({"kind": "hero", "day": int(day), "hero": int(hero), "target": int(target), "tile": (x, y, z), "arrived": status == "arrived"})
            continue
        found = BUILDS.search(line)
        if found and found.group(4) != "0":
            events.append({"kind": "build", "day": int(found.group(1)), "town": found.group(2), "building": found.group(3)})
            continue
        found = HIRES.search(line)
        if found and found.group(3) != "0":
            events.append({"kind": "hire", "day": int(found.group(1)), "town": found.group(2)})
            continue
        found = RECRUITS.search(line)
        if found:
            events.append({"kind": "recruit", "day": int(found.group(1)), "town": found.group(2), "level": found.group(4), "count": found.group(5)})
            continue
        found = SELLS.search(line)
        if found:
            if found.group(4) != "0":
                sold[RESOURCES[int(found.group(3))]] += int(found.group(2))
            continue
        found = BATTLE.search(line)
        if found:
            fights.append({"tile": found.group(1), "attacker": int(found.group(2)), "hero": int(found.group(3)), "defender": int(found.group(4)), "side": int(found.group(5)), "winner": None, "lost": None})
            continue
        found = OVER.search(line)
        if found and fights:
            fights[-1]["winner"] = int(found.group(1))
            continue
        found = COST.search(line)
        if found and fights:
            fights[-1]["lost"] = int(found.group(1))
    resolve_hires(events, heroes)
    return {"events": events, "fights": fights, "sold": sold}


def resolve_hires(events: list[dict], heroes: list[int]) -> None:
    known = set(heroes)
    spare = 0
    for index, event in enumerate(events):
        if event["kind"] != "hire":
            continue
        event["hero"] = None
        for later in events[index + 1:]:
            if later["kind"] == "hero" and later["hero"] not in known:
                event["hero"] = later["hero"]
                break
        if event["hero"] is None:
            spare -= 1
            event["hero"] = spare
        known.add(event["hero"])


def trace_text(heroes: list[int], events: list[dict]) -> str:
    out = ["vanguard-trace 1"]
    out += [f"captain {hero}" for hero in heroes]
    day = None
    for event in events:
        if event["kind"] == "hero" and not event["arrived"]:
            continue
        if event["day"] != day:
            day = event["day"]
            out.append(f"day {day}")
        kind = event["kind"]
        if kind == "build":
            out.append(f"build {event['town']} {event['building']}")
        elif kind == "hire":
            out.append(f"hire {event['town']} {event['hero']}")
        elif kind == "recruit":
            out.append(f"recruit {event['town']} {event['level']} {event['count']}")
        elif event["target"] == -1:
            out.append("reach {} {} {} {}".format(event["hero"], *event["tile"]))
        else:
            out.append(f"visit {event['hero']} {event['target']}")
    return "\n".join(out) + "\n"


def docker_command(run: Path, seat: int, days: int, odds: list[str]) -> list[str]:
    return [
        "docker", "run", "--rm",
        "-u", f"{os.getuid()}:{os.getgid()}",
        "-v", f"{REPO}:/work",
        "-v", f"{REPO.parent / 'vcmi'}:/vcmi:ro",
        "-v", f"{run}:/run:ro",
        "-w", "/work", IMAGE,
        TOOL, "replay", f"/run/starts/start-{seat}.txt", f"/run/trace-{seat}.txt", "--days", str(days), "--csv", *odds,
    ]


def simulate(run: Path, seat: int, days: int, odds: list[str]) -> dict[str, list[dict[str, str]]]:
    command = docker_command(run, seat, days, odds)
    done = subprocess.run(command, capture_output=True, text=True, check=False)
    if done.returncode != 0:
        print(" ".join(command), file=sys.stderr)
        print(done.stderr, file=sys.stderr)
        raise SystemExit(1)
    return parse_sections(done.stdout)


def parse_sections(text: str) -> dict[str, list[dict[str, str]]]:
    sections: dict[str, list[str]] = {}
    current = None
    for line in text.splitlines():
        if line.startswith("#"):
            current = line[1:].strip()
            sections[current] = []
        elif current and line:
            sections[current].append(line)
    parsed = {}
    for name, rows in sections.items():
        parsed[name] = list(csv.DictReader(rows, delimiter=";"))
    return parsed


def real_rows(stats: Path, colour: str) -> dict[int, dict[str, str]]:
    with stats.open(newline="") as handle:
        return {int(row["Day"]): row for row in csv.DictReader(handle, delimiter=";") if row["Player"] == colour}


def number(row: dict[str, str] | None, column: str) -> int:
    if not row or column not in row:
        return 0
    return int(float(row[column]))


def gap(real: int, sim: int) -> str:
    if real == 0:
        return "-"
    return f"{100.0 * (sim - real) / real:+.0f}%"


def show(headers: list[str], rows: list[list[str]]) -> None:
    widths = [max(len(header), *(len(row[i]) for row in rows)) if rows else len(header) for i, header in enumerate(headers)]
    print("  ".join(header.rjust(width) for header, width in zip(headers, widths, strict=True)))
    for row in rows:
        print("  ".join(cell.rjust(width) for cell, width in zip(row, widths, strict=True)))


def day_table(real: dict[int, dict[str, str]], days: list[dict[str, str]]) -> None:
    headers = ["day", "army real", "sim", "gap", "income real", "sim", "gold real", "sim", "level real", "sim", "heroes real", "sim", "won real", "sim", "troop real", "sim", "build real", "sim", "backlog"]
    rows = []
    for row in days:
        day = int(row["day"])
        r = real.get(day)
        army = number(r, "ArmyStrength")
        rows.append([
            str(day),
            str(army), row["army"], gap(army, int(row["army"])),
            str(number(r, "Income")), row["income"],
            str(number(r, "gold")), row["gold"],
            str(number(r, "MaxHeroLevel")), row["level"],
            str(number(r, "NumberHeroes")), row["heroes"],
            str(number(r, "NumWinBattlesNeutral")), row["won"],
            str(number(r, "goldSpentResourcesForArmy")), row["troopGold"],
            str(number(r, "goldSpentResourcesForBuildings")), row["buildGold"],
            row["backlog"],
        ])
    show(headers, rows)


def fight_table(real: list[dict], simulated: list[dict[str, str]]) -> None:
    by_tile = {f["tile"]: f for f in real}
    print(f"real fights {len(real)}, won {sum(1 for f in real if f['winner'] == f['side'])}; simulated fights {len(simulated)}, won {sum(1 for s in simulated if s['won'] == '1')}")
    headers = ["day", "captain", "kind", "tile", "sim might", "guard", "after", "won", "real might", "real guard", "real won"]
    rows = []
    for s in simulated:
        tile = f"{s['x']},{s['y']},{s['z']}"
        cells = [s["day"], s["captain"], s["kind"], tile, s["might"], s["theirs"], s["after"], "yes" if s["won"] == "1" else "no"]
        f = by_tile.get(tile)
        if f:
            cells += [str(f["hero"]), str(f["defender"]), "?" if f["winner"] is None else ("yes" if f["winner"] == f["side"] else "no")]
        else:
            cells += ["-"] * 3
        rows.append(cells)
    show(headers, rows)
    met = {f"{s['x']},{s['y']},{s['z']}" for s in simulated}
    unmet = [f for f in real if f["tile"] not in met]
    print("real fights the replay never met:", ", ".join(f"{f['tile']} ({f['hero']} against {f['defender']})" for f in unmet) or "none")


def curve(ratio: float, toll: float) -> float:
    capped = min(1.0, ratio)
    return min(1.0, toll * (1.0 - (1.0 - capped * capped) ** 0.5))


def loss_table(real: list[dict], toll: float) -> None:
    counted = [f for f in real if f["lost"] is not None and f["side"] == 0 and f["winner"] == 0 and f["hero"] > 0 and f["attacker"] > 0]
    if not counted:
        print("real losses per fight: the log has no battle cost lines")
        return
    headers = ["tile", "army", "might", "guard", "ratio", "lost", "share", "curve share"]
    rows = []
    predicted = 0.0
    for f in counted:
        ratio = f["defender"] / f["hero"]
        share = f["lost"] / f["attacker"]
        predicted += curve(ratio, toll) * f["attacker"]
        rows.append([f["tile"], str(f["attacker"]), str(f["hero"]), str(f["defender"]), f"{ratio:.2f}", str(f["lost"]), f"{share:.2f}", f"{curve(ratio, toll):.2f}"])
    show(headers, rows)
    lost = sum(f["lost"] for f in counted)
    print(f"real losses over {len(counted)} won attacks: {lost}; the loss curve gives {predicted:.0f}")


def miss_table(misses: list[dict[str, str]]) -> None:
    print(f"targets the replay could not reach: {len(misses)}")
    headers = ["day", "captain", "reason", "kind", "tile", "from", "from tile"]
    rows = [[m["day"], m["captain"], m["reason"], m["kind"], f"{m['x']},{m['y']},{m['z']}", m["fromKind"], f"{m['fromX']},{m['fromY']},{m['fromZ']}"] for m in misses]
    show(headers, rows)


def verdict(real: dict[int, dict[str, str]], days: list[dict[str, str]]) -> str:
    last = days[-1]
    r = real.get(int(last["day"]))
    army_real = number(r, "ArmyStrength")
    income_real = number(r, "Income")
    level_real = number(r, "MaxHeroLevel")
    army_gap = abs(int(last["army"]) - army_real) / max(1, army_real)
    income_gap = abs(int(last["income"]) - income_real) / max(1, income_real)
    level_gap = abs(int(last["level"]) - level_real)
    checks = [
        ("army", army_gap <= 0.30, f"{100 * army_gap:.0f}% off"),
        ("income", income_gap <= 0.30, f"{100 * income_gap:.0f}% off"),
        ("level", level_gap <= 1, f"{level_gap} off"),
    ]
    parts = [f"{name} {'in' if ok else 'OUT'} ({detail})" for name, ok, detail in checks]
    return f"verdict day {last['day']}: " + ", ".join(parts) + " -> " + ("INSIDE the band" if all(ok for _, ok, _ in checks) else "OUTSIDE the band")


def main() -> int:
    args = parse_args()
    run = args.run.resolve()
    start = read_start(run / "starts" / f"start-{args.seat}.txt")
    colour = COLOURS[start["seat"]]
    log = parse_log(vanguard_lines(run / "client.out", colour), start["heroes"])
    (run / f"trace-{args.seat}.txt").write_text(trace_text(start["heroes"], log["events"]))
    sections = simulate(run, args.seat, args.days, ["--odds", args.odds, "--margin", str(args.margin), "--toll", str(args.toll), "--seed", str(args.seed)])
    real = real_rows(run / "stats.csv", colour)

    print(f"trial of {run.name}, seat {args.seat} ({colour}), {args.days} days")
    day_table(real, sections["days"])
    print()
    print("failures:", ", ".join(f"{row['reason']} {row['count']}" for row in sections.get("failures", [])) or "none")
    print("lag (days late: targets):", ", ".join(f"{row['lag']}: {row['count']}" for row in sections.get("lag", [])) or "none")
    print("late (days late: builds and recruits):", ", ".join(f"{row['late']}: {row['count']}" for row in sections.get("late", [])) or "none")
    print()
    fight_table(log["fights"], sections.get("fights", []))
    print()
    loss_table(log["fights"], args.toll)
    print()
    miss_table(sections.get("misses", []))
    print()
    print("units the real game sold:", ", ".join(f"{name} {count}" for name, count in log["sold"].items() if count) or "none")
    print(verdict(real, sections["days"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
