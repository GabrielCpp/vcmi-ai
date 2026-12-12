from __future__ import annotations

import json
import re
from pathlib import Path

ANSI = re.compile(r"\x1b\[[0-9;]*m")
DAY = re.compile(r"day (\d+):")
BATTLE = re.compile(r"battle at (\d+,\d+,\d+): attacker army (\d+) hero (\d+), defender army (\d+), we are side (\d)")
HERO = re.compile(r"battle hero (\d+) of (\w+):")
OVER = re.compile(r"battle over: side (\d) won")


def lines_of(path: Path) -> list[str]:
    return [ANSI.sub("", line) for line in path.read_text(errors="replace").splitlines()]


def vanguard_colours(folder: Path) -> list[str]:
    seats = json.loads((folder / "result.json").read_text()).get("seats", [])
    return [seat["player"] for seat in seats if seat["ai"] == "Vanguard"]


def games_in(folder: Path) -> list[Path]:
    if (folder / "result.json").exists():
        return [folder]
    return [sub for sub in sorted(folder.iterdir()) if sub.is_dir() and (sub / "result.json").exists()]
