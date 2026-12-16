# Vanguard

Vanguard is an adventure-map AI for VCMI 1.7.5, written in C++20 with CMake.

| Folder | Holds |
|---|---|
| `core/` | Every decision, game-free, tested with GoogleTest in seconds |
| `plugin/` | The VCMI adapter, built inside VCMI's tree as the `Vanguard` target |
| `arena/` | Python scripts that play AI-only matches and series and score them |
| `docker/` | The recipe for the image `vcmi-ai-build` |
| `patches/` | Changes this repo needs in VCMI |
| `docs/design/adventure-ai.md` | The design record, with its revision log in section 5 |
| `docs/design/simulator.md` | The month simulator's design record, for the code under `core/include/vanguard/sim/` |

## Build and run in the container (load-bearing)

The host lacks VCMI's libraries, so every configure, build, test and game runs in the image `vcmi-ai-build`.
Build the image with `docker build -t vcmi-ai-build docker/`.
Mount this repo at `/work` and the VCMI source at `/vcmi` on every run.
The CMake caches in `build/` and `build-core/` hold those absolute paths, so any other mount breaks them.

Core tests, the fast loop:

```bash
docker run --rm -u "$(id -u):$(id -g)" -e CCACHE_DIR=/work/.ccache -v "$PWD:/work" -v /home/gabriel/Documents/workspace/vcmi:/vcmi:ro -w /work vcmi-ai-build sh -c 'cmake -S /work/core -B /work/build-core -G Ninja -DCMAKE_BUILD_TYPE=Debug -DGTEST_DIR=/vcmi/test/googletest && cmake --build /work/build-core && /work/build-core/vanguard_core_tests --gtest_brief=1'
```

The plugin, after `build/` was configured from `/vcmi` with `-DEXTRA_AI_DIR=/work/plugin`:

```bash
docker run --rm -u "$(id -u):$(id -g)" -e CCACHE_DIR=/work/.ccache -v "$PWD:/work" -v /home/gabriel/Documents/workspace/vcmi:/vcmi:ro -w /work vcmi-ai-build cmake --build /work/build --target Vanguard
```

A game, once the plugin is built:

```bash
python3 arena/run.py --map <map.vmap> --ai Vanguard Nullkiller2 --out runs/<name>
python3 arena/series.py --map <map.vmap> --ai Vanguard Nullkiller2 --out runs/<name>
```

`ladder.py --days 28` stops every game on day 28, and the ladder counts it as capped, not as a loss.
`arena/reading.py <arms...>` prints each arm's day-28 medians: army share, towns, hero fights won and lost, and deaths as defender.

`--planner bred` makes every Vanguard seat follow a bred month in place of the Kingdom.
`--planner chooser` makes every Vanguard seat pick its moves greedily each round from a rule-made plan.
`--planner nullkiller` runs Nullkiller2's own adventure code in every Vanguard seat, as the base Vanguard improves on.
With it, `--tune key=value,...` overrides Nullkiller2's settings, `--profile` picks another difficulty's settings, `--surrender <ratio>` lets a losing hero pay to keep its army, and `--battle-ai <name>` names the battle AI the seat fights with.
`--mod <dir>` loads and enables one more mod, such as MMAI's model mod unpacked under `deps/mods/mmai`. The runner mounts `deps/` at `/work/deps`, where a build with `-DENABLE_MMAI=ON -Donnxruntime_DIR=/work/deps/ort/lib/cmake/onnxruntime` finds onnxruntime's library.
`--months` caps the simulated months a bred turn plays. `--rounds`, on run.py and ladder.py, caps the times a bred turn looks and plans again in one day. `--turn-ms`, on run.py, ladder.py and `vanguard_sim roll`, sets the time a bred
turn may plan for, 6000 ms by default. `--cpu-shares` sets the docker CPU weight of the
game, so a match can run beside other work without taking its cores.
`run.py --starts` saves the start and each day's view of a bred seat under the run's `starts/` folder.
Each bred turn writes two lines to `client.out`. `holds` is the seat's morning and `expects` is the evening its plan counts on. Read them beside `stats.csv` to find the gold, troops or fights that did not arrive.
`build-core-release/vanguard_sim roll <start>` replays a saved start in the simulator and plans again every `--every` days, as a bred seat does in a match.
`roll --plans` prints each fogged morning's legs and promises, and the places taken and buildings built that day, in the game's own `plans` log format.
`build-core-release/vanguard_sim mornings <starts...> --leads` plans each saved morning with yesterday's plan carried and prints the general it names.
Beside each day's view, a bred seat saves `brief-<seat>-<day>.txt`, the plan it carried into that morning and the months its first round bred.
`mornings <beliefs...> --briefed` plans each saved morning from that carried plan with that many months, as the match turn did. `--fresh` drops the carried plan and `--months` sets another budget.
`mornings <start> --rolling --worth prospect --reckon every --orders` plans one saved morning the way a match turn does and prints each hero's legs and the fights the plan holds. `--ahead <days>` sets how far past the morning the plan looks, and `--toll` and `--sharpness` set the fight odds.
`build-core-release/vanguard_sim guards <start>` lists the guards the strongest hero could reach within `--days`, each with its odds and the prizes behind it.
`mornings --landfights` prints what the judged lands win, lose and kill under the plan.
`mornings --hiresplit` scores each morning's best plan with a hire today against a second breed that may not hire today.
`mornings --rivals 1,2,3` breeds the last morning once per seed and prints each plan's Capitol day, day-28 income and troops, and its worth per judging seed at three horizons.
`--beyond bare|likeness|truth` picks the land past the fog a bred seat judges its plans in. `truth` reads past the fog, so use it to measure only.
`--winding <x>`, on `roll` and `mornings` with `--beyond likeness`, makes each fog tile cost the usual step times x. It is for measurement only.
`--town-daily <gold>`, on any `vanguard_sim` command that loads a start, sets the daily gold of every free town in it. It is for measurement only.
`--worth army|lead|prospect|muster|output` picks what a bred seat judges a plan by: the sum of its hero armies, its strongest hero, its strongest hero plus what two weeks of its income buy, every hero and garrison plus that income, or every hero and garrison after the towns build and buy alone for two more weeks.
A bred seat's horizon ends on `--days`. `--rolling` gives it the two-week rolling horizon instead.
`--breeder neighbourhood|flow|sweep`, on run.py and ladder.py, picks the breeder a bred seat plans with. `sweep` tries each unbuilt building at the head of each town's queue after the search.
`--buy-all`, on run.py, ladder.py, `roll` and `mornings`, makes a bred seat buy every troop its towns can pay for each day before it builds, and plan with that.
`--alone-dwellings`, on run.py, ladder.py, `roll` and `mornings`, makes the potential worth sell each held dwelling's weekly stock to the nearest town in the weeks it plays alone.
`--home <w>` counts a troop in a town garrison at that share of its strength under `--worth potential`, 1 by default.
`--objective`, on run.py, ladder.py and `roll`, makes a bred seat hold one objective across days: a free town, a troop delivery or a dwelling. `client.out` logs each ruling as `objective opened|held|done|lost|dangerous|beaten`.
`--build <dir>` runs the plugin from another build tree, such as a copy of `build/` made while a series uses the first.

The scripts start the container themselves and read the game data from the VCMI flatpak under `~/.var/app/eu.vcmi.VCMI`.
`run.py --map <save.vsgm1>` loads a VCMI save and plays on from it, every seat an AI. With `--days <save day + 1> --starts`, it writes the saved kingdom as a Vanguard view.
`--save-days <days...>`, on run.py and ladder.py, saves the game as `day<N>.vsgm1` at the start of each Vanguard seat's turn on those days, under the run's `data/vcmi/Saves`. It works under `bred` and `nullkiller` alike.
`ladder.py --saves <ladder folder> --save-day <N>` plays every game on from those saves, under any `--planner`. It is for measurement.
`arena/corpus.py --saves <autosave folder> --map <map>` files a game the operator played under `corpora/`, with its saves, a view per day and `curve.tsv`, their kingdom by day.
`run.py --debug` runs the game under gdb and prints every thread's stack on a crash.

## Where the C++ skills do not apply here

- The repo has no `CMakePresets.json`, `.clang-format` or `.clang-tidy`, and the image has no clang tools. The closing commands are the core tests and the plugin build above.
- There is no sanitizer build.
- `plugin/` follows VCMI's style and headers: tabs, Allman braces, `StdInc.h` as the precompiled header, `DLL_EXPORT` entry points. VCMI's tree sets hidden visibility.
- The worker in `plugin/` runs on VCMI's task pool, not a `std::jthread`. It holds `CGameState::mutex` shared while it reads the game, because VCMI requires that lock. It releases the lock while it waits for the game to answer.

## core/ stays game-free (load-bearing)

`core/` includes no VCMI header and links the standard library alone.
The game reaches the core through the ports `vanguard::View`, `Commands` and `Game` in `core/include/vanguard/game.h`.
Core tests drive the ports with the scripted fake in `core/tests/scripted_game.h` and the `play()` helper in `core/tests/play.h`.
A rule lands in `core/` with its test, and the plugin changes only to feed it.

## The game's threads (load-bearing)

VCMI calls the AI on the thread that applies game changes.
A command that waits for its result inside such a call waits on itself.
Every callback in `plugin/` therefore records its query and hands the answer to `later()`, which runs on the worker.

## VCMI is read-only

The VCMI source sits in `/home/gabriel/Documents/workspace/vcmi`, at 1.7.5 plus the patches in `patches/`, committed there as one commit each.
Never edit that checkout.
A change VCMI needs becomes a new patch file in `patches/`, named for what it enables, and the user applies it.

## The design record

A change to a part, rule or invariant in the design adds the next `R<n>` entry to the revision log in section 5.
The entry names the sections it changes and lands in the same commit as the code.

## Outputs

`build/`, `build-trial/`, `build-core/`, `runs/` and `.ccache/` are outputs that git ignores.
Never edit them by hand.
