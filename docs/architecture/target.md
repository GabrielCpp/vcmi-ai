# Target Repository Architecture

This document defines the target repository layout and dependency rules for Vanguard.

## Target tree

```text
vcmi-ai/
├── libs/                         # Game-free C++20 libraries (standalone CMake root)
│   ├── CMakeLists.txt
│   ├── domain/                   # types, goldValue, game ports, planner interface, books, bestiary, regroup, outfit, passage
│   ├── sim/                      # month simulator: army, start, atlas, position, rulebook, odds, growth, sightings, rivalry, hazard, morning, beyond, land, campaign, worth, legs
│   ├── bridge/                   # game-port bridge and offline replay: herald, stage, trial
│   └── planners/                 # independent planner implementations
│       ├── kingdom/              # sight, judgement, intent, kingdom, foresight
│       ├── bred/                 # breeder, objective, campaigner
│       ├── chooser/              # scorer, chooser
│       ├── marshal/              # economy, marshal (goal-tree, relay chaining, magic routing)
│       └── wave/                 # choke-zone DAG dynamic programmer and spanning-tree cohort-wave planner
├── tools/
│   └── sim-cli/                  # offline vanguard_sim CLI split by subcommand
├── plugins/                      # VCMI host plugins (-DEXTRA_AI_DIR=/work/plugins)
│   ├── CMakeLists.txt
│   ├── vcmi-telemetry/           # BattleLog, Keepsake shared by VCMI host plugins
│   ├── vanguard/                 # VanguardAI, Config, VcmiGame, Survey, Mechanics, Troops, Outfit, Foes, Busy, Handover
│   ├── nullkiller-bench/         # NullkillerBench plugin (Seasoned, Tuning)
│   └── battle-bench/             # VanguardBattle battle-AI plugin
├── arena/                        # Python package for match running, reporting, and experiments
│   ├── pyproject.toml
│   ├── src/arena/                # config, gamelog, reading, run, series, ladder, corpus
│   ├── experiments/              # battles, evolve, fit_rivals, forecast, holdings, search_scorer, trial, uses, queue.sh, duel-maps.md, scorers/
│   └── tests/
├── data/
│   └── corpora/                  # tracked human play maps and curves (saves/ and views/ ignored)
├── docker/
├── patches/
├── docs/
│   ├── architecture/             # target.md
│   ├── design/                   # adventure-ai.md, simulator.md
│   ├── notes/                    # manual-digest.md, my-play.md
│   └── cli.md                    # CLI flag reference for arena and vanguard_sim
├── build/                        # single gitignored build root (vcmi/, core-debug/, core-release/, snapshots)
└── var/                          # gitignored runtime outputs (runs/, deps/)
```

## Allowed C++ dependency edges

```text
vanguard_domain (stdlib only)
  ├── vanguard_planner_kingdom (links vanguard_domain)
  └── vanguard_sim (links vanguard_domain)
        └── vanguard_bridge (links vanguard_domain, vanguard_sim)
              ├── vanguard_planner_bred (links vanguard_domain, vanguard_sim, vanguard_bridge)
              ├── vanguard_planner_chooser (links vanguard_domain, vanguard_sim, vanguard_bridge)
              ├── vanguard_planner_marshal (links vanguard_domain, vanguard_sim, vanguard_bridge)
              └── vanguard_planner_wave (links vanguard_domain, vanguard_sim, vanguard_bridge)
```

Host targets:

- `vanguard_sim_cli` links `vanguard_domain`, `vanguard_sim`, `vanguard_bridge`, `vanguard_planner_bred`, `vanguard_planner_chooser`, `vanguard_planner_wave`. It never links `vanguard_planner_kingdom` or `vcmi`.
- `Vanguard` links `vcmi`, `vcmi_telemetry`, `vanguard_domain`, `vanguard_sim`, `vanguard_bridge`, `vanguard_planner_kingdom`, `vanguard_planner_bred`, `vanguard_planner_chooser`, `vanguard_planner_marshal`, `vanguard_planner_wave`. It never links Nullkiller2 or BattleAI.
- `NullkillerBench` links `vcmi`, `vcmi_telemetry`, and Nullkiller2 sources. It never links `vanguard_*`.
- `VanguardBattle` links `vcmi` and BattleAI sources.

## Invariants

1. Every library under `libs/` includes no VCMI header and links only the standard library and allowed sibling targets above.
2. `vanguard_sim` never includes headers from `kingdom`, `bred`, `chooser`, or `bridge`.
3. `vanguard_planner_bred`, `vanguard_planner_chooser`, and `vanguard_planner_kingdom` never include each other.
4. No folder uses catch-all names (`utils`, `helpers`, `shared`, `common`, `misc`).
5. Plugin configuration loads from a single `Config` parser supporting both `VANGUARD_CONFIG=<file>` and `VANGUARD_*` environment overrides.
6. Existing untracked root artifacts (`runs/`, `build*`, `deps/`, `docs/*.pdf`) remain untouched and gitignored until removed manually by the operator.
