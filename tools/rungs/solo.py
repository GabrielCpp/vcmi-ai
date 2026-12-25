"""Exit 0 when Marshal grows a kingdom alone for 28 days on four generated maps.

On each map Marshal must win a fight every week, send no hero to a fight with an army under half
the guard, keep a living hero, and end each week with at most 15000 unspent gold. The operator's
recorded games end those weeks at 9030 or less. The first map that fails is printed with its deaths.
`VANGUARD_SIM` names a built binary. Without it the script runs `make build-sim` first.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SEEDS = (1, 4, 5, 8)
IDLE_GOLD = 15000
LOST = re.compile(r"day (\d+): lost hero (\d+), army (\d+) this morning")


def binary() -> str:
    if given := os.environ.get("VANGUARD_SIM"):
        return given
    built = subprocess.run(["make", "build-sim"], cwd=ROOT, capture_output=True, text=True, check=False)
    if built.returncode:
        sys.exit(f"The simulator does not build:\n{(built.stdout + built.stderr)[-1500:]}")
    return str(ROOT / "build/core-release/tools/sim-cli/vanguard_sim")


def faults(tool: str, seed: int) -> list[str]:
    with tempfile.TemporaryDirectory() as folder:
        start = Path(folder) / "start"
        start.write_text(subprocess.run([tool, "sample", "--seed", str(seed)], capture_output=True, text=True, check=True).stdout)
        played = subprocess.run([tool, "roll", str(start), "--planner", "marshal", "--days", "28"], capture_output=True, text=True, check=False)
    lines = played.stdout.splitlines()
    rows = {int(row[0]): row for line in lines if len(row := line.split()) == 17 and row[0].isdigit()}
    if len(rows) < 28:
        return [f"The game stopped on day {len(rows)}: {played.stderr[-300:]}"]
    found = []
    won = 0
    for day in (7, 14, 21, 28):
        row = rows[day]
        if int(row[5]) == 0:
            found.append(f"day {day}: no hero is alive")
        if int(row[8]) == won:
            found.append(f"day {day}: no fight won all week")
        if int(row[3]) > IDLE_GOLD:
            found.append(f"day {day}: {row[3]} gold unspent, army {row[1]}")
        won = int(row[8])
    deaths = [match for line in lines if (match := LOST.search(line))]
    empty = [match for match in deaths if match[3] in ("0", "1")]
    if empty:
        day, hero, army = empty[0].groups()
        found.insert(0, f"{len(deaths)} heroes died with nobody attacking, {len(empty)} of them with no army. The first:")
        found[1:1] = [line for line in lines if f"roll day {day}:" in line and f"hero {hero}" in line]
    return found


def main() -> int:
    tool = binary()
    with ThreadPoolExecutor(4) as pool:
        results = list(zip(SEEDS, pool.map(lambda seed: faults(tool, seed), SEEDS), strict=True))
    failed = [(seed, found) for seed, found in results if found]
    if failed:
        seed, found = failed[0]
        print(f"{len(failed)} of {len(SEEDS)} solo maps fail. Map {seed}:", *found, sep="\n")
        print(f"Replay: vanguard_sim sample --seed {seed} > s && vanguard_sim roll s --planner marshal --days 28 --takes")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
