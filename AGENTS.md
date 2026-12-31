# Vanguard

Vanguard is an adventure-map AI for VCMI 1.7.5, written in C++20 with CMake.

| Folder | Holds |
|---|---|
| `libs/domain/` | Game-free domain values, `View`/`Commands`/`Game` ports, `Planner`, books, bestiary, regroup, outfit, passage (`vanguard_domain`) |
| `libs/sim/` | Month simulator engine: atlas, position, rulebook, odds, growth, start, beyond, land, campaign, worth (`vanguard_sim`) |
| `libs/bridge/` | Simulator to `Game` port bridge and offline replay: herald, stage, trial (`vanguard_bridge`) |
| `libs/planners/` | Independent planner libraries: `kingdom`, `bred`, `chooser`, `marshal`, `wave` |
| `tools/sim-cli/` | Offline `vanguard_sim` CLI, one file per subcommand |
| `plugins/` | VCMI host plugins (`-DEXTRA_AI_DIR=/work/plugins`): `vanguard`, `nullkiller-bench`, `battle-bench`, `vcmi-telemetry` |
| `arena/` | Python package (`src/arena/`) for running and scoring AI matches, plus `experiments/` and `tests/` |
| `data/corpora/` | Tracked human play maps and kingdom curves |
| `docker/` | Recipe for the `vcmi-ai-build` image |
| `patches/` | Changes this repo needs in VCMI |
| `docs/architecture/target.md` | Target layout and compiler-enforced dependency graph |
| `docs/design/adventure-ai.md` | Adventure AI design record, with its revision log in section 5 |
| `docs/design/simulator.md` | Month simulator design record |
| `docs/cli.md` | Full CLI flag reference for `arena` and `vanguard_sim` |

## Build and run in the container (load-bearing)

The host lacks VCMI's libraries, so every C++ configure, build, test and game runs in `vcmi-ai-build`.
Build the image with `docker build -t vcmi-ai-build docker/`.
Mount this repo at `/work` and the VCMI source at `/vcmi` on every run.
CMake caches hold those absolute paths, so any other mount breaks them.

Common targets live in `Makefile`:

```bash
make test-core      # build libs/ + tools/sim-cli/ into build/core-debug and run GoogleTest
make build-sim      # release build of vanguard_sim into build/core-release
make build-plugins  # build Vanguard, NullkillerBench and VanguardBattle into build/vcmi
make test-arena     # run pytest on arena/tests
make lint-arena     # run ruff on arena/
make check          # run test-core, test-arena and lint-arena
```

Configuring a fresh VCMI plugin build tree passes `-DEXTRA_AI_DIR=/work/plugins` against `/vcmi`.
To enable MMAI, add `-DENABLE_MMAI=ON -Donnxruntime_DIR=/work/deps/ort/lib/cmake/onnxruntime`.

Running matches:

```bash
PYTHONPATH=arena/src python3 -m arena.run --map <map.vmap> --ai Vanguard Nullkiller2 --out var/runs/<name>
PYTHONPATH=arena/src python3 -m arena.series --map <map.vmap> --ai Vanguard Nullkiller2 --out var/runs/<name>
PYTHONPATH=arena/src python3 -m arena.ladder --maps <maps...> --ai Vanguard Nullkiller2 --out var/runs/<name>
```

See `docs/cli.md` for all `arena` and `vanguard_sim` flags.

## Where the C++ skills do not apply here

- The repo has no `CMakePresets.json`, `.clang-format` or `.clang-tidy`, and the image has no clang tools. The closing commands are `make test-core` and `make build-plugins`.
- There is no sanitizer build.
- `plugins/` follows VCMI's style and headers: tabs, Allman braces, `StdInc.h` as the precompiled header, `DLL_EXPORT` entry points. VCMI's tree sets hidden visibility.
- The worker in `plugins/vanguard/` runs on VCMI's task pool, not a `std::jthread`. It holds `CGameState::mutex` shared while it reads the game, and releases the lock while waiting for answers.

## Compiler-enforced boundaries (load-bearing)

`libs/` and `tools/sim-cli/` include no VCMI header and link only the standard library and allowed sibling targets:

- `vanguard_domain` links nothing.
- `vanguard_sim` links `vanguard_domain` only.
- `vanguard_bridge` links `vanguard_domain` and `vanguard_sim`.
- `vanguard_planner_kingdom` links `vanguard_domain` only.
- `vanguard_planner_bred`, `vanguard_planner_chooser`, `vanguard_planner_marshal`, and `vanguard_planner_wave` link `vanguard_domain`, `vanguard_sim`, and `vanguard_bridge`, never each other or `kingdom`.
- `Vanguard` plugin never links Nullkiller2 or BattleAI. Those live in `plugins/nullkiller-bench/` (`NullkillerBench`) and `plugins/battle-bench/` (`VanguardBattle`).

The game reaches the domain through `vanguard::View`, `Commands`, and `Game` in `libs/domain/include/vanguard/game.h`.
A rule lands in `libs/` with its test, and `plugins/vanguard/` changes only to feed it.

## The game's threads (load-bearing)

VCMI calls the AI on the thread that applies game changes.
A command that waits for its result inside such a call waits on itself.
Every callback in `plugins/vanguard/` records its query and hands the answer to `later()`, which runs on the worker.

## VCMI is read-only

The VCMI source sits in `/home/gabriel/Documents/workspace/vcmi`, at 1.7.5 plus the patches in `patches/`, committed there as one commit each.
Never edit that checkout.
A change VCMI needs becomes a new patch file in `patches/`, named for what it enables, and the user applies it.

## Falsifiable Strategy Tests (load-bearing)

A strategy change may not chase a single-map metric with hardcoded `if` thresholds (`day <= N`, `income < X`, `dist <= Y`, ad-hoc multipliers).
Before landing any planner rule change, run `make test-generality` and verify all three falsifiable checks:

1. **Beat random selection:** on the offline views, the planner's chosen targets/zones must strictly beat a deterministic uniform-random baseline drawn from the same feasible set. If random selection ties or wins, the strategy is invalid or overfit.
2. **Parameters must matter (ablation/sensitivity):** varying the strategy's own parameters (for example `caution`, `strikeBar`, `maxZoneDpDepth`, `sweepDepth` in `WaveOptions`, i.e., what the hero seeks) must change the chosen actions or targets. A dead parameter proves hardcoded guards have hijacked the planner.
3. **Held-out generalization:** do not tune constants on the same single map used to diagnose a failure. Validate on held-out views or maps before keeping a rule.

## The design record

A change to a part, rule or invariant in the design adds the next `R<n>` entry to the revision log in section 5.
The entry names the sections it changes and lands in the same commit as the code.

## Outputs

`build/`, `var/`, `runs/`, `.ccache/`, and `deps/` are outputs that git ignores.
All CMake build trees live under `build/` (`build/vcmi`, `build/core-debug`, `build/core-release`, and snapshots). Never edit generated outputs by hand.
