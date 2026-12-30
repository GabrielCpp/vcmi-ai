from __future__ import annotations

import argparse
import json
from pathlib import Path

import pytest
from arena.config import (
    add_planner_args,
    effective_ai_seats,
    planner_cli_args,
    read_pack,
    vanguard_config_entries,
    write_vanguard_config,
)


def _parse(argv: list[str], *, days: int = 28) -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--days", type=int, default=days)
    add_planner_args(parser)
    return parser.parse_args(argv)


def test_bred_config_entries_and_file_roundtrip(tmp_path: Path) -> None:
    rivalry = tmp_path / "rivalry.txt"
    rivalry.write_text("keep=7\nlead=1200\n")
    args = _parse([
        "--planner", "bred",
        "--worth", "potential",
        "--beyond", "likeness",
        "--months", "500",
        "--turn-ms", "4000",
        "--buy-all",
        "--objective",
        "--rivalry", str(rivalry),
    ])
    entries = vanguard_config_entries(args)
    assert entries["planner"] == "bred"
    assert entries["worth"] == "potential"
    assert entries["beyond"] == "likeness"
    assert entries["months"] == "500"
    assert entries["turn_ms"] == "4000"
    assert entries["buy_all"] == "1"
    assert entries["objective"] == "1"
    assert entries["judged_day"] == "28"
    assert entries["rivalry"] == "keep=7,lead=1200"

    cfg = tmp_path / "vanguard.cfg"
    write_vanguard_config(cfg, entries)
    lines = dict(line.split("=", 1) for line in cfg.read_text().splitlines())
    assert lines == entries


def test_rolling_bred_omits_judged_day() -> None:
    args = _parse(["--planner", "bred", "--rolling"])
    entries = vanguard_config_entries(args)
    assert "judged_day" not in entries


def test_read_pack_rejects_unknown_keys(tmp_path: Path) -> None:
    pack = tmp_path / "bad.json"
    pack.write_text(json.dumps({"heroes": 4, "bogusKey": 1}))
    with pytest.raises(SystemExit):
        read_pack(pack)


def test_effective_ai_seats_routes_nullkiller_planner() -> None:
    assert effective_ai_seats(["Vanguard", "Nullkiller2"], "bred") == ["Vanguard", "Nullkiller2"]
    assert effective_ai_seats(["Vanguard", "Nullkiller2"], "nullkiller") == ["NullkillerBench", "Nullkiller2"]


def test_loan_plan_sets_config_and_cli_arg(tmp_path: Path) -> None:
    loan = tmp_path / "loan.txt"
    loan.write_text("2 mine 9 9 0\n")
    args = _parse(["--planner", "bred", "--loan-plan", str(loan)])
    entries = vanguard_config_entries(args)
    assert entries["loan_plan"] == "/arena/loan.txt"
    cli = planner_cli_args(args)
    assert "--loan-plan" in cli


def test_planner_cli_args_roundtrip() -> None:
    args = _parse([
        "--planner", "bred",
        "--worth", "tail",
        "--beyond", "likeness",
        "--months", "200",
        "--buy-all",
        "--itinerary",
    ])
    cli = planner_cli_args(args, force_rolling=True)
    reparsed = _parse(cli)
    assert reparsed.planner == "bred"
    assert reparsed.worth == "tail"
    assert reparsed.beyond == "likeness"
    assert reparsed.months == 200
    assert reparsed.buy_all is True
    assert reparsed.itinerary is True
    assert reparsed.rolling is True


def test_wave_planner_cli_roundtrip() -> None:
    args = _parse(["--planner", "wave", "--rounds", "8"])
    entries = vanguard_config_entries(args)
    assert entries["planner"] == "wave"
    assert entries["rounds"] == "8"
    cli = planner_cli_args(args)
    reparsed = _parse(cli)
    assert reparsed.planner == "wave"
    assert reparsed.rounds == 8
