# Corpus Play Styles and Mechanics Audit

Six human games in `data/corpora/` show how the operator beats Nullkiller2 at Rook difficulty and above.
Daily `belief-0-*.txt` snapshots and `stats.csv` logs sit in `runs/corpus/` on the local machine for `s1850702`, `s8776565`, and `Shattered_Odys`, and on `gabriel-macos` for `Barren_Reverie`, `Dire_Bounty`, and `Silver_Crucibl`.
The operator reports losing to Nullkiller2 when Nullkiller2 surprises the General with a stronger army.
Mechanics facts below come from `docs/notes/manual-digest.md`, `docs/notes/my-play.md`, `runs/goal/marshal/v12-18`, `plugins/vanguard/`, `libs/`, and Nullkiller2 at 1.7.5.

## Six-Game Corpus Overview

| Game | Size | Days read | End or peak army vs AI avg | Heroes d56 / end | Towns d28 / end | Dwellings d28 / end | PvP fights |
|---|---|---|---|---|---|---|---|
| `2026-12-13_15-43_ppmap_s1850702` | 36x36x2 | d1..59, stats d1..60 | 283k d56 vs 24k | 4 / 5 | 5 / 5 | 4 / 7 | 20 |
| `2026-12-16_23-15_Silver_Crucibl` | 36x36x2 | d2..43 | 121k d43 vs 36k | 2 / 2 | 1 / 2 | 0 / 0 | 17 |
| `2026-12-13_16-59_ppmap_s8776565` | 144x144x2 | d61..105, stats d1..91 | 921k d91 vs 415k | 4 / 6 | 3 / 7 | 5 / 20 | 12 |
| `2026-12-16_16-53_Barren_Reverie` | 144x144x2 | d2..118 | 1.94M d118 vs 1.9k | 3 / 5 | 1 / 4 | 10 / 48 | 15 |
| `2026-12-16_19-27_Dire_Bounty` | 144x144x2 | d2..124 | 1.80M d124 vs 0 | 3 / 4 | 2 / 21 | 8 / 44 | 29 |
| `2026-12-19_13-32_Shattered_Odys` | 144x144x2 | d1..120, Conflux win | 2.87M d120 vs 0 | 5 / 7 | 2 / 15 | 13 / 60 | 42 |

## Eleven Unconsidered Play Styles

### 1. Map-size and contact-tempo adaptation

Small 36x36 maps compress into immediate PvP.
`Silver_Crucibl` keeps one hero from d8 to d27, fights 3 PvP battles by d7, fights 17 PvP vs 8 neutral battles by d42, and trades 300 gold total.
`s1850702` takes 4 towns and fights 8 PvP battles by d14.

XL 144x144 maps invert that pacing.
All four XL games match or trail AI army through d28 while investing in growth and tech.
Army ratios at d28 read 48k vs 71k in `Barren_Reverie`, 54k vs 75k in `Dire_Bounty`, 38k vs 82k in `s8776565`, and 70k vs 77k in `Shattered_Odys`.
Those games then overtake AI army by 2x to 5x between d56 and d98.
Measured ratios reach 815k vs 161k, 831k vs 434k, 1.14M vs 350k, and 1.94M vs 2k.
Vanguard runs one fixed roadmap regardless of map size or expected contact day.

### 2. Town-parked vault hero and rare bulk handovers

Every corpus game parks a low-level hero permanently inside town as a vault and guardian.

- `Barren_Reverie` `H7899`: 93 of 97 days in town, peak 344k.
- `Dire_Bounty` `H5572`: 94 of 100 days in town, peak 529k. `H5571`: 64 of 64 days.
- `s8776565` `H7924`: 45 of 45 days in town, peak 90k. `H4939`: 41 of 45 days, peak 140k.
- `Silver_Crucibl` `H742`: 15 of 16 days in town, peak 40k.
- `s1850702` `H678`: 15 of 21 days in town, peak 103k. `H680`: 17 of 24 days, peak 29k.
- `Shattered_Odys` `H7872`: 71 of 92 days in town, peak 282k. `H5062`: 65 of 75 days, peak 25k.

The vault holds reserves and slow or off-faction stacks behind castle walls.
The General runs multi-week excursions lasting up to 19 days in `Silver_Crucibl`, 21 days in `Dire_Bounty`, 45 days in `Shattered_Odys`, and 65 days in `Barren_Reverie`.
Reinforcements arrive in 3 to 14 bulk handovers per game.
Examples include 283k on d64 of `Barren_Reverie`, 115k on d43 of `Dire_Bounty`, and 230k on d70 of `Shattered_Odys`.
Vanguard runs daily courier churn instead and records 3,932 town visits across 18 duels vs 1,527 for Nullkiller2.

### 3. Lean roster with two to three disjoint fighting fronts

XL games run 2 to 5 heroes through d56 and 4 to 7 heroes late.
They spend 40% to 68% of the AI total `MovementPointsUsed`.
Totals read 1.52M vs 2.75M in `Dire_Bounty`, 1.79M vs 2.64M in `Barren_Reverie`, 1.31M vs 3.20M in `s8776565`, and 1.79M vs 2.90M in `Shattered_Odys`.
Those same games win 32% to 122% more neutral fights: 68 vs 34, 66 vs 45, 67 vs 50, and 82 vs 37.

Secondary heroes act as self-sufficient fighters rather than mules.

- `Barren_Reverie` `H8018`: lv 18, peak 105k, median speed 10, 2,552 MP, 0 of 117 days in town.
- `Dire_Bounty` `H5560`: lv 21, peak 435k, `Town Portal` and `Fly`, might 3.87, mana 200.
- `s8776565` `H7925`: lv 19, peak 391k, might 3.11, mana 130.
- `Shattered_Odys` `H7878`: lv 21, peak 459k, `TP`, `DD`, `View Air`, `View Earth`, might 3.11, mana 170.
- `Shattered_Odys` `H7885`: lv 18, peak 209k, `TP`, `DD`, `Water Walk`, mana 285.

Top fighters partition disjoint sectors and clear local clusters for 2 to 13+ days before shifting.
Median separation between the top two fighters is 73.6 tiles in `Barren_Reverie` with 12% of days under 15 tiles.
`Dire_Bounty` averages 47.0 tiles median with 11% under 15 tiles.
`Shattered_Odys` averages 48.0 tiles median with 3% under 15 tiles.

### 4. Week-1 Castle and mid-to-high dwelling rush

Four of five day-1 games finish Citadel on d3 to d5, Castle on d5 to d7, and T3 to T6 dwellings inside Week 1.
`Shattered_Odys` builds T3 on d2, Citadel on d3, Town Hall on d4, Castle on d5, T4 on d6, and T2 upgrade on d7.
Those games defer Marketplace to d8-d9, City Hall to d9-d14, and Capitol to d16-d24.
Vanguard schedules City Hall and Marketplace ahead of Citadel and pushes Castle and T5-T6 into Week 2 or later.

### 5. Dwelling-snowball, town-snowball, or hybrid scaling

The operator matches the growth engine to the map layout.
`Barren_Reverie` holds 1 town until d65 and grows external dwellings from 5 on d7 to 10 on d28, 18 on d56, and 48 on d118.
`Dire_Bounty` captures abundant towns from 2 on d28 to 7 on d42, 16 on d84, and 21 on d124 with 46.5k income and 9 MG4s.
`Shattered_Odys` combines both sources and reaches 60 dwellings, 15 towns, and 37.8k income by d120.

### 6. Active `third-upgrades` mod scaling

All five games reaching week 3 build `third-upgrades` structures.
Counts reach 18 in `Dire_Bounty` starting d18, 14 in `Barren_Reverie` starting d29, 4 in `Silver_Crucibl` starting d31, and 11 in `Shattered_Odys` starting d48.
Armies field third-upgrade stacks on 105 of 123 days in `Dire_Bounty`, 58 of 117 days in `Barren_Reverie`, 45 of 45 days in `s8776565`, and 61 of 120 days in `Shattered_Odys`.

Belief files expose key building rules from `third-upgrades`.
`third-upgrades:extraCapitol` is a zero-cost auto-unlock triggered by Castle plus upgraded T6.
`third-upgrades:dwellingUp2Lvl7` costs 40k gold plus 20 of each rare resource and produces units worth 26,300 vs 8,776 for upgraded T7.
`dwellingUp2Lvl2`, `Lvl3`, and `Lvl6` raise Castle unit value by 34% to 51%: 184 to 278, 448 to 675, and 2,100 to 2,820.
Vanguard gates lower-tier upgrades behind `allTroops + 15000` and never saves resources for `dwellingUp2Lvl7`.

### 7. Speed-pure field armies with faction purity as a soft tradeoff

The General keeps high movement speed by offloading slow stacks to the vault or scouts.

- `Barren_Reverie` `H7893`: 0 of 117 mixed-faction days, median speed 7, median MP 2,160.
- `Silver_Crucibl` `H607`: 0 of 42 mixed-faction days, median speed 6.
- `s1850702` `H668`: 2 of 40 mixed-faction days, median speed 5.
- `Shattered_Odys` `H7748`: median speed 8 vs speed 3 to 4 on late scouts `H4752`, `H5062`, and `H5959`.

`Shattered_Odys` mixes factions on 75 of 120 days for `H7748` and 96 of 111 days for `H7878` when morale or high-tier power compensates.
Army assembly should weigh speed and morale-adjusted power together instead of imposing a hard faction ban.
In `v12-18`, Vanguard fought 2,500 of 14,589 stacks at negative morale, or 17.1%.
In `bet2-b3-18`, negative morale climbed to 35.2% of stacks, including `-3` morale on 6 of 7 stacks of a level-31 General.

### 8. Early Mage Guild 3-4 plus multi-hero mobility casters

Mage Guilds reach levels 2 to 4 in Weeks 2 to 3.
`Barren_Reverie` builds them on d14, d15, and d16.
`Silver_Crucibl` builds MG2 on d12 and MG3 on d15.
`Shattered_Odys` builds MG2 on d14, MG3 on d15, and MG4 on d19.
Captured towns repeat Mage Guilds: `Dire_Bounty` finishes with 19 MG1, 14 MG2, 12 MG3, and 9 MG4, while `Shattered_Odys` finishes with 12 MG1, 8 MG3, 5 MG4, and 4 MG5.
Two to three fighting heroes carry `Town Portal`, `Fly`, or `Dimension Door` with 170 to 460 mana and might 3.0 to 11.1.

### 9. Zero Week-1 to Week-3 market dumping

All six corpus games record 0 gold traded on day 7.
`Shattered_Odys` keeps gold traded at 0 through day 21, holding 14M/12S/12C/20G at d14 and 9M/9S/6C/38G at d21.
Its first trade on d28 sells only excess wood (-35) and ore (-21), never rare resources.
In `v12-18`, Vanguard dumps rare stocks by day 14 and keeps median 3 crystal, 2 gems, 2 mercury, and 5 sulfur vs Nullkiller2 medians of 21, 17, 20, and 20.

### 10. Universal scouting-spell network

In `Shattered_Odys`, 5 of 7 heroes learn `View Earth`.
All three fighting heroes carry `View Earth`, `View Air`, and `Visions` alongside `Town Portal` and `Dimension Door`.
On d87 to d88, `H7748` jumped from `(5,39,0)` to `(58,132,0)` in one day via `Town Portal` when a town was threatened.
Vanguard never casts `View Air`, `View Earth`, or `Visions`.

### 11. General-ambush avoidance

The operator loses when Nullkiller2 surprises the General with a stronger army.
In `Shattered_Odys`, the human lost one small hero fight on d55 for -11.8k army and survived a -271k decisive clash on d99 that lifted `H7748` from level 24 to 26.
Vanguard suffers the same failure mode at scale: 42.3k per game L4+ defensive losses in `bet2-b3-18` and a 1.0% defensive PvP win rate across `v6..B3`.
Preventing ambushes requires enemy threat tracking, scouting spells, Town Portal retreats, and reserves behind Castle walls.

## Active Arena Ruleset and Mechanics Baseline

Arena matches on `gabriel-macos` run with preset `default` and five active mods.

- `hota`: Cove faction, Cannon, Interference, Spell Research, `lessrandomstart`, and HotA balance updates.
- `wake-of-gods`: commanders, stack experience, stack artifacts, level-8 units, creature banks, artifacts, and map objects.
- `third-upgrades`: HotA and WoG compatibility plus third-tier creature upgrades and new creatures.
- `new-old-spells-plus` and `vcmi-extras`: adventure helpers, extended lobby, and quick exchange.

Vanguard does not yet model Commanders, Stack Experience, Stack Artifacts, Third Upgrades, or HotA Spell Research.
Vanguard also lacks cluster or sector planning, planner-level morale and speed optimization, adventure scouting and mobility spells such as `Dimension Door`, `View Air`, `View Earth`, and `Visions`, and visits to Hill Forts, Universities, Seer's Huts, Keymaster Tents, and Town Artifact Merchants.

Executor-side filtering does not substitute for planner-level army design.
In `fix-mech-18` (`R112` and `R113`), `protectArmy` in `regroup` and `Troops.cpp` caused courier split-brain loops without fixing morale.
Zero-transfer `carry/100d` rose from 99.9 to 121.9, `handover/100d` rose from 16.4 to 23.2, `explore` dropped 25%, and negative morale moved from 17.1% to 17.2%.
`R114` reverted `protectArmy` so morale and speed composition move into the planner and simulator instead.

Nullkiller2 leaves seven concrete openings for fair play.

1. `TacticalAdvantageEngine` returns `1.0f`, and combat spells do not enter danger or loss formulas.
2. `ArmyManager::getBestArmy` never checks slowest-unit speed, so the main hero drags speed 3-4 walkers.
3. `useHeroChain` shuts off after the first non-main task, drops chains over 1 turn, comments out `DwellingActor`, and excludes `Town Portal` from multi-turn chains.
4. Nullkiller2 never casts `Dimension Door`, `View Air`, `View Earth`, or `Visions`, comments out `StayAtTownBehavior`, and ignores Spell Research.
5. `BuildAnalyzer` skips Day-7 growth deadlines and ignores external Trading Posts, Universities, Black Markets, and Grail digging.
6. Nullkiller2 never surrenders and scores 0 for several major artifact bonuses including immunities, free shooting, and full mana regeneration.
7. Source defects include dropped `recruitHero` tasks in `GatherArmyBehavior.cpp`, inverted `minElementByFun` upgrade picks in `ArmyManager.cpp`, and a self-dividing `rightUnitPower` bug in `ArmyManager.cpp`.

## Corpus Evaluation Plan

Leave `2026-12-15_22-03_Lost_Wastes_(3` untouched until that 180x180 game finishes, then ingest it if it tests 180-map macro play.
Run periodic Vanguard vs Nullkiller2 comparisons from the red seat on the tracked 36x36 and 144x144 corpus maps.
That checks economy, dwelling, scouting, and hero-role changes across map sizes rather than only on 72x72 duels.
