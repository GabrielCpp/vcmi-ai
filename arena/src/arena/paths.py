from __future__ import annotations

import os
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
VAR = REPO / "var"
CORPORA = REPO / "data" / "corpora"
GAME_HOME = Path(os.environ.get("VANGUARD_GAME_HOME") or Path.home() / ".var/app/eu.vcmi.VCMI")


def default_build() -> Path:
    preferred = REPO / "build" / "vcmi"
    if preferred.exists():
        return preferred
    return REPO / "build"


def default_sim() -> Path:
    for candidate in (
        REPO / "build" / "core-release" / "tools" / "sim-cli" / "vanguard_sim",
        REPO / "build" / "core-debug" / "tools" / "sim-cli" / "vanguard_sim",
        REPO / "build" / "old-core-release" / "vanguard_sim",
    ):
        if candidate.exists():
            return candidate
    return REPO / "build" / "core-release" / "tools" / "sim-cli" / "vanguard_sim"


def default_deps() -> Path:
    preferred = VAR / "deps"
    if preferred.exists():
        return preferred
    return REPO / "deps"


def default_runs() -> Path:
    preferred = VAR / "runs"
    if preferred.exists():
        return preferred
    return REPO / "runs"


DEFAULT_BUILD = default_build()
DEFAULT_SIM = default_sim()
DEPS = default_deps()
RUNS = default_runs()
