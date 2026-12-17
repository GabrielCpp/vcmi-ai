# Arena and Simulator CLI Reference

## Arena commands

Run commands with `PYTHONPATH=arena/src python3 -m arena.<cmd>` (or after `pip install -e arena`, via `arena-run`, `arena-series`, `arena-ladder`, `arena-reading`, `arena-corpus`).

### Match runners

- `python3 -m arena.run --map <map.vmap|save.vsgm1> --ai Vanguard Nullkiller2 --out var/runs/<name>`
- `python3 -m arena.series --map <map.vmap> --ai Vanguard Nullkiller2 --out var/runs/<name>`
- `python3 -m arena.ladder --maps <maps...> --ai Vanguard Nullkiller2 --out var/runs/<name>`
- `python3 -m arena.reading <arms...>` prints each arm's medians: army share, towns, hero fights won and lost, and deaths as defender.
- `python3 -m arena.corpus --saves <autosave folder> --map <map>` files a played game under `data/corpora/`, with its saves, a view per day, and `curve.tsv`.

### Planner and match flags

`arena.run` writes every planner setting into `<run>/vanguard.cfg` and passes `VANGUARD_CONFIG=/arena/vanguard.cfg` to VCMI. Individual `VANGUARD_*` environment variables override file keys.

- `--planner kingdom|bred|chooser|nullkiller`: picks the planner for Vanguard seats. `nullkiller` routes Vanguard seats to the separate `NullkillerBench` plugin.
- `--tune key=value,...`, `--profile <difficulty>`, `--surrender <ratio>`, `--battle-ai <name>`: configures `NullkillerBench` seats.
- `--mod <dir>`: loads an extra VCMI mod, such as `deps/mods/mmai`.
- `--months`, `--rounds`, `--turn-ms`: caps bred planning budget (6000 ms default).
- `--beyond bare|likeness|truth`: sets the land past the fog (`truth` is measurement-only).
- `--worth army|lead|prospect|muster|output|potential|tail`: sets the plan worth function.
- `--breeder neighbourhood|flow|sweep`: selects the breeder variant.
- `--rolling`, `--buy-all`, `--alone-dwellings`, `--home <w>`, `--objective`, `--itinerary`, `--general strongest|bred`: bred turn options.
- `--starts`: writes starting views and daily beliefs (`brief-<seat>-<day>.txt`) under `<run>/starts/`.
- `--save-days <days...>`: saves `day<N>.vsgm1` under `<run>/data/vcmi/Saves`.
- `ladder --saves <folder> --save-day <N>`: resumes games from saved mornings.
- `--build <dir>`: runs VCMI from another build tree (defaults to `var/build/vcmi`, falling back to `build/`).
- `--cpu-shares <n>`: sets the Docker CPU weight.
- `--debug`: runs under `gdb` and prints every thread's backtrace on crash.

### Experiment scripts

Experiment and calibration scripts live under `arena/experiments/` and run with `PYTHONPATH=arena/src`:

- `battles.py`, `fit_rivals.py`, `forecast.py`, `holdings.py`, `trial.py`, `uses.py`
- `evolve.py`, `search_scorer.py`, `scorers/`, `queue.sh`, `duel-maps.md`

## Offline simulator CLI (`vanguard_sim`)

Built at `var/build/core-debug/tools/sim-cli/vanguard_sim` (or `core-release`).

- `sample`, `describe`, `play`, `way`, `strikes`: generate or inspect starts, paths, and rival strikes.
- `breed <start>`: breeds a month offline.
- `replay <start>`: replays logged real-game orders in the simulator.
- `roll <start> [--every <n>] [--plans]`: replays a saved start with periodic replanning.
- `mornings <starts...> [--leads] [--briefed] [--fresh] [--orders] [--landfights] [--hiresplit] [--rivals 1,2,3] [--rolling] [--worth <w>] [--reckon every|last] [--ahead <days>]`: replays and diagnoses saved mornings.
- `misses <beliefs...>`: prints forecast holds and ahead lines across mornings.
- `guards <start> [--days <n>]` and `reach <start>`: lists reachable guards with fight odds and prizes behind them.
- Measurement-only flags: `--winding <x>` (fog step cost multiplier under `likeness`) and `--town-daily <gold>` (free town daily gold override).
