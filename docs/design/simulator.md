# The month simulator

This note designs a fast, game-free model of one month on the adventure map.
Vanguard plans in it, and offline tools breed plans in it.

Disclosure: I wrote the existing planner and had read it before this note.
Each part and concept below was checked against the test "would I have named this from the problem alone".
The design decisions that reached me from the request are listed as claims in section 1b.

## 1. Problem

**Who feels it.** A player who faces Vanguard meets heroes that stay at level 3 and never cast a spell.
A stock opponent's best hero reaches level 5 or 6 in the same month.
Vanguard picks each move from a seven-day view of income, so a payoff that takes weeks never looks good.

**Who else feels it.** The person who improves Vanguard waits 12 minutes for six matches.
The result moves by 0.2 with nothing changed, so two plans cannot be told apart.

**Why chain.**

1. The player wants an opponent that is hard because it plays well. (stated)
2. Playing well over a month means committing to a hero and growing it. (stated: "Heroes are either good at spellcasting or good at fighting... The strategy start there")
3. A commitment is only found by comparing whole months, not single moves. (inferred from 2)
4. Whole months can only be compared when a month is cheap to play and gives the same result twice. (inferred from 3 and the 12 minutes)

The root need is link 4: a month that plays in milliseconds and repeats exactly.

**Done.**

- A saved start of a real game plays a full month in the simulator in under 10 ms.
- The same start, plan and seed give the same end, bit for bit.
- A plan bred in the simulator beats the plain default plan in the simulator.
- The simulated month of a plan lands near the real month of the same plan (section 5b sets the band).
- In the arena, Vanguard's army share at day 28 rises by more than 0.2 on both maps, and its best hero reaches level 5.

**Out of scope.**

- Playing a battle. The battle AI owns it. The simulator draws its result.
- Other players in the simulated month. The first simulator grows one kingdom alone (A2).
- Teleports and the underground link, until a slice names them.
- Adventure spells and artifact sets. They enter later as new gifts and new ways.

## 1b. Claims

From the request, in the user's words:

- C1. "Exclude battle, battle are battle AI realm and we can do them probabislistically."
- C2. "We would exclude moving the hero on any tile of the map, it can only move on a target tile (visitable only or other hero/monster, edge of sight considering hero sight radius)."
- C3. "thing which are already visited disapear form the list (e.g. creature bank are visitable once, skill building too but once per hero."
- C4. "Either we can evolve strategies as you said or target (buy a build, reach a target on the map, start a fight)."
- C5. "Rather, than optimising for an objective only we may need to look for a specific 'state' we want to be in."
- C6. "let keep c++ then."

From my own earlier answers:

- C7. One kingdom alone first.
- C8. The same code plans in the game and offline.
- C9. A truth check holds the simulator against real games.

## 2. Parts and concepts

### Level 1: parts

| Part | Owns | Never knows | Hands over |
|---|---|---|---|
| **Atlas** | The map as places and the ways between them, and each rival's walk to every node past places and not through a standing monster (r57) | Who moves, or what has been taken | Ways and sightlines to the Rulebook |
| **Position** | Everything that changes during a month | Why it changed | Itself to the Rulebook and the Appraisal |
| **Rulebook** | What an order or a new day does to a Position, and which captains a rival expects to beat (r57) | Which order is good | The next Position to the Campaign |
| **Odds** | The result of a fight between two sides | The map | A result to the Rulebook |
| **Campaign** | A month of orders, and the breeding of better months. No march ends where a stronger rival reaches the captain (r57) | How an order is carried out | Orders to the Rulebook, the first orders to the game |
| **Appraisal** | What a Position is worth at the horizon | How the Position was reached | A score to the Campaign |
| **Proof** | The match between simulated months and real ones | How plans are bred | A saved start to the Atlas, fitted numbers to the Odds |

**Flow.**

- At a start: a Start becomes an Atlas and a first Position. This happens once offline, and again in a game whenever new land comes into sight.
- Each simulated day: the Campaign names the next order for each hero and town. The Rulebook carries it out on the Position. It asks the Atlas for the way and the Odds when armies meet. Then it ends the day.
- At the horizon: the Appraisal scores the Position. The Campaign keeps the better months and breeds from them.
- In a real game: the first orders of the best month become the day's commands.
- Offline: the Proof plays one plan in the simulator and in the arena, and compares the two months. It refits the Odds from logged fights.

**Start** is a shared value: the full description of a game on one day.
Two makers produce it: the live game, and a file saved from a live game.

### Level 2: concepts

**Atlas**

| Concept | Owns | Never knows |
|---|---|---|
| Place | One spot a hero can go to, and the fixed facts of what stands there | Whether it is spent |
| Gift | What a visit gives, stated as data: resources, income, army, experience, a skill point | The place kinds that carry it |
| Renewal | When a place can give again: never, once per hero, each week, or while owned | The gift |
| Way | The cost between two places and the guards whose ground it crosses. It takes no step the game forbids (r17). It names the last tile of its path the seat has seen (r26) | The traveller's pace |
| Lookout | A place with nothing on it, from which unseen land comes into sight. A cell with no stepped tile and only unseen ones gets a fog lookout with no ways, flagged frontier when a cell beside it holds a lookout on stepped ground (r62). The default explorer may walk to one that is not Known (r63) | Gifts |
| Sightline | Which places come into sight from a place | The Position |

**Position**

| Concept | Owns | Never knows |
|---|---|---|
| Holding | For each place: owner, spent marks and whether its guard still stands | The gift |
| Captain | One hero: where it is, the distance left on its way, move points, army and growth | The Atlas |
| Seat | One town: what is built, what waits to be recruited and the troops that wait inside (revised, r1) | Prices |
| Troops | What one captain or one seat holds: seven kinds at most, each with its strength. A shared value, which the Start carries too (r16) | Who holds them and how they move |
| Purse | The resources in hand | Income sources |
| Known | The places the player has seen | Sightlines |

**Rulebook**

| Concept | Owns | Never knows |
|---|---|---|
| March | Moving a captain along a way, day by day, into the guards on it | What the destination gives |
| Visit | Applying a place's gift under its renewal | How the captain got there |
| Works | Building and recruiting in a seat. A purchase enters the garrison by the Regroup rule, and one the garrison would refuse is not bought (revised, r16). A building the Start marks lone stands in one seat only (r21). A dwelling sells until a raised dwelling of its level takes it over (r22) | The map |
| Market | Turning the resources no unbuilt building and no waiting troop costs into gold, at the rate the Start gives (r19) | Who set the rate |
| Dawn | What a new day and a new week bring. A captain's move points for the day come from its slowest troop (r25) | Orders |
| Growth | Experience into levels, levels into skill | Where the experience came from |
| Handover | Troops passing between a captain and the seat it stands in: the general takes them, any other captain leaves all but one creature of its fastest kind (r12, revised r24 and r25). Which troops pass is the Regroup rule of the adventure note, the one the game adapter runs (revised, r16) | Why a general was named |
| Level gain | What one level adds to a hero's fighting strength, from its skills and the odds of its class (r12), plus 2.7% for the secondary skills and spells a level brings (r46) | The Position |

**Odds**

| Concept | Owns | Never knows |
|---|---|---|
| Meeting | The role: two sides in, a winner and each side's loss out | Places |
| Ratio odds | One variant: the chance from the strength ratio, with the sharpness and the toll the Fit measured (revised, r4 and r6) | Logged fights |
| Fixed odds | One variant: the stronger side always wins. Tests and the replay's second reading use it (revised, r4) | The draw |

**Campaign**

| Concept | Owns | Never knows |
|---|---|---|
| Order | One thing to do: go to a place, build, recruit, hire, sell (revised, r19) | Its cost |
| Plan | The orders of a month, read leniently: an order that cannot be done is skipped. A build is a goal the seat reaches through the buildings it needs (revised, r5) | The Rulebook's rules |
| Default | What a captain or seat does when its orders run out | The plan |
| General | The one captain a plan names to carry the army. A plan may name none (r12) | Troop counts |
| Breeder | The role: a better plan from scored plans. Its habit moves breed caution within 0.9 to 0.999 (r64) | The Rulebook |
| Season | The start, the last day, the seeds and the lands a plan is scored on, as one mean worth. It asks the Reckoning what each played month is worth (r5, revised r7, r18) | How a plan is changed |
| Land | One land that holds more than the seat has seen, and a plan's nodes renamed into it (r7) | How the land was imagined |
| Beyond | The role: lands past the fog from the land a seat has seen (r7) | The Season |
| Bare | One variant of Beyond: no land past the fog (r7) | Other variants |
| Likeness | One variant of Beyond: ground past the seen edge, with places like the seen ones as densely as the seen land (r7). A seen wall goes on into the fog, with one guarded door between two sides (r31) | Other variants |
| Truth | One variant of Beyond, in the plugin and the tool only: the game's real land. A measure, never the default (r7) | Other variants |
| Evolution | One variant of the breeder: change one plan and keep the better of the two | Other variants |
| Niches | One variant of the breeder: keep the best plan of each kind and breed from all of them (r5) | Other variants |
| Neighbourhood | One variant of the breeder: change a plan by cutting goals and inserting others, accept by annealing, and rank the best plan behind each distinct first day (r94) | Other variants |
| Budget | How long one search may run: a count of months, and a clock when the game sets one (r6) | What is searched |
| Brief | A plan in the game's own names, object ids and tiles, so it outlives one day's Atlas (r6). A lookout is keyed by its cell, so an aim at a fog lookout follows the cell as the fog lifts (r62) | Node numbers |
| Campaigner | One variant of the planner in the game: breed from yesterday's Brief on today's Start, then give today's orders to the Herald (r6). It keeps yesterday's general unless the bred one scores more than 50% better (r48, r49). It looks and breeds again in the same day when a hero with movement left has seen new land (r23). The orders come from the Land the plan was scored in (r26) | How an order is carried out |
| Chooser | The greedy planner: each round it scouts, makes a Plan by rule with no breeder, runs the day and gives the orders to the Herald (r77) | How a plan is bred |
| Herald | Carrying today's orders out in the game, in order, with a report of each (r6). A hero that arrives where unseen land was in sight gets no further order in that round (r23), and neither does one sent to the edge of the fog (r26). A hero stops for the day before a standing guard it would not dare today (r44). Each round the general first attacks the strongest guard it reaches today at the strike bar, which a bred seat takes from the plan's caution clamped to 98.5% to 99.5% and a chooser seat sets by its Bearing, about 2:1 or better (r51, r64, r77), and skips a guard that would leave it where a stronger rival reaches it (r57), or the strongest hero when the plan names no general (r47) | Why an order was chosen |

**Appraisal**

| Concept | Owns | Never knows |
|---|---|---|
| Worth | The role: a Position in, a number out | The plan |
| Army worth | One variant: the troops of every captain and seat at the horizon, the number the arena writes (revised, r2) | Other variants |
| Lead worth | One variant: the fighting strength of the strongest captain at the horizon (r12) | Other variants |
| Prospect worth | One variant: the Lead worth plus the troops the seat's gold income buys over the days it is given, at the default gold price of army (r20) | Other variants |
| Tail worth | One variant: an inner worth plus the troops of each living captain times the might its levels added since the morning, times a stretch (r50) | Other variants |
| Reckoning | The role: the worth of each evening of a played month in, the worth of the month out (r18) | The Worth that priced the evenings |
| Last evening | One variant: the month is worth its last evening. For a planner told the day it is judged on (r18) | Other variants |
| Every evening | One variant: the month is worth the mean of its evenings. For a planner with no judged day (r18) | Other variants |

**Proof**

| Concept | Owns | Never knows |
|---|---|---|
| Start | The saved beginning of a real game | The simulator's internals |
| Trial | One real month replayed order by order in the simulator, with the gap between the two (revised, r4) | Breeding |
| Fit | The numbers of the ratio odds, from logged fights (revised, r4) | The map |

## 3. Invariants

- **I1. A month repeats.** The same Start, plan and seed give the same final Position, bit for bit. Owner: Rulebook. Upheld by Odds, which draws only from the seed it is handed.
- **I2. The Atlas never changes during a month.** Every change lives in the Position. Owner: Atlas. This is what makes a Position cheap to copy.
- **I3. A player acts only on what it has seen.** An order to an unseen place is skipped. The one exception is an aim at a lookout, which needs no Known mark: it carries no gift, so the aim reads nothing past the fog, and the hero walks to the last seen tile and looks again (r62). The one exception is an aim or a default order at a lookout (r63). Owner: Plan.
- **I4. Nothing is gained twice.** A spent place gives nothing until its renewal says so. Owner: Visit.
- **I5. One Rulebook.** The planner in the game and the offline tools link the same library. Owner: the build.
- **I6. The simulated month stays near the real one.** Owner: Trial. Section 5b sets the band.
- **I7. The Purse never goes below zero.** Owner: Works.
- **I8. The core stays game-free.** No part above includes a game header. Owner: the build.
- **I9. A handover loses no troops.** What a captain leaves enters the seat or the general, or stays with the giver, which keeps one whole creature. Owner: Handover (r12, revised r16 and r24).
- **I10. A plan with no general plays the month it played before r12.** Owner: Plan. The tests written before r12 enforce it (r12).
- **I11. No army holds more than seven kinds.** Owner: Troops, whose value has seven places and no way to add an eighth (r16).
- **I12. The forecast and the game move troops by one rule.** Owner: Regroup. The Handover, the Works and the game adapter all call it, and none of them ranks a stack itself (r16).
- **I13. A start with one kind and a general plays the month it played before r16.** Owner: Troops. The tests written before r16 enforce it, because their armies are one unnamed kind. A saved morning from before r16 reads as one unnamed kind. A month with no general differs: an idle captain in the seat takes the whole garrison after a purchase, as the game adapter does, where it took the purchase alone before (r16).
- **I14. No captain ends a forecast day exposed while a refuge lies within its walk.** Owner: Campaign (r57).

## 4. Forces and patterns

**Forces.**

- F1. A search plays thousands of months, so copying a Position and looking up a way must be cheap.
- F2. Fight results are random, and their numbers will be refitted from real fights. Tests need a fixed result.
- F3. What is worth aiming at will change, from army size to a value learned from games.
- F4. The way plans are improved will change, and a turn in the game has a time limit.
- F5. New kinds of place keep arriving, with mods and with each mechanism the simulator learns.
- F6. A Start has two makers, the live game and a file.
- F7. The existing planner must keep working until the new one wins in the arena.
- F8. The land past the fog can be imagined in more than one way, and a measure needs the true land in the same place (r7).

**Between parts.** One value, the Position, is handed along a fixed sequence each day: Campaign, Rulebook, Appraisal. The Atlas is a read-only reference every part consults (F1, I2).

**Inside parts.**

| Force | Pattern | Where |
|---|---|---|
| F1 | Flat arrays indexed by place number. The Position holds no pointer into the Atlas | Atlas, Position |
| F2 | Role with variants, drawn from a seed passed in | Meeting |
| F3 | Role with variants | Worth |
| F4 | Role with variants, stopped by a budget of months played | Breeder |
| F5 | Data, not code: a place carries a Gift and a Renewal, so a new kind is a new line in the Start | Gift, Renewal |
| F6 | Plain value with a text form. No pattern | Start |
| F7 | The plugin chooses the planner. The old one stays one choice among two | Assembly in the plugin |
| F8 | Role with variants, chosen by the plugin and the tool | Beyond |

March, Visit, Works, Dawn and Growth have no variation. They are plain functions over a Position.

**Claims.**

- C1 holds, from F2.
- C2 holds, from F1. The Lookout is how "edge of sight" becomes a place.
- C3 holds as I4, with four renewals where the claim names two. Weekly refills and owned places are the other two.
- C4 holds for orders, from F4. Evolving strategies is a later variant of the Breeder.
- C5 holds as the Worth role, from F3. The first variant is army size. A value learned from games is a later variant.
- C6, C8 hold as I5 and I8.
- C7 is assumption A2.
- C9 holds as I6.

**SOLID check.**

- Single responsibility: each Owns reads without "and", except Captain, whose growth is split out into Growth.
- Open/closed: a new odds, worth or breeder adds one concept and one line where the plugin or the tool assembles the parts.
- Liskov: each variant is a kind of its role only.
- Interface segregation: Meeting takes two sides and a seed. Worth takes a Position. Breeder takes scored plans.
- Dependency inversion: the Rulebook names Meeting, never a variant. The Campaign names Worth and Breeder, never a variant.

**Open lookups.**

- L1. Can the plugin read the whole map on day 1, past the fog? The offline Start waits on it.
- L2. What does a step cost in the game, and how many points does a hero have per day? The Way's cost waits on it.
- L3. What does the arena log per day and per fight? The Trial and the Fit wait on it.
- L4. How fast is the existing seven-day projection? It sets the budget the new planner must stay inside.

## 5. Mapping onto the existing system

The existing system is Vanguard's core and plugin at `70195ab`, and VCMI 1.7.5.

Revision log:

- r1. Section 2, Seat. The game puts recruited troops in the town. A hero takes them by standing there. The Seat now owns the troops that wait inside.
- r2. Section 2, Army worth. The arena writes the troops of every hero and every town, with no hero skill in the number (`lib/gameState/GameStatistics.cpp:89` and `:319`). Army worth now reads the same number.
- r3. Section 4, L1 to L3 are resolved below. L4 became assumption A5.
- r4. Section 2, Trial, Fit and the Odds variants. Findings from S3 and S7, on one match per map (`runs/trial-map1`, `runs/trial-map2`):
  - The Trial replays the real month's orders. The plugin logs each build, recruit, hire, visit and reached tile, and the Trial feeds them to the Rulebook in order. An order that cannot be done yet waits and is tried again each day. An order still waiting at day 28 is counted by its cause.
  - A captain routes hop by hop through places and around the ground a guard holds. It takes the troops that wait in a seat when it stands there.
  - A hired hero brings the army the tavern offered. The Start carries the tavern's offers.
  - A wandering guard grows 10% each week after the first, as in the game. A guard that stands on its place does not.
  - The Fit gave one number. Real won attacks cost 1.55 times the loss curve, on each map alone and on both together over 36 attacks. The real game lost 2 of 38 attacks, at ratios 0.68 and 0.28, so the sharpness stays at 8. A fitted variant of Meeting is dropped: the Fit sets two numbers of the Ratio odds.
  - With the toll, map 1 ends 21% over the real army at day 28, down from 35%. Income and hero level match. Map 1 is inside the band.
  - Map 2 ends 50% over, down from 52%. Income is 20% under and the level one under, both inside. The army gap has named causes. The replay cannot say which hero carries the troops, so its main hero met a guard of 5,720 with 1,371 where the real one had 9,092, and died. Eight real fights were then never met, and their losses were never charged. The replay does not sell resources, and the real seat sold four kinds to reach its income.
- r5. Section 2, Plan, Season, Evolution and Niches. Findings from S4, on the two saved starts:
  - A Season scores a plan as its mean worth over a set of seeds. A changed plan is scored on the same seeds as the plan it challenges, so the luck of the fights cancels. It is dropped after two seeds when it is behind.
  - A build in a plan is a goal. A list of exact next buildings broke at every change, because one swap made the rest of the list impossible.
  - New targets come from the places the plan's own month came to know. Half of the picks come from known places the month left untaken.
  - Evolution with 4000 months ends at 2.2 times the Default's army on map 1 and 2.4 times on map 2, on 16 seeds the search never saw. It plays 120 to 430 months a second.
  - Evolution depends on its dice. Five searches end between 66k and 102k on map 1 and between 99k and 133k on map 2. Four times the budget moves it by 1% to 6%. It stalls where one change no longer helps.
  - Niches was added for that reason. A kind is the number of heroes alive at the end and the share of gold that went to troops, three bands each. A changed plan challenges the best plan of its own kind only, so a plan that is behind the overall best still survives as the best of its kind. One child in four crosses two kinds.
  - With 4000 months the two score the same within the spread of the dice. With 16000 months Niches ends at 108k to 119k on map 1 where Evolution ends at 92k to 108k. On map 2 both end near 125k. Niches is the tool's default.
  - Open doubt. The bred army is 1.7 to 2.5 times the real Vanguard's, and the simulator runs 21% and 50% over the real month. S6 measures how much of the gain is real.
  - A6 holds with the sign reversed. The simulated hero reaches a target one to three days late more often than early.
- r6. Section 2, Budget, Brief, Campaigner, Herald and the Ratio odds. Findings from S6, on three matches of map 1 (`runs/bred-smoke` to `runs/bred-smoke3`) and one series per map (`runs/series-bred`, `runs/map2-bred`):
  - The plugin chooses the planner (F7). `VANGUARD_PLANNER=bred` picks the Campaigner. The Kingdom stays the default.
  - The Campaigner breeds each turn on the Start its seat sees (I3). It carries the best plan to the next day as a Brief. The horizon is day 28 for the first two weeks, then two weeks ahead.
  - The first match ended at 0.16 of a stock army. Three causes were found and fixed.
  - A planned target skipped the caution check a default target passed, so heroes died on guards. Every leg of every order now passes the check at its start. A hero declines a leg when any fight on it fails its caution.
  - The odds were too sure near even strength. Over 1,706 real fights the attacker wins 0.86 of the time at ratios 1.0 to 1.3, 0.93 at 1.3 to 1.6 and 0.98 at 2 to 4. The sharpness is now 6, where r4 kept 8.
  - The game refuses a hire while a hero stands in the town. The Herald asks again before every leg.
  - A simulated month cost ten times more late in the game, and a turn took up to 80 s. The route between two nodes depends on the Atlas alone, so the Atlas keeps each route it found. The search plays 130 to 400 months a second on a real day's Start, and gives the same plans as before.
  - The Budget adds a clock. The plugin gives a turn 6 s, with 12,000 months as the cap. A bred turn takes 2 to 7 s (A5). A series takes 15 minutes.
  - Outcome. The bred seat ends at 0.73 of a stock army on map 1, where the Kingdom ends at 0.98. On map 2 it ends at 0.58, where the Kingdom ends at 0.88. S6 did not raise the shares. No hero died in the last match.
  - Cause, open. The bred seat beats 2 guards a month where the Kingdom beats 14 to 20. It earns half the gold, and spends 12,590 of it on troops where the Kingdom spends 63,022.
  - The Season scores a plan on the Start alone. On day 3 the seat has seen 1.3% of the map and knows 43 places. Nothing beyond the fog has a worth. A plan that builds income and keeps its heroes safe then scores best: the breeder sets the caution to 0.999, a strength ratio of 3.2, and saves three days for a capitol.
  - Replayed in the tool, the plan bred from the day 3 Start wins its first fight on day 13. The day 8 plan wins its first on day 15 and the day 14 plan on day 18. With the whole map known, the plan bred from day 1 wins 15 fights. The plugin saves each day's Start beside the run when `--starts` is given, so a day can be bred again in the tool.
  - After day 14 the horizon lies past day 28. The seat then builds for days the arena never plays.
  - A3 is neither shown nor refuted. The next change is a Start that holds imagined land beyond the fog, drawn from the land the seat has seen, with one draw per seed.
- r7. Section 2, Season, Land, Beyond, Bare, Likeness and Truth. Section 4, F8. Slice S8. Findings on the saved days of one map 1 match (`runs/bred-smoke3/starts`):
  - A Season scores a plan in a Land when it holds any. Seed `s` plays in land `s` modulo their count. A Land is a Start that holds more than the seat has seen, with its own Atlas. The plan is renamed into the land's nodes before its month. The marks of the month's end come back in the seen nodes, so the breeder still picks targets from what the seat knows (I3).
  - Beyond is the role that makes the lands. Bare makes none. Likeness opens the ground up to 24 tiles past the seen edge and draws places like the seen ones, as densely as the seen land. A guarded prize brings its guard. Towns and what others own are left out. Truth hands over the game's real land.
  - The horizon ends on the judged day when the arena names one (`VANGUARD_JUDGED_DAY`). Without one the r6 rule stays.
  - The measure. A plan is bred from the seat's view of one day with 3,000 months, then scored in the true land to day 28. The true land is that day's view with the day 1 map behind the fog (A9). Each figure is the mean of three breeding seeds, five on day 1.
  - Day 1: Default 57.6k, Bare 44.6k, Likeness 43.6k, Truth 96.8k.
  - Day 6: Default 70.0k, Bare 96.6k, Likeness 104.0k, Truth 132.0k.
  - Day 12: Default 74.4k, Bare 105.4k, Likeness 97.6k, Truth 109.4k.
  - Day 22: Default 87.8k, Bare 92.8k, Likeness 95.8k, Truth 96.9k.
  - Knowing the true land doubles the army on day 1 and adds a third on day 6. It adds 4% on day 12 and nothing on day 22. The fog costs the first week.
  - Likeness gives no gain that holds. Its breeding seeds end between 29k and 63k on day 1 and between 93k and 120k on day 6, a spread wider than its gap to Bare. On day 1 both Bare and Likeness end below the Default.
  - Why Likeness misses on day 1. The seat has seen 18 places: 12 piles, 3 chests, 1 mine and 2 monsters, twice as dense as the true land. The true land holds dwellings, artifacts, banks, towns and 314 monsters. The Default scores 83.6k in a Likeness land and 58.5k in the true one. By day 6 the seat has seen 54 places of more kinds.
  - Likeness slows the search. On day 6 it plays 16 to 33 months a second where Bare plays 97 to 271, both on a loaded machine. Three lands take 0.6 s to draw on day 6 and 1.0 s on day 22.
  - What a Truth plan holds, with one part set back to the Default at a time on day 1. The builds carry the most: 97k falls to between 27k and 55k, and all five plans put a city hall or a capitol first. The targets come next (65k to 74k), then the habits (55k to 80k). No single part repairs a Bare or a Likeness plan.
  - r6 read the caution of 0.999 as an effect of the fog. That reading is refuted. Truth plans hold a caution of 0.83 to 0.999 on day 1 and 0.999 on day 6.
  - Decided. Bare stays the default. Likeness stays as a variant no one gets by default. Truth judges a plan on land its seat has not seen, so it is a measure and never the default (5b).
  - Open when written, closed by r8. The arena series with the judged day, and with Truth. A Beyond that draws from a stock of places seen on other maps is worth building only if the Truth series shows the day 1 gain in the game (A8).
- r8. No part changes. The arena series r7 left open, six matches each with the bred planner (`runs/beyond-bare-map1`, `runs/beyond-truth-map1`, `runs/beyond-bare-map2`). Other jobs shared the machine. Each figure is the seat's army as a share of the stock median on days 14, 24 and 28.
  - Map 1, rolling horizon (r6): 1.03, 0.74, 0.73.
  - Map 1, judged day, Bare: 0.83, 0.76, 0.85.
  - Map 1, judged day, Truth: 0.94, 0.90, 0.82.
  - Map 2, rolling horizon (r6): 0.87, 0.58, 0.58.
  - Map 2, judged day, Bare: 1.14, 0.84, 0.80.
  - The judged day raises day 28 by 0.12 on map 1 and by 0.22 on map 2. Over the twelve matches the mean share goes from 0.65 to 0.83, one and a half times the standard error of the gap. The judged day stays the arena's behaviour. The Kingdom ends at 0.98 and 0.88 and stays the default.
  - Truth ends 0.03 under Bare on map 1. No day's gap passes the noise of 0.2. A8 is wrong: the day 1 gain of r7 does not reach the game. The fog is not what holds the bred seat under a stock army.
  - The search had its time. A turn plays 9,000 to 11,700 months on average in every series, where the measure of r7 used 3,000. A Truth match takes 208 to 247 s, a Bare one 163 to 256 s, and none timed out.
  - What differs on day 28 on both maps. The bred seat has spent 20k gold on troops where a stock seat has spent 48k. It has beaten 3 guards where a stock seat has beaten 14.
  - One match of the first series died of an arithmetic fault on day 26, inside a stock seat's turn, and was replayed. It is the second such fault in about a hundred matches, and its cause is unknown.
  - Decided. No Beyond that draws from a stock of places is built. S8 closes unmet. The next cause to isolate is the troop gold and the guards, not the land.
- r9. Start gains the places the game says are used. No other part changes. Why the bred seat buys few troops and avoids guards, isolated on map 1 with one bred seat against five stock seats.
  - The instrument. Each bred turn logs what the seat holds in the morning and what its plan expects by evening: army, garrison, gold, troop gold, build gold, hire gold, gold found, guards beaten. A script sets each expectation beside what the game's own statistics show the next morning. `vanguard_sim roll <start>` replays a saved morning to the judged day, with a fresh plan each day.
  - Where the gap opened. Over the month the plan expected 37,250 gold from places and the seat found 15,200. Of 95 arrivals at a place, 38 were a second arrival at the same place inside one week. One windmill took fifteen visits in eleven days.
  - Refuted first. A start that held a town hall and a city hall counted both incomes. That is fixed, and the plan kept its shape. The fight toll and the odds, a second town, and a fresh plan each day inside the simulator each left the gap where it was. Repeat visits did not split the good bred matches from the bad ones, because every bred match had them.
  - The cause. The survey handed every weekly place and every boost to the plan as fresh each morning. The plan counted gold and experience the game would not give. It sent heroes to collect them where they could have fought a guard.
  - Removed. The survey asks the game whether the player or each hero has used a rewardable place. The start file carries the answer on a `used` line, `all` or a list of hero ids, and the first position marks the place taken. One match before and one after, same map and seats (`runs/expects-map1`, `runs/expects-spent-map1`). The judged army on day 28 went from 47,654 to 69,537, second of six, where the stock seats ended at 45,278, 55,944, 57,190, 66,415 and 108,598. Troop gold went from 26,515 to 37,585 and the heroes from 6 to 8.
  - Restored. The saved morning of day 26 of the second match holds seven `used` lines. With those lines stripped, the plan again counts 4,500 gold found by day 28. With them it counts 1,500. The four spent chests hold the 3,000 between the two. The stripped plan also wins 2 fights by day 28 where the intact one wins 4.
  - One match each. The share noise between matches is 0.2, so the army gain is one reading. The restored half is exact and does not depend on the match.
  - What remains in the second match. The plan expected 31,600 gold from places and the seat found 19,600. Of 94 arrivals, 29 were still a repeat inside a week.
  - A hero that stands on a place blocks the next one. Three heroes went to one learning stone on day 24. The first took it and stood on it. The plugin reported the other two as arrived, because the last step did not move them and no monster stood there. The game gave them nothing and the plan sent them back the next day. Eight of the 94 arrivals were a second hero at one place on the same day.
  - An owned dwelling with nothing to hire took eight visits. A place with no gift took four. An unreachable target is planned again each morning. The plan's worth counts garrison troops and the judge does not.
  - The seat beat 4 guards where the stock seats beat 14 to 16. The spent places do not explain that. It is the next cause to isolate.
- r10. No part changes. Why the bred seat beats few guards, isolated on the saved mornings of `runs/expects-spent-map1`. Assumption A7 is the cause, and its "if wrong" clause describes what the match shows.
  - The effect. By day 28 the bred seat had beaten 4 guards, on days 4, 5, 21 and 23. The five stock seats had beaten 9, 14, 16, 16 and 17. The bred seat's best hero was level 2 where theirs were level 4 to 7. Its army was second of six.
  - The loop. `vanguard_sim roll` on the saved morning of day 15, two seeds, read as fights won by day 28. The morning of day 6 does not serve. It knows four guards a hero can reach, and every variant below wins four from it. A roll never grows the known land, so a readout needs a morning that knows enough guards. Day 15 knows 34 guarded places.
  - The readings, fights won by day 28 and the army on day 28, one pair per seed.

    | Variant of the day 15 morning | Fights won | Army |
    |---|---|---|
    | As the game had it | 7, 5 | 92.0k, 80.3k |
    | Each monster holds 1,500 gold | 11, 10 | 89.9k, 86.8k |
    | Each monster holds 4,000 gold | 8, 12 | 79.4k, 81.9k |
    | Monster guards at a quarter of their strength | 13, 14 | 78.3k, 92.1k |
    | The three armies merged on one hero | 10, 9 | 88.6k, 81.7k |
    | Bought troops go straight to the biggest hero | 5, 7 | 86.5k, 87.7k |

  - The cause. The worth counts the troops held on the last day and nothing else. A fight costs troops. What it returns is the gift behind the guard and experience, and the worth counts experience at nothing. A lone monster holds no gift, so a plan that beats it ends the month with fewer troops than a plan that walks around it. The breeder keeps the second plan. It is right to, under the worth it was given.
  - Removed and restored. A gift of 1,500 gold on each monster takes the fights won from 5 and 7 to 10 and 11. Without the gift the same morning gives 5 and 7 again. The army on day 28 stays between 78k and 92k in every variant, so the plan gives up nothing it can count by fighting more or less.
  - The price moves it too. Guards at a quarter of their strength give 13 and 14 fights, the level of a stock seat.
  - Split armies are a part of it. From day 6 to day 15 the biggest hero held 4,891 of an army of 9.4k to 15.7k. At the three to one the bred caution asks for, it could beat none or one of the known guards. The whole army on one hero could have beaten up to fourteen. Merging the day 15 armies adds three or four fights. From day 18 the biggest hero could beat 9 to 27 known guards and the seat still fought twice.
  - Refuted. The hero as the courier of bought troops: delivering them free to the biggest hero changes nothing. The horizon: a roll to day 56 wins 6 fights by day 28 and 14 by day 42, so a longer month moves the fights later and adds none before day 28.
  - What the game shows of the cost. On day 28 the bred seat held 69.5k army where the stock seats held 45.3k to 108.6k. The fights it skipped cost it no troops by the judged day. They cost it hero levels, which the judge does not read.
  - What remains. From day 15 on the game won 2 fights where the roll wins 5 to 7. The game's plans ordered a fight on 7 of the 28 days, 8 orders of 246. 23 orders ended stuck, each two to nine tiles from a monster. The game hired heroes up to 8 and the rolls hire none. One late fight cost about 7% of the army where the odds charge under 2%. None of these is isolated.
  - Decided. No weight on experience is added by hand. A7 is now known to be wrong for the month after day 28, not for the judged day. What a level returns has to be played by the simulator or read by the worth, and that is a design choice for S5.
- r11. No part changes. The request was to make the simulator play what a hero level returns. A trial before the design shows r10 named the wrong cause.
  - What the simulator already plays. Experience raises the level. A level multiplies the hero's might by one plus its gain. Might multiplies the army in every fight. Only the worth ignores it.
  - What the game says a level is worth. A hero's fighting strength is the square root of (1 + 0.05 attack) times (1 + 0.05 defence). The same form over power and knowledge, scaled by the mana left, multiplies it when the hero holds a combat spell. A level adds one point to one of the four skills. The hero's class sets the odds of each skill, by one table below level 10 and another from level 10. A Barbarian gets attack 60 times in 100 and gains about 2.0% a level. A Wizard gets attack or defence 10 times in 100 and gains about 0.25% a level until it holds a combat spell. The Start gave every hero 2% a level whatever its class. The user raised the class odds on 2026-12-01 and supplied the game manual and the Prima guide as sources.
  - The trial. Day 15 morning of `runs/expects-spent-map1`, fights won by day 28 and the best hero's level, one value per seed.

    | Worth | Gain a level | Fights won | Best hero level |
    |---|---|---|---|
    | Army alone | 2% | 7, 5, 7, 8 | 3, 2, 3, 4 |
    | Sum of each hero's army times might | 2% | 7, 7, 8, 6 | 3, 3, 3, 2 |
    | Sum of each hero's army times might | 4% | 7, 7, 8 | 3, 3, 4 |
    | Sum of each hero's army times might | 8% | 9, 8, 6 | 4, 4, 3 |
    | The strongest hero's army times might | 2% | 9, 10, 7, 9 | 4, 4, 3, 3 |

  - The reading. A worth that adds the heroes up does not care which hero holds the troops. So it does not care about a level either, even at four times what the game gives one. A worth that counts one hero's force moves the plan with no new rule: two more fights and one more level on three seeds of four.
  - What r10 got wrong. The worth does ignore levels, and removing that changes nothing. The gift r10 put on each monster was 1,500 gold. A level on a hero of 5,000 army is worth 100 strength. r10 showed that fights follow price and prize. It did not show that the missing prize is the level.
  - The price is what holds the fights back. The breeder settles on a caution that fights at three to one or better. On day 15 the five heroes held 4,891, 3,579, 3,252, 2,679 and 1,301 army, each close to the army it was hired with. No rule passes troops from one hero to another. The biggest hero could beat none or one of the 34 known guards. One hero with the whole 15.7k could have beaten up to fourteen. The merged morning of r10 wins 10 and 9 fights.
  - The domain agrees. One hero's army fights a fight. The Prima guide names four hero roles: a general who carries the army, scouts, a garrison commander and troop transports. It says guarded places belong to the generals.
  - Decided. r12 designs the general.
- r12. Section 2, Rulebook, Campaign and Appraisal. Section 3, I9 and I10. Section 5b, one row. Section 6, S9 to S11. Section 7, A10 to A14. The design of the general, in the order of this note.
  - Problem. A player who faces Vanguard meets five weak heroes that walk around every guard. A stock seat sends one strong hero through 9 to 17 guards in the month, and its best hero reaches level 4 to 7 where Vanguard's reaches 2. Done is more guards beaten by day 28 and a higher best level, with the day 28 army no lower. Out of scope: handing troops over away from a town, secondary skills from a level, a second general, and spells.
  - Claims. From the request: a level's return must be played. It already is, and r11 shows it is not the cause. From the user: the class and the faction bias which skill a level raises. It holds as Level gain, from the force that a hero's class varies. From the Prima guide: one general carries the army and the others scout or ferry. It holds as a choice the breeder makes, never a fixed role, because a plan with no general must stay possible.
  - Parts. The Campaign gains the General: the one captain a plan names to carry the army, or none. The Rulebook gains the Handover: in a seat the general takes the troops that wait there, and any other captain leaves its troops there and keeps a token. The Appraisal gains Lead worth, a second variant. Growth gains Level gain, which the Start's maker calls for each hero.
  - Flow. A plan names a general or none. With none, every rule is the rule before r12. With one: a hired hero leaves its army in the seat it is hired in. The general takes it at once when it stands there. Bought troops go to the general when it stands in the seat, and wait in the seat otherwise. A captain that arrives in a seat hands over or takes, by who it is. A dead general counts as none.
  - Forces and patterns. What is worth aiming at varies (F3), so Lead worth is a variant of Worth beside Army worth. The choice moves to assembly: the plugin and the tool pick the variant. Who the general is varies with the plan (F4), so it is one more gene the breeder changes. A hero's class varies, so Level gain is a plain function of skills and odds, with no pattern.
  - Mapping. Worth and Army worth exist. Lead worth is new, in `worth.h`. The Campaigner built its own Army worth (`core/src/sim/campaigner.cpp:301`), which broke the dependency rule of section 4. It now takes the Worth it is given. The Plan and the Brief are reshaped to carry the general, by captain number in the Plan and by hero id in the Brief. The Position carries the general's number, set from the plan before the first day. Handover is new in the Rulebook. The seat rule there gave every arriving captain the garrison (`rulebook.cpp`, `muster`), and a hired hero kept its tavern army for good. The Herald took the garrison for every hero in a seat. It now takes for the general and leaves for the others. The game port gains one command, a hero leaving its troops in a town (R28 of the adventure note). The simulator hired with a hero standing in the seat, and the game refused that hire. The plugin now moves the standing hero inside the walls first.
  - Rejected. A fixed rule that the strongest hero is the general. It is a hand rule, and the breeder can find the general itself. A worth that sums army times might, by the trial of r11.
  - Open. Which worth the Campaigner gets. S9 and S10 settle it by fights won and the day 28 hero armies.
- r13. Section 6, S9 to S11. Section 7, A11 and A13. The general as built, and what three matches show.
  - Correction to r11. The army worth row read 7, 5, 7, 8 fights. The same four seeds give 10, 5, 7, 8.
  - S9, offline. The breeder changes the general under either worth. Day 15 morning of `runs/expects-spent-map1`, rolled to day 28 at `8b93463`, one value per seed.

    | Worth | Fights won | Best hero level | Hero armies | Strongest force |
    |---|---|---|---|---|
    | Army | 5, 5, 6, 6 | 4, 5, 4, 5 | 95.7k, 98.4k, 98.6k, 99.2k | 113k, 118k, 118k, 118k |
    | Lead | 9, 9, 9, 9 | 6, 6, 6, 6 | 92.0k, 92.2k, 95.2k, 91.9k | 119k, 117k, 124k, 117k |

    The five heroes held 15.7k between them that morning, the largest 4.9k. Lead worth wins three to four more fights and two more levels, and ends 3% to 7% lower in hero armies. S9 is met on fights and levels. The hero armies before the general were not kept, so that half of its check is not closed.
  - The rally rule. The Herald gathers once when something changed: every other hero leaves its troops in each town, then the general takes each garrison. A hero that arrives in a seat takes when it is the general and leaves otherwise.
  - S10, in the game. The slice split in two: the port command and the Herald in the core, then the plugin. Three matches on map 1 with lead worth, against the 69.5k of r9.

    | Match | Day 28 hero armies | Best hero level | Fights won | What changed before it |
    |---|---|---|---|---|
    | `runs/general-lead-map1` | 12.2k | 2 | 4 | The general as designed |
    | `runs/general-lead-map1b` | 46.2k | 2 | 5 | A planned target that gives nothing today is passed over |
    | `runs/general-lead-map1c` | 29.5k | 6 | 12 | Troops pass through the hero that holds a town gate |

    S10 is met on fights and level and fails the army row of 5b, which holds at 55.6k.
  - Cause chain of the first match. The plan kept a target the general had already emptied, so the general stood still. Couriers then ringed the town gate. The hero inside could not leave and the general could not come home. The plugin refused 70 handovers and 30 orders stalled.
  - The gate. The game lets a hero step onto a friend, and the meeting lets the two move troops. A hero next to a gate that one of ours holds now meets the holder and gives or takes there. In the third match no handover was refused and 2 orders stalled.
  - What the third match still shows. The troops moved by day read as a general that changes between mornings: one hero fought to day 25, a second took 17k from the garrison on day 26, and a third received 19k on day 28. One hero lost half its army on day 27 for two levels. On the morning of day 28 the seat owned 56.6k and 26.0k of it sat in the garrison. The log does not print the plan's general, so the changes are read from troop movements and are not confirmed.
  - A11 is revised. Troops also change hands at a gate one of ours holds. A13 is likely false. An army holds seven kinds, and a full general leaves the rest in the garrison.
  - S11. Level gain is a plain function of the four skills, the class odds and the share of mana left (`core/include/vanguard/sim/growth.h`). The plugin reads the odds from the hero's class and feeds each hero and the tavern's strongest offer. Six mornings saved by `runs/class-gain-check` give gains from 1.56% to 2.31%, where every hero had 2%. No seat started with a magic hero that lacks a combat spell, so that half of the check rests on the core test: a Wizard gains 0.25%. A magic hero with a combat spell and full mana gains about 2%.
  - Decided. Army worth stays the plugin's default and `--worth lead` stays a choice. The match line stopped at twice its worth after three matches missed the army row.
  - Open. A general that changes between mornings, whose cause is in r14. The seven kinds an army holds. A general that trades half its army for levels near the judged day.
  - 293 core tests pass.
- r14. One rule changes: the horizon holds on the judged day itself. Why the general changes between mornings, isolated on the saved mornings of `runs/general-lead-map1c`.
  - The loop. `vanguard_sim mornings <starts> --worth lead --leads` plans each saved morning as the Campaigner does, with yesterday's plan carried. It prints the general, the forecast of the carried plan, and the forecast of the bred plan under each hero as general. It is deterministic and takes 100 s for 28 mornings.
  - What it shows on 1c. One hero is general from morning 1 to morning 25. The general changes on mornings 26, 27 and 28.
  - The trigger of morning 26, confirmed both ways. On day 25 the game refused the general's walk. The general lost a day, 15 rows from home and three days from the judged day. With the saved morning 26 the search names a new general at 87.4k. With the general set one day along its walk the search keeps it at 101.7k.
  - Refuted as the whole cause: a poor carried plan. Offered the plan with no targets as a second start, the search still changes general on morning 26, 95.6k against 85.5k.
  - The judged day. The match is judged after the turn of day 28. The rule of r7 held only before the judged day, so on day 28 the planner aimed at day 42. In 1c the general went exploring that day and 19.6k stayed in the garrison. The rule now holds through the judged day (`horizon` in `campaigner.h`, which the tool shares). The replay of morning 28 then gathers and forecasts 68.6k.
  - The match with the fix, `runs/general-lead-map1d`. Day 28 ends at 45.3k in hero armies against 29.5k in 1c, with 5 fights won and level 2. One match sits inside the noise of 0.2. The plan of day 28 expected 74.5k in heroes and an empty garrison. The gather moved 6.7k to the general. The plan hired a hero that day, the hire stood on the gate, the troops passed through it, and the 25.5k of the garrison stayed in the town.
  - The changes in 1d. The general changed on 14 of 27 mornings. In 11 of the 14 the bred plan forecasts under 10% less with the old general kept. On the 13 mornings with no change the carried plan forecasts 0.75 to 1.08 of what it forecast the day before. A gain under 10% is inside that drift. On 4 of the 14 the carried plan forecast under a fifth of the day before, so the game had left the plan. Only one of those four forced the change.
  - The cause. Several heroes rank within 10% of each other as general. The forecast charges a change only the days of walking. Each morning the search starts again on a land the game has moved, and a gain smaller than the forecast's own overnight drift names a new general. A day the game takes away, as on day 25 of 1c, is one way the land moves. In the game a change moves troops through a gate, where an army holds seven kinds and a garrison can stay behind (A13).
  - The refused walks. The plugin logs why the game refuses a walk (`Vanguard stuck:`). In 1d the game refused 5 of 173 orders, on days 3, 4, 9 (two) and 28. Each time the game's pathfinder found no path. The saved land has a path on days 4 and 9, also with our own heroes as blocks. Day 28 is the hire boxed in at the gate, as in r13. The cause of the other four is open.
  - Decided. No rule sends the general home and no threshold holds the general in place. Both would be hand rules over a forecast that is wrong about the gather. The gather comes first. Army worth stays the plugin's default.
  - Open. The gather at a gate that a hire holds, and the seven kinds. A hire on the judged day, which no worth charges. A walk the game refuses where the saved land has a path. A bank fight that cost 10.5k where the forecast said 4.9k, on day 27 of 1c. A charge on changing the general that matches what the game takes.
  - 293 core tests pass.
- r15. Section 7, A13. Why the gather of day 28 left the garrison in the town, and the rule that moves it.
  - The cause. An army holds seven kinds of troops. Every move the plugin made asked the game to merge same kinds and fill free slots. A full receiver took nothing, even from a giver with stronger stacks. In `runs/general-lead-map1d` on day 28 the town refused two purchases for want of a slot, one hand-over moved 13.8k of 31.1k, the next moved nothing, and 6.7k reached the general.
  - The rule. A troop move leaves the receiver the strongest stacks (`core/include/vanguard/regroup.h`). Same kinds join first. The giver's other stacks go strongest first into free slots. A full receiver swaps its weakest stack for a giver's stack that is worth more. A stack is worth its count times its unit value. A hero that would be left empty keeps one creature.
  - Where it runs. The plugin runs the rule when a hero takes a garrison, when a hero leaves its troops in one, and when two heroes meet at a gate (`plugin/Troops`). The Herald's order is unchanged.
  - The match with the rule, `runs/gather-map1e`. On the morning of day 28 the garrison held 54.5k of 67.3k. The day ended with 67.4k in hero armies, against 12.7k the day before and 45.3k in 1d.
  - Purchases. In 1e the town refused 10 purchases because seven leftover kinds filled the garrison, and 13.8k gold was unspent on day 28. A purchase that finds no slot now dismisses the garrison's weakest stack when the purchase is worth more, by the same rule. The plugin checks the purse first, so no stack leaves for a purchase the game would refuse. In `runs/gather-map1f` the town refused 3 of 25 purchases. Each of the three was worth less than the weakest stack. Seven stacks worth about 10.5k were dismissed for purchases worth about 30k.
  - What 1f still shows. A13 is false. The general received 54.0k on day 28 and the heroes ended at 55.0k, where the plan expected 73.2k in heroes and an empty garrison. About 14k stayed in the garrison as the kinds that rank below the general's seven. The forecast counts an army as one number, so it counts troops the general cannot carry. It also orders purchases the garrison cannot hold: on day 27 the town dismissed 7 grand elves for centaurs, and on day 28 it dismissed 59 gnolls for 14 grand elves.
  - Decided. The troops the general cannot carry stay in the garrison. No rule hands them to the other heroes, because that would serve the scoreboard's count of hero armies and not the general. One match each sits inside the noise of 0.2, so 1e and 1f do not rank the purchase rule by army. It closed on the refusals.
  - Open. The forecast and the seven kinds: what the general can carry, and which purchases fit. A hire on the judged day, which no worth charges. A walk the game refuses where the saved land has a path. A hired hero boxed in at the gate by three heroes on the tiles below the town.
  - 303 core tests pass.
- r16. Section 2, Troops, Works and Handover. Section 3, I9 and I11 to I13. Section 7, A4, A12, A13 and A15 to A18. The forecast learns the seven kinds.
  - Who feels it. The general on the judged day gets less than the plan promised, and the town throws stacks away for purchases the general cannot carry. In `runs/gather-map1f` the plan expected 73.2k in hero armies and the general ended with 55.0k.
  - Done. On a morning saved with kinds, the forecast of the judged day counts in the general only what its seven kinds hold, and the rest in the garrison. A purchase the garrison would refuse is not in the plan. In one match the hero armies of day 28 sit within the I6 band of the forecast, and the town dismisses fewer stacks than the seven of 1f.
  - Out of scope. Upgrading stacks at a town, which would fold a base kind into its upgraded kind. Splitting an army over two heroes. The odds of a fight, which still read one strength (A4). Troops handed over in the open field (A11).
  - Forces. Kinds vary by faction and by mod, so a kind is a number the simulator never interprets. The rule that moves troops must be the game adapter's rule, or the forecast drifts from the game one edge case at a time. A Position is copied for every simulated month, so Troops stays a fixed block with no allocation. The tests and the saved mornings from before r16 must keep their months.
  - Decided. Troops is a plain value: seven places, each a kind and a strength. It is no role, because nothing varies in how an army is held. The moves call the Regroup function, which is the pattern for I12: one function, three callers. A stack's count and unit value are not held, because Regroup ranks by their product and the Meeting reads the total.
  - Decided. A fight takes the same share from every kind (A15). A purchase goes to the garrison first, as in the game, and the general that stands idle in the seat then takes the garrison by the rule. A stack that the rule swaps out of a full garrison for a purchase is dismissed.
  - Decided. The Start names the kind of every stack a hero, a garrison, a bank's reward and a tavern hero hold, and the kind each dwelling sells. The file is version 2. A version 1 file still loads, as one unnamed kind (I13).
  - Rejected. A cap on the general's army as one number, with the overflow left in the seat. It needs the ranking of kinds to say what overflows, which is the rule itself. A copy of the rule written for the simulator. Two copies drift (I12).
  - Mapping. Troops is new, in `core/include/vanguard/sim/army.h`. Captain, Seat, the tavern and the Start's hero, town, gift and tavern reshape from a number to Troops. Handover and Works reshape in `core/src/sim/rulebook.cpp`. The Regroup rule exists in `core/include/vanguard/regroup.h`. The plugin's Survey reshapes to feed kinds. The worths and the planner's readings keep reading a total.
  - Slices: S12 and S13.
  - Built. S12 and S13. The moves call `pass` and `join` in `core/src/sim/army.cpp`, which run Regroup on strengths. A captain that leaves its troops takes a token of its weakest kind back only when it would end with none (A12). The core runs 328 tests in 2.1 s, where it ran 303.
  - Measured, old mornings. The 28 mornings of `runs/gather-map1f/starts` replay in 83.1 s, where they took 81.9 s. Every general's forecast, every bred value and every chosen general is the same. The month with no general differs on four mornings, by the cause I13 names. The count of plans kept differs on days 7 and 23.
  - Measured, one match. `runs/kinds-map1a` on map 1 dismisses no stack, where 1f dismissed seven. The town delivers each of its 28 purchases in the count the plan ordered. The morning of day 28 expects 85,052 in heroes and garrison together, and the heroes end the day with 85,052. The five stock seats end between 62.9k and 80.8k. The turn takes 3.4 s at the median and 5.6 s at most.
  - What the match still shows. The forecast leaves 6,684 of that total in the garrison, and the game leaves it with a hero. On day 28 a hero passes its troops to the general at the gate, hero to hero. The kinds the general cannot carry stay with the giver, where the simulator's captain leaves them in the seat first (A11). The total and the general's seven kinds are the same on both paths. The general's own army in the game was not read, because the stats count all heroes together.
  - Measured, a series. `runs/series-kinds` plays map 1 three times, Vanguard in the first, second and third seat. In the first two the heroes end day 28 with 76.6k and 73.2k, second of six both times, where the best stock seat ends with 83.6k and 95.5k. The forecast of the last morning is within 1% of what the heroes end with in both. The first seat ended with 85.1k in `runs/kinds-map1a`, so one seat moves by a tenth between two matches. In the third seat the heroes end with 3.1k and 46.1k stays in the town. The game gives the general no path to its own gate on days 18 to 28, and the town's hire fails on days 21 to 28. The plan of the last morning expected 55.3k in heroes, which would be fourth of six. Vanguard beats 7, 3 and 1 guards where the stock seats beat 7 to 27, and its best hero is level 3, 3 and 1 against 5 to 9. The town dismisses 1, 0 and 1 stacks.
  - Read. The army lead of one match does not hold. The refused walk is no longer a small cost: on the judged day it costs the whole army.
  - Revised, 5b. The old-morning row holds for every general. It no longer holds for the month with no general, which I13 now states.
  - Open. A walk the game refuses where the saved land has a path, 21 times in this match. A hire on the judged day, which no worth charges. A hired hero boxed in at the gate. Seven guards beaten against 12 to 20 for the stock seats, with a best hero of level 3.
- r17. Section 2, Way. The Start names the sides a tile is entered from.
  - Who feels it. A captain sent to a place the game enters only from below walks to the tile above it and stands there. On map 1 the plan believed a mine lay 1,093 points away, entered from above. The game's way to it runs 2,289 points, from the south and through a monster. The captain was sent, refused and sent again.
  - Done. A Way never takes a step the game forbids, so a place costs in the plan what it costs in the game.
  - Forces. The game sets the entry sides per object, and a mod may change them. The simulator never interprets an object, so the sides arrive as a fact of the tile.
  - Decided. The Ground holds one byte per tile, one bit per neighbour. A step joins two tiles only when the tile left and the tile entered both allow it. Open ground allows all eight. The Start writes one `side` line for each tile that closes a side. The file is version 3. A file of version 1 or 2 loads with every side open.
  - Rejected. A fixed rule in the Atlas that no place is entered from above. The game holds exceptions per object, and the copy would drift.
  - Mapping. `Ground::sides` and `Ground::joins` are new in `core/include/vanguard/sim/start.h`. The search in `core/src/sim/atlas.cpp` asks `joins` for every step. The plugin's Survey fills the sides from the game's own rule (R34 of the adventure note).
  - Built. The core runs 346 tests. The tool gains `way`, which prints the believed hops from a hero to a place, `roll --ahead`, and `mornings --rolling --orders`, which prints each hero's legs and aim for the day.
  - Measured, one match. `runs/sides-a` against `runs/long-roll-a`, both on map 1 over 56 days with the planner not told the judged day. The seat fights 13 battles where it fought 6. Its general is level 4 on day 37, where it stayed level 1 until day 50. The seat's whole army is 43.0k, 105.6k and 178.7k on days 28, 42 and 56, where it was 54.7k, 112.4k and 194.7k. That is inside the noise of one match. The seat is still last of six, with 10 guards beaten against 33 to 44.
  - Open. The seat's army stays in the town. On day 56 the garrison holds 106k of the 179k, and no hero fetched it after day 37. Forty orders still end stuck.
- r18. Section 2, Worth. A played month is reckoned by a role of its own.
  - Who feels it. A seat with no judged day never fetches the army its town grows. Each morning the plan looks two weeks ahead and is scored on the last day alone. The garrison grows every week, so a fetch on the last day is never worse than a fetch today. The next morning the last day has moved, and the fetch moves with it. In `runs/sides-a` no hero fetched the garrison between day 37 and day 56.
  - Done. A plan with no judged day holds the army in the general's hands as early as the walk allows.
  - Forces. How the days of a month add up varies with what the planner was told, apart from what a Position is worth (F3). A planner told its judged day is paid on that day alone. A planner told nothing is paid by every day it is strong.
  - Decided. Reckoning is a role beside Worth. The Season prices each evening by the Worth and asks the Reckoning for the month. Last evening returns the last price. Every evening returns the mean. The choice is made at assembly: the plugin picks Every evening when no judged day is set, and the tool takes `--reckon last|every`.
  - Rejected. A discount per day inside Lead worth. A Worth sees one Position and knows no calendar. A carried aim that pins the fetch to a date. The plan is bred anew each morning, so the score has to pay for the early fetch.
  - Mapping. `Reckoning`, `LastEvening` and `EveryEvening` are new in `core/include/vanguard/sim/worth.h`. `play` takes an `Evening` to call at the end of each day, and `Season::played` returns the end and the reckoned worth (`core/src/sim/breeder.cpp`). The Niches breeder scored its first seed by the Worth of the end, apart from the Season. It now takes the Season's reckoning.
  - Built. The core runs 350 tests.
  - Checked on saved mornings. `breed --days 15 --months 12000 --worth lead --daily` on mornings 45 and 50 of `runs/sides-a`. By the last evening the general's force stays near 110k and jumps to 315k on day 59 and to 291k on day 60. By every evening it reaches 228k on day 48 and 264k on day 54, the day its walk to the town ends.

- r19. Section 2, Rulebook. A seat sells the resources nothing it owns can use.
  - Who feels it. A seat with a full store of wood and gems buys fewer troops than a rival with the same land. In `runs/sides-a` the five stock seats sold 16k to 33k of gold in resources by day 56. Our seat sold nothing and ended with resources worth 14.9k at the market.
  - Done. Each morning the seat holds no resource beyond what its unbuilt buildings and its waiting troops cost, when its market buys that resource.
  - Forces. The rate varies with the number of markets a seat owns, so it arrives as a fact of the Start. What to keep does not vary: a resource a building still costs is worth more in the building than at the market's rate.
  - Decided. Market is a rule of the Rulebook. The Start carries the gold one unit of each resource sells for, zero where no market buys it. The day opens with the sale, before any building. The sale keeps the cost of every building not yet raised and the cost of the troops waiting in a raised dwelling. The rest turns into gold. The Campaign writes one sell Order per resource sold, and the Herald hands it to the game.
  - Rejected. A habit that sets how much to sell. Inside a two-week month a plan that sells everything always scores higher, so the breeder would learn to strip the store. A purchase of a missing resource with gold. The rate is a tenth of the sale rate with one market, and no saved morning shows a building waiting on one resource alone.
  - Mapping. `Rules::sale` is new in `core/include/vanguard/sim/start.h`, written as one `sale` line. A file with no such line sells nothing. `Rulebook::sell` and `Tally::soldGold` are new. `Sell` joins the `Order` variant in `core/include/vanguard/sim/campaign.h`. The plugin's Survey fills the rates from the game's own offer (R36 of the adventure note). The Kingdom planner already sold by the same keep rule (`Outlay::sales`).
  - Built. The core runs 358 tests. The tool takes `--sale N`, which prices wood and ore at N and the four rare resources at twice N on a saved morning with no sale line. Its daily table gains a `sold` column.
  - Checked on saved mornings. `breed --days 14 --worth lead --reckon every --daily --sale 25` on morning 28 of `runs/sides-a`. The seat sells 2,775 of gold on day 28 and 8,175 by day 41. It spends 61.6k on troops by day 41, where it spent 54.8k with no sale.

- r20. Section 2, Appraisal. A plan paid on every evening is also paid for its income.
  - Who feels it. A seat scored by Lead worth on every evening stays poor. A Capitol raised on day 10 of a two-week month pays four evenings of troops, so the plan buys troops in its place. Replayed from the first morning of `runs/sides-a` (`roll --days 28 --ahead 14 --worth lead`), the seat ends day 28 with 2500 gold a day and 78k of army by every evening, against 4500 a day and 102k by the last evening.
  - Done. A plan with no judged day raises its income buildings as early as a plan judged on the last day, and still holds its army in the general's hands early.
  - Forces. What a Position is worth varies with what its owner will still gain from it after the last day played (F3). Income is the part of a Position that pays after the month ends.
  - Decided. Prospect worth is a variant of Worth. It adds to the Lead worth the army the seat's gold income buys over a number of days, at the default gold price of army (`Habits{}.armyGold`). The assembly gives it the days the Drill looks ahead, so the income counts for one more month of the same length.
  - Rejected. Rising weights on the later evenings inside Every evening. They trade the early fetch back for the late building, and no weight fits both. A longer month. It costs playing time each morning and still ends before a Capitol pays.
  - Mapping. `ProspectWorth` is new in `core/include/vanguard/sim/worth.h`. The tool takes `--worth prospect`, the arena takes `--worth prospect`, and the plugin reads `VANGUARD_WORTH=prospect`.
  - Built. The core runs 360 tests.
  - Checked offline. The same replay with `--worth prospect --reckon every` ends day 28 with 5500 gold a day, 122k of army and a general's force of 118k, against 88k by Lead worth on the last evening. On ten saved mornings of `runs/sides-a` (days 12 to 30) the general heads for its town on six mornings, against one by Lead worth on the last evening and nine by Lead worth on every evening.
- r21. Section 2, Works, and the Start. A seat's plan orders only what the game will build.
  - Who feels it. A seat with two towns stops building. In `runs/like-b` the plan ordered a shipyard in the home town on 25 mornings and a Capitol in the second town on 18. The game refused each one, because the home town has no water beside it and a player holds one Capitol. The home town built nothing after day 29, and up to 35,000 gold sat unspent.
  - Done. A saved morning lists no building its town can never raise, and the plan orders no second Capitol.
  - Decided. The Start marks a building one player may hold once as lone, and the Works refuses it while another seat holds the same building. The game adapter leaves out of the Start every building the game says the town can never raise. The file is version 4. A file of version 1 to 3 loads with no lone building.
  - Rejected. A list of building numbers in the core. Which building is lone is a fact of the game, so the adapter names it.
  - Mapping. `BuildingSpec::lone` is new in `core/include/vanguard/sim/start.h`, and `Rulebook::canBuild` reads it. The plugin's Survey asks the game for each unbuilt building (`plugin/Survey.cpp`).
  - Built. A plan that names a lone building another seat holds passes over it and builds its next choice. The core runs 367 tests.
- r22. Section 2, Works. A horde building leaves its dwelling selling.
  - Who feels it. A seat stops buying a creature level once its town raises the horde building of that level. In `runs/truth-b` the home town held 114 creatures of its second level and 33 of its fifth on day 56, with 41,000 gold in the purse. Those 147 creatures cost 35,700 gold and are worth 57,700 of army, the gap between the seat and the middle stock seat.
  - Cause. The game names the dwelling a horde building draws over, in the same field an upgraded dwelling uses for the dwelling it takes over. The Works read every such link as a takeover, so the level had no dwelling left to sell from.
  - Decided. A dwelling is taken over only by a raised dwelling of the same creature level. Any other building that names it leaves it selling.
  - Rejected. Dropping the link in the game adapter. A saved morning from before the change would still lose the level, and the rule about what sells belongs to the Works.
  - Mapping. `Rulebook::dwellingOf` in `core/src/sim/rulebook.cpp`.
  - Built. A town with a dwelling and a horde building that names it sells the dwelling's creatures. On the day 50 morning of `runs/truth-b` the plan now buys the 33 fifth-level creatures. The core runs 368 tests.
- r23. Section 2, Campaigner and Herald. A turn looks again when a hero sees new land.
  - Who feels it. A hero at the edge of the seen land walks one step into the fog a day, then spends the rest of the day walking home. In `runs/truth-b` the scout reached 143,158 on day 11, 147,159 on day 12 and 151,162 on day 13. Each day it then walked back toward its town at 130,168. It gained four to seven tiles a day out of fifteen.
  - Cause. The Campaigner planned once a morning, on the land seen that morning. Past the edge that land holds nothing, so the next order of the day is the best thing already known, and that lies behind the hero. The Herald sent that order before anyone looked at what the walk had shown.
  - Decided. A turn is up to `Drill::rounds` rounds, four by default. In every round but the last, a hero that arrives on a tile with unseen land in sight gets no further order. When such a hero has movement left, the Campaigner asks its scout for a new Start, breeds again from the carried Brief and carries out the rest of the day. A later round plans with one share in `rounds` of the months and of the time. The Outlook stays the first round's.
  - Rejected. A rule that keeps an exploring hero walking outward. It is a hand rule, and it picks a direction without a look at what the fog held.
  - Mapping. `Ground::unseenWithin` is new in `core/include/vanguard/sim/start.h`, and the Atlas counts a lookout's unseen tiles with it. `Campaigner::playRound` is new. The plugin reads `VANGUARD_ROUNDS` and the arena takes `--rounds` (R40 of the adventure note).
  - Built. A turn whose hero sees new land with movement left walks to the pile the second look shows, and never walks home in between. The core runs 371 tests.
- r24. Section 2, Handover. A captain keeps one whole creature.
  - Who feels it. A hired hero walks back to its town every day and never ranges out. In `runs/rounds-a` hero 11969 held one creature worth 357 and was ordered home on each of days 1 to 9. It arrived on six of them, and the garrison stayed empty. In `runs/rounds-b` the seat's heroes arrived at their town 23 to 38 times a week from week 4.
  - Cause. The Handover kept a token of 59 for every giver, the worth of one creature of the largest tavern army. A giver that held one creature worth more than the token was read as able to leave the rest, 298 here, and the Campaign priced the walk home at that gain. The game cannot split one creature, so the giver left nothing, the next morning showed the same army, and the plan ordered the same walk.
  - Decided. The Start lists the worth of one creature of each kind (`heads`). A giver keeps one creature of its weakest kind at that worth. A kind the Start does not list keeps the token. A giver that holds no more than that one creature has nothing to hand over, so the seat is spent for it.
  - Rejected. A plugin that leaves a part of a creature: the game has no such move. A rule that stops a hero from walking to its town twice: it hides the wrong price and leaves the forecast wrong.
  - Mapping. `Rules::heads` is new in `core/include/vanguard/sim/start.h`, with a `heads` line in the Start file. `Rulebook::keeps` names the troop that stays, and `leave` and the Campaign's hand-over price both read it. The plugin's Survey fills the list from the game's creatures.
  - Built. A captain with one creature leaves nothing in its seat and gets no order home. The core runs 375 tests.
- r25. Section 2, Captain, Dawn and Handover. Section 7, A12. A captain walks a day at the pace of its slowest troop.
  - Who feels it. The seat's main army changes hero every two or three days and spends those days in the town. In `runs/heads-a` the heroes arrived at their town 19 times in 14 days, both held one creature on day 5 while the garrison held 8,599 of army, and the seat beat no guard where stock seats beat 5 to 12.
  - Cause. The Start gave each hero the day's move points the game showed that morning, and the Rulebook kept them as the hero's own. The game sets them from the slowest troop the hero carries. A helper with one fast creature showed 1,900 points and the army's holder 1,560, so the plan named the helper general and moved the army to it. The game then slowed the new holder and sped up the old one, and the next morning's plan moved the army back.
  - Checked on a saved morning. Day 6 of `runs/heads-a`, bred whole with `mornings --rolling --worth prospect --reckon every`. The morning as saved names the helper general and walks the holder home. The same morning with the helper's points set to the holder's keeps the holder as general and sends it to a pile and a boost.
  - Decided. The Start lists the speed of each kind (`speeds`) and, for each hero and for a hired one, the day's move points at each speed (`strides`), with that hero's own bonuses. Dawn gives a captain the points of its slowest troop. A captain that leaves its troops keeps one creature of its fastest kind, the cheapest of them on a tie, as the game adapter does. A captain with a troop of unlisted speed, or a Start with no strides, keeps the points the Start measured and the weakest kind.
  - Rejected. A rule that holds the general for some days: TRIED lists it as refused, and it would leave the forecast of the walk wrong. A cost on a change of general: a weight set by hand.
  - Mapping. `Rules::speeds`, `Rules::hireStrides` and `HeroSpec::strides` are new in `core/include/vanguard/sim/start.h`, with a `speeds` line and a `strides` tail on the hero and hire lines of the Start file. `Rulebook::pace` is new, `dawn` calls it, and `keeps` picks the fastest kind. The Survey fills the three from the game's movement table and each hero's land movement bonuses.
  - Built. A captain that takes the troops of its seat walks the next day at their pace, and one that left them walks at the pace of the creature it kept. The core runs 381 tests.
- r26. Section 2, Way, Campaigner and Herald. Today's orders come from the land the plan was scored in, and a walk into the fog ends on the last seen tile.
  - Who feels it. The seat stays in its home pocket for two weeks while the stock seats take a second town in the first. In `runs/pace-truth` the seat held 13,800 of army and 2,500 of income on day 14 and took its second town that day. The first morning rolled offline on the true land goes east on day 4 and holds 23,384 of army and 4,500 of income on day 14.
  - Cause. The Season scores a plan in a Land, where the ground under the fog can be walked. The Campaigner then drew the day's orders from the Start as seen, where that ground is closed. A target the seat sees through its ally has a way in the Land and none in the seen Start. The orders skipped it and fell back to the nearest pile at home. The plan was scored for moves the game never got.
  - Checked on five saved mornings. Days 2 to 6 of `runs/pace-truth`, bred with the true land. On each the Land's first leg is the pile at 140,159 beyond the pocket's exit, and the orders from the seen Start stay in the pocket.
  - Decided. A Way names the last tile of its path the seat has seen, with the cost to reach it. When the path leaves the seen land, the Campaign orders a Venture to that tile in place of the leg and drops the stops past it. The Campaigner draws the orders and the outlook from the Land of the first seed, with the plan renamed into it. The Herald walks a Venture and ends that hero's orders for the round, and the turn looks again (r23).
  - Rejected. Scoring plans on the seen Start alone: that is the bare Beyond, and it scores no move past the fog (r7). A rule that sends a hero to the exit: a rule by hand, and the plan already holds the move.
  - Mapping. `Way::edge` and `Way::edgeAt` are new, filled in `Atlas::search` and read through `Atlas::edge`. `Venture` joins `Order` in `campaign.h`, and `route` in `campaign.cpp` writes it. `Season::landOf` names the Land of a seed. `Campaigner::playRound` and the Herald read that Land. A playout is unchanged, because only the orders read the edge.
  - Built. On the five saved mornings the Land's orders now walk to 136,162 or 136,161, the last seen tile before the exit. The core runs 386 tests.
- r27. Section 2, Worth. Muster worth counts every hero's force and every garrison beside the income.
  - Who feels it. The seat ends day 56 with 162k of army where a stock player in the same seat holds 257k (`runs/edge-b` against `runs/stock-ref`). In the second month the seat lost 57k of troops in fights and left 35k standing in its towns. A second hero walked 14,647 of army into a guard of 13,666 that the forecast priced at 70% of that army, and lost 11,646.
  - Cause. Prospect worth counts the strongest hero alone. Every other hero's army and every garrison is worth nothing in the score, so a plan pays nothing to lose one or to leave one unbought.
  - Decided. Muster worth is a variant of Worth: each living captain's army times its might, plus each garrison, plus the income term of Prospect worth. No weight is new.
  - Rejected. A share under one for the armies outside the strongest hero: a weight set by hand. Army worth: it counts no might and no income, so it raises no income building (r21).
  - Mapping. `MusterWorth` is new in `core/include/vanguard/sim/worth.h`. The tool takes `--worth muster`, the arena takes `--worth muster`, and the plugin reads `VANGUARD_WORTH=muster`. The tool's `--prospect <days>` sets the days of income a worth counts apart from `--ahead`.
  - Built. The core runs 387 tests.
  - Checked in a match. `runs/muster-a`, 56 days on map 1 in the tan seat: 324,667 of army on day 56 against 161,826 by Prospect worth and 256,792 for the stock player in that seat, 20 guards beaten against 12, 221,570 gold of troops bought against 154,840. The seat is fourth of six. Saved mornings bred offline do not show the change: one breed moves the fights of a plan by 9 to 21, more than the two worths differ.
- r28. Section 2, the turn. A walk a guard halted makes the turn look again.
  - Who feels it. The seat loses heroes that were only exploring. In `runs/muster-a` two heroes walked into one guard at 105,159 on day 44, with 7,815 and 1,402 of army against 23,226 and 18,802. In `runs/muster-m2` two more died on days 4 and 28, with 3,736 against 7,320 and 3,872 against 24,708. In `runs/edge-b` one died with 2,343 against 27,104.
  - Cause. The guard stood in the fog when the plan was bred, so no order named it. The walk followed the game's path, and the game's path may end its day on a tile a monster watches. The step onto that tile starts the fight.
  - Decided. The walk reads who watches the next tile before each step. A watcher the order did not aim at halts the walk, with the new move result Halted. The Herald counts a halted walk as a look, so the turn breeds again with the guard now in the belief. `wakes(watcher, target)` in the core's passage rules is the test: a guard the walk aims at is a fight the plan chose.
  - Rejected. A strength test at the step, fighting when the forecast says the hero wins: the plan did not price that fight, so the choice belongs to the next breed. A halt that ends the hero's day: the hero keeps its movement for the order the next round gives it.
  - Mapping. `MoveResult::Halted` is new in `core/include/vanguard/types.h`. `wakes` is new in `core/include/vanguard/passage.h`. The Herald in `core/src/sim/campaigner.cpp` looks again after a halted leg or venture. The fallback planner bans a halted aim as it bans a stuck one. The plugin's walk in `plugin/VcmiGame.cpp` asks the game for the watcher of each next tile.
  - Built. The core runs 389 tests.
  - Checked in a match. `runs/halt-a`, 56 days on map 1 in the tan seat: the walk halted once, on day 25 before a guard at 156,173, and no hero died on an explore order. The seat still ended last of six with 127,763 of army, for two causes this entry does not touch. One enemy hero with 112,787 of army beat eight of the seat's heroes one after the other, and fifteen defences cost 129,640 of army. Two heroes attacked a walled enemy town at 1.8 and 2.1 times its garrison and lost 39,608. The same settings gave 324,667 in `runs/muster-a`, where no enemy hero came, so one match cannot rank two builds that differ by less than that.
- r29. Section 2, the rules of a month. An enemy hero strikes at night. This revises A2.
  - Who feels it. The seat loses its heroes while they stand still. In `runs/halt-a` one enemy hero with 154,038 of force walked the seat's land from day 37 to day 46 and beat a hero on eight nights. Fifteen defences in the match cost 129,640 of army, and the seat ended last of six.
  - Cause. The plan read no enemy hero. A month in the simulator had one kingdom alone (A2), so a hero left in the open within a day's walk of a stronger enemy cost nothing in any plan.
  - Decided. A place may carry a reach: the movement points its guard walks in one night. A place with a reach and a standing guard is a rival. At each dawn, before the day turns, every standing rival strikes once. It strikes the captain or the seat without a captain that holds the most troops, among those it reaches and expects to beat. It reaches a target when the way from its place costs no more than its reach and every guard on that way has fallen. It expects to beat a target when the Meeting gives our side less than one chance in two. A captain on a seat defends with the garrison of the seat. A defence lost kills the captain and empties the garrison. A defence won fells the rival, costs the loss share and pays the guard's experience. A captain in mid-walk is reached through the place behind it or the place ahead of it, whichever is nearer, which reads the captain as nearer than it is. A rival is a place like any other for an attack: a plan may aim at it, and the default order takes it when the captain can beat it.
  - Rejected. A rival that walks, with a rule for where it goes: the plan is bred again each morning from where the enemy then stands, and a pursuit rule is a guess about another player's mind. A new record kind beside the place: the fight, the way and the target of an order are the place's already. A penalty on the worth for standing near an enemy: the forecast must lose the troops, so that a garrison, a retreat and an attack are each priced by the same rule.
  - Assumed. The rival reaches one more day of its movement each forecast day, loses nothing when it wins and does not grow (A19, revised in r39). A seat it beats passes to the enemy with its income and its waiting troops (A20, revised in r38). A defence in a seat gets no wall (A21). An enemy hero inside a town, in a garrison or on a boat is not a rival (A22).
  - Mapping. `PlaceSpec::reach` is new in `core/include/vanguard/sim/start.h`, written as a trailing `reach <n>` on the place line when above 0, so the start version stays 4. `Atlas::rivals()` lists the nodes. `Rulebook::raid` runs at the start of `Rulebook::dawn`, with `reaches`, `nears` and `fall` beside it in `core/src/sim/rulebook.cpp`. The plugin's survey in `plugin/Survey.cpp` writes one rival for each enemy hero that stands on seen land outside a town: its guard is its army times its might, its reach is its movement on land.
  - Built. The core runs 404 tests, 15 of them new in `core/tests/sim/test_raid.cpp`.
  - Checked on saved mornings. Two mornings of `runs/halt-a` were bred again with the raider written in by hand at its last fight. On day 43 the plan without it sends the hero with 34,128 of army toward a chest at 154,148, where the raider killed it that night in the match. The plan with it sends that hero to a lookout at 171,171, away from the raider, and its forecast loses no fight. On day 38 the default plan is worth 363,527 without the raider and 274,869 with it, so the forecast now counts what the raider takes.
  - Checked in a match. `runs/rival-a`, 56 days on map 1 in the tan seat: 321,620 of army on day 56, second of six behind 436,401, with no hero lost and no defence fought. The match does not test the strike. One morning of 57 held an enemy hero, on day 32, with 13,746 of force, and no enemy hero came at the seat. The match shows only that the survey writes a rival when one is in sight and that the plan runs to day 56 with it.
- r30. Section 2, the rules of a month. A hero walks its troops to the general. This revises A11.
  - Why. The search did not gather. On 24 saved mornings of `series9-m1-orange` and `series9-m2-tan` the kept plan named a main hero on 9. Troops entered at the towns and at hired heroes, and they changed hands only in a seat the general stood in. With hand-over made free in an experiment the plan named a main hero on 20 of 24, at +2% of worth. So the missing rule was the walk, not the will.
  - Rule. `Rulebook::deliver` hands a captain's troops to the general when the general is within the captain's points today, by a direct way with every stop fallen. The captain takes its seat's garrison along, keeps the hire token, ends at the node of the general and pays the walk plus what the general has walked today. `Rulebook::carry` sends a captain that is farther away toward the general's node and marks it a carrier. A carrier keeps its troops through a rally and through a hand-over at a seat, and musters the garrison of a seat it stands in. The mark falls when the captain arrives, turns, halts or loses a fight.
  - Distance. `Atlas::far` gives the walking distance between two nodes over any number of hops, cached. `Rulebook::apart` reads it from a captain to the general. Before, the Atlas knew a distance only between two nodes within reach of each other.
  - Default order. A captain's default order now weighs an errand beside its best prize: the strength the general would gain, at the plan's army gold, over the days of the walk. One errand is the walk to the general. The other goes by a seat where troops wait and then to the general. The second is left out when the general aims at that seat itself. The search can also give the order by leaving a captain with no target near a general.
  - Order. `Carry{captain}` is the new order the campaign writes. The Herald calls the game's new `carry` command with the hero and the general, and the captain is done for the day unless the game says it arrived.
  - Assumed. After a hand-over the giver stands where the general stood when the order was read (A23). A carrier walks to the general's node as of the order and decides again each morning. A carrier that halts in a seat drops its load at the next rally. A carrier in a seat musters what other heroes left there.
  - Mapping. `Captain::carries` in `core/include/vanguard/sim/position.h`. `Delivery`, `apart`, `delivery`, `deliver` and `carry` in `core/src/sim/rulebook.cpp`. `Carry`, `carried` and `errand` in `core/src/sim/campaign.cpp`. `Commands::carry` in `core/include/vanguard/game.h` and `AimKind::Carry` in `core/include/vanguard/intent.h`. In the plugin `VcmiGame::carry` takes the garrison of the town the hero stands in, walks to the general's tile and regroups in the exchange the game opens. Two heroes in one town regroup with no walk.
  - Built. The core runs 416 tests, 12 of them new.
  - Checked on saved mornings. The same 24 mornings were bred again. The kept plan names a main hero on 15 of 24 against 9. The strongest hero holds 0.54 of all troops at the end of the forecast on average, and more than half on 15 mornings. The bred worth moved by -1% on map 1 and +1% on map 2, inside the spread of single breeds.
  - Corrected in r31. That reading bred 12000 months on the bare land. A match breeds about 3000 months a day on Likeness lands. Under those conditions the kept plan names a main hero on 10 of 24.
- r31. Section 2, Likeness. A seen wall goes on into the fog, and the fog is drawn whole. This revises r7.
  - Who feels it. A player who faces Vanguard meets heroes that keep their troops apart. In `series12-m2-tan` the seat ends second of six with eight heroes of level 1 to 3, and its strongest hero holds 32% to 49% of the troops. The plan of a match ordered a hand-over five times in `series12-m1-orange` and never made one hero its main one for long.
  - The cause. Likeness opened every fog tile as plain ground. A hero walked around any seen wall or guard through the fog, so the forecast reached most seen prizes with no fight and one strong hero bought nothing. On the orange seat of map 1 the forecast held 57 seen prizes in free reach on day 12 and 89 on day 28. The true land holds 25 and 32. On the true land the plan names a main hero on 4 of 4 mornings of map 1.
  - Sides. The seen walkable ground splits into sides: the tiles a hero joins by walking over seen ground alone. Each side spreads into the fog, first over the four straight neighbours and then over the diagonals, so a border runs midway between two sides and does not lean.
  - Walls. A fog tile is a wall when a neighbour belongs to another side and that neighbour is seen or has the greater side number. A wall tile cannot be walked and takes no drawn place.
  - Doors. Two sides that touch get one door in each land. The door is one wall tile opened as a passage, with a guard on an open fog tile beside it whose own side keeps another open tile. The guard is drawn from the loose monsters the seat has seen, else from the guards of seen prizes. With no guard seen the door stands open. No prize is drawn on a door or beside it. Each land draws its own door from the land's number and the two sides.
  - Reach. Likeness now draws the whole fog unless a reach is given. With a reach of 24 tiles the fog of two sides often did not touch, so no door joined them. On map 2 day 28 that left 63 seen prizes that no walk reached. With the whole fog all of them are reached, 51 free and 103 behind a fight. A reach of 96 and the whole fog give the same lands on the 180-tile maps.
  - Mapping. `Fog`, `Gap`, `sidesOf`, `wallsOf`, `gapsOf`, `openDoors` and `keepersOf` in `core/src/sim/beyond.cpp`. `Likeness::WholeFog` in `core/include/vanguard/sim/beyond.h`. The plugin builds `Likeness` with no reach, so it follows the default. `vanguard_sim mornings --save <prefix>` writes each drawn land to a file.
  - Built. The core runs 420 tests, 4 of them new.
  - Checked on the drawn lands. A walk from the town over a drawn land counts the seen prizes it reaches with no fight. Map 1, orange seat: 29 on day 12 and 33 on day 28, where the true land holds 25 and 32. Map 2, tan seat: 46, 51 and 65 on days 16, 28 and 40, where the true land holds 44, 43 and 63. The true land asks three fights or more for 63 seen prizes on map 2 day 28, and the drawn land for 17 (A24).
  - Checked on saved mornings. The 24 mornings were bred again at 3000 months on Likeness lands. Map 1 names a main hero on 10 of 12 mornings, against 7 before. Map 2 names one on 0 of 12, against 3 before, and the plan with no main hero leads by 8% to 15% on each. On the true land map 2 names one on 2 of 4 mornings. The count of mornings with a main hero is a noisy reading, so the walk over the drawn land is the check this entry closes on.
  - Cost. Three lands take 1.7 to 3.0 s of processor time to draw with the whole fog, against 0.5 to 0.7 s at 24 tiles. The months bred a second do not move.
- r32. Section 2, the default order. A hero far from its town weighs going home for the troops that wait.
  - Who feels it. A player who faces Vanguard meets a seat that leaves its bought troops in town. In `series12-m2-tan` the garrison grows each day from 20k on day 50 to 74k on day 56, a quarter of the seat's army, and no hero goes in. One hero stands 10 tiles from the town on day 52 and walks away to collect.
  - The cause. The default order scores a town only among the places within 3000 movement points of the hero, about two days of walking. Past that, a hero goes home only when its bred targets say so or when it carries troops to the main hero. Map 2 names no main hero, so nobody fetches. On 5 saved mornings of that seat the forecast fetches the garrison 9, 7, 5, 1 and 10 days after the morning.
  - Checked first. A worth that counts no garrison (field worth) was read on 10 mornings and dropped. The fetch came no sooner, and on one morning 186k piled up in town for 14 days though it counted for nothing. The worth is not the lever.
  - The rule. `fetch` reads each known town of the seat over the long walk (`Atlas::far`). It scores the troops the hero would take there, at the gold of an army point, over the days of the walk. That is the score every near place gets. When it beats the best near place, the hero aims at the town. The rule holds for the main hero, and for every hero when the seat names none. A hero under a main hero keeps its errand. A first hop the hero does not dare leaves the near places in charge.
  - Mapping. `fetch` and its call in `orderFromDefault`, `core/src/sim/campaign.cpp`.
  - Built. The core runs 421 tests, 1 of them new: a hero 44 tiles from a town with 5000 troops walks home and takes them, where it went for a pile of 10 gold before.
  - Checked on saved mornings. The 10 mornings were bred again at 3000 months on Likeness lands. On the tan seat of map 2 the garrison is fetched 6, 4, 3, 2 and 4 days after the morning, against 10, 8, 6, 2 and 11 before. The heroes end the forecast with 344k of troops on average against 332k. On the red seat of map 1 the plan keeps its strongest hero as the main one on mornings 50 to 54 and walks it 85 tiles to a town that holds 128k, where the plan before named a weaker hero that stood near. The bred worth moves by -3% on the tan seat and +6% on the red seat, inside what one breed moves.
- r33. Section 2, towns. A town the seat does not hold is a place a hero can take, and a seat from the day it is taken.
  - Who feels it. A player who faces Vanguard keeps the neutral towns near it. In the matches on record Vanguard walked past neutral towns guarded by 2k to 11k of troops while it held 58k to 300k. The stock seats' record ties the army to the towns: a median of 241k on day 56 with one town, 287k with two, 329k with three and 386k with four or more.
  - The cause. The forecast knew a foreign town as a place that pays 500 gold a day once owned. It knew nothing of the troops the town sells or of what the seat could build there. Over a horizon of 14 days that is about 5000 gold, so the guard never paid. A price check on 10 saved mornings showed the size of the gap: the kept plan takes the town on 0 mornings at 500 gold a day, on 5 at 2000 and on 6 at 4000.
  - The rule. A start may list a town the seat does not hold (`TownSpec::held`), with its buildings and the creatures that wait. Such a town has no seat node. It stands on the place of its id, and a start that lists one with no such place is refused. Before a hero takes it the town gives no income, no garrison, no build and no hire, and its dwellings fill at half the weekly growth, the game's rule for a neutral town. A hero that takes the place holds the town (`Rulebook::holds`): the seat pays its income, builds, sells its creatures at full growth and takes a hero's troops like any seat. The default order prices such a town by half the strength it sells up to the horizon (`Rulebook::sells`, `BoughtShare`), at the gold of an army point, beside the place's daily gold. A town not held is never spent, so a hero aims at it even when it pays no gold.
  - Rejected. A higher flat price for a town: a weight set by hand, and the check above shows no single figure fits. A second kind of node for a foreign town: the place already carries the guard, the owner mark and the walk.
  - Mapping. `TownSpec::held` and the text form (`core/include/vanguard/sim/start.h`, `core/src/sim/start.cpp`, version 5, an older text reads every town as held). `Atlas::seatAt` and the seat node of a town not held (`core/src/sim/atlas.cpp`). `holds`, `grows` and `sells` (`core/src/sim/rulebook.cpp`). The read, the errand, the fetch and the spent test (`core/src/sim/campaign.cpp`). The rally (`core/src/sim/campaigner.cpp`).
  - Built. The core runs 433 tests, 12 of them new in `core/tests/sim/test_capture.cpp`: the town is a place and no seat, gives nothing before a hero takes it, is a full seat after, fills at half rate and then at full rate, sells what waits and what the weeks bring, is refused with no place, draws the default order by its troops and loses to a pile when it sells nothing, and a forecast takes it, builds in it and buys its troops.
  - Checked on saved mornings. Ten saved mornings with no town of this kind forecast the same as before the change, line for line. The same ten were read again with each neutral town in sight listed as a town not held, with the buildings of the seat's own town on day 1 as a stand-in. The kept plan takes the town on 3 of the 10, 5 to 12 days out, against 0 before. After the capture the forecast raises the seat's income by the town's 500 gold, builds a town hall there and grows about 10k of troops in it by the horizon. The gain inside 14 days is about 24k on a seat worth about 450k, so the plan finds it on some mornings only (A25).
- r34. Section 2, towns. A seat upgrades the stacks that stand in it to the top tier it has built.
  - Who feels it. A player who faces Vanguard meets armies of base creatures late in the game. On day 42 of `runs/series15-m1-red` the garrison held top-tier kinds alone, and eight heroes away from town held base and first-upgrade stacks. Upgrading all of them would have added 14.5k, 28.4k and 33.4k of army on days 28, 42 and 55, about 15% of the total on day 55, for 12.5k, 20.3k and 24k gold. On the same days 24.7k to 26.4k gold sat unspent.
  - The cause. The forecast had no upgrade (A16), so the plugin never ordered one. The gold stayed in the purse because `works` kept the whole gold price of the next plan building, a tier-7 dwelling that needs 20 mercury while the seat held 6 and earned none.
  - The rule. `Rulebook::refit` turns each stack of a kind the town sells into the top built tier of its level, for the difference of the two unit prices a creature. It takes whole stacks only, ranks the kinds by strength gained a gold, and spends no gold kept for a building. It reaches the garrison and every captain standing in the seat. The day refits each seat after it levies, and again when a captain arrives at a held seat, so the order follows the walk. A seat node is not spent while the seat could upgrade a stack of the captain (`Rulebook::refits`), and the read, the fetch and the plan target count that gain beside the troops handed over. `works` keeps gold for a building only when income brings every other resource it lacks, and then only the part the gold income will not bring back by that day.
  - Rejected. A partial upgrade of a stack: it splits one kind over two slots of seven. A fixed number of days to wait for a resource: a weight set by hand. Buying the missing resource: one marketplace sells a unit of a rare resource for about 5000 gold.
  - Mapping. `Refit` in the order variant (`core/include/vanguard/sim/campaign.h`). `refit`, `refits`, `promote` and `tierOf` (`core/src/sim/rulebook.cpp`). `homecoming`, `awaited`, the arrival refit in `act` and the keep in the context (`core/src/sim/campaign.cpp`). The Herald's `give(Refit)` (`core/src/sim/campaigner.cpp`). The `refits:` column of `--orders` (`core/tools/vanguard_sim.cpp`).
  - Built. The core runs 450 tests, 16 of them new in `core/tests/sim/test_refit.cpp` and one in `core/tests/sim/test_campaigner.cpp`.
  - Checked on saved mornings. With the morning rule alone, mornings 28, 42 and 55 of `runs/series15-m1-red` ordered no upgrade, because the old stacks stood away from town. With the arrival rule and the seat's gain in the read, the day-42 plan walks five heroes home, the main hero among them, and mornings 49 and 55 order upgrades. Thirteen mornings of days 2 to 16 raise a building on the same nine days as before the keep rule, and levy on four days against one.
- r35. Section 2, towns. A plan may stop the dwellings a town raises on its own.
  - Who feels it. A player who faces Vanguard meets a seat that spends its building gold on cheap dwellings while its top dwelling stays unbuilt. The top dwelling was missing in 8 of 13 matches of series 12 to 16.
  - The cause. On a day the plan names no building, the default builder raised the best gold income, then the cheapest dwelling it could reach. A plan had no way to hold that gold for a building it names later.
  - The rule. `Habits::dwell`, on by default. When off, the default builder raises gold income alone and the plan's goals raise every dwelling. The breeder flips it as one more habit move.
  - Rejected. Removing the default dwellings: the default plan then raises none, and every morning starts from the default plan. A ranking of dwellings by level in the default builder: a weight set by hand.
  - Mapping. `Habits::dwell` (`core/include/vanguard/sim/campaign.h`). `defaultBuilding` (`core/src/sim/campaign.cpp`). The habit move in `core/src/sim/breeder.cpp`. The `dwell` field of the habits line and the `--raise` option that forces plan goals (`core/tools/vanguard_sim.cpp`).
  - Built. Four tests in `core/tests/sim/test_works.cpp`.
  - Checked on saved mornings. Under the muster score, bred plans of `runs/series16-m1-red` switched the habit off on 24 of 30 mornings. Under the output score of r36 the habit stays on in 2 of 3 mornings of days 29 to 31, because a dwelling now adds to the score.
- r36. Section 2, the score. A plan may be judged by the army the seats put out in the days after the horizon.
  - Who feels it. A player who faces Vanguard meets a seat that sits on 10k to 32k gold each Sunday from week 4, owns no crystal mine by day 56 with three in sight, and has no top dwelling. Stock Nullkiller2 on the same seat ends with 4% to 14% more army.
  - The cause. The muster score counts two weeks of gold income as army at 0.7 gold a point, whether or not the seat can spend it. It gives nothing for a resource, a mine of one, a dwelling built late or the gold in the purse. So a plan that takes a crystal mine scores no more than a plan that walks past it, and a mage guild scores the same as the dwelling the crystal was for.
  - The rule. `OutputWorth(days)` plays `days` more days from the evening it judges. In them every hero stands still. Each seat gets its dawn, sells and buys goods, raises what the default builder raises, levies and refits, with the default plan. The score is every living hero's army times its might plus every garrison at the end. Gold counts through the troops it buys, a resource through the building it opens, a dwelling through the weeks it grows. The plugin plays `Drill::ahead` days, the same 14 the horizon looks ahead.
  - Rejected. A longer horizon: the breed's cost grows with every day played with heroes, and the end still needs a value. Goods counted at their sale price: a pile then scores as gold and a crystal mine as 500 gold a week. A value set by hand for each resource or dwelling: the operator wants no weight set by hand. The lesser of gold and supply as a formula: it repeats the rulebook's levy with its errors.
  - Mapping. The role `Worth::of(rulebook, position)` and `OutputWorth` (`core/include/vanguard/sim/worth.h`, `core/src/sim/worth.cpp`). `MusterWorth::mustered` holds the sum both scores share. `toil`, `enlist` and `seatsAlone` split the town work out of `day` (`core/src/sim/campaign.cpp`). `Season::played` hands the score the rulebook the plan was played on (`core/src/sim/breeder.cpp`). `--worth output` in `core/tools/vanguard_sim.cpp`.
  - Built. The core runs 462 tests, 8 of them new in `core/tests/sim/test_output.cpp`.
  - Checked on saved mornings. Under the muster score the 49 mornings of `runs/series16-m1-red` give the same orders and scores as before the split of `day`. A breed of 3000 months on day 36 takes 9.4 s against 5.1 s. The default plan scores 1% to 4% above muster on days 8 to 56. On day 29, a plan told to take the crystal mine's guard and the mine first gains 30.5k over the default plan under output and 21.7k under muster, with the same walk. Bred goals of days 29 to 34 are dwellings on every morning under output, the top dwelling's branch among them, against one dwelling in six under muster.
- r37. Section 2, towns. An upgrade of a dwelling adds no troops on the day it is built.
  - Who feels it. A player who faces Vanguard sees it pay for an upgraded dwelling and then buy nothing from it. In `runs/series16` the game refused 5, 8 and 3 recruit orders outright, each for a level whose upgrade was built the same morning or that had nothing waiting.
  - The cause. `Rulebook::build` added a week of growth for every dwelling building. The game adds it for the first dwelling of a level alone (`processBeforeBuiltStructure` in the game's `server/CGameHandler.cpp`). So the forecast counted a free week of the upgraded kind for each upgrade and ordered troops that did not exist.
  - The rule. `Rulebook::build` adds the growth when no dwelling of that level stood before.
  - Mapping. `Rulebook::build` (`core/src/sim/rulebook.cpp`).
  - Built. The core runs 463 tests, one of them new in `core/tests/sim/test_rulebook.cpp`.
  - Checked on saved mornings. On day 19 of `runs/series16-m1-red`, a plan told to raise the level-5 upgrade bought 3 creatures of that level with none waiting. With the rule it buys none of that level and 16 of the level that has 19 waiting.
- r38. Section 2, rivals. A seat a rival beats passes to the enemy (A20).
  - Who feels it. A player who faces Vanguard sees it buy troops into a town an enemy hero is about to take. In `runs/series17-m1-orange` an enemy hero of 149k took a town with a 23k garrison on the night of day 55, and the forecast still counted that town's income and growth for the two weeks after.
  - The cause. `Rulebook::raid` emptied the garrison of a beaten seat and left the seat held, so its income, its growth and the output worth after the horizon stayed in every plan.
  - The rule. `Rulebook::surrender` takes the seat's income and waiting troops away and marks its node `Lost`. `Rulebook::holds` reads a lost seat as not held.
  - Mapping. `Rulebook::raid`, `Rulebook::surrender` and `Rulebook::holds` (`core/src/sim/rulebook.cpp`), the `Lost` mark (`core/include/vanguard/sim/position.h`).
  - Built. The core runs 465 tests, one new in `core/tests/sim/test_raid.cpp` and one in `core/tests/sim/test_capture.cpp`.
  - Checked on saved mornings. Days 53 to 55 of `runs/series17-m1-orange` give no plan that saves the town, because the rival is 149k against the strongest hero's 95k. The rule is a truth fix of the forecast. Its effect on play is read by the duel ladder.
- r39. Section 2, rivals. A rival's reach grows by its daily movement each forecast day (A19).
  - Who feels it. A player who faces Vanguard takes its only town with a small hero on day 15 of a duel, while 7,390 gold and 14 troops of level 1, 10 of level 2, 7 of level 3 and 3 of level 4 wait in that town. In `runs/duel0-s201-b` the hero of 1.7k was two days away on day 13. The garrison held 616.
  - The cause. `Rulebook::raid` measured a rival's reach as one day of movement for the whole forecast. A town two days away was never at risk in the forecast, so the plan bought buildings and left the troops waiting.
  - The rule. `Rulebook::reachOf` gives a rival its daily movement times the days since the morning. `Rulebook::nears` and the seat check of `Rulebook::raid` read it.
  - Mapping. `Rulebook::reachOf`, `Rulebook::nears` and `Rulebook::raid` (`core/src/sim/rulebook.cpp`).
  - Built. The core runs 466 tests, one new in `core/tests/sim/test_raid.cpp`.
  - Checked on saved mornings. On day 14 of `runs/duel0-s201-b` the plan now buys 14, 8 and 3 troops of levels 1, 2 and 4 into the town, for a garrison of about 4.2k against the 1.7k hero. It bought 3 and 1 before. Day 13 still buys 2 and 1, so the town holds only if the next morning's plan buys the rest.
- r40. Section 2, rivals. A rival out of sight stays in the forecast for a week (A19).
  - Who feels it. A player who faces Vanguard picks off its small heroes one by one with a hero Vanguard saw days before. In `runs/duel0-s201-a` Vanguard saw enemy heroes on 12 mornings from day 12 to day 30, then lost a hero to an enemy it could not see on days 35, 38, 43, 52, 63, 65, 66 and 71. The forecast of those mornings held no rival.
  - The cause. The survey lists the enemy heroes in sight alone, so a hero that stepped into the fog left the forecast.
  - The rule. `Sightings::recall` keeps each rival with the day it was last seen. A rival not in sight this morning joins the start where it was seen, with `age` set to the days since. It is forgotten after 7 days. `Rulebook::reachOf` adds the age to the days it walks.
  - Mapping. `Sightings` (`core/include/vanguard/sim/sightings.h`), the `age` field of `PlaceSpec` and its `age` token in the start file, `Rulebook::reachOf`, and the bred survey in `plugin/VanguardAI.cpp`.
  - Built. The core runs 471 tests, five new in `core/tests/sim/test_sightings.cpp`.
  - Checked. The duel ladder reads its effect. Saved mornings of earlier runs hold no memory, so they cannot show it.
- r41. Section 2, rivals. A rival takes an empty seat it reaches, and a seat comes before a captain.
  - Who feels it. A player who faces Vanguard walks a hero of 2k into its empty home town on day 13 of a duel. Vanguard had moved the 2k garrison into its main hero two days before, with the rival in sight. Its 13k hero then attacked the walled town, lost, and Vanguard was out on day 14 (`runs/ladder2-r40/ppmap_s201_72-a`).
  - The cause. `Rulebook::raid` chose the target with the largest army it could beat and skipped any target with no army. An empty seat was never at risk in the forecast, so emptying it cost nothing.
  - The rule. A rival takes any seat it reaches whose defence it beats, an empty one included. A seat ranks above every captain in the field, and the largest army breaks ties inside each rank.
  - Mapping. `Rulebook::raid` (`core/src/sim/rulebook.cpp`).
  - Built. The core runs 473 tests, two new in `core/tests/sim/test_raid.cpp`.
  - Checked on saved mornings. On day 11 of that game the plan now keeps the 2k garrison. On days 12 and 13 it buys 7 and 6 troops of levels 2 and 3 into the town, about 3k, against the 2k rival.
- r42. Section 2, Worth. A fallen captain costs Muster and Output worth the price of a hire.
  - Who feels it. A player who faces Vanguard catches its small heroes one by one and feeds their experience to one main hero. In `runs/ladder3-r41/ppmap_s201_72-b` Vanguard lost 128 of 138 fights against enemy heroes from day 63, and 92 of its 129 defences were heroes under 10k troops. It hired 128 heroes in that game.
  - The cause. Muster worth counted a dead captain by its troops alone. A hero with 50 troops cost the plan 50 troops when it died, while the game charges a new hero at the tavern.
  - The rule. `MusterWorth::fallen` counts the captains that are not alive and charges each the gold of a hire, turned into army at the rate `Habits::armyGold` that income already uses.
  - Mapping. `MusterWorth::fallen`, `MusterWorth::of` and `OutputWorth::of` (`core/src/sim/worth.cpp`).
  - Built. The core runs 475 tests, two new in `core/tests/sim/test_output.cpp`.
  - Checked on saved mornings. Days 130, 152 and 167 of that game kept the same plans. The losses they showed were not dead heroes. Section r43 names what they were.
- r43. Section 2, rivals. A rival raids a seat the enemy already holds no more.
  - Who feels it. The plan of day 152 in `runs/ladder3-r41/ppmap_s201_72-b` forecast 70 lost fights in 14 days. The plan of day 167 forecast 30.
  - The cause. `Rulebook::raid` kept a lost seat among its targets. A rival in reach took it again each dawn, counted another loss and took its income from the purse once more. The purse fell by the town's income every day past its fall.
  - The rule. A rival weighs a seat only while the seat is held. A captain standing in a lost seat is weighed as a captain in the field.
  - Mapping. `Rulebook::raid` (`core/src/sim/rulebook.cpp`).
  - Built. The core runs 476 tests, one new in `core/tests/sim/test_raid.cpp`.
  - Checked on saved mornings. The forecast losses on days 130, 152 and 167 fell from 2, 70 and 30 to 2, 2 and 3. On day 152 the main hero no longer walks to the rival that took the town. It takes chests and mines.
- r44. Section 2, Herald. A hero stops for the day before a standing guard it would not dare today.
  - Who feels it. A player who faces Vanguard watches its small heroes walk into guards that kill them. On day 23 of `runs/ahead42/ppmap_s203_72-a` heroes of 357 and 50 troops attacked a guard of 10.7k one after the other. The plan had the main hero clear that guard first, and the main hero was stuck two days running.
  - The cause. The Herald gave each leg as the plan's day had it. The plan's day counted the guard as fallen, so a later leg crossed it with no check against the game.
  - The rule. Before a leg, the Herald finds the guards on the hero's way and at its end that still stand in the game. It weighs each with the plan's odds and caution against the hero's strength in the game. A guard the hero would not dare halts the hero for the round.
  - Mapping. `Herald::dares` (`core/src/sim/campaigner.cpp`). The Herald keeps each hero's node from its camp and moves it on each leg that arrives.
  - Built. The core runs 478 tests, two new in `core/tests/sim/test_campaigner.cpp`.
  - Checked in play. Four games to day 30 (`runs/dares`) lost one attack by day 28, against 1 to 3 in each of the trials that pushed heroes to fight. On s201 Vanguard's army stood at 100k and 95k on day 28 against Nullkiller2's 75k and 80k.

- r45. Section 2, Herald. Each round the general first attacks the strongest guard it reaches today at 97% odds or better.
  - Who feels it. A player who faces Vanguard meets a main hero that leaves beatable guards standing while Nullkiller2's main hero clears them. By day 56 Nullkiller2 had won 53 to 57 fights against neutrals and Vanguard 13 to 25.
  - The cause. The bred plan sends the general to prizes. It counts a guard only as a cost on the way, so a guard with no prize behind it is never a target, and its experience is never earned.
  - The rule. Before the plan's orders, the Herald finds the standing guards the general reaches within today's moves. Among those the general beats at 97% odds, or at the plan's caution if that is higher, it attacks the strongest. The general then takes no plan order that round.
  - Mapping. `Herald::strike` (`core/src/sim/campaigner.cpp`).
  - Built. The core runs 480 tests, two new in `core/tests/sim/test_campaigner.cpp`.
  - Checked in play. Four full games (`runs/strike-full`) were all lost, as were the four before it (`runs/dares-full`). Neutral fights won by day 56 rose from 14, 25, 13 and 16 to 15, 36, 20 and 25. The s203 games lasted to days 130 and 179 against 101 and 87. The best hero's level did not rise, because the fights spread over six or more heroes.
- r46. Section 2, Level gain. A level adds 2.7% for secondary skills and spells on top of its primary skills.
  - Who feels it. A player who faces Vanguard meets several heroes of level 4 to 8 where Nullkiller2 brings one of level 14 to 17. With the strike step (r45), Vanguard's fights spread over six or more heroes, and no hero passed level 4 by day 84 on s203-a.
  - The cause. Vanguard's main hero grew from might 1.16 at level 1 to 2.05 at level 14 in play, about 4.5% a level. The level gain counted primary skills alone, about 1.8% a level. A plan gained little by keeping the fights on one hero, so the bred general changed almost every day by margins of 1 to 2%.
  - The rule. The level gain adds 2.7% a level, the measured gap, to what the primary skills give. A class with no odds still gains nothing.
  - Mapping. `levelGain` (`core/src/sim/growth.cpp`).
  - Built. The core runs 480 tests, three changed in `core/tests/sim/test_growth.cpp`.
  - Checked in play. Four full games (`runs/level-full`) were all lost. The best hero reached level 11, 11, 7 and 19, against 13 at most with r45 alone. In three games one hero took 20 to 31 fights.
- r47. Section 2, Herald. The strike step falls to the strongest hero when the plan names no general, and it uses its own 97% bar alone.
  - Who feels it. A player who faces Vanguard on s203 as blue meets a red side that stood still 7 to 10 of its first 28 days in every game, while its main hero waited beside beatable guards.
  - The cause. On the saved day-10 morning of `runs/ladder4-r43/ppmap_s203_72-a`, the best plan named no general and carried caution 0.999. The strike step needed a named general and raised its bar to the plan's caution, so it never fired. Guards a few tiles away stood at 98 to 100% odds with 3 to 9% loss.
  - The rule. With no general named, the strongest hero in the band strikes. The bar is 97% whatever the plan's caution.
  - Mapping. `Herald::strike` (`core/src/sim/campaigner.cpp`).
  - Built. The core runs 488 tests, one new in `core/tests/sim/test_campaigner.cpp`.
  - Checked in play. In `runs/fallback-full` red stood idle 2 and 1 of its first 28 days on s203 and s201. Both red games were still lost, on days 85 and 50.
- r48. Section 2, Campaigner and General. A new morning keeps yesterday's general unless the bred plan's general scores more than 5% better.
  - Who feels it. A player who faces Vanguard meets a main army that changes hands almost every morning, so no hero gathers the fights and the levels.
  - The cause. The breeder redraws the plan's general at random and crossing copies it from either parent. Two heroes within 1 to 2% of each other trade places every morning.
  - The rule. When the bred plan names another general than the carried one and the carried general is still in the Start, the Campaigner scores a copy of the bred plan with the carried general on the same seeds and lands. The bred plan wins only when its score beats the copy by more than `Drill::leadMargin` (0.05) of the copy's absolute score. A general that fell or left the Start is replaced at once. `Outlook::general` holds the general's hero id, and the plugin logs it in the "bred" line.
  - Mapping. `Campaigner::playRound` (`core/src/sim/campaigner.cpp`), `Drill`, `Outlook` (`core/include/vanguard/sim/campaigner.h`).
  - Built. The core runs 491 tests, three new in `core/tests/sim/test_campaigner.cpp`.
- r49. Section 2, Campaigner and General. The hold margin rises from 5% to 50%, and a plan that names no general is not held.
  - Who feels it. A player who faces Vanguard still meets a main army that changes hands every few days after r48, 12 times in the first 27 days of `runs/p1-smoke`.
  - The cause. On saved mornings of days 2 to 20 (`runs/p1-starts`, `mornings --leads`) the held copy of the bred plan scored 8% to 95% below it on days 6, 14, 15 and 17, because the plan's routes were bred around the new general. On days 4, 11 and 18 a plan with no general beat the held one by 2% to 45%, and a carried plan with no general let any hero in on days 2, 5, 13 and 19. The 5% margin could not hold either kind of swap.
  - The rule. `Drill::leadMargin` is 0.5. The hold applies only while the carried general is in the Start. A carried plan with no general adopts the bred general at once.
  - Mapping. `Campaigner::playRound` (`core/src/sim/campaigner.cpp`), `Drill` (`core/include/vanguard/sim/campaigner.h`).
  - Built. The core runs 492 tests, one new in `core/tests/sim/test_campaigner.cpp`.
  - Checked in play. In `runs/p1-smoke4` the general stayed 1762 on all 28 days. The 5% margin changed it 12 times in `runs/p1-smoke` and 14 in `runs/p1-smoke2` when a held none was added. A held none with the 50% margin kept no general for all 28 days in `runs/p1-smoke3`.
- r50. Section 2, Appraisal. A new variant, the Tail worth, counts the might a level adds past the horizon.
  - Who feels it. A player who faces Vanguard meets a main hero that reaches level 1 to 5 by day 28 against Nullkiller2's 4 to 9, because the plan skips the neutral fights that cost troops and pay in levels.
  - The cause. A level adds about 2% to its hero's troops for the rest of the game. The Output worth sees only the army held within 14 days, so a fight that costs 15% of the army and brings two levels scores below staying home.
  - The rule. `Captain::born` holds the hero's might at the morning, and at a hire. `TailWorth(inner, stretch)` returns the inner worth plus `stretch` times the sum over living captains of `army.total() * (might - born)`. The plugin builds it over the Output worth with `VANGUARD_WORTH=tail`, and `VANGUARD_STRETCH` sets the stretch. The default stretch is 5.0, (84 - 14) / 14, where 84 is the median day of the decided games in `runs/ladder4-r43`: a level pays for the 70 days of a game past the 14-day horizon, in fortnights. `arena/run.py` and `arena/ladder.py` take `--worth tail` and `--stretch`, and the ladder's default worth stays `output`.
  - Mapping. `Captain` (`core/include/vanguard/sim/position.h`), `TailWorth` (`core/include/vanguard/sim/worth.h`, `core/src/sim/worth.cpp`), `VanguardAI::choosePlanner` (`plugin/VanguardAI.cpp`).
  - Built. The core runs 494 tests, two new: `Output.TailWorthCreditsMightPastTheHorizon` and `Play.TailWorthTakesAFightThatPaysInLevels`, red before the change.
- r51. Section 2, Herald. The strike step attacks at the plan's caution, clamped to 80% to 97%, in place of a fixed 97%.
  - Who feels it. A player who faces Vanguard meets a main hero that passes by guards the plan priced as worth a fight, because the plan breeds `habits.caution` and the hands ignored it.
  - The cause. `strike` used a constant 97% bar (r45, r47), so the plan the Worth chose was not the plan played.
  - The rule. `Herald::strike` takes `habits.caution` of the played plan, clamped to [0.80, 0.97], as the odds a guard needs before the general attacks it.
  - Mapping. `Herald::strike` (`core/src/sim/campaigner.cpp`).
  - Built. The core runs 495 tests, one new: `Campaigning.StrikesAtThePlannedCaution`, red before the change.
- r52. Section 2, Campaign and Breeder. The hero count the breed may ask for falls from 8 to 5, a day hires one hero at most, and a month hires at most the habit plus one a week.
  - Who feels it. A player who beats a Vanguard hero meets a new one a few days later, and again, up to 65 hires in one lost game against Nullkiller2's 4 to 5.
  - The cause. In the 36 games of `runs/p2-arm` the hires equal the heroes lost: in `ppmap_s202_72-b` 65 hires and 68 falls, 143 of 176 rival fights lost, and the median game hired 6 heroes by day 56 and lost none by day 28. Heroes die to rival heroes, not as carriers, and each morning's Start forgets the earlier deaths, so a fallen hero is bought again.
  - The rule. `nudgeHabits` bounds `habits.heroes` to [1, 5]. `day()` hires for the first seat that can and then stops for the day. It hires only while the hires made since the morning stay below `habits.heroes` plus the weeks elapsed.
  - Mapping. `day` (`core/src/sim/campaign.cpp`), `nudgeHabits` (`core/src/sim/breeder.cpp`).
  - Built. The core runs 496 tests, one new: `Play.HiresNoMoreThanTheHabitAllows`, red before the change. The weekly bound holds inside one forecast. Across mornings the carried plan keeps the count at 5 or below, and the 5-hero bound is what limits the game.
- r53. Section 2, Campaigner. `Outlook` reports the time of the Scout, the Breeder and the Herald in each turn, summed over its rounds, and the plugin logs it in a "phases" line.
  - Who feels it. A player waits for a Vanguard turn of 7 s at the median and 15 s at the highest in `runs/p2-arm`, and no reading said which phase held the time.
  - The measure. In `runs/p5-smoke` (`ppmap_s201_72`, 28 days) the Scout took 2 to 42 ms, the Herald 1 to 255 ms and the Breeder 1.5 to 10.6 s a turn. The highest turn took 10.7 s, with 4 rounds. The Breeder time is the clock the drill gives it, 6 s a round, so the turn grows with the rounds a turn needs.
  - The rule. None changes. No turn passed 18 s, so P5 needs no fix beyond the fields. A later part that widens the month reads the "phases" line to see which phase moved.
  - Mapping. `Campaigner::playRound` (`core/src/sim/campaigner.cpp`), `Outlook` (`core/include/vanguard/sim/campaigner.h`), `plugin/VanguardAI.cpp`.
  - Built. The core runs 497 tests, one new: `Campaigning.ReportsTheTimeOfEachPhase`, red before the change.
- r54. Section 2, Appraisal. The days the Output and Tail worths let the towns build and buy alone become their own setting, `VANGUARD_ALONE`, with the 14-day look-ahead as its default.
  - Who feels it. A player who faces Vanguard meets one town until day 28 where Nullkiller2 holds two by day 14, and an army half the size on day 14.
  - The cause. `OutputWorth(days)` counts a captured town for the days it has left in those 14, so a plan that pays a fight and a walk for a town scores about what staying home scores.
  - The rule. The plugin passes `VANGUARD_ALONE` days to `OutputWorth` and, through it, to `TailWorth`. Unset, the span is `Drill::ahead`. `arena/run.py` and `arena/ladder.py` take `--alone <days>`, and `vanguard_sim mornings` takes `--alone` and `--worth tail` with `--stretch`. The `--orders` ahead line marks a town a plan takes as `d<day>:TOWN@x,y`.
  - Mapping. `VanguardAI::choosePlanner` (`plugin/VanguardAI.cpp`), `worthNamed` and `aheadLine` (`core/tools/vanguard_sim.cpp`).
  - Checked on saved mornings. In `runs/t1-starts-s210` (days 3 to 21, `--worth tail --rolling --reckon every`) the kept plan takes the neutral town on 0 of 9 mornings with 14 days alone, 6 of 9 with 28 and 9 of 9 with 42. The town enters the start on day 13. In the 21 starts of `ppmap_s203_72` and the 28 of `runs/p1-starts` no neutral town is in the start.
  - Built. The core runs 498 tests, one new: `Capture.ALongerAloneSpanPaysForATakenTown`. At 14 days alone the plan that takes the town scores 370 below staying home. At 42 days it scores 330 above.
- r55. Section 2, Works. A goal in the plan's build list whose next step lacks a resource the seat earns none of is skipped for the day, and the Works tries the next goal and then the default building.
  - Who feels it. A player who faces Vanguard sees its town build nothing and buy nothing for three days with 3.5k to 4.9k gold in the purse.
  - The cause. In `runs/t2-fog-s206/starts/belief-0-6.txt` to `-8` the list starts with City Hall (12). Its prerequisites need 5 wood, the town holds 3 and no building earns wood. `works` returned at the first unbuilt goal, and `toil` kept its missing gold back from the troops.
  - The rule. A step whose cost exceeds the purse in a resource other than gold, with no income of that resource, passes to the next goal. A goal short of gold, or of a resource the seat earns, still waits (A26).
  - Mapping. `stranded` and `works` (`core/src/sim/campaign.cpp`).
  - Checked on saved mornings. With `--worth tail --rolling --reckon every` the town of days 6, 7 and 8 held 3525, 4875 and 3725 gold in the morning. The evening held 4050, 4875 and 3525 before the change, with no raise on any of the three days, and 1025, 2375 and 3250 after it, with a raise on each.
  - Built. The core runs 500 tests, two new: `Works.AGoalShortOfAResourceNobodyEarnsGivesWayToTheNextGoal`, red before the change, and `Works.AGoalShortOfAnEarnedResourceStillWaits`.
- r56. Section 2, Works and Herald. The market buys. A seat that earns none of a resource its next build or its waiting troops lack, and whose market sells it, buys the shortfall with gold.
  - Who feels it. A player who faces Vanguard sees a town idle on a building that needs a few ore or wood the market sells at 100 to 250 gold a unit.
  - The rule. `Rules::price` holds the gold a seat pays for one unit of each resource, and the Start text gains a `price` line (version 6, older texts read it as empty). `Rulebook::buy` converts gold at that price. `trade` buys the shortfall of the next build when the purse holds the build's gold, or the reserve, whichever is higher, plus the price of the shortfall. `enlist` buys the shortfall of the most waiting troops the gold above the seat's keep pays for, before the levy. A resource with a price is not unearned, so `works` no longer skips a goal for it, and while the gold falls short the goal waits and keeps that sum back. The new Order `Buy` reaches the game through `Commands::buy` and the report through `Bought`.
  - Mapping. `trade`, `provision`, `target` and `works` (`core/src/sim/campaign.cpp`), `Rulebook::buy` (`core/src/sim/rulebook.cpp`), `Rules::price` (`core/include/vanguard/sim/start.h`), `VcmiGame::buy` and `VcmiGame::buyPrices` (`plugin/`).
  - Built. The core runs 505 tests, five new: `Rulebook.BuyChargesTheMarketPrice`, `Rulebook.BuyRefusesWithoutAPriceOrTheGold`, `Works.BuysTheOreTheNextBuildingLacks`, `Works.BuysNothingWhenTheGoldAboveTheReserveFallsShort` and `Start.ATextWithNoPriceLineBuysNothing`. `Rulebook.BuyChargesTheMarketPrice`, `Works.BuysTheOreTheNextBuildingLacks` and `Works.BuysNothingWhenTheGoldAboveTheReserveFallsShort` are red before the change.
- r57. Section 2, Atlas, rivals, Campaign and Herald. A rival walks past places, and no captain ends a day where a stronger rival reaches it (A19 revised).
  - Who feels it. Vanguard's heroes die as defenders. A review of 72 games found Vanguard defended in 71 of the 72 deciding fights, and it wins 96% of the hero fights it starts. In `runs/ladder4-r43/ppmap_s205_72-a` on day 23 the plan ventured a hero of 10k to a tile ten steps from a seen enemy of 26k, and the enemy killed it that night.
  - The cause. `Rulebook::reaches` asked for one direct Way, and a Way ends at the first place or seat. A rival with an object between it and a hero never reached that hero. `Rulebook::nears` subtracted the walk from the reach, which read a captain in mid-walk as farther than it stood, against r29's own text.
  - The rule. `Atlas::stalk` holds, for each rival, the walk to every node, past places and seats and not through a standing monster. A rival reaches a node when that walk, or the direct Way through fallen guards, fits its reach. A captain in mid-walk is reached when the nearer of its two nodes, less the walk between, fits the reach. A captain is exposed when a standing rival reaches it outside a held seat and expects to beat it. In a day, a captain whose march would end exposed stops where it stands. A captain already exposed walks to the nearest node that is a held seat or is not exposed, and ends its day there. The Herald's strike skips a guard that would leave the general exposed.
  - Rejected. A penalty on the worth for an exposed evening: the raid already prices the loss, and a penalty is a second price. A plugin veto on the day's legs: the forecast would plan a month the game does not play.
  - Mapping. `Atlas::stalk` (`core/src/sim/atlas.cpp`). `Rulebook::exposed`, `reaches` and `nears` (`core/src/sim/rulebook.cpp`). `evening`, `flee` and the shelter in `act` (`core/src/sim/campaign.cpp`). `Herald::sheltered` (`core/src/sim/campaigner.cpp`). The `evening exposed` line of `--orders` (`core/tools/vanguard_sim.cpp`).
  - Checked on saved mornings. Seven mornings of seats that later defended (`belief-0-22` and `belief-0-23` of `ladder4-r43/ppmap_s205_72-a`, `belief-0-14` and `belief-0-38` of `ladder4-r43/ppmap_s206_72-a`, `belief-1-43`, `belief-1-46` and `belief-1-49` of `ladder3-r41/ppmap_s201_72-b`) were planned with `--rolling --worth output --reckon every --orders`. Heroes evening exposed: 2 with the reach model alone, 0 after the shelter. The plan of `belief-0-23` replans a different day than the match played, and its hero 1964 ends the day in a seat there with or without the shelter.
  - Built. The core runs 516 tests, eleven new. Nine were red before their change: `Atlas.ARivalsWalkPassesPlacesAndStopsAtMonsters`, `Raid.ARivalStrikesPastAPlaceOnItsWay`, `Raid.ACaptainWalkingTowardARivalIsStruckMidWay`, `Raid.AnExposedCaptainIsOneARivalExpectsToBeat`, `Campaign.ACaptainStopsShortOfAStrongerRivalsReach`, `Campaign.ACaptainInReachFleesToAHeldSeat`, `Campaign.ACaptainWithNoRefugeStaysPut`, `Campaign.AMonthWithAShelteredCaptainKeepsIt` and `Campaigning.TheGeneralStrikesNoGuardInAStrongerRivalsReach`. Two hold a rule the change must keep: `Raid.ARivalDoesNotStrikeThroughAStandingGuardOnALongerWalk` and `Campaign.ACaptainStrongerThanTheRivalWalksOn`.
- r58. Section 2, the rules of a month (Regroup, deliver and carry, r30 and r32). A captain carries a seat's garrison to the general before its own targets once the garrison reaches a quarter of the general's army.
  - Who feels it. A player who faces Vanguard meets a general short of the troops it bought, while a hero-less town holds a fifth or more of the army.
  - The cause. `act` ran `orderFromPlan` first, and only a captain with no target left reached the errand to the general. A second hero with targets never carried.
  - The rule. `courier` runs before the plan's targets. When the best errand takes a seat's garrison and that garrison is at least `CourierShare` (a quarter) of the general's army, the captain walks to the seat or carries. A captain that arrives carrying delivers at once, before the general walks on in the same round. `--orders` prints each town's garrison in the morning and the evening.
  - Mapping. `courier`, `Errand::from` and `act` (`core/src/sim/campaign.cpp`), `orders` (`core/tools/vanguard_sim.cpp`).
  - Built. The core runs 519 tests, three new: `Play.ACaptainWithItsOwnTargetsStillCarriesABigGarrisonToTheGeneral` and `Play.ABigGarrisonReachesTheGeneralWithinDays`, red before the change, and `Play.ASmallGarrisonLeavesTheCaptainOnItsTargets`, which guards the threshold.
- r59. Section 2, Herald (r45, r51). The Herald moves a purchase into the hero standing in the town at the moment of purchase, before the general's strike leaves.
  - Who feels it. A player who faces Vanguard meets a general that left a town with the troops it had just bought still inside.
  - The cause. `Rulebook::collect` hands a purchase to the general standing in the seat when the forecast buys. The Herald struck first and levied after, so the general had left when the purchase came.
  - The rule. `give(Levy)` takes the garrison into the general, or into every hero when the plan names none, right after the recruit. The strike runs before the first hero order, after the purchases.
  - Mapping. `Herald::give` and `Herald::carryOut` (`core/src/sim/campaigner.cpp`).
  - Built. The core runs 521 tests, two new: `Herald.ALevyGoesToTheGeneralInTheTownBeforeItStrikes`, red before the change, and `Herald.ALevyGoesToTheHeroInTheTownBeforeItWalksOff`, which was green before: the muster ahead of each leg already covered that case.
- r60. Section 2, Appraisal (r36, r50). The tail score credits gold income held past the horizon with the stretch that credits levels.
  - Who feels it. A player who faces Vanguard meets a seat that holds half the purse of Nullkiller2 on day 28, with gold mines and dwellings in reach left untaken.
  - The cause. The Output worth counts gold only as troops the towns buy in 14 days (`Output.GoldTheSeatsCannotSpendAddsNothing`), and the tail adds hero levels only. In `runs/g1-smoke2` of 35 holdings on the seat's half, 4 were held, 22 never seen and 9 seen and not taken, 7 of them within two days of the strongest hero at odds 0.98 or better. Forcing the two mines of that map lowered the tail score (day 10: 105k to 88k, day 16: 128k to 96k), so the breeder kept plans that walked past them.
  - The rule. `TailWorth(inner, stretch, span)` adds `stretch * span * income[gold] / armyGold` to the inner worth, beside the levels term. `span` is the look-ahead in days: `Drill::ahead` in the plugin, `--days` in `vanguard_sim`.
  - Rejected. Rare resources at hand prices (r36). A longer alone span. A separate stretch for income.
  - Counted on `runs/h0-starts28` (36 duel games to day 28, `arena/holdings.py`, `vanguard_sim reach`). Dwellings: held 72, ordered and not taken 13, never seen 191, out of reach 15, scored below 87. Mines: held 239, ordered 19, never 343, out of reach 30, scored below 96. Towns: held 19, ordered 0, never 40, out of reach 0, scored below 0. Of 834 holdings not held, 32 were ordered and 574 never seen.
  - Replayed. Mornings 4, 8, 12, 16 and 20 of the Vanguard seat in the 36 games of `runs/h0-starts28`, planned with `--rolling --worth tail --reckon every --beyond likeness --months 300 --orders --fresh`. The ahead line holds 24 towns, 308 mines and 347 dwellings before the change and 23, 310 and 359 after. Gold mines and towns in reach at odds 0.9 or better that a kept plan takes: 29 before, 31 after. Won fights in the look-ahead: 886 before, 900 after. The count did not rise, so the tail credit alone does not change which plans the breeder keeps.
  - Result. `runs/e1-arm28` against `runs/g1-arm28`, day-28 medians. Income 5.0k against 4.35k (up 15%, 14.9% exactly), towns 1 against 1, gold mines 0 against 0, dwellings 2 against 1, field army 52k against 48k, neutral fights won 14 against 14. Hero fights won 7 against 7, lost 11 against 16, heroes fallen 10 against 16. The towns and gold mine pass marks were not met. The default order's price (`read` in `core/src/sim/campaign.cpp`) still caps an owned place at the days left and is the next change.
  - Mapping. `TailWorth` (`core/include/vanguard/sim/worth.h`, `core/src/sim/worth.cpp`), `worthNamed` (`core/tools/vanguard_sim.cpp`), `VanguardAI::choosePlanner` (`plugin/VanguardAI.cpp`). `reachCommand` (`core/tools/guards.cpp`) and `arena/holdings.py` count the buckets. The `--orders` ahead line marks a mine or dwelling a plan takes as `d<day>:MINE@x,y` and `d<day>:DWELLING@x,y`.
  - Built. The core runs 523 tests, two new and red before the change: `Output.TailWorthCreditsGoldIncomePastTheHorizon` and `Play.TailWorthTakesAGoldMineOverAChestTheTownsCannotSpend`.
- r61. Section 2, Appraisal and Lookout. A plan earns a gold price for each unseen tile around a lookout it sights.
  - Who feels it. A player who faces Vanguard meets a seat that uncovers 0.25 of the map per million movement points against 0.38 for Nullkiller2, so its heroes arrive late at mines and dwellings it has not yet seen.
  - The cause. Over `runs/h0-starts28` Vanguard used 93% of Nullkiller2's movement with 91% of its hero-days. Tiles uncovered a day fell from 77 in week 1 to 26 in week 2 and 11 in week 4. No worth counts land uncovered, `poolFrom()` offers Known nodes only, and a fog lookout is Known only when its tile is seen, so the breeder keeps plans that collect what is already seen.
  - The rule. `revealed(atlas, position)` sums `min(unseen, gap * gap)` over every lookout marked Taken. `RevealWorth(inner, price)` adds `price * revealed / armyGold` to the inner worth. `Rulebook::march` marks a lookout Taken when a way passes within sight, so a plan earns the price for land it walks past.
  - Rejected. Marking fog lookouts Known. Raising the default explore habit.
  - Replayed. Mornings 4, 8, 12, 16 and 20 of the Vanguard seat in the 36 games of `runs/h0-starts28` (180 mornings), planned with `--rolling --worth tail --reckon every --beyond likeness --months 300 --orders --fresh --reveal P`. Medians and totals over the 180, in the first drawn land unless marked seen:

    | P | evening revealed seen | ahead revealed land | towns | mines | dwellings | won | lost |
    |---|---|---|---|---|---|---|---|
    | 0 | 48 / 10756 | 873.5 / 190760 | 0 / 31 | 6 / 1433 | 4 / 951 | 8 / 1743 | 0 / 50 |
    | 12 | 53.5 / 11361 | 976 / 203416 | 0 / 30 | 6 / 1534 | 4.5 / 1028 | 9 / 1834 | 0 / 51 |
    | 25 | 55 / 11523 | 1097 / 217913 | 0 / 30 | 6 / 1605 | 4 / 1057 | 10 / 1934 | 0 / 49 |
    | 50 | 57.5 / 11680 | 1075.5 / 223823 | 0 / 27 | 6.5 / 1640 | 5 / 1023 | 9 / 1963 | 0 / 46 |
    | 100 | 56 / 11390 | 1211 / 238077 | 0 / 26 | 7 / 1761 | 5 / 1107 | 9 / 2007 | 0 / 50 |
  - Result. Rejected. The pass mark was a land ahead-line revealed median 1.5 times that of P=0, which is 1310. The best price, 100, reaches 1211, 1.39 times, and the seen-map median of the ahead line moves from 226 to 232.5. Holdings and won fights rise a little with the price but the plans do not go into the fog: the breeder's pool still offers Known nodes only, so a price on sighted tiles changes the order of seen targets and not the reach. The rule stays in the core and the tool as `--reveal`, with no plugin default. Next lever: let the pool offer fog lookouts (the reopen condition of decision 3).
  - Mapping. `revealed` and `RevealWorth` (`core/include/vanguard/sim/worth.h`, `core/src/sim/worth.cpp`).
  - Built. The core runs 527 tests, four new and red before the change: `Output.RevealCountsTheUnseenTilesOfASightedLookout`, `Output.RevealCapsALookoutAtItsCell`, `Output.RevealWorthAddsThePriceOfTheSightedTiles` and `Play.ARevealPriceRanksAWalkIntoTheFogAboveStandingStill`.

- r62. Section 2, Atlas, Plan, Breeder and Brief. The breeder aims heroes at lookouts in the fog.
  - Who feels it. A player who faces Vanguard meets a seat whose heroes uncover little land after the first days, because no plan names a place it has not seen.
  - The cause. The plugin gives unseen tiles step 0, so a cell of fog had no lookout. A lookout on an unseen tile was never Known, so `Rulebook::go` and `orderFromPlan` refused it and `poolFrom()` left it out. r61 priced revealed land and the breeder still could not reach it.
  - The rule. `Atlas::makeLookouts` places a fog lookout in each cell with no stepped tile, on the unseen tile nearest the cell centre, with `fog` set and `frontier` set when a cell of the 3x3 around it holds a lookout on stepped ground. A fog lookout has no ways, because `search` returns at once from a step-0 tile. An aim at a lookout needs no Known mark in `Rulebook::go` and `orderFromPlan`. `route()` already sends a hero to the last seen tile with a `Venture`, and the Herald looks again.
  - The pool. `Pool::fog` holds each lookout with unseen land in sight that is neither Known nor Taken, and for a fog lookout only a frontier one. `changeTargets` draws from it one time in four, and draws no extra die when it is empty. The Brief keys a lookout by `cellOf(tile, gap)`, so a plan keeps its aim when the lifted fog moves the lookout inside its cell.
  - Rejected. Marking fog lookouts Known. Offering every fog lookout, not only the frontier. A share other than one in four before the replay.
  - Replay protocol. The 180 mornings of r61 (days 4, 8, 12, 16 and 20 of the Vanguard seat in `runs/h0-starts28`) with `--rolling --worth tail --reckon every --beyond likeness --months 300 --orders --fresh --reveal P`, medians of the evening revealed in the seen map and in the first land, of the ahead line's revealed, won and lost, and of the turn's processor time. Pass: the land evening median at P=0 at least 1.5 times the median before P4 and P5, with won and lost within 1.
  - Replayed. The 180 mornings, medians per morning (processor ms is the lands' build and the plan together):

    | build | P | evening seen | evening land | ahead revealed seen | won | lost | ahead revealed land | won land | processor ms |
    |---|---|---|---|---|---|---|---|---|---|
    | before P4 and P5 | 0 | 56.5 | 49 | 292 | 5 | 0 | 920 | 8 | 368.5 |
    | before P4 and P5 | 25 | 59.5 | 45.5 | 293 | 5 | 0 | 1033 | 8 | 365 |
    | after P4 and P5 | 0 | 64.5 | 49 | 275 | 5 | 0 | 1033 | 9 | 353 |
    | after P4 and P5 | 25 | 66.5 | 47.5 | 280.5 | 5 | 0 | 1314 | 9 | 355.5 |
  - Result. Missed. The pass mark was a land evening median at P=0 of 1.5 times 49, which is 73.5, and it stayed 49. Won and lost held. The ahead revealed in the land rose 12% at P=0 and 27% at P=25, so plans do reach into the fog later in the month and not on the first day. The price stays 0 in the plugin: P=25 did not beat P=0 by 10% on the land evening median (47.5 against 49). The plugin ladder did not run.
  - Counted at P=0 over the 180 mornings (278 hero seats, 210 with targets, 273 targets). Fog lookouts are 100 of the targets, and 77 heroes have one first. Of those 77, `route()` gives no order for 0 because the way's `edgeAt` is 0, and the land holds a way from the hero to the named lookout for only 21: in the other 56 the land has no way (the first drawn land still has unseen tiles in that cell, so its lookout is a fog node too, and the search from the hero reaches no node there within `reach` or finds no stepped path). At P=25: 163 of 343 targets, 104 first, 78 without a way.
  - Next lever. Why the land has no way to a fog lookout of its own, before any change to the one-in-four share.
  - Mapping. `NodeInfo::fog` and `frontier`, `Cell` and `cellOf` (`core/include/vanguard/sim/atlas.h`), `Atlas::makeLookouts`, `Pool` and `poolFrom` (`core/include/vanguard/sim/breeder.h`), `changeTargets`, `Index` in `core/src/sim/campaigner.cpp`.
  - Built. Tests red before the change: `Atlas.AFogCellGetsALookoutNearItsCentre`, `Atlas.OnlyAFogCellBesideSeenGroundIsAFrontier`, `Lands.AFogLookoutIsNamedByItsCellInTheLand`, `Rulebook.AnUnseenLookoutCanBeAimedAt`, `Pools.AFrontierFogLookoutIsOffered`, `Pools.ASeenLookoutWhoseTwinIsUnknownIsOffered`, `Breeding.APlanCanAimAHeroIntoTheFog` and `Briefs.AFogAimFollowsItsCellAsTheFogLifts`.

- r63. Section 2, Lookout, and section 3, I3. The default explorer may pick a lookout it has not seen.
  - Who feels it. A player who faces Vanguard meets a seat whose default hero stops at the last seen tile, so a day spent on seen ground uncovers nothing.
  - The correction to r62. The count of 56 heroes with no way tested one direct `Atlas::way`, capped at 3,000 points. `Atlas::next` chains ways and reaches all 77 fog aims. Fog aims sit a median 4,116 points (2.5 days) away.
  - The cause. `orderFromDefault` skipped every node without Known, and a lookout past the seen edge in a likeness land is never Known, so a hero with no target stopped at the edge. At P=0 the worth has no term for land seen, so a plan had no reason to correct it.
  - The rule. In the loop over `ways(hero.at)`, `orderFromDefault` accepts a node that is not Known when it is a Lookout. The `nearest()` fallback stays Known-only.
  - Replayed. The 180 mornings of r62 with the same protocol, medians per morning. Pass: land evening at P=25 at least 73.5, and seen and land won and lost within 1 of 5, 0, 9, 0. The best single aim reaches 186 on the land evening, so the median stays far under the bound.

    | P | evening seen | evening land | ahead revealed seen | won | lost | ahead revealed land | won land | lost land | processor ms |
    |---|---|---|---|---|---|---|---|---|---|
    | 0 | 63 | 56.5 | 278.5 | 5 | 0 | 2391.5 | 8.5 | 0 | 365 |
    | 25 | 70 | 73.5 | 280.5 | 5 | 0 | 2865 | 9 | 0 | 366.5 |
    | 100 | 76 | 74.5 | 293.5 | 5 | 0 | 3159.5 | 9 | 0 | 366 |
  - Result. Passed at the mark: 73.5 at P=25. The plugin price default becomes 25.
  - Rejected. Gating the fix at P=0. The near draw, a `Pool::near` of fog lookouts within a hero's day of walking, because the replay passed without it.
  - Arm. `runs/f1-arm28`, 36 games to day 28 with `--worth tail` and the price 25. Pass, all: explored median at least 0.36, army share at least 0.64, never-seen share of untaken holdings below 54%. Explored 0.394 and the share 50% passed. The army share 0.53 missed, against 0.73 in `h0-starts28`, 0.71 in `e1-arm28` and 0.58 in `x2-arm28`, and Vanguard lost 2 games. The arm missed, so the exploration track closes.
  - Mapping. `orderFromDefault` (`core/src/sim/campaign.cpp`).
  - Built. The core runs 540 tests. `Play.TheDefaultWalksPastTheLastSeenTile` was red before the change. `Play.TheDefaultLeavesAnUnseenPlaceAlone` held before and after. `Breeding.APlanCanAimAHeroIntoTheFog` turned red with the fix and now breeds from a seed with `habits.explore = 0`.

- r64. Section 2, Herald and Breeder. The general strikes only a guard it outnumbers about two to one, and bred caution never falls below 0.9.
  - Who feels it. A player who faces Vanguard meets a main hero that wins fights it should have declined. In `runs/f1-arm28`, 27% of Vanguard's guard fights start below 1.5:1, against 2.4% for Nullkiller2, and they cost 38.5% of the army brought. Vanguard loses 0.36 of troops per value killed, against 0.25. Its heroes earn half the experience (6.1k against 12k), and its best hero is level 4 against 6.5. Spells and war machines are ruled out: neither seat fought with a war machine, and BattleAI cast spells in a similar share of fights for both.
  - The cause. The strike bar clamped the plan's caution to 0.80 to 0.97, which is a 1.26:1 to 1.8:1 fight, and the general takes the strongest guard that passes, so it fights at the bar again and again. The breeder let caution fall to 0.5, so plan routes and the halt check accepted an even fight.
  - The rule. `StrikeFloor` is 0.985 and `StrikeCeiling` is 0.995, a ratio of 2.0 to 2.42 at the measured odds. `CautionFloor` is 0.9, the `Habits` default, and `nudgeHabits` clamps to it. Caution is not clamped where it is used.
  - Built. Tests red before the change: `Campaigning.TheGeneralStrikesOnlyAGuardItOutnumbersTwoToOne`, `Campaigning.StrikesAtThePlannedCaution` (now 0.985 against 0.995) and `Breeding.NoBredPlanFallsBelowTheCautionFloor`.
  - Arm. `runs/b64-arm28`, 36 games to day 28 with `--worth tail`, none lost, none broken. Pass: army share at least 0.73 and two of five others. Read with `arena/battles.py`, whose f1 reading differs from the plan's estimate on top-hero share (0.63 against 0.54) and on loss and kill totals.

    | mark | f1 | b64 | pass |
    |---|---|---|---|
    | army share | 0.53 | 0.58 | no (0.73) |
    | loss per value killed | 0.37 | 0.39 | no (0.30) |
    | troops lost per game, kill value per game | 17.6k, 49.3k | 17.8k, 50.2k | yes (at most f1's lost, kills not below f1) |
    | best hero level | 4 | 4 | no (5) |
    | total experience | 6.1k | 7.2k | no (8k) |
    | guard fights below 1.5:1 | 25.8% | 7.4% | yes (10%) |
  - Result. Missed on army share. The strike bar and the caution floor removed the cheap fights, and experience rose 18%, but Vanguard still kills half of what Nullkiller2 does (50k against 84k per game) and its hero level stays at 4. Next lever per the plan: revert the r63 reveal default to 0.
  - Mapping. `StrikeFloor`, `StrikeCeiling` (`core/src/sim/campaigner.cpp`), `CautionFloor` (`core/include/vanguard/sim/campaign.h`), `nudgeHabits` (`core/src/sim/breeder.cpp`), `arena/battles.py`.
- r88. Section 2, the default policy. A hero scores the prize behind a guard together with the guard.
  - Who feels it. A player who faces Vanguard sees its heroes walk past a weak monster that stands in a gap and leave the mine behind it for weeks. In `runs/series17-m1-red` a sawmill one step past a monster was never taken, because the monster alone scores its loss and no gain.
  - The cause. `bestWay` scored only the places one way away. A way stops at a zone guard, so every prize behind a guard in a gap lay two ways away and was never read. The fallback of `orderFromDefault` reaches it only when no direct way scores above zero.
  - The rule. For a way to a standing zone guard, `bestWay` also reads each place one way past the guard. The guard's score is the best of the guard alone and the guard with that place: both gains less both losses, over the days of both ways.
  - Mapping. `standing` and `bestWay` in `core/src/sim/campaign.cpp`.
  - Built. The core runs 671 tests, two new in `core/tests/sim/test_campaign.cpp`. The first was red before the rule.
  - Checked on a saved morning. On day 7 of `runs/series17-m1-red` the forecast to day 28 beats 13 guards against 7 and takes 6 mines against 3, with no loss. The mines at 144,1 and 128,1 fall on days 8 and 12 against 20 and 28.

**Lookups resolved.**

- L1. The client holds the whole game state. Fog is checked only in the callback's own getters (`lib/callback/CGameInfoCallback.cpp:498` and `:114`). The map's tiles and objects are public on the map (`lib/mapping/CMap.h:85` and `:92`). Whether the client's copy holds hidden land is A1. The first slice checks it.
- L2. A step costs what the tile it leaves costs: 100 on dirt, grass, lava and cave, 125 on rough, 150 on sand and snow, 175 on swamp. A road under both tiles costs 75, 65 or 50. A diagonal step costs 1.41 times as much (`lib/pathfinder/CPathfinder.cpp:712` to `:732` and `:687`). A hero has 1,500 to 2,000 points a day from its slowest troop (`config/gameConfig.json:527`). A monster guards its own tile and the eight around it (`lib/mapping/CMap.cpp:361`). A hero sees 5 tiles (`config/gameConfig.json:536`).
- L3. The arena writes one row per player per day: army, income, mines, towns, heroes, best hero level, explored share, fights won. It writes who won each fight. It writes no losses per fight, so the Fit needs a new log line.

**Parts.**

| Part | Verdict | Where |
|---|---|---|
| Atlas | New | `core/include/vanguard/sim/atlas.h` |
| Position | New | `core/include/vanguard/sim/position.h` |
| Rulebook | New | `core/include/vanguard/sim/rulebook.h` |
| Odds | Reshape | `Forecast` in `core/include/vanguard/judgement.h` |
| Campaign | New | `core/include/vanguard/sim/campaign.h` |
| Appraisal | New | `core/include/vanguard/sim/worth.h` |
| Proof | New | `core/include/vanguard/sim/start.h`, `core/tools/vanguard_sim.cpp`, `arena/trial.py` |

**Mismatches.**

- The existing projection copies a tile grid and every object list for each month it plays (`Sketch`, `core/src/foresight.cpp:21`). It cannot build or hire (`:39`, `:42`). The design is right: F1 needs a Position that copies in microseconds. The Sketch stays for the skill choice until S6 (F7).
- The existing fight rule gives one fixed result for a strength pair (`core/src/judgement.cpp:15`). The design is right for the search: a fixed threshold makes a plan look safe at 1.5 and deadly at 1.49. Ratio odds keep its loss curve and draw the win. The old rule stays one variant of Meeting, for tests and for the old planner.
- The game port gives the ground as open or blocked, with no step cost (`core/include/vanguard/types.h:68`). A Start needs the cost. The plugin builds a Start from the game directly, beside the port, not through it.
- The port lists a town's buildings only when they can be built today (`plugin/VcmiGame.cpp:449`). A Start needs the whole tree, so the plugin's Start maker reads the tree from the town.

**What the existing system has that the design lacks.**

- Territories and gates (`core/include/vanguard/sight.h`). Waste for the simulator: a Way already carries the guards it crosses.
- The Bestiary's lessons from lost fights. A concept the design has under another name: it is a Fit made during the game. S7 joins them.
- Selling resources, upgrading troops, and taking over enemy towns' garrisons. Missed. Selling and upgrades enter as orders in S5. They are out of the first slices.

**Claims.** The existing system follows C1 in part (a fixed result, no draw), C3 in part (piles and chests leave, per-hero marks are in the plugin), C8 (one core) and none of C2, C4, C5, C9. The design follows all nine.

Code lives in the namespace `vanguard::sim`, because `Purse`, `Town` and `Hero` already name other things in the core.

## 5b. What must not move

| Receiver | Gets today | Enforced by | Before | Holds when |
|---|---|---|---|---|
| The player facing Vanguard | An opponent with 0.98 of a stock army at day 28 on map 1 and 0.88 on map 2 | Nothing | Measured, `runs/series-onescale` and `runs/map2-onescale` | No share falls by more than 0.2 in any slice before S6. S6 must raise both |
| The person waiting on Vanguard's turn | A turn inside the game's 18 seconds | The Budget's clock | 2 to 7 s with the bred planner, `runs/series-bred` (r6). Likeness draws its lands in 0.6 to 1.0 s of that clock. Truth adds 3.9 s on a loaded machine (r7). With the whole fog Likeness draws them in 1.7 to 3.0 s (r31) | The turn stays under 18 s with the search running |
| The person who changes the core | 293 tests that run in seconds (r13) | The test run | 293 pass. 303 before r16, 328 with it in 2.1 s | All pass, and the run stays under 10 s |
| The reader of a morning saved before r16 | The plans and forecasts it replayed before | The tests written before r16 (I13) | The replay of `runs/gather-map1f/starts`, kept before the change (r16). After it, the same for every general, in 83.1 s against 81.9 s | The replay prints the same plan and forecast for every general (revised, r16) |
| The person who runs a series | Six matches in 10 to 12 minutes | Nothing | 10 to 12 min with the Kingdom, 15 min with the bred planner (r6) | Saving a start adds under a second a match |
| The player's installed game | Untouched files | The arena mounts them read-only | No write | No write |
| The judge of a match | The sum of the hero armies on day 28 | Nothing | 69.5k in the match of r9. Offline from the day 15 morning: measured in S9 before the general is built (r12) | The offline sum is not below the lowest seed before, and the match is not below 0.8 of 69.5k, the noise of one match |
| A stock seat in the same match | The same information as Vanguard | Nothing | Vanguard reads only what its seat sees | The saved start reads past the fog for offline use only. The planner in the game never does (I3, kept on purpose). Truth does, so a seat that runs it is a measure, never an opponent (r7) |

The band for I6: the simulated army and income at day 28 stay within 30% of the real ones, and the best hero's level within one.
A series mean moves by 0.2 with nothing changed, so a tighter band could not be checked.

## 6. Slices

- **S1. A saved start.** Start, with the plugin as its first maker. Done when a real match leaves one start file per Vanguard seat, and the tool reads it and prints the same towns, heroes and mines as the game's first row.
- **S2. A solo month.** Atlas, Position, Rulebook, Ratio odds, Default, Army worth. Done when the tool plays 28 days from the saved start in under 10 ms, and twice with one seed gives the same end.
- **S3. The truth check.** Trial. Done when a table shows the simulated and the real month side by side, day by day, and the day 28 gaps are inside the band or each gap has a named cause.
- **S4. Breeding.** Plan, Season, Breeder, Evolution, Niches. Done when a bred plan beats the Default over eight seeds in the simulator, and the tool prints months per second.
- **S5. The hero grows.** Growth, and the chest's choice as part of an order. Done when the simulated best hero is within one level of the real one, and breeding picks experience where it pays.
- **S6. In the game.** The plugin as the second maker of a Start, and the choice of planner. Done when Vanguard follows the bred plan in the arena and the section 1 outcome is measured on both maps.
- **S7. Fitted odds.** Fit, with a loss line in the plugin's log. Done when fitted odds shrink the Trial's gap.
- **S8. The land past the fog.** Land, Beyond and its variants, and the horizon on the judged day. Done when a plan bred with imagined land ends higher in the true land than a plan bred bare, on every saved day. Not met: r7. Closed unmet: r8.
- **S9. One general.** General, Handover, Lead worth, and the hero armies and the strongest force as two new columns of the roll. Done when rolls from the day 15 morning of `runs/expects-spent-map1` win more fights by day 28 than the 5 to 8 before, on the same four seeds, and the hero armies on day 28 are not lower. Met on fights: r13.
- **S10. The game hands over.** The game port's new command, the Herald and the plugin. Done when one match on map 1 shows more than 4 fights won and a best hero above level 2 by day 28, with the army row of 5b held. Fights and level met, army row not held: r13.
- **S11. A level by class.** Level gain, fed by the plugin for each hero and for the tavern's offer. Done when a start saved from a match gives a might hero about 2% a level and a magic hero with no combat spell under 0.5%. Met, the magic half by the core test: r13.
- **S12. Seven kinds in the month.** Troops, Handover and Works, with the Start's version 2. Done when a start with eight kinds leaves the eighth in the seat after a muster, a purchase the garrison would refuse costs no gold, and the replay of the mornings saved before r16 prints what it printed before. Re-reads the test row, the old-morning row and the turn row of 5b.
- **S13. Kinds from the game.** The plugin's Survey. Done when one match on map 1 saves mornings with kinds, the forecast of day 28 made that morning is within the I6 band of the hero armies the day ends with, and the town dismisses fewer than the seven stacks of 1f. Re-reads the turn row and the judge's row of 5b.

Every slice re-reads the rows of 5b that it can move. S1 to S5 move the tests and the series time. S6 and S7 move all six.

## 7. Assumptions

Ordered by the cost of being wrong.

- **A1. The client's copy of the game holds the land the seat has not seen.** Decided: the plugin saves a full start with a fog mark per tile. Basis: fog is enforced in the getters, not in the data. If wrong: S1 needs a change in VCMI, which is a patch the user applies. S2 to S5 then run on starts that hold only the seen land.
- **A2. One kingdom alone is close enough to a month among five rivals.** Decided: no rival in the simulator. Basis: none. If wrong: the Trial shows the simulated month running ahead late. The Rulebook then gains a rule that empties places over time. Revised by r29: `runs/halt-a` showed it wrong for enemy heroes. An enemy hero in sight now strikes at night. The places other kingdoms empty stay unmodelled.
- **A3. A plan bred alone still helps when it is bred again each day from the real position.** Decided: S6 breeds every turn. Basis: rolling horizon evolution in the research on real-time strategy games. If wrong: S6 misses its outcome and the Breeder needs rivals (A2).
- **A4. One strength number per army is enough for the odds.** Decided: an army is a number. Revised in r16: the Meeting still reads one total, and only the moves read kinds. Basis: fights won at a ratio of 0.70 cost about a fifth of the army (R9 in the adventure note). If wrong: the Fit shows a wide spread at one ratio, and the Meeting takes troop kinds.
- **A5. Vanguard's turn takes far less than 18 seconds today.** Decided: the search gets a budget in months and a clock, set from a measurement in S6. Basis: the Kingdom's turn takes under a second, and a bred turn with a 6 s clock takes 2 to 7 s (r6). If wrong: the budget shrinks.
- **A6. Hops between places are close enough to walking tile by tile.** Decided: a captain moves along ways, and a long trip hops over lookouts. Basis: none. If wrong: the Trial shows the simulated hero reaching more than the real one, and ways get a detour cost.
- **A7. Army at day 28 is what the search should aim at first.** Decided: Army worth. Basis: the arena judges by it. If wrong: a bred plan trades the hero's growth for troops, and S5 brings the learned worth forward.
- **A8. A plan's score in the simulator's true land says what the game would give.** Decided: the variants of Beyond are compared in the tool before the arena. Basis: the simulator runs 21% and 50% over the real month (r4), with no test that the error is the same for every variant. If wrong: the Truth series in the arena stays near the Bare one, and the day table of r7 says nothing about the game. Wrong: r8.
- **A9. The land behind the fog on a later day is still the land of day 1.** Decided: the tool joins a day's view with the day 1 map. Basis: none, and it is A2 again. If wrong: the true land of days 12 and 22 holds prizes rivals already took, and Truth is overrated there.
- **A10. One general is enough for a month.** Decided: a plan names one captain or none. Basis: the Prima guide's roles, and one town in the first month. If wrong: a seat with two towns far apart leaves one side with scouts only, and the Plan names a general per seat.
- **A11. Troops change hands in a town only.** Decided: no handover between two heroes that meet in the open. Basis: the game allows both, and the town needs no new way in the Atlas. If wrong: S10 shows armies waiting in a seat the general never returns to, and the Handover gains a meeting in the field. Revised: troops also change hands at a gate one of ours holds (r13). Revised again: a hero walks its troops to the general in the field (r30).
- **A12. A giver keeps one creature and gives the rest.** Decided: the giver takes back one creature of its fastest kind when it would end with no troops, at the worth the Start lists for that kind (r24, r25). A giver with a troop of unlisted speed keeps its weakest kind. A kind the Start does not list falls back to the token, the worth of one creature of a tavern army (r16). The game keeps one creature of the fastest kind too, and only when nothing else stays. Basis: the game keeps one creature on a hero and cannot split one. If wrong: the garrison differs from the simulator's by the gap between one creature of the fastest kind and one of the weakest, once, and the next morning's Start corrects it.
- **A13. Every troop fits the general.** Decided: an army is a number, so a handover never fails for want of a free slot. Basis: A4. If wrong: the match log shows handovers that move part of an army, and the Handover takes troop kinds with the Meeting. Likely false: r13. False: r15. Replaced by Troops and I11: r16.
- **A14. A level's gain is the gain of the next level.** Decided: the Start gives each hero one gain, from its skills and class odds on the saved day. Basis: the gain moves slowly, from 2.0% to 1.9% over five levels for a Barbarian. If wrong: nothing before level 10, where the odds table changes.
- **A15. A fight takes the same share from every kind.** Decided: a won fight scales each kind by the loss share. Basis: none. The game's battle loses the front stacks first. If wrong: the forecast keeps weak kinds the game would lose, by less than the loss share of one fight, and the Meeting takes kinds (A4).
- **A16. A stack upgrades only in a town of ours that sells its kind, and only to the top tier built there (revised by r34).** Decided: `Rulebook::refit` upgrades whole stacks in the garrison and on captains standing in the seat, and a base kind and its upgraded kind stay two kinds until then. Basis: the game upgrades a creature in a town with the upgraded dwelling, and `runs/series15-m1-red` held 28k of missing upgrades on day 42. If wrong: a hill fort or a hero skill that upgrades away from town is a gain the forecast misses, and the Works gains it as a place gift.
- **A17. Troops of an unnamed kind are one kind.** Decided: a tavern hero of a later week and a morning saved before r16 carry one unnamed kind, and two unnamed stacks join. Basis: none. If wrong: a hire of a later week brings more kinds than the forecast says, by one or two weak stacks.
- **A18. The replay of saved mornings stands for the turn's time.** Decided: S12 reads the turn row of 5b from the replay's run time, and S13 from the match. Basis: the replay breeds each morning with the game's budget of months.
- **A19. An enemy hero walks toward what it can beat.** Decided in r39: a rival's reach is its daily movement times the days since the morning, measured from the tile the morning saw it on. It keeps its strength, and a fight it wins costs it nothing. Basis: in `runs/duel0-s201-b` an enemy hero two days from Vanguard's only town walked to it and took it on day 15, while the forecast held it out of reach. If wrong: the plan guards a town against a hero that walks elsewhere. The cost is troops bought early, not lost. A rival out of sight stays for a week where it was last seen, and its reach counts the days since (r40). Revised in r57: a rival walks every day of the forecast past every object but a standing monster.
- **A20. A seat a rival beats is lost.** Decided in r38: a lost defence of a seat costs the garrison, the captain in it, the town's income and its waiting troops, and the seat is no longer held for the rest of the forecast. Basis: `runs/series17-m1-orange` lost its second town to the one enemy hero it saw, on the night of day 55. If wrong: the forecast drops a town the enemy only passes by. The seat is not retaken unless it was a taken town a captain enters again.
- **A21. A wall adds nothing to a defence.** Decided: a captain or a garrison in a seat defends at the strength it has in the open. Basis: none. In `runs/halt-a` two of the seat's heroes lost at 1.8 and 2.1 times a walled garrison, so the factor is large. If wrong: the plan flees a town it could hold. The wall factor of the walled town forecast then serves both sides.
- **A22. An enemy hero in a town, in a garrison or on a boat is no threat.** Decided: the survey writes no rival for it. Basis: the town is a place already and the first place on a tile owns it. If wrong: a hero that waits in an enemy town strikes from it unseen. The town place then takes the reach of its visitor.
- **A23. After a hand-over in the field the giver stands at the general's node.** Decided: `deliver` lands the giver there and charges the walk plus what the general walked today. Basis: none, the game leaves the giver one tile short. If wrong: a giver's next walk is priced from the wrong node by up to one day of the general's walk. `deliver` then leaves the giver on its own node and charges the way there and back.
- **A24. One guarded door between two sides is close enough to the true land.** Decided: Likeness opens one door for each pair of sides that touch, guards it with a monster like the loose ones the seat has seen, and still draws free prizes in the fog of the home side. Basis: the drawn lands hold as many seen prizes in free reach as the true land on five mornings of two maps (r31). If wrong: the forecast pays one fight for a prize the true land sets behind three, and a main hero looks less needed than it is. Likeness then draws a door guard for each wall a way crosses, from the strength of the guards seen at that distance from home.
- **A25. A foreign town in sight can be read as the game holds it, and half growth is close enough for every town not held.** Decided: the plugin lists each foreign town in sight with its buildings and waiting creatures, and the forecast fills every town not held at half the weekly growth. Basis: the game halves a neutral town's growth (`server/processors/NewTurnProcessor.cpp`, `generateTownGrowth`), and stock Nullkiller2 reads a foreign town's buildings too (`AI/Nullkiller2/Engine/PriorityEvaluator.cpp:418`). An enemy player's town grows at the full rate, so its price is understated. The plugin does not ask the game whether a building can ever be built in a foreign town, so a building the game forbids by state may be listed. The stand-in reading used a day-1 home town, and a horizon of 14 days understates a town held for the rest of the game. If wrong: the price of a town in `read` and the growth in `Rulebook::grows`.
- **A26. A resource no income brings will not come in time to matter.** Decided: `works` keeps no gold for a building that lacks a resource the seat earns none of. Basis: on days 42 to 55 of `runs/series15-m1-red` 24.7k to 26.4k gold waited on 14 mercury that never came, and thirteen early mornings built on the same days with the rule. If wrong: a pile picked up tomorrow finds the gold spent on troops and the building waits for the next income, and the plan's reserve is the lever that holds gold back.
- **A27. What the towns do alone for two weeks stands for what the seat will get out of them.** Decided: the output score plays 14 days in which heroes stand still and each seat follows the default plan, and the tail score adds the gold income that holds past them (r60). Basis: the default plan is where every morning's breed starts, and on day 29 of `runs/series16-m1-red` the score ranks a plan that takes the crystal mine 9k above its muster gain, the size of a top dwelling opened a week sooner. If wrong: a building only a plan goal raises, such as a mage guild or a prerequisite the default builder skips, adds nothing to the score, and the lever is to let the days after the horizon keep the plan's goals.
- **A28. A sighted lookout brings its cell's unseen tiles into sight.** Decided: `revealed` counts `min(unseen, gap * gap)` for each Taken lookout. Basis: a lookout stands at the centre of a `lookoutGap` cell and the hero sees five tiles around it, so the cell is the most one sighting can cover. If wrong: the credit over-counts by up to the cap and a plan that skims a cell edge is paid for the whole cell, and the lever is to count the tiles the way's sight covers.

- r65. Section 2, Start and Rulebook. A hero carries mana, a spellbook flag and its adventure spells, and a town carries its mage guild level.
  - Who feels it. A player who faces Vanguard meets a seat that never plans around mana, so no plan can rest a hero in a guild town or learn a spell.
  - The rule. `HeroSpec` and `Captain` carry `mana`, `manaCap`, `manaDaily`, `book`, `guildCap`, `spells`, `castMight` and `casts`. `Rulebook::dawn` adds `manaDaily` up to `manaCap`, and refills to `manaCap` a captain that stands in a held seat whose guild level is above 0. The guild level is the larger of `TownSpec.guild` and the built `BuildingSpec.guild`.
  - Format. `StartVersion` is 7. The new fields are written only when not at their default, so a version 6 text still reads.
  - Built. Red before the change: `Rulebook.ManaGrowsEachDawnUpToTheCap`, `Rulebook.AGuildTownRefillsMana` and `Rulebook.AGuildBuiltInTheMonthCountsForTheRefill`. `Rulebook.ATownWithoutAGuildRefillsNoMana` held before and after. `Start.AnOlderTextKnowsNoManaNoBookAndNoGuild` reads a text without the new fields.
  - Mapping. `heroSpecOf`, `townSpecOf` and `buildingOf` in `plugin/Survey.cpp`, and `castMightOf` in `plugin/Mechanics.cpp`.

- r66. Section 2, Rulebook, Campaign, Herald and Habits. The general buys a spellbook in a guild town and learns the guild's spells.
  - Who feels it. A player who faces Vanguard meets a general that never casts. It walks past a mage guild with no book, so its fights stay at the army's bare strength.
  - The rule. `TownSpec.spells` lists the guild spells by level, and `Rules.bookCost` is the book's price, 500 gold by default. `Rulebook::study` marks a captain with a book as a caster when its seat offers a combat spell at a level up to the smaller of the guild level and `guildCap`, and multiplies its might by `castMight` once. `Rulebook::bindBook` charges the price and calls `study`. A visit to a held seat calls `study`. `day()` binds a book for the general in a held seat when `Habits.book` holds, the guild teaches a combat spell and the purse covers the price above the savings the plan keeps. The order is `Study`.
  - Breeder. `nudgeHabits` flips `book` as one of nine moves, and `cross` carries it with the habits.
  - Format. `StartVersion` is 8. The `bookcost` line and the `spells` line under a town are written only when not at their default.
  - Built. Red before the change: `Rulebook.ABookBoughtInAGuildTownTeachesItsSpells`, `Rulebook.GuildCapBoundsTheLevelLearned`, `Rulebook.TheFirstCombatSpellRaisesMight`, `Campaign.TheGeneralBuysABookWhenItsSpellsPay` and `Orders.StudyBecomesABuySpellbookCall`. `Campaign.TheGeneralBuysNoBookWhenItsSpellsDoNotPay` held before and after.
  - Mapping. `Commands::buySpellbook` calls `buyArtifact(hero, SPELLBOOK)` while the hero visits the town, and `townSpecOf` reads the guild's offered spells.

- r67. Section 2, Rulebook, Campaign, Herald and Habits. The general buys war machines at a blacksmith town.
  - Who feels it. A player who faces Vanguard meets a general that fights its guards and heroes without a ballista or a first aid tent, though the town forges them for a few hundred gold.
  - The rule. `TownSpec.machines` lists the machines its blacksmith sells with price and strength, and `HeroSpec.machines` the ones a hero holds. `Captain.extra` sums the strength of its machines and `Captain::force` is its army times its might plus `extra`. Every fight, strike check, worth and trial reads `force`. `Rulebook::forge` charges the price and adds the strength to a captain that stands in the town. `day()` forges for the general, strongest first, while the purse covers the price above the savings the plan keeps and `Habits.forge` holds. The order is `Forge`.
  - Breeder. `nudgeHabits` flips `forge` as one of ten moves.
  - Format. `StartVersion` is 9. The `machines` lines are written only when a town or hero has any.
  - Built. Red before the change: `Rulebook.AMachineAddsToTheFight`, `Campaign.TheGeneralForgesABallistaBeforeABorderlineFight` and `Orders.ForgeBecomesABuyWarMachineCall`. `Rulebook.AMachineIsBoughtOnceAndOnlyWhereTheHeroStands` held before and after.
  - Mapping. `Commands::buyWarMachine` calls `buyArtifact(hero, machine)` while the hero visits the town. `townSpecOf` reads `isWarMachineAvailable`, `getPrice` and the machine creature's AI value for the ballista, the ammo cart and the first aid tent.

- r68. Section 2, Start, Rulebook, Campaign, Herald. The general buys artifacts at a merchant.
  - Who feels it. A player who faces Vanguard meets a general that walks past black markets with thousands of gold in its purse and fights with the bare army the gold could have armed.
  - The rule. `PlaceSpec.offers` lists the artifacts a merchant place sells with price and `might`, the factor the artifact multiplies the hero's might by. `Rulebook::shop` charges the price, multiplies `Captain.might` and empties the shelf, for a captain that stands on the merchant's tile. The shelf is one slot of `Position.stock` per offer, after the place's units. A visit buys nothing and leaves the merchant open. A merchant is a target worth its best offer's might gain on the captain's army, priced through `armyGold`, minus its price, and it is spent when no offer pays above the savings the plan keeps. `day()` and `act()` shop for a captain that stands at a merchant, best offer first. The order is `Shop`.
  - Breeder. No new move. The merchant is a node every plan may name.
  - Format. `StartVersion` is 10. The `offers` line follows its place and is written only when the place has offers.
  - Built. Red before the change, as a build that did not compile with the tests in place: `Rulebook.ShopRaisesMightAndCharges`, `Rulebook.ShopNeedsTheGeneralAtTheMerchantAndGold`, `Rulebook.AVisitToAMerchantLeavesItOpen`, `Campaign.TheGeneralDetoursToAMerchantWhenTheOfferPays`, `Campaign.TheGeneralSkipsAMerchantWhenTheOfferCostsMoreThanItAdds` and `Orders.ShopBecomesABuyArtifactCall`.
  - Mapping. `Commands::buyArtifact` calls `trade(market, RESOURCE_ARTIFACT, gold, artifact, 1, hero)` while the hero visits the market. `survey()` lists each black market the hero can see, with the offers priced through the artifact reader. The Artifact Merchants building of a held town is not read: its tile is the seat's, and the seat node already takes it.

- r69. Section 2, Start, Rulebook, Campaign, Herald. The general casts Town Portal.
  - Who feels it. A player who faces Vanguard meets a general that walks days to a town while its spellbook holds Town Portal.
  - The rule. `Rulebook::portal` moves a captain that stands still to a held seat. It needs the spell in `Captain.spells`, its mana and the spell's points: `Rules.portal` takes 300 and needs 300, `Rules.portalExpert` takes 200. Below advanced mastery the seat must be the nearest held seat by tile distance, and no captain may stand on it. The captain arrives as if it had marched there. The campaign casts when the next plan target is a held seat that is more than a day's walk away and has something to do, and when a fleeing captain has no refuge within its points. The order is `Cast`.
  - Not built. A cast that rescues a held seat a rival threatens, apart from the flight of an exposed captain.
  - Breeder. No new move. The portal is a way to reach a target the plan names.
  - Format. `StartVersion` is 11. The `portal` and `portalexpert` lines are written only when they differ from 300 300 and 200 200, which the plugin does not read from the spell's config.
  - Built. Red before the change, as a build that did not compile with the tests in place: `Rulebook.PortalTakesTheGeneralHome`, `Rulebook.BelowAdvancedThePortalGoesToTheNearestSeatOnly`, `Rulebook.PortalNeedsManaAndPoints`, `Rulebook.PortalFailsOnATownAnotherHeroHolds`, `Campaign.APortalBeatsAFourDayWalkHome` and `Orders.CastBecomesACastCallAndTheHeroStandsAtTheTown`.
  - Mapping. `Commands::cast` calls `castSpell(hero, spell, town tile)` and succeeds when the hero's mana fell. The tile always names the town, so VCMI opens no town dialog and `showMapObjectSelectDialog` stays unreached. The log gains a `casts` line per cast and a `knows` line per hero with adventure spells.

- r70. Section 2, Start, Atlas, Rulebook, Campaign, Herald. The general casts Dimension Door and Fly.
  - Who feels it. A player who faces Vanguard meets a general that fights a guard it would lose to, or walks around a wall, while its spellbook holds the spell that skips both.
  - The rule. `Atlas::within` lists the nodes a captain can door to: the same level, at most 9 tiles across and 8 down, never a camp. `Rulebook::door` needs the spell, its mana, points left and fewer casts today than the mastery plus one, and moves the captain to a known node that no other captain holds. It takes `Rules.door.taken` points, or `Rules.doorExpert` at expert, and no guard on the way stops it. The node's own guard is fought as on arrival. `Rulebook::fly` sets `Captain.flying` until dawn. A flying captain pays `Way.flight` for a way, the straight run at 100 a tile, plus 40 percent at basic, 20 at advanced and none at expert, and never more than the walk. The campaign doors when the walk is longer than the points left or does not exist, or when the plan's leg would stop at a guard the captain would lose to. It flies when flight saves a day on the leg it is about to march. The order is `Cast`, with no node for Fly.
  - Not built. A flight over ground where no way exists, which waits for water.
  - Breeder. No new move.
  - Format. `StartVersion` is 12. The `door` and `doorexpert` lines are written only when they differ from 0 300 and 0 200.
  - Built. Red before the change, as a build that did not compile with the tests in place: `Atlas.WithinFindsNodesAcrossABlock`, `Rulebook.DoorJumpsPastAGuard`, `Rulebook.ADoorHasARangeAndACountPerDay`, `Rulebook.FlightCutsTheWay`, `Campaign.TheGeneralDoorsPastAGuardItWouldLose` and `Campaign.TheGeneralFliesWhenFlightSavesADay`.
  - Mapping. `Commands::cast` is the same call as for Town Portal. The Herald casts Fly before the first move order and `cast` waits for the game to answer. A failed Fly does not halt the hero. A failed Door does.

- r71. Section 2, Start, Atlas, Rulebook, Campaign, Herald. The general casts Water Walk and Summon Boat.
  - Who feels it. A player on a map with water meets a general that stops at a shore, though its spellbook holds the spell that crosses.
  - The rule. `Ground.water` marks water tiles, and `Rules.boats` counts the boats the seat owns. The Atlas runs a second search over water for each node and keeps only the ways to nodes that no dry way reaches. Those ways carry `Way.wet`. A map with no water makes no second search. `Rulebook::march` turns back a captain on a wet way unless `Captain.afloat` or `Captain.flying` holds. `Rulebook::waterWalk` sets `afloat` until dawn for the cost of the spell. `Rulebook::boat` does the same for Summon Boat, and needs a boat on the map and a captain at a node beside water, which `Atlas::shore` reads. The campaign casts one of them before the first leg of a wet way, Water Walk first. The order is `Cast`, with no node.
  - Not built. A boat that stays on the map and carries the general along the water, and a hero that starts a day afloat. Rivals' reach ignores wet ways.
  - Breeder. No new move.
  - Format. `StartVersion` is 13. `water X Y Z` lines and `boats N` are written only when present.
  - Built. Red before the change, with the march check removed: `Rulebook.ABoatCarriesTheGeneralAcross`. Green with it, plus `Atlas.WaterWaysOpenOnlyToAWaterWalker`, `Rulebook.ABoatNeedsAShoreAndABoatOnTheMap`, `Rulebook.WaterWalkLetsTheGeneralCrossAndAnotherSpellDoesNot` and `Campaign.TheGeneralWalksTheWaterBeforeALegAcrossIt`.
  - Mapping. `Survey` marks water tiles and counts boats the seat owns. `Commands::cast` carries both spells.


- r72. Section 2, Survey. View Air, View Earth and Visions are not built.
  - Who feels it. Nobody. A hero that knows View Air in 11 of 36 games gains no sight for the plan.
  - The finding. `ViewWorldEffect` lists the objects under fog and sends them to the player's interface as `showWorldViewEx`. It changes no tile's sight. `survey` skips every object on an unseen tile, so a cast cannot grow its counts. Visions shows guard armies, and `Foes` already reads them for every seen guard.
  - Closed by reading the source, not by a counted cast. No game in the arm showed a Herald cast of `viewAir`.
  - Not built. A `showWorldViewEx` handler that feeds fogged artifacts to the survey.
- r73. Section 2, General, Campaigner, Appraisal (r12, r48, r49, r50, r60). The strongest hero leads every bred plan, and a level of the general counts on every troop the seat holds.
  - Who feels it. A Vanguard seat that spread its troops over 3 to 5 heroes and fought 2 guards a week with its best one. In w3 its top hero landed 0.62 of its guard kills and it killed 46k of guard value by day 28, against Nullkiller2's 0.89 and 87k.
  - The finding. On 30 saved w3 mornings the bred plan named no general 27 times under the tail worth. Under army, lead and prospect it named none on 24 of 24, even under the lead worth, by up to 40%. The top hero ended the horizon with 0.55 of the force. The tail plans held a median of 5 guard fights, the other worths 18.
  - The rule. `Season::lead` pins the general the breeder gives every plan. `leader(position, carried, LeaderKeep)` names the strongest living captain by force, and keeps yesterday's general while it holds at least 0.8 of that force. `Drill::strongestLeads` turns the pin on in the Campaigner and skips the lead-margin hold. The plugin sets it unless `VANGUARD_GENERAL=bred`. `vanguard_sim mornings --general strongest|bred` and `arena --general` mirror it. `TailWorth` multiplies the general's added might by the seat's whole force, every living hero and every garrison, since those troops are meant to end on it.
  - Rejected. Lowering `CourierShare`, kept for a miss of the top-share mark. Dropping the stretch from the income term, a separate change. A fixed general for the whole game.
  - Mapping. `Season`, `Niches::breed` (`core/src/sim/breeder.cpp`), `leader` (`core/src/sim/position.cpp`), `Drill`, `Campaigner::playRound` (`core/src/sim/campaigner.cpp`), `TailWorth` (`core/src/sim/worth.cpp`), `mornings` (`core/tools/vanguard_sim.cpp`), `VanguardAI::choosePlanner`, `arena/run.py`, `arena/ladder.py`.
  - Built. The core runs 591 tests, 9 new and red before the change: `Breeding.APinnedGeneralSurvivesEveryMutation`, `Position.TheStrongestLivingCaptainLeads`, `Position.AGeneralWithinTheKeepStaysGeneral`, `Position.AFallenGeneralGivesWayToTheStrongest`, `Output.TailWorthCreditsTheGeneralsLevelsOnEveryTroop`, `Output.TailWorthCreditsAnotherHerosLevelsOnItsOwnTroops` (green before, a guard), `Campaigning.TheStrongestHeroLeadsWhenThePlanNamesNone`, `Campaigning.TheStrongestHeroOverridesAWeakBredGeneral`, `Campaigning.AGeneralWithinTheKeepIsNotReplaced`. Replay on the 30 w3 mornings, `--general strongest` against `--general bred`: top share 0.94 against 0.55, planned fights 3 against 5. The top-share mark of 0.75 is met and the fights mark of 10 is missed, so the arm was not run.
- r74. Rejected. Section 2, Campaign rules (r73). The general priced a guard's experience at what a level adds on the seat's whole force.
  - Who feels it. A Vanguard seat whose main hero walked past guards it could beat. In w3 it killed 46k of guard value by day 28, against Nullkiller2's 87k.
  - The finding. On 30 w3 mornings the tail worth's terms were not the cause. Zeroing income or reveal, scaling levels by 30, or crediting kills at 5x their value left fights at 3. `read()` priced experience at 1 gold a point against losses at full troop value. A guard with no prize never paid, and the general had no targets on 17 of the 30 mornings. Forcing every known guard into the route still gave 3 fights, so known supply caps that count.
  - The rule. `experiencePrice` returns `max(experienceGold, LevelPrice x whole x might x gain / span x armyGold)` for the general, with `LevelPrice` = 5, the tail stretch. Any other captain keeps `experienceGold`.
  - Rejected. Reweighting the tail terms. A kill credit. Longer breeding.
  - Mapping. `experiencePrice` and `read` (`campaign.cpp`), `experienceFor` (`rulebook.cpp`), `mornings --landfights` (`vanguard_sim.cpp`). The flag is not `--lands`, which already sets the number of likeness lands.
  - Built. Red before the change: `Play.TheGeneralFightsABareGuardThatPaysInLevelsOnTheWholeForce`, `Campaign.ExperienceIsPricedAtWhatALevelAddsOnTheWholeForce`. `Play.ACaptainThatIsNotTheGeneralStillSkipsABareGuard` is green before and after. Replay on the 30 w3 mornings, `--general strongest` with `mornings --landfights`, medians, r73 against r74: lands killed 42k against 68k (up on 22 mornings, down on 6), lands won 7.7 against 9.5, lands lost 0.00 against 0.06, top share 0.94 against 0.82, planned fights 3 against 4. All P3 marks were met.
  - Arm `runs/fight-worth`, 36 Vanguard games to day 28, none lost, none broken. Guard value killed 51.7k a game against w3's 45.6k, so the 65k mark was missed. Top-hero kill share 0.65 against 0.62, so the 0.80 mark was missed. Army share 0.57 held above 0.55. Median towns fell to 1 against 1.5, below the 1.5 guard. Day-28 medians: income 5.2k against 7k for Nullkiller2, army strength 40k against 68k, hero level 4 against 7, neutral fights won 16 against 21.
  - Control arm `runs/fight-worth-d3`, r73 alone from a build at 5207ac1. Killed 54.2k, top share 0.77, army share 0.70, towns 1, neutral fights won 18. r74 did not beat r73 alone on any mark. Rejected on that control. The rule was removed in the commit that reverts it: `read()` prices experience at `experienceGold` for every captain, and `experiencePrice`, `LevelPrice` and their two tests are gone. `experienceFor` is private to `rulebook.cpp` again. `mornings --landfights` and `Play.ACaptainThatIsNotTheGeneralStillSkipsABareGuard` stay.
- r75. Section 2, Deliver and carry (r30, r32, r58). A captain in the field that holds at least a quarter of the general's army carries it to the general before its own targets.
  - Who feels it. A player who faces Vanguard meets a general that holds 0.53 of its seat's force in week 3, against 0.96 in week 1.
  - The finding. Every game morning builds a fresh `Start`, so `Captain.carries` is false. `courier()` refused an errand that began from the captain's own army, and its quarter test read only the town garrison. A hero with plan targets never reached the default errand to the general. The forecast kept the flag overnight, so it planned for troops that never arrived.
  - The rule. `courier()` takes a field errand when `errand()` yields one with no seat under the captain, and the captain's own army is at least `CourierShare` of the general's. A seat errand whose garrison is under that bar gives way to the field errand when the captain's own army meets it. Each morning derives the order again, so the forecast and a fresh game morning agree without a stored flag.
  - Rejected. Storing `carries` in `HeroSpec`. A lower `CourierShare`.
  - Mapping. `courier` (`core/src/sim/campaign.cpp`).
  - Built. The core runs 597 tests, 4 new and red before the change: `Play.ACaptainInTheFieldWithABigArmyCarriesItToTheGeneralBeforeItsTargets`, `Play.ACarryTheNightForgotStillGoesOn`, `Campaigning.AHeroInTheFieldWithABigArmyIsSentToCarryOnAFreshMorning`, `Play.ACaptainInTheFieldWithABigArmyPassesASmallGarrisonOnItsWay`. `Play.ASmallArmyInTheFieldLeavesTheCaptainOnItsTargets` is green before and after. `Campaigning.AHeroThatComesHomeLeavesItsTroopsForTheGeneral` gave its hero a 200 army so it stays under the quarter.
  - Arm `runs/r75-courier`, 36 Vanguard games to day 28, none lost, none broken, all capped. Against d3: guard value killed 52.0k a game (d3 54.2k, mark 62k), top-hero kill share 0.79 (d3 0.77, mark 0.88), army share on day 28 0.65 (d3 0.70, mark 0.65), towns 1 (d3 1). The general's share of the force by week: 0.96, 0.89, 0.68, 0.63 (d3 0.96, 0.75, 0.53, 0.54), so the mark of 0.75 in weeks 3 and 4 was missed. General switches per game: median 1, mean 1.36, 27 games with one (d3 median 1, mean 1.53, 29 games). The troops gather better and the kills do not follow. Churn (c) is the next track.
  - Checked. Part 2 replay, 1008 d3 mornings, `mornings --fresh --general strongest`: second heroes holding a quarter of the general's army that carry on day 1, 143 of 514 before and 334 of 508 after. Of the 469 that can hand troops over, 450 carry or walk to a seat to fetch the garrison first. Heroes under a quarter that carry: 190 of 2071 before, 216 of 2076 after.
- r76. Rejected. Section 2, towns (r35). A town whose plan sets `dwell` false would build dwellings once no income building is left to raise.
  - Who feels it. A player who faces Vanguard meets hero armies of 4.7k on day 14 against 10.5k for Nullkiller2, on the same income. The seat piles up gold from day 8 and buys level 1 and 2 troops only.
  - The cause. The breeder turns `dwell` off in about two thirds of bred plans. With it off, the default builder raised gold income and nothing else, so a town with its hall chain done raised no dwelling.
  - The rule. In `defaultBuilding`, a town counted as dwelling when the habit said so or when no unbuilt gold income building was left that another town did not hold.
  - Replay. 108 mornings of days 4, 8 and 11 of `runs/r75-courier`: paired forecast army on day 28 +9.4k, up on 64 and down on 21, income unchanged at 4000, unspent gold on day 28 from 22k to 39k down to 4.5k to 9k, day-14 army 0 (38 up, 31 down), day-21 army +32. The forecast did not hold in the game.
  - Arm `runs/r76-income-done`, 36 games to day 28, none lost, none broken, all capped. Against r75-courier: Vanguard army strength on day 28 41.2k (44.3k, interval of the difference -10.1k to +3.6k), guard value killed 48.2k (52.0k), killed by day 14 23.0k (20.4k), army share on day 28 0.51 (0.65), towns 1 (1), income on day 28 5175 (6000, interval -1100 to +500), top-hero kill share 0.70 (0.79). The income guard failed.
  - Second arm `runs/r76b-income1x`, the rule plus gold income credited at 1 times its weight in the tail worth: army strength on day 28 47.6k (interval -10.0k to +9.1k), killed 52.7k, killed by day 14 22.0k, army share 0.62, towns 1, income on day 28 5000 (interval -1275 to +325). The army mark of 50k and the income guard both failed.
  - Rejected. The rule, alone and with the income credit at 1 times. The rule was removed in the commit that reverts it.
- r77. Section 2, Campaigner and Herald. A chooser seat plays each round from a Plan made by rule, and the Herald takes its strike bar as a parameter.
  - Who feels it. A player who faces Vanguard meets a seat that lost 35 of 36 duels with a bred plan.
  - The rule. `choose` makes the Plan: the strongest hero leads, each held town builds its income buildings by daily gold and then its dwellings by level, and the habits take caution, experience price and hero count from the `Bearing`. `Chooser::takeTurn` scouts, runs `today` on that Plan and hands the orders to the `Herald`, again while a hero that looked has movement left.
  - Mapping. `Herald` (`core/src/sim/herald.cpp`), `choose`, `hallChain` and `Chooser` (`core/src/sim/chooser.cpp`).
  - Defence. A held seat that a known standing rival reaches within its reach (`Rulebook::threat`, the rival's days to arrive) and beats at chance 0.5 or more against the garrison gets its defender: the nearest captain whose force plus the garrison beats the rival at the plan's caution and who arrives in no more days than the rival. The seat goes first in that captain's targets. A captain already in the seat, or none that qualifies, adds nothing.
  - Guilds. A captain with a book that has not cast walks to the quickest held seat whose guild teaches it a combat spell, when `(castMight - 1) * force * armyGold` per day of walk beats `bestPace`, the best default value per day (`orderFromDefault` reads the same rule). A Seat target is not spent while its captain can study there.
- r78. Section 2, Campaigner and Herald (r58, r75, r77). A chooser seat frees its spare heroes to claim holdings and scout.
  - Who feels it. A player who faces Vanguard meets a seat with one roaming hero, 2.5 holdings on day 28 against 7.5 for Nullkiller2's code, and 0.31 of the map explored against 0.48.
  - The rule. `choose` sets the hero habit to `Bearing::heroes` plus `Bearing::perTown` for each held town past the first, up to `Bearing::heroCap`. `courierOf` names the one captain, other than the general, with the largest army, and `courier` and `orderFromDefault` send only that captain to the general. `claim` gives each other captain with no target the best unowned holding it and every guard on its route beat at the plan's caution, scored by daily gold over 14 days plus the town's purchasable troops, per day of walk, or else the lookout with the most unseen tiles per day of walk.
  - Mapping. `choose`, `claim` and `Bearing` (`core/src/sim/chooser.cpp`), `courierOf` (`core/src/sim/position.cpp`), `courier` and `orderFromDefault` (`core/src/sim/campaign.cpp`), `chosen` (`core/tools/vanguard_sim.cpp`, `mornings --chooser`).
- r83. Section 2, rivals (A19 and A22). A `Rivalry` holds the open parameters of the enemy-hero model, and its defaults keep the model of r40, r57 and A22.
  - Who feels it. A player whose bred seat loses a hero or a town to an enemy the forecast did not expect, and whoever fits the model to the saved games.
  - The rule. `keep` is the days `Sightings` keeps a rival out of sight, 7 by default. `inside` lets the Atlas keep a hero in a town as a rival, false by default (A22). `rate` grows a rival's strength by `exp(rate * days)`, 0 by default, with days counted from the morning plus the rival's age (A19 kept the strength fixed). `lead` and `pace` name a presumed main hero, 0 meaning none. When `lead` is above 0, an enemy player in the start with no rival at its presumed strength gets a phantom rival. The phantom stands where that player's strongest hero was last seen, or at its town nearest one of ours, and walks `pace` movement points a day. A rival that is inside a town counts as one only when `inside` is true.
  - Mapping. `Rivalry`, `parseRivalry` and `rivalForce` (`core/include/vanguard/sim/rivalry.h`), `Rules::rivalry` and its `rivalry` line in the start file, `Rulebook::guardAt`, `Herald::sheltered`, `Sightings::recall` and `Atlas`. The plugin reads `VANGUARD_RIVALRY`, `arena/run.py --rivalry <file>` sets it, and `vanguard_sim misses` replays saved beliefs under it.
  - Built. The core adds ten tests, none of the old ones change except one `Sightings` test that dropped its constructor argument.
- r84. Section 2, the chooser (R84). A `Hazard` holds the five weights of a fitted logistic, and an `Exposure` holds what it reads about one place.
  - Who feels it. A player whose chooser seat loses a mine or a town to a rival it could have seen coming.
  - The rule. `exposure` takes the nearest fresh rival to a tile, by Chebyshev distance on the same level. A rival is fresh when it is not fallen and its age is at most 7. It counts whether or not it is known. The exposure also holds the strength of that rival, the garrison and the largest force of a living own hero within 5 tiles. `lossChance` is the logistic of `bias`, `distance` times the log of the distance clamped to 1 to 60, `odds` times the log of the rival strength over hero plus garrison plus 1, and `age` times the age. A place with no fresh rival reads `bias + distance * log(60) + alone`. The key `days` in a fit file is accepted and dropped.
  - Mapping. `Hazard`, `Exposure`, `parseHazard`, `hazardText`, `exposure` and `lossChance` (`core/include/vanguard/sim/hazard.h`), `Bearing::hazard`, `claim` and `defend` in `core/src/sim/chooser.cpp`. `parseHazard` and `parseRivalry` share `core/src/sim/pairs.h`.
  - Built. The core adds tests for the parser, the formula, the exposure and the chooser's four new choices.
- r85. Section 2, the chooser (R85). A `Scorer` holds one weight for each of 18 named features, and `assign` rates every reachable target for each hero with it.
  - Who feels it. A player whose chooser seat leaves its lead idle and never fights an enemy hero it could beat.
  - The rule. With a scorer, `assign` runs after defence and study and before claim. It takes each living hero with no target, the strongest first and ties by index, the lead included. The candidates are every place claim accepts, each guarded place that claim does not take, each known standing rival and the nearest held town as home. A hero skips a candidate that is unreachable, already aimed or blocked on the route at caution. A feature is read from the hero and the candidate, and the score is the dot product with the weights. The hero takes the best candidate with a score above 0. A hero with no such candidate gets no target and claim treats it as it does today. With no scorer, plans are unchanged.
  - Mapping. `Scorer`, `Feature`, `parseScorer`, `scorerText` and `score` (`core/include/vanguard/sim/scorer.h`), `Bearing::scorer`, `claimWorth` and `assign` in `core/src/sim/chooser.cpp`. `parseScorer` shares `core/src/sim/pairs.h`.
  - Built. The core adds three scorer tests and five chooser tests.
- r86. Section 2, the chooser (R86). `Feature::Prize` and `Kind::Prize` follow `Home`, so a `Scorer` holds 19 features.
  - Who feels it. A player whose chooser seat walks past unguarded piles, chests, artifacts and boosts.
  - The rule. With a non-zero prize weight, `candidates` adds each known, untaken pile, chest, artifact or boost with a positive gift as a prize candidate, guarded or not, in place of a guard candidate. Its worth is `giftGold` of the gift with the lead's army total as the wearer. A boost a hero already used is skipped for that hero. With prize at zero, plans are unchanged.
  - Mapping. `giftGold` in `core/src/sim/campaign.cpp`, shared with `read`. `Feature::Prize` in `core/include/vanguard/sim/scorer.h`. `Kind::Prize`, `candidates` and `assign` in `core/src/sim/chooser.cpp`.
  - Built. The core adds one scorer test and three chooser tests.
- r87. Section 2, the chooser (R87). `Feature::Explore` and `Kind::Lookout` follow `Prize`, so a `Scorer` holds 20 features.
  - Who feels it. A player whose chooser seat meets neutral towns only after a rival took them, because heroes scout only when nothing else is picked.
  - The rule. With a non-zero explore weight, `candidates` adds each lookout node that is not taken and has unseen tiles as a lookout candidate, the set the fallback of `claim` draws from. Its worth is the count of unseen tiles. A lookout another hero already aims at is skipped. With explore at zero, plans are unchanged.
  - Mapping. `Feature::Explore` in `core/include/vanguard/sim/scorer.h`. `Kind::Lookout`, `candidates` and `assign` in `core/src/sim/chooser.cpp`.
  - Built. The core adds one scorer test and two chooser tests.
- r89. Section 2, the chooser and the market (R88). `Habits::horizon` and `Bearing::horizon` hold H, and `BuildingSpec::market` flags a marketplace.
  - Who feels it. A player whose chooser seat sells nothing while its purse holds wood and ore it will not spend for weeks.
  - The rule. With H above 0, a sale keeps the cost of the waiting units and of the next H unbuilt buildings in each held seat's build order, with each goal's unbuilt needs first, while the gold in the purse and H days of income reach them. The chooser puts the seat's marketplace first in its build order when no held seat has one and some resource other than gold exceeds what that stock keeps. With H at 0, plans are unchanged.
  - Mapping. `Rulebook::kept`, `Rulebook::due` and `Rulebook::sell` in `core/src/sim/rulebook.cpp`. `frontMarket` in `core/src/sim/chooser.cpp`. The start text writes ` market 1` after the guild token, and its version stays. `townSpecOf` in `plugin/Survey.cpp` flags the marketplace, and `VANGUARD_HORIZON` and `arena/run.py` pack key `horizon` set H.
  - Built. The core adds five rulebook tests, one campaigner test, one start test and five chooser tests.
- r90. Section 2, the chooser's build order (R89). `Bearing::margin` switches the order on, and `margins` returns each candidate building's gain.
- r91. Section 2, the chooser (R90). `Bearing::dayFloor` holds F, one by default.
- r92. Section 2, the chooser and the campaign (R91). `Habits::couriers` and `Habits::courierShare` replace the single courier and the fixed quarter, and `Bearing` carries both.
- r93. Section 2, the chooser (R92). `Role` names general, collector and scout. `Scorer::roles` holds one weight set per role, filled from the shared weights and then from `role.feature` keys, and `roleOf` gives each hero its role from its strength against the lead's and `Bearing::collectorShare`.
- r94. Section 2, Neighbourhood (R93). A third breeder searches whole kingdom plans by adaptive large neighbourhood search. A cut removes goals, cuts a route's tail, nudges the habits or moves a goal to another hero. A mend inserts a near goal, a random goal or a build at the best of a few positions. Simulated annealing accepts a change, and each cut and mend earns weight by how often it improved the plan. After the main search, each living hero's four nearest goals are pinned in turn as its first move and searched again. A ladder keeps the best plan per distinct set of orders for the first day, and `Bred::ranked` returns its top places, best first. `mornings --ranked N` prints them, and `--dawn` rolls a saved evening view over to the next morning.
- r95. Section 2, the rulebook and Neighbourhood (R94). A rival that could beat a hero or a town in its reach now strikes on a given night with the boldness chance, drawn from the position's dice, and lurks otherwise. `MeasuredBoldness` is 0.1. `Drill::boldness` carries it to the bred seat's rulebook and lands, and a rulebook built without it keeps the old certain strike. The reason: on 464 logged mornings of 20 bred games against Nullkiller2 (runs/rivals-data), the certain strike predicted a lost fight on 172. A player battle or a loss followed on 10% of them, against 9% on the other mornings, and on 84 mornings it predicted a lost town with 8 followed. On the operator's small-map game it predicted a lost fight on each of days 5 to 9 and none came, so every plan of those mornings scored near zero. `Neighbourhood` also takes asked openings and returns, per opening, the best plan found whose first target or a leg of the first day reaches it. `mornings --weigh hero:x,y;...` prints their worth below the best, and `strikes <views>` lists the strikes the rulebook predicts on each saved morning.
- r96. Section 2, Plan and Neighbourhood (R95). `Plan::hires` lists `Hiring{day, seat}`, and the day's step hires each one due before the habit hire runs. An `Opening` with a seat pins a hire on the first day in that town, and `Neighbourhood` adds one such opening per held town when the purse covers a hire. The ranked printout shows it as `hire@town`. The reason: a hire matters only on the day the seat acts, because the seat plans again each morning, so the search ranks it as a first-day choice instead of drawing hire days at random. A random hire move found the one useful hire too rarely and diluted the main search.
- r97. Section 2, the Appraisal (R97). `PotentialWorth(days, weeks)` lets the seats build and buy alone for `days`, then for one week more, and adds `weeks` times that week's troop gain, scaled by the might of the general or else the strongest hero, minus the price of each fallen hero. `PotentialWeeks` is 10. The tool and the plugin name it `potential`. The reason: income, growth and captured towns compound over the game, so the measure counts them for the weeks a game runs on, while a fight's loss still counts once.
- r98. Section 2, the Appraisal (R98). `PotentialWorth` adds `SurplusShare` (0.5) times the strength a week of gold income buys at `Habits::armyGold`, less that week's growth, for each of its `weeks`, at the lead's might, and the same share of the gold left after the week. The reason: without it, gold beyond one week's growth added nothing, and every plan that built a Capitol before day 20 scored lower than one that did not.
- r99. Section 2, measurement tools. `routed` reads a logged opening, one line per hero with its visits and one per tavern hire, and turns it into a plan: each visit becomes a target at the nearest place within one tile, each start-town build joins the build list in its logged order, the first start hero leads, and the habits are the defaults. `vanguard_sim mornings --legs <file>` plays that plan beside the bred one and prints both scores, the visits it never reached with the reason for each guarded one, and its day-14 income, towns, dwellings, fights won and top level. A stop may carry its logged day, and for each guarded stop the replay never took, the tool prints that day's fighter strength, the strength of every hero, the guard and the odds. The reason: the bred plan and Nullkiller2's real opening could not be compared on the same morning, under the same judge.
- r100. Section 2, the rally rule and the legs replay. A plan may carry a share weight per hero and one for the garrison. When it does, every rally, every visit to an own town and every hire splits the troops in that town by the weights of the heroes standing there and the garrison, and a hero with no weight keeps its token. A plan with no weights keeps the old rule, so the general takes everything. A legs file may set the weights with `share <hero id> <weight>` and `hold <weight>` lines. The reason: replays of Nullkiller2's openings showed the plan could send only one hero with an army. Every other hero fought with its token and refused the fights the real game won.
- r101. The legs replay's printout. `mornings --legs` now prints one line per day to day 28: income, gold held, found and sold, buildings standing, troops hired, the general's experience, the hall level, and each hero's tile and army. The reason: the cause table for the replayed openings compares halls, gold by source, experience and armies day by day with the real game's stats.
- r102. Section 2, the rally rule and the legs replay. A plan may name meetings, each a day, a giving hero and a taking hero. On that day the giver walks to the taker in its first idle moment and hands its troops over. When both heroes carry a share weight, the two armies pool and split by the weights. When only the giver carries one, the taker hands its troops over instead. A legs file names a meeting with `meet <day> <giver id> <taker id>` after the hero lines. A replayed stop with a logged day lapses seven days after it, so a stop the replay cannot take does not hold back the rest of the route. The day lines' town count now includes captured neutral towns, which the simulator holds as places. The reason: Nullkiller2's logged openings move troops between heroes in the field, and the replayed general kept retrying a day-4 dwelling it could not take until day 19.
- r103. The legs replay's sight. The replay starts with every listed stop seen. The reason: the real hero chose its route with the stops in sight, and the replayed general on s204-b walked home for three days because fog hid the town it should have walked to, while the fountain that showed it to the real hero grants nothing the simulator models.
- r104. Section 2, the plan's targets. Each hero keeps the index of the last route stop it reached, where a route stop is a target with a last day. The hero passes over every route stop before that index. The reason: the replayed general on s206-a left its northern route on day 12 and walked back south for a mine it had skipped on day 8, while the real hero never walks back to a stop that comes before one it already reached.
- r105. Section 2, Neighbourhood. Two more cuts change how troops flow between heroes. A share cut sets one hero's weight, or the hold's, to 0, 1, 2 or 4, and a plan with no weights first gets weight 1 on its general and 0 elsewhere. A meeting cut drops a random meeting, or adds one on a random day of the month between two random heroes. The reason: Nullkiller2's logged openings reach its day-14 army in the simulator only once plans carry weights and meetings, and a search without those moves never proposes them.
- r106. Section 2, the vanguard_sim tool. The ahead line names the heroes whose experience rose on the day of each fight, as `#0` or `#0+1`. `--orders` prints a flow line with the plan's hold, weights and meetings. `mornings --beyond truth` with no `--whole` marks every place of the start seen. The reason: Fable's read of the flow moves asks which hero fights each guard and on what day a bred plan takes a town it can see, and the rivals-data starts list every place but have no whole-map file.
- r107. Section 2, Neighbourhood (r105). The share and meeting cuts run only in a neighbourhood built with flow on, and every breeder the tool and the plugin build has it off. The reason: on the 8 rivals-data day-1 starts at 300 months, the two cuts lowered the median bred worth in 24 of 32 cells and moved the second-town day toward Nullkiller2's on 1 of 4 maps, while second heroes already fought guards in 26 to 30 of 40 plans without them.
- r108. Section 2, the vanguard_sim tool. `roll` prints the towns the seat holds each evening, counting captured neutral towns, and `roll --beyond truth` marks every place of the start seen before day 1. The reason: Fable's two-by-two roll compares plans made with the map seen against plans made under fog, and replanned every morning against one day-1 plan, by the day each takes its second town.
  - Who feels it. A player whose chooser seat builds a hall or a low dwelling while the gold it saves would buy more army from a dearer dwelling.
  - The rule. With margin on and H above 0, each held seat prices every building in its chain, and its unbuilt marketplace, by the army the kingdom's gold buys with it built. The baseline gold is the purse plus H days of income. The baseline supply is each held dwelling's waiting units plus its growth for each week start in the next H days. A building charges its cost and its unbuilt needs' cost, and adds its daily gold for the H days left after its needs. A new dwelling adds a lot of its growth for each week start after it stands, and an upgrade swaps its level's lot to its own strength and price. A marketplace adds the stock above what `Rulebook::kept` holds, at the sale price. A lot sells in order of strength per gold, as `Rulebook::recruit` buys. The gain is the army with the building minus the baseline army. Buildings with a gain above 0 come first, ranked by gain per gold charged, and the rest follow in the chain's order. The plan buys troops first only when no building gains. The marketplace keeps its place at the front. With margin off or H at 0, plans are unchanged.
  - Mapping. `Bearing::margin`, `Margin` and `margins` in `core/include/vanguard/sim/chooser.h`. `margins`, `byMargin` and their helpers in `core/src/sim/chooser.cpp`. `VANGUARD_MARGIN` and `arena/run.py` pack key `margin` set it.
  - Built. The core adds ten chooser tests.
- r109. Section 2, the vanguard_sim tool. `roll` prints each evening the buildings the seat raised that day and its purse. The reason: Fable's ledger compares the days the simulator and the game raise their halls, and the gold each holds when a hall comes due.
- r110. Section 3, the campaigner's turn loop, and the position. A position carries whether the seat hired a hero today, the rulebook refuses a hire on such a day, and dawn clears it. The campaigner marks it on every round after one that hired, and the breeder then offers no hire today. The turn report records where each round's events end, and the plugin logs a line as each round begins. The reason: the plugin breeds again each time a hero sees new land, up to 46 times a fortnight, and each later plan hired again on the day round 0 had hired. On 8 fresh games the seat ended day 14 with 1 to 3 more heroes than its rolled plan, 2,500 to 7,500 gold, about one City Hall.
- r111. The `mornings` tool. `--hiresplit` breeds each morning a second time with today's hire refused, and prints whether the bred plan hires today, its worth with a hire today, and the worth of the best plan without one, on the same seeds. The reason: Fable's track 3b asks whether each morning's hire wins by more than breeding noise, wins on every seed, or wins only on a small budget.
- r112. Section 2, the Appraisal (r97). `PotentialWorth` takes a home weight, 1 by default, and counts each seat's garrison at that share of its strength. `MusterWorth::mustered` takes the same weight. The tool reads it as `--home` on `roll` and `mornings`, and the plugin reads it from `VANGUARD_HOME`. The reason: on fx28on most of the day-28 garrison was bought after the general's last town visit in 30 of 34 games, and at face value a troop left home scores the same as one walked to the general, so no plan earns anything for the walk.
- r113. Section 2, the vanguard_sim tool (r107). `--breeder flow` names the neighbourhood with the share and meeting cuts on, so a roll can compare the search with and without them. The plugin keeps the neighbourhood with them off.
- r114. Section 2, the vanguard_sim tool (r107). `mornings --rivals <seeds>` breeds the last morning once per listed breeding seed. It plays each plan out to day 28 and prints the day it builds the Capitol, its day-28 income and hero troops, and its worth per judging seed at the morning's horizon and at 21 and 28 days ahead. Two plans of one morning are then compared on the same lands. With `--raise`, each rival that builds no Capitol is scored again with the raised goals at the head of its queue, alone and with one habit changed at a time.
- r115. Section 2, the neighbourhood breeder. A neighbourhood with the sweep keeps a fifth of its months and time for one last pass over its winner. The pass puts each building a town has not built at the head of that town's queue in a copy of the winner, and keeps the copy that scores higher on the season's seeds. When the open buildings outnumber the months kept, it draws that many at random. `--breeder sweep` names it in the tool. The reason: on split mornings, a plan with the Capitol at the head of the queue scored above the no-Capitol winner on a third of them. A single breed found that plan one time in four.
- r116. Section 2, the start and the day. A start may name the heroes its seat hired since a given day, in a line `hired <n> since <day>`. The position keeps that count and adds each hire to it. A habit hire and the breeder's hire-today opening both wait while the count stands at the plan's heroes plus one per week since that day. A start without the line counts from its own day, as before.
- r117. Section 2, the vanguard_sim tool (r107). `roll` plans under fog unless `--beyond truth`. Each morning it writes the rolled position back as a start that holds only the places the seat has seen, draws lands from it as the plugin does, breeds there with yesterday's plan carried, and plays the plan on the whole map. `--beyond truth` keeps the old roll, which plans on the whole map. The reason: the old roll read every place from day 1, so its heroes, army and Capitol day were the marks of a seat that sees through the fog. On all 36 starts of g1h10 the fogged day-1 view holds the same places as the game's day-1 belief.
- r118. Section 2, the vanguard_sim tool (r117). A fogged `roll` plays each day through the plugin's own turn runner. A stage answers the runner's commands on the whole map: it walks a hero to the stop at a tile, fights the guards on the way, and buys, builds and hires as the rulebook does. The runner plans on the seat's view, plays the plan's orders, and looks again when a hero's sight opens new ground, up to its round cap. It strikes with its general between rounds as in a match. `--takes` prints each day's rounds and fallen guards. The reason: the r117 roll played the believed plan on the whole map, where a hero's greedy legs chose among stops the seat had not seen. Its plans held 45 fights on days 1 to 3 and the roll took 11. The game took 107, most of them in later rounds. A move toward a tile with no known stop ends at the nearest known stop. A refit upgrades every kind the town can pay for once a day, where the game upgrades one kind per order.
- r119. Section 2, the market. A plan with no horizon sells every resource its own build queue does not need, and keeps the queue's cost and the troops waiting in its towns. It used to keep the cost of every unbuilt building in the town, so a bred seat with a marketplace sold almost nothing. A plan with a horizon still keeps only what its queue raises within it.
- r120. Section 2, the day. A seat whose drill says buy-all buys every troop its towns hold and can pay for at the start of each day, after the day's hires and before any building. The turn sets the habit on the plan it carries, so every bred plan judges its days with the buy. `roll` and `mornings` take `--buy-all`, the plugin reads `VANGUARD_BUY_ALL=1`, and `run.py` and `ladder.py` take `--buy-all`. It is an arm for measuring whether the judge underrates troops in hand, and it is off by default.
- r121. Section 2, Start. The survey names a war machine factory and a refugee camp `seller`, not `dwelling`. The game never flags either, so a visit in the simulator no longer marks them ours, and neither the chooser nor the campaign aims at them as a capture. A seller pays its weekly gift once a week like any weekly place. Before this, a seat in s201-a sent a hero to a factory on days 1 to 4 to own it.
- r122. Section 2, the turn outlook. A bred turn plays its plan five days on and records what it promises: each place it fights, owns or takes with the day and the hero, each building with the day and the town, and the troop gold it spends each day. It also records each hero's target list in the plan. The plugin writes them as `plans legs`, `plans fights`, `plans owns`, `plans takes`, `plans builds` and `plans levies` lines in `client.out`, one line per kind per turn, so follow-through is read on the game's own plans. The play-out names the hero by the leg that reached the place, or by the hero that ends its day there. A hero the plan hires carries -10 minus its captain index until a morning view holds it, and a place neither names carries -1. `mornings --promises` prints the same promises.
