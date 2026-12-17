from __future__ import annotations

import json
from pathlib import Path

from arena.gamelog import vanguard_colours
from arena.reading import read_arm, read_game
from arena.run import ending, fallen, last_day
from arena.series import seating


def test_seating_rotates_all_seats() -> None:
    ais = ["Vanguard", "Nullkiller2", "StupidAI"]
    assert seating(ais, 0) == ["Vanguard", "Nullkiller2", "StupidAI"]
    assert seating(ais, 1) == ["StupidAI", "Vanguard", "Nullkiller2"]
    assert seating(ais, 2) == ["Nullkiller2", "StupidAI", "Vanguard"]


def test_run_log_helpers(tmp_path: Path) -> None:
    rows = [
        {"Day": "1", "Player": "red", "Status": "0"},
        {"Day": "1", "Player": "blue", "Status": "0"},
        {"Day": "12", "Player": "red", "Status": "0"},
        {"Day": "12", "Player": "blue", "Status": "1"},
        {"Day": "14", "Player": "red", "Status": "0"},
        {"Day": "14", "Player": "blue", "Status": "1"},
    ]
    assert len(last_day(rows)) == 2
    assert fallen(rows) == {"blue": 12}

    log = tmp_path / "client.out"
    log.write_text("turn 1\nArena: a player won\n")
    assert ending(log) == "won"
    log.write_text("turn 28\nArena: day limit reached\n")
    assert ending(log) == "day limit"
    log.write_text("crash\n")
    assert ending(log) == "broken"


def test_read_game_and_arm(tmp_path: Path) -> None:
    game = tmp_path / "map1-a"
    game.mkdir()
    (game / "result.json").write_text(json.dumps({
        "ai": ["Vanguard", "Nullkiller2"],
        "seats": [
            {"seat": "0", "player": "red", "ai": "Vanguard"},
            {"seat": "1", "player": "blue", "ai": "Nullkiller2"},
        ],
    }))
    (game / "stats.csv").write_text(
        "Day;Player;ArmyStrength;NumberTowns;NumberHeroes;Income;MapExploredRatio;NumWinBattlesNeutral;NumBattlesPlayer;NumWinBattlesPlayer\n"
        "28;red;6000;3;4;3000;0.45;10;2;1\n"
        "28;blue;4000;2;3;2000;0.35;8;2;1\n"
    )
    (game / "client.out").write_text(
        "Vanguard red day 1: battle at 1,1,0: attacker army 5000 hero 1, defender army 2000, we are side 1\n"
        "Vanguard red battle over: side 0 won\n"
    )
    assert vanguard_colours(game) == ["red"]

    reading = read_game(game, 28, "Vanguard")
    assert reading is not None
    assert reading["share"] == 1.5
    assert reading["towns"] == 3
    assert reading["won"] == 1
    assert reading["lost"] == 1
    assert reading["fell"] == 1

    arm = read_arm(tmp_path, 28, "Vanguard")
    assert arm["games"] == 1
    assert arm["share"] == 1.5
    assert arm["towns"] == 3.0
