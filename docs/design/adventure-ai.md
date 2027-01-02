# An adventure AI that needs no boost

Disclosure. Before this note I read VCMI's `docs/developers/AI.md` and the AI interface
headers. I also read a week of the stock AI's turn log. The design decisions they carry are
listed in section 1b as claims. Each part and concept below passed the test "would I have
named this without having seen that AI".

Disclosure for Foresight, added 2026-11-29. That part was designed after the whole of our
own AI was built and after the stock AI's level-up answer was read. The decision our own
code carried is claim 7. Foresight's concepts are named for what a player weighs at a
level-up, not after any file.

## 1. Problem

A player who wants a harder computer opponent on the adventure map has one choice today.
They turn on a mod that hands the computer resources, experience and cheats. On a generated
180 map the stock opponents sat at home for eight weeks. Each held 2 of 26 towns and no gold
mine, with the guards on their own exits still alive.

Done, as that player sees it: an opponent that plays with the same rules, the same starting
resources and the same view of the map as they do, and still spreads over the map and comes
for them. Measured: over a series of AI-only games with seats swapped, our AI with no
advantage wins more games than the stock AI running Boost AI. The first observable step is
smaller. By the end of week 4 our AI has opened an exit of its home on every arena map: it has won a
fight against a guard and seen more of the map than the stock AI did from the same seat
(revised, R1). At weeks 4 and 8 it holds more towns and mines than the stock AI did from
that seat.

The same player also meets an opponent that wastes what the rules give it (added, R19). Its
heroes take the first skill offered. A spell that needs a skill and a building is never
prepared for. A set of artifacts is never completed. Done, for this part of the problem:
each such choice is made by comparing where the kingdom stands some days later with it and
without it. No choice has a rule of its own that says when to take it.

Out of scope:

- Battle play. Our AI hands battles to an existing battle AI.
- The underground, until the land game is won.
- Team play with allies.
- Delivery through the mod list, and the proposal to VCMI upstream.
- Campaigns and scripted maps.

## 1b. Claims

From VCMI's `docs/developers/AI.md` and the stock AI's log.

1. The AI is one root object the game calls back, and it runs its turn on a thread of its own.
2. A turn is a loop of passes: refresh the state, gather and rank goals, run the best one.
3. Map objects are grouped by the monster that blocks the way to them, and a blocker is
   worth the objects seen behind it.
4. Goals are ranked with fuzzy logic.
5. Heroes split into one main army carrier and scouts.
6. An adventure AI hands battles to a separate battle AI.

From our own revision log, R4 to R18.

7. Each new ability enters as a rule that says when to use it.

## 2. Parts and concepts

### Level 1: parts

| Part | Owns | Never knows | Hands to |
|---|---|---|---|
| Sight | What this player knows of the map now | What the kingdom wants | Judgement, Intent |
| Judgement | What a fight, a building or a day is worth | Which hero goes where | Intent |
| Intent | What the kingdom tries to do in the coming days | How a command reaches the game | Hands |
| Hands | Carrying one piece of intent out in the game | Why it was chosen | Sight (what changed) |
| Foresight | What the coming days bring if the kingdom plays on from here (added, R19) | The real game's commands | Hands (the worth of each offer) |
| Arena | Fair games between AIs and their score | How any AI decides | The person reading the score |

Flow. When the game gives the player its turn, Sight is brought up to date. Intent asks
Judgement what each possible aim is worth and picks aims for the heroes and the gold. Hands
carries out one step. The map has changed, so Sight is updated and Intent looks again. The
turn ends when no aim left is worth a step. Outside its turn the game still asks the player
questions: a level-up, a dialog, a retreat. Hands answers each one from the current intent.
When a question offers lasting changes to a hero, Hands asks Foresight first. Foresight
copies what Sight knows, plays the kingdom forward some days once per offer, and hands back
what each offer leaves the kingdom worth. It plays with Intent's own way of deciding and
Judgement's own prices, so an offer is worth what the kingdom would do with it (added, R19).
The Arena acts at other moments altogether. Before a game it seats the AIs. At each week's
end it reads the score. After a series it gives the verdict.

In plain words: one part looks, one part weighs, one part decides, one part acts, and a
referee keeps score. Two different code bases could fit that.

### Level 2: concepts

**Sight**

| Concept | Owns | Never knows |
|---|---|---|
| Territory | One stretch of land a hero can cross without a fight | What lies in another territory |
| Gate | One thing that stands between two territories: a guard, a garrison, a locked border | Whether we can beat it |
| Frontier | The edge where seen land meets unseen land | What the unseen land holds |
| Prize | One thing worth a visit, with its kind, its owner and its place | What it is worth to us |
| Journey | The days one hero needs to reach one place | Why the hero would go |
| Threat | One enemy army with the places of ours it can reach, and when | How we answer it |

**Judgement**

| Concept | Owns | Never knows |
|---|---|---|
| Forecast | The outcome of one army meeting another: who wins, at what loss | Why the fight is wanted |
| Muster | The army the kingdom can put on one hero by a given day | Where that hero goes |
| Bestiary | What one kind of creature is worth in a hostile army, with what each lost attack taught (added, R22) | Which fight is wanted |
| Regroup | Which stacks change hands when two armies meet, so the receiver ends with the strongest its slots hold (added, R31). The month simulator calls it too, on strengths (R32) | Why the armies meet |
| Outfit | Which pieces a hero puts on from its backpack and from a hero that meets it, best worth first, into a free slot or over a weaker piece (added, R53) | Why the heroes meet |
| Yield | What a prize, a building or an opened gate pays, in gold a day | Who collects it |
| Purse | The gold and resources free to spend, after what is promised | What they buy |

**Intent**

| Concept | Owns | Never knows |
|---|---|---|
| Aim | One thing to achieve, with its price in hero-days and losses | The other aims |
| Ranking | The order of aims by what they pay over the days left to count | How an aim is carried out |
| Posting | Which hero carries which aim | The orders it becomes |
| Outlay | What the purse buys at each moment it can buy (revised, R6) | The map |

**Hands**

| Concept | Owns | Never knows |
|---|---|---|
| Errand | The chain of orders one hero follows for one aim | The aim's worth |
| Order | One command to the game with the result it expects | The errand it serves |
| Answer | The reply to one question the game asks | Other questions |
| Turn | The loop from "your turn" to "end turn", on a thread of its own, with its time budget (revised, R2) | What is decided inside |
| Passage | Which of our heroes step aside, and to which tile, so that a hero the game gives no path can walk (added, R33), and the tile the walker waits on when one of them stays (added, R38) | Why the hero walks |

**Foresight** (added, R19)

| Concept | Owns | Never knows |
|---|---|---|
| Traits | What one hero can do, in the units a day is played in: tiles walked a day, the factor on its army's strength | Which skill, artifact or spell gave it |
| Boon | One lasting change on offer, stated as its effect on a hero's traits and on the daily gold | Whether it is worth taking |
| Sketch | A copy of what the player knows that can be played forward: heroes walk, fights follow the forecast, prizes are taken, days pass | The real game, and what the unseen land holds |
| Projection | What the kingdom is worth after some days played on a sketch | Which offer is being weighed |
| Choice | Which of the offers leaves the kingdom worth most | How a day is played |

**Arena**

| Concept | Owns | Never knows |
|---|---|---|
| Match | One game: a map, who sits where, a day limit | The other matches |
| Scoreboard | Each seat's towns, mines, share of the map seen, fights won against guards and army at each week's end (revised, R1) | Which AI sat there |
| Series | The matches that give every AI every seat | How a match runs |
| Verdict | Which AI won the series, and by how much | The moves played |

A Territory, a Gate and a Prize are shared value types. Sight builds them. Every other part
reads them. Traits is a shared value type too. Sight fills it for each hero, and Foresight
changes it by a boon. Books is a shared reference: what a purchase, a sale and a guard's
post do to a purse and a stock. Every game that keeps its own accounts consults it (added,
R19).

## 3. Invariants

| Rule | Owner |
|---|---|
| The AI reads the game only through the view the game gives its seat (revised, R3). | Sight |
| No command is sent from inside a call the game makes to the AI (added, R2). | Turn |
| Every question the game asks gets an answer. | Answer |
| A turn ends inside its time budget, whatever happened in it. | Turn |
| No hero starts a fight the forecast says it loses. | Ranking |
| The same gold is never promised twice. | Purse |
| A kingdom under its hero cap hires before it buys anything else (added, R7, revised, R11). | Outlay |
| Gold that no hire, no building and no awaited income building claims buys the troops on offer the same day (added, R6, revised, R22). | Outlay |
| An upgraded creature is never read as weaker than the creature it upgrades from (added, R22). | Bestiary |
| A hostile army that beat our attack is read from then on as worth at least what we brought (added, R22). | Bestiary |
| A troop move never leaves the receiver a stack weaker than one the giver still holds, unless the two are the same kind (added, R31). | Regroup |
| A hero never gives away its last creature (added, R31). | Regroup |
| A hero asked to make way is sent to a tile off the walker's route that no other asked hero was sent to (added, R33). | Passage |
| A walker whose way a hero of ours bars waits on the last tile of its route before that hero (added, R38). | Passage |
| A general strikes only a guard it outnumbers about two to one, by default, and the bar is a parameter (added, R64, R77). | Herald |
| The same game state and seed give the same decisions. | Ranking |
| A sketch never sends a command to the real game (added, R19). | Sketch |
| A projection plays by the live kingdom's way of deciding and its prices, so no offer has a rule of its own (added, R19). | Projection |
| An effect the traits cannot state changes no projection. It is worth nothing, never a guess (added, R19). | Boon |
| Offers of equal worth keep the first one offered, unless one is at least the other in every trait. Then the larger one wins (added, R19, revised, R21). | Choice |
| A boon that takes nothing away is never worth less than no boon (added, R21). | Choice |
| The strength the live kingdom reads for a hero counts every trait a projection counts (added, R19). | Traits |
| A lasting change to a hero is credited for the projected days only, whatever its kind. What the hero takes with it, a mine or a town, pays to the horizon (added, R19). | Projection |
| Each AI sits in each seat the same number of times in a series. | Series |
| A match gives no AI resources, sight or bonuses the others lack, unless the match names it as the handicap under test. | Match |

## 4. Forces and patterns

Forces:

- F1. The game behind the AI changes with every VCMI version, and a full game takes minutes.
  The decisions must be tested in seconds without a game.
- F2. The map changes after every step. Fog lifts, a guard dies, an enemy moves.
- F3. The kinds of aim grow: collect, open a gate, take a town, explore, defend, gather.
- F4. The way to forecast a fight will improve, from a strength ratio to a played-out battle.
- F5. An army's power grows faster than its size, so armies concentrate.
- F6. Aims of different kinds compete for the same hero-days and the same gold.
- F7. The AI under test changes from match to match.
- F8. A turn must stay short. The stock AI takes 1 to 18 seconds.
- F9. Some choices pay only days later and only together with other things. A skill pays
  through the roads and fights ahead of that hero. A spell pays once its skill, its
  building and its mana are there. A set pays once its last part is held (added, R19).
- F10. The things on offer grow with every mod. The mechanisms they act through stay few:
  how far a hero walks, how hard its army hits, what a day pays (added, R19).

Between parts:

- Ports and adapters, from F1. Sight and Hands are the two places that touch the game. The
  rest depends on a narrow `Game` role that states only what they ask. One variant speaks to
  VCMI. One is a scripted map for tests.
- Look, decide, act one step, look again, from F2. Intent never plans past the next step of
  each hero, because the step may change what is known.
- A third variant of the `Game` role, from F9. The Sketch is a game the kingdom can play
  with no real game behind it. Foresight runs the unchanged kingdom on it, as the tests run
  it on the scripted map. Intent never learns that a day was only projected.

Inside parts:

- Boon is a plain value stated per mechanism, from F10. A skill, an artifact or a mod's own
  skill each become the same few numbers. Adding a mechanism adds one field to Traits or
  Boon and one line where the Sketch plays it.
- Projection and Choice are plain functions. The worth is Yield's unit: the gold in the
  purse, the daily income over the days left in the horizon, the hero's strength at the
  price Ranking uses for losses, and each tile revealed at Yield's price for unseen land.

- Aim is a role with one variant per kind of aim, from F3. Ranking sees only the role.
  The assembly of the AI lists the variants.
- Forecast is a role, from F4. The first variant compares strengths. A later one plays the
  battle out.
- Yield uses one unit for everything, gold a day over a counted horizon, from F6. A plain
  function. Fuzzy sets answer no force here.
- Journey and Territory are computed once per look and kept until the next look, from F8.
- The Arena names a contestant by its library name and settings, from F7. A plain value.
- Everything else is a plain value type or a plain function.

Rules the plain functions follow (added, R4 to R9):

- Ranking orders aims by gold a day: worth less losses, over the days the aim takes. Days
  are fractions of a day, with a floor of one tile of walking, so two prizes in reach on
  the same day still rank by distance (R4).
- Yield prices a prize we own at nothing. It prices unseen land at a floor per tile. An
  aim to explore pays one tile of walking for each tile it reveals. The loot lying beside
  a guard counts toward beating that guard (R5).
- Outlay spends each day's gold on heroes and buildings first. A hero that arrives in a
  town buys the troops and the upgrades it can carry (R6, R22). Before Outlay pays for a
  dwelling it sets aside the price of the troops on offer in every town (R12). What is
  left after the hire price and the builds buys the troops on offer into the town the
  same day, where the next gathering hero takes them (R22).
- An aim to gather is worth the strength gained, plus what lies behind every gate the hero
  loses to alone and beats with the muster. One hero gathers at each town: the strongest
  hero within two days of it, or the kingdom's strongest when none is that near, from F5
  (R6, R13).
- Outlay hires heroes up to two plus two per town. A kingdom under that cap hires before
  it builds (R7, R11).
- Outlay picks the income building that pays back inside the horizon, or the building that
  stands between the town and one. When the purse cannot pay for it yet, Purse holds the
  gold for it, and troops are bought from the rest. A building that stands between the
  town and a dwelling counts as the dwelling it leads to (R8).
- Forecast's first variant asks for one and a half times the enemy's strength. It reads
  the loss from Lanchester's square law: the share lost is one less the root of one less
  the squared ratio of strengths (R9).
- Sight reads an enemy stack's strength from the Bestiary: its count times the value the
  game gives the AI for that creature, the same value our own armies are read at,
  floored by the creature it upgrades from and raised by each attack lost to it (R10,
  revised, R22).

Claims:

1. Kept as a domain fact. The game owns when it calls. The thread is an open lookup.
2. Re-derived from F2, with one change: a pass ends after one step per hero.
3. Rejected. A gate's worth is what lies behind it, seen or not. Yield prices the unseen
   land behind a gate from the land already seen. A gate that hides everything behind it is
   the usual case on a map where every home is closed, and it is worth the most.
4. Rejected. No force asks for it. F6 asks for one unit.
5. Re-derived from F5 as a result of Ranking and Muster. It is no fixed role on a hero.
6. Kept. Battles are out of scope.
7. Kept for what pays at once: collecting, hiring, selling. Rejected for what F9 names. A
   rule for each skill, spell and set would have to restate the kingdom's whole way of
   deciding inside itself, and a mod's skill would have none. Foresight weighs those by
   projection.

SOLID check for Foresight. Each Owns reads without "and". A new mechanism adds one field and
one line in the Sketch. The Sketch is a kind of `Game` only, never a kind of the scripted
map. Choice asks Projection for a worth and names no mechanism.

SOLID check. Each Owns reads without "and". A new kind of aim adds one variant and one line
in the assembly. Each aim variant is a kind of Aim only. The `Game` role lists only what
Sight and Hands call. Ranking never names an aim variant.

Open lookups:

- L1. From where does VCMI load an AI library, and can two computer players in one game run
  different adventure AIs? The Arena's Match waits on it.
- L2. Does VCMI already record each player's towns, mines and army per day? The Scoreboard
  waits on it.
- L3. Can a game run with no window and stop at a day limit? The Match waits on it.
- L4. Which thread calls the AI, and may the AI command the game from inside a callback?
  The Turn waits on it.
- L5. Does VCMI's pathfinder give days-to-reach for a hero and name the guard on the way?
  Journey, Territory and Gate wait on it.

## 5. Mapping onto the existing system

The existing system is VCMI 1.7.5 with its AI interface, and an empty `vcmi-ai` repository.

Revision log:

- R1. Section 1 done-statement and section 2 Scoreboard. VCMI records per player per day
  the towns, mines, army strength, share of the map explored and fights won against
  neutrals. It records no "exit opened". An opened exit is now read as one fight won against
  a guard plus a larger explored share.
- R2. Section 2 Turn and section 3. The game calls the AI on the thread that applies game
  changes. A command that waits for its result from inside such a call waits on itself. The
  turn therefore runs on its own thread, and every answer is sent from that thread.
- R3. Section 3. The game gives an AI seat the exact size of a neutral army. A human sees a
  word such as "pack". The rule of fairness is now the seat's own view of the game, the same
  one the stock AI has (A3).

- R4. Section 4 rules. Whole days ranked every prize in a day's reach the same, and the
  hero zigzagged. Days are now fractions with a one-tile floor.
- R5. Section 4 rules. The hero walked back to mines it already held and spent days
  lifting single tiles of fog. Owned prizes are worth nothing, and exploring pays per tile.
  A guard whose only reward was the pile beside it was never fought, so that pile counts.
- R6. Section 2 Outlay, section 3 and section 4 rules. In a 14-day match the kingdom spent
  all its gold on troops that stayed in town. Its hero's army never grew. Troops are now
  bought on pickup, and a gather is worth the gates it opens.
- R7. Section 3 and section 4 rules. The only hero died on day 12 and the seat sat idle to
  the end. Outlay now hires, and hires first when no hero is left.
- R8. Section 4 rules. Income stayed at the starting level because the game lists a
  building only once its requirements stand. Outlay now sees the requirement chain and
  saves for the income building.
- R9. Section 4 rules. Fights won at a strength ratio of 0.70 cost about a fifth of the
  army, and battle outcomes vary between runs. The margin went from 1.3 to 1.5.
- R10. Section 4 rules. A hero with 2,815 strength lost to a guard listed at 323. The guard
  was a creature from an installed mod whose AI value is a typo, 17 where its battle value
  is 135. Of 57 mod creatures it is the only one out of line. Sight now takes the larger
  of the two values for every stack it does not own.
- R11. Section 3 and section 4 rules. Against the stock AI the kingdom held two heroes for
  ten days because buildings took the gold first. The stock AI fields four to six. The cap
  is now two plus two per town, and hiring comes before building while under it.
- R12. Section 4 rules. At every pickup the kingdom had 4 to 32 gold left, because
  dwellings had taken it. Over six matches against five stock seats its median army at day
  28 was 27,483 against 65,680. With the troop gold set aside before a dwelling is paid
  for, the median rose to 39,488 against 67,371. One match swings by a factor of two, so a
  rule is judged on a series with each AI in each seat. Setting the troop gold aside
  ahead of the income building too was tried and dropped: the median fell to 30,471.
- R13. Section 4 rules. In one seat 30,000 gold sat unspent for the last two weeks. The
  strongest hero was four days from home, so a trip back never ranked first and no other
  hero was allowed to gather. The strongest hero within two days of a town now gathers
  there. The median army at day 28 rose from 39,488 to 51,335 against 68,564, and the
  weakest seat from 26,246 to 34,235.
- R14. Section 2 Verdict. Six-game medians moved by about 15% with no change in behaviour,
  because the stock seats' armies differ from match to match. A rule is now judged by our
  army as a share of the stock seats' median in the same match, averaged over the six
  seats. One seat's share still moves by 0.2 to 0.3, so a mean difference near 0.1 is noise.
  The baseline for R13 reads 0.63 at day 14, 0.75 at day 24 and 0.75 at day 28.
- R15. Section 4 rules. Heroes now act before the town builds, so a hero at home buys troops
  with the week's gold. The shares read 0.60, 0.75 and 0.71. The order changed nothing and
  stays as structure.
- R16. Section 2 Prize and Outlay. The stock AI held four creature dwellings on the map by
  day 28 and we held none. A dwelling is now a place to capture and to buy from, paid from
  the gold left after the town's troops. The shares rose to 0.81, 0.86 and 0.82.
- R17. Section 4 rules. The kingdom had one or two heroes for the first week, because a hire
  waited for the next day's turn. Hires now happen as soon as the gold allows, up to three
  passes a turn, and three heroes walk on day 1. The shares read 1.08, 0.84 and 0.69.
- R18. Section 2 Outlay and Purse. Troops stayed unbought for lack of gold while rare
  resources piled up. Outlay now sells each resource beyond what the unbuilt buildings and
  the creatures on sale cost. The shares read 0.99, 1.03 and 0.76, and troop gold at day 28
  rose from 0.90 of the stock seats' to 1.03. The sales are mostly gems and crystal. The
  kingdom still holds 150 wood and 150 ore at day 28 where the stock seats hold 45, because
  the unbuilt buildings ask for them. Our army stops growing between day 24 and day 28: it
  gains 800 strength on 7,000 gold of troops, where the stock seats gain 19,000 on 8,700.
  The fights of those days are the likely cost. This is a reading, not a confirmed cause.
- R19. Section 1, claim 7, section 2 Foresight, section 3, section 4 F9 and F10, section 5
  "what the design lacks", 5b, slices S7 to S10 and A8 to A12. R4 to R18 each added a rule
  that says when to do one thing. A hero still took the first skill offered at every level,
  and no rule could say when a skill, a spell that needs a skill and a building, or a set
  of artifacts pays. Their worth depends on everything else the kingdom will do. The design
  gains one part, Foresight, that plays the kingdom forward on a copy and compares the
  results. The earlier line "None is a missing concept" was wrong for these choices.
- R20. Section 5b. The rules of R15 to R18 were played on a second generated map against
  the rules before them, six matches each. The army share went from 0.57, 0.84 and 0.61
  at days 14, 24 and 28 to 0.79, 0.71 and 0.59. The first two weeks gain a fifth of a
  stock army on both maps. Day 28 does not move on either map. The day 24 fall is one
  seat in six that ends at 0.17, so it is inside the noise of a series. The rules stay.
  The late stall is the open gap, and it is the same on both maps.
- R21. Section 3 Choice, slice S7 and A10. S7 played in the plugin. In its first series a
  skill with no stated effect beat logistics once, by a tenth of the projected worth. The
  cause is the kingdom's greedy order of errands. A hero five percent faster reaches a
  different first prize, and its seven days end somewhere else. The core's tests
  reproduce it on a scripted map with every tile seen. Choice gains two rules from one
  fact: a hero that gains can still do what it would have done. A boon that takes
  nothing away is never worth less than no boon, and on equal worth the offer at least
  as large in every trait wins. In the series played after it, an offer with a stated
  effect won all eleven meetings with an offer that had none. The army share read 1.06,
  1.12 and 0.93 at days 14, 24 and 28 against 0.99, 1.03 and 0.76, so the fifth row of
  5b holds. The day 28 share rose in both series by a little more than the spread of a
  series, which is not enough to call a gain. A pick takes 74 ms at the median and 784 ms
  at worst. Still open: between two small boons, such as offence against logistics, the
  swing of the projection decides. One match of the first series stopped on day 9 with
  an arithmetic fault inside a stock seat's turn. A replay of that seat under the
  debugger and the six matches after it ran clean. It is unexplained, one match in 78.
- R22. Section 2 Bestiary, section 3, Sight's reading in section 4, and 5b. The late
  stall. Three causes were found and each fix met its own check. First, gold sat idle:
  about 15,000 a seat at day 28. Outlay now buys upgrades, and it buys the troops on
  offer every day with the gold no hire, no building and no awaited income building
  claims. Those claims come first, so the purchase cannot starve the hires as it did in
  R6. Idle gold at day 28 fell to between 1,400 and 2,850 on the first map. On the
  second about 10,000 stays unspent, a little under a stock seat's. Second, hostile creatures
  from mods were misread. Over three series all 25 lost attacks were against mod
  creatures, and none of 160 fights against creatures of the base game was lost. Seven
  creatures of one mod carry a value below the creature they upgrade from, one of them
  292 where its base has 1,068. Bestiary floors an upgrade at its base and raises a
  kind that beat our attack to what we brought. The floor raises eight creatures. The
  lesson fired six times in play. Third, Sight had read every hostile stack at the
  larger of the game's two values since R10, while our own armies are read at the
  value the AI is given. That reads thirteen creatures of the base game 8% to 43% too
  strong, among them pikemen, skeletons, dwarves, zombies and ogres, which guard much
  of the early map. R10 took the larger value for one mod creature with a broken value.
  The floor now covers that creature, so both sides are read on one scale. With one
  scale the kingdom took 112 attacks where it took 88, and lost none of 98 against
  creatures of the base game over two maps.
  Army share at days 14, 24 and 28, first map: 1.06, 1.12, 0.93 before (R21). 1.07,
  0.94, 0.74 with upgrades. 1.11, 1.03, 0.80 with the daily purchase. 0.84, 0.78, 0.71
  with the Bestiary on the larger value. 0.99, 1.29, 0.98 on one scale. Second map:
  0.79, 0.71, 0.59 before, 0.68, 0.94, 0.58 on the larger value, 1.13, 0.87, 0.88 on
  one scale. The mean of a series moves by about 0.2 with nothing changed, and the
  stock median itself by about a tenth, so the fifth row of 5b now allows 0.2. The gain
  from one scale is 0.27 and 0.30 at day 28 on the two maps. It is the first reading
  near 0.9 on the second map.
  What the stall still is: at day 28 the kingdom has spent as much gold on troops as a
  stock seat and holds less army for it, 1.11 to 1.22 of army per gold against 1.24 to
  1.28. Its best hero is level 3 where a stock seat's is level 5 or 6, after as many
  fights. It spreads its fights over four to seven heroes. At a chest it takes the gold,
  never the experience. On the second map it holds 2 dwellings against 8, and it lost
  eight defences to enemy heroes in two seats. Still lost on first contact: five
  attacks in 191 against mod creatures with abilities their value does not show, at
  strength ratios of 1.6 to 2.1. Next slices from these: Forecast plays the fight from
  unit traits, Ranking prices the troops a won fight costs and Muster gathers the army
  on one hero, and Threat (S6) answers a raid.
- R23. Section 2 Foresight, and slices S8 to S10. The seven-day projection settles a
  strategy it cannot search: its private copy of the game neither builds nor hires, and
  it plays one greedy kingdom. A month simulator joins the core to play whole months of
  orders fast enough to breed them. Its design has its own note,
  `docs/design/simulator.md`, with its own revision log. Its code lives under
  `core/include/vanguard/sim/` in the namespace `vanguard::sim`. The first piece is the
  Start, the saved beginning of a real game, with a text form the game writes and the
  simulator reads. Foresight stays the planner in the game until a bred month wins in
  the arena.
- R24. Section 2, Planner. The plugin asks one role for a turn, the Planner. The Kingdom,
  the planner so far, is one variant. The Campaigner, which follows a bred month, is
  the other (simulator note, r6). `VANGUARD_PLANNER=bred` picks the Campaigner. The
  Kingdom stays the default: the Campaigner ends at 0.73 of a stock army on map 1 and
  0.58 on map 2, where the Kingdom ends at 0.98 and 0.88. A plan bred on the land the
  seat has seen puts no worth on the land it has not, so it builds and does not fight.
- R25. Section 2, Planner. The Campaigner asks a new role, Beyond, for the land past the
  fog (simulator note, r7). `VANGUARD_BEYOND` picks the variant: `bare` imagines nothing
  and stays the default, `likeness` draws land like the land the seat has seen, and
  `truth` reads the game's real land. Truth judges a plan on land its seat has not seen,
  so a seat that runs it is a measure and never an opponent. `VANGUARD_JUDGED_DAY` ends
  the bred horizon on the day the arena judges. Replayed in the tool on one map, the
  true land doubles the bred army on day 1 and adds nothing from day 12 on. Likeness
  gives no gain on any day and slows the search three to ten times.
- R26. Section 2, Planner. No part changes. The arena series R25 waited for (simulator
  note, r8). With the horizon on the judged day the Campaigner ends at 0.85 of a stock
  army on map 1 and 0.80 on map 2, from 0.73 and 0.58. The Kingdom ends at 0.98 and 0.88
  and stays the default. A seat that reads the real land ends at 0.82 on map 1, so the
  fog is not what holds the Campaigner back. No further variant of Beyond is built. The
  Campaigner spends 20k gold on troops in a month where a stock seat spends 48k, and
  beats 3 guards where a stock seat beats 14.
- R27. Section 2, Start. The Start now says which places the game holds as used, by the
  player or by each hero. The plugin's survey reads that from the game for every
  rewardable place (simulator note, r9). The Campaigner had counted a used windmill or
  learning stone as fresh each morning. With the fix one match on map 1 ends at 69.5k
  army against 47.7k before, second of six seats. The Campaigner still beats 4 guards
  where a stock seat beats 14 to 16.
- R28. Section 2, Game port. The port gains one command: a hero leaves its troops in the
  town it stands in and keeps one creature. The troops go to the hero inside the walls
  when there is one, and to the town otherwise. The Herald gives it for every hero that
  is not the plan's general (simulator note, r12). Two adapter rules change with it. A
  hire in a town with a visiting hero moves that hero inside the walls first, where the
  plugin refused the hire before. A hero inside the walls trades places with the
  visiting hero before it moves, where it waited before.
- R29. Section 2, Game port. No command is added. Two adapter rules change (simulator
  note, r13). A hero next to a town gate that one of ours holds counts as at the town.
  Its troops pass through the holder: the two meet, and the plugin moves the troops
  during the meeting. The general takes a garrison the same way, after the holder takes
  it. The meeting needs movement points for the step. With the rule one match on map 1
  refuses no handover, where 70 were refused before. The plugin also feeds each hero's
  gain a level from its class odds, where it fed 2% for every hero.
- R30. Section 2, Planner. The horizon of the bred planner holds on the judged day
  itself, where it moved 14 days past it on that day (simulator note, r14). The plugin
  logs why the game refuses a walk. The general changes between mornings because
  several heroes forecast within 10% of each other as general. No rule is added to
  hold it.
- R31. Section 2 Regroup, section 3, and the mapping. An army holds seven kinds, and
  the plugin's troop moves only merged same kinds and filled free slots, so a full
  general took nothing from a garrison with stronger stacks (simulator note, r15).
  Regroup names the stacks that change hands so that the receiver ends with the
  strongest. The plugin runs it for a garrison taken, a garrison left and a meeting
  at a gate. A purchase that finds the garrison full dismisses the weakest stack
  when the purchase is worth more. With the rule the heroes of one match on map 1
  end day 28 with 67.4k where 45.3k ended there before, and the town refuses 3
  purchases where it refused 10. The forecast still counts troops the general
  cannot carry.
- R32. Section 2, Regroup. The month simulator holds an army as seven kinds and
  moves troops by Regroup, so the forecast and the game rank stacks by one rule
  (simulator note, r16). A stack's count is a 64-bit number, because the simulator
  passes a strength there. The plugin's Survey names the kind of every stack it
  feeds. In one match on map 1 the town dismisses no stack, where it dismissed
  seven, and the heroes end day 28 with the 85.1k the morning's plan expected.
- R33. Section 2 Passage, section 3, and the mapping. The game counts a hero of ours as
  an obstacle. A hero parked in a one-tile passage left every hero behind it with no
  path. A walk whose last step met a friend parked beside it and locked it in. Passage
  takes the route that crosses the fewest of our heroes, and gives each hero on it the
  nearest free tiles off that route. The target is entered only from a tile the game
  allows. The plugin asks when the game gives no path, or when a hero of ours stands
  on the target. It never asks a hero in a town, in a garrison or in a boat, nor one
  that stands on a place other than the target. A tile a monster guards counts as free
  ground only when that monster is the target, and no hero steps aside onto one. The
  game rates a tile that holds two visitable things as free ground
  (`evaluateAccessibility`), so the plugin closes the tile of every hero of ours
  itself. In three matches of the tan seat, one after each step of the rule,
  the game refuses 1, 4 and 4 walks where it refused 28, and the heroes end day 28
  with 49.3k, 71.0k and 53.8k where they ended with 3.1k. The walks still refused
  wait behind a hero that ended its day in the mouth of the town gate with no
  movement left. A captain whose walk is refused still halts for the day.
- R34. Section 5, the Survey. The month simulator's Start names the sides each tile is
  entered from (r17 of the simulator note). The Survey fills them for every visitable
  tile from the game's own rule, `checkForVisitableDir`, one question per neighbour. A
  mine, a dwelling and most places close their three upper sides. The plan now prices a
  place by the way the game allows.
- R35. Section 2, Regroup, and the mapping. A hero with seven kinds walked to a dwelling
  that sells an eighth, and the game sold nothing. The month simulator buys there by
  Regroup and drops the weakest stack, so the plan sent the general back every day. In
  `runs/sides-a` it returned to two dwellings from day 42 to day 56, and the whole match
  logged two dwelling sales. The game lets no stack be dismissed while the dwelling's
  window is open (`server/queries/MapQueries.cpp:162`). The adapter now asks Regroup
  before the last step onto a dwelling, and dismisses the stack Regroup gives up
  (`VcmiGame::makeRoomAt`). It makes room for one new kind a visit. A dwelling that
  sells two new kinds sells the second on the next visit.
- R36. Section 5, the Survey and the Herald. The stock seats sold 16k to 33k of gold in
  resources by day 56 of `runs/sides-a`, and the bred planner sold nothing. The Kingdom
  planner already sold through `Game::sell`. The Survey now writes the gold each resource
  sells for into the Start, from the offer of the seat's own market
  (`VcmiGame::salePrices`). The month simulator sells the spare each morning (r19 of the
  simulator note), and the Herald hands each sell order to the game.
- R37. Section 5, the Survey. The Survey wrote an artifact into the Start as gold, at its
  shop price. A hero that picked one up gained no gold in the game, so the bred plan
  counted on troops it could never buy. The Survey now writes an artifact as might: one
  step of 2.5% per point of attack or defense it gives, and one step for an artifact that
  gives neither. The same holds for the artifacts a creature bank pays. The Kingdom
  planner still prices an artifact at its shop price (`VcmiGame.cpp`, `prizeOf`).
- R38. Section 2 Passage, section 3, and the mapping. In `runs/sides-a` the game lost
  20 orders of 451 to one cause. A hero that had walked earlier the same day stood in
  a one-tile corridor with no movement left, so it reached no refuge, and the walker
  behind it gave up its day where it stood. Passage now names the last tile of the
  walker's route before the hero that stays (`waitBehind`). The plugin stops asking at
  the first hero that stays, walks the walker to that tile and reports the order as on
  the way. The walker is stuck only when it already stands on that tile.
- R39. Section 5, the Survey. In `runs/like-b` the game refused 43 building orders of
  the bred plan: a shipyard in a town with no water beside it, and a Capitol in a
  second town. The Survey now asks the game about each unbuilt building and leaves
  out one the town can never raise. It marks the Capitol as a building one player
  holds once (r21 of the simulator note).
- R40. Section 5, the Survey and the plugin's turn. The bred planner now asks for a
  Survey more than once a turn, each time a hero with movement left has seen new land
  (r23 of the simulator note). The plugin saves one belief file a day, from the first
  Survey of the turn, so a saved morning stays the morning. `VANGUARD_ROUNDS` sets the
  most rounds a turn may take, and the arena passes it as `--rounds`. One round is the
  turn as it was before.
- R41. Section 5, the Survey. The Survey now writes the worth of one creature of every
  kind the game knows into the Start (`heads`), so the simulator keeps one whole
  creature on a hero that leaves its troops in a town (r24 of the simulator note). A
  saved morning written before this entry has no such line and keeps the token.
- R42. Section 5, the Survey. The Survey now writes the speed of every kind (`speeds`)
  and, for each hero and for the tavern hero, the day's land move points at each speed
  (`strides`), so the simulator moves a hero at the pace of its slowest troop (r25 of the
  simulator note). It reads the game's movement table and the hero's land movement
  bonuses, and shifts the table by the speed bonus the hero gives its first troop. A
  saved morning written before this entry has neither and keeps each hero's measured
  points.
- R43. Section 5, the plugin's turn. The bred planner's orders now come from the land
  its plan was scored in, and a hero bound through the fog walks to the last tile the
  seat has seen (r26 of the simulator note). The plugin is unchanged: the order reaches
  it as a walk to a seen tile, and the next round of the turn looks again (R40).
- R44. Section 5, the plugin's turn. The plugin offers a fourth score for the bred
  planner, `VANGUARD_WORTH=muster`: every hero's force and every garrison beside the
  income (r27 of the simulator note). The arena passes it with `--worth muster`. The
  default score is unchanged.
- R45. Section 5, the plugin's turn. Before each step of a walk the plugin asks the game
  who watches the next tile. A watcher that is not the walk's own target ends the walk
  with the result "halted by a guard", and the plugin logs `Vanguard halts`. The bred
  planner then breeds the turn again with the guard known (r28 of the simulator note).
  The fallback planner drops the aim for the day. In `runs/halt-a` the walk halted once
  and no hero died exploring. The same match shows Threat (S6) is the largest gap left:
  one enemy hero beat eight of the seat's heroes for 129,640 of army.
- R46. Section 2, Threat, and slice S6. The survey writes each enemy hero it sees on open
  land as a place of kind `rival`: its guard is the hero's army times its might, and its
  reach is the hero's movement on land. An allied hero, a hero in a town or a garrison
  and a hero on a boat are left out. The simulator makes such a place strike at night
  (r29 of the simulator note), so the bred plan prices a hero left within reach, a
  garrison, a retreat and an attack with one rule. This is the first part of Threat and
  it begins S6. Left for S6: an enemy that moves during the forecast, a town the enemy
  takes, and the walls of a defended town.
- R47. Section 2, Threat. The plugin reads a hero in a town's garrison or at its gate the
  way it reads a rival: its army times its might. Before, the town's guard counted that
  army with no skill. In `runs/halt-a` the seat attacked the town at 123,125 twice and
  lost both armies: 18,700 of force against a guard read as 10,608, then 27,386 against
  12,929. The mornings show that town's own stacks empty, so the army was a hero's. The
  same hero attacked a few days later with a might of 1.26. With that might the first
  attack reads a chance of 0.88 and the plan refuses it. The second still reads 0.96, and
  it lost its whole army for a quarter of the defenders. So a hero behind walls is worth
  more than its might. Two fights show it and no factor is fitted. Of eighteen logged
  attacks on towns across all runs, these two are the only losses. A fort with no hero
  inside showed no extra cost. Both attacks were the first act of the seat's turn, planned
  that morning with the hero seen inside, so a second look on arrival would change
  nothing.
- R48. Section 2, Handover. A hero walks its troops to the main hero in the field. Before,
  troops changed hands in a town or at its gate only, so the troops of a hired hero and
  of a second town stayed where they entered. The simulator gains the rule (r30 of the
  simulator note) and the plan may order it. The plugin's `VcmiGame::carry` takes the
  garrison of the town the hero stands in, walks to the main hero's tile and passes
  every stack but its fastest in the exchange the game opens. Two heroes in one town
  regroup with no walk. The hero keeps one stack, so it can walk on.
- R49. Section 2, Survey. The survey lists each foreign town in sight as a town the seat
  does not hold, after the seat's own towns, with its buildings and the creatures that
  wait in it. Before, the simulator knew such a town as a place that pays gold a day and
  nothing else, so no plan paid its guard. The simulator's rule is r33 of the simulator
  note. The survey leaves the garrison of such a town to the guard of its place. It does
  not ask the game whether a building can be built there, because the game answers only
  for a town the player holds (A25 of the simulator note). An order for a town not yet
  taken fails at the game with no effect, and the next morning's survey lists a taken
  town among the seat's own.
- R50. Section 2, Herald and game port. The plan may order a troop upgrade (`Refit`, r34
  of the simulator note). Each upgrade option the survey lists now names the kind of the
  stack it upgrades (`UpgradeOption::kind`). The Herald answers a `Refit` by upgrading
  every stack of that kind in the town's garrison and on each hero that stands on the
  town's tile, through the port's `upgrade`, and reports each as gold spent. Before, the
  port could upgrade and nothing asked it to. The Herald runs orders in sequence, so an
  upgrade ordered after a walk home reaches the hero once it stands in the town.
- R51. Section 2, strategist. The plugin offers a fifth score for the bred planner,
  `VANGUARD_WORTH=output` (`OutputWorth`, r36 of the simulator note): every hero and
  garrison after the towns build and buy alone for the fourteen days past the horizon.
  The arena passes it with `--worth output`. The default score is unchanged. The breed
  is bound by its count of months, so this score lengthens a bred turn to about twice
  its time and searches no less.
- R52. Section 2, Survey. The survey reads a border gate or a quest gate the seat cannot
  pass as a wall, and writes no place for it. Before, it wrote the gate as open ground and
  a place of no worth. In `runs/ladder3-r41/ppmap_s202_72-a` the seat's 14k main hero
  stood at a closed light blue gate from day 10 to day 50. Each day the plan walked it
  through the gate to a pile behind it, and the game refused the walk 58 times. A replay
  of that seat's first 22 days (`runs/gate-s202-a`) has no walk stopped at the gate. The
  keymaster tent that opens a gate is still a place of no worth.
- R53. Section 2, Outfit. Each morning a hero puts on the best pieces in its backpack, and a
  hero that hands its troops over hands its best worn pieces too. A piece is worth its primary
  skill points, attack and defence counted twice, before its price. The catapult and the
  spellbook never move. `core/outfit` picks the pieces and `plugin/Outfit` reads the slots and
  sends the swaps. The plugin also logs each hero's skills and pieces every morning and in
  every battle. In `runs/outfit-full` pieces moved 23, 9 and 4 times a game, and all games were
  lost. In `runs/wears2-s201` Nullkiller2's level-10 hero wore seven combat pieces and expert
  offence and armorer, while Vanguard's best hero wore five pieces at level 7.
- R54. Section 2, the planner choice. `VANGUARD_PLANNER=nullkiller` makes the plugin hand the
  seat to Nullkiller2's own adventure code, compiled from VCMI's tree into the Vanguard library.
  The Kingdom and the bred planner stay as they were. The reason: about fifteen changes to the
  bred planner each lost 4 of 4 duels, and Nullkiller2's best hero stays twice Vanguard's level
  from the first 20 days. Vanguard now starts from Nullkiller2's strength and replaces a part only
  where a duel ladder shows its own part plays better. In `runs/mirror-nk2` Nullkiller2 against
  itself won the blue seat on s201 and the red seat on s203 both times, so a two-map ladder
  holds two outcomes. `runs/nkbase-smoke` shows the base playing 20 days as Vanguard.
- R55. Section 2, the Nullkiller2 base's switches. The plugin compiles its own constructor for
  Nullkiller2's Settings, which reads the game's profile and then the overrides in
  `VANGUARD_TUNE`. The opponent's library keeps the stock constructor. `VANGUARD_PROFILE` picks
  another profile, `VANGUARD_SURRENDER` lets a hero losing to a hero pay to keep its army, and
  `VANGUARD_BATTLE_AI` names the battle AI the seat fights with. All are off by default. The
  reason: copy games are decided by fights between heroes (the first won fight picks the winner
  22 times in 31), so these switches reach engagement, retreat and the fight itself. No setting
  or surrender arm read above one half (`runs/arm-loss`, `runs/arm-keep`, `runs/arm-surrender`).
- R56. Section 2, Judgement's price of experience. The bred planner can judge a plan by the Output
  worth plus a tail that counts the might a hero's levels add for the troops it leads, `stretch`
  times as much as the army it holds (simulator r50). The default stretch is 5.0. The reason: a
  level adds about 2% to a hero's troops for the rest of the game and the 14-day horizon cannot
  see it, so Vanguard skipped the neutral fights Nullkiller2 takes (3 to 12 fights and level 1 to 5
  at day 28 against 16 to 25 fights and level 4 to 9). `VANGUARD_WORTH=tail` turns it on, and the
  arena's ladder keeps `output` until a gate says otherwise.
- R57. Section 2, Judgement's span. The days the Output and Tail worths let the towns build and buy
  alone are their own setting, `VANGUARD_ALONE`, and default to the 14-day look-ahead (simulator
  r54). The reason: a town a plan takes counts only for the days left in that span, so at 14 days
  the plan does not pay a fight and a walk for it. On saved mornings with a neutral town in the
  start the kept plan takes it on 0 of 9 mornings at 14 days and 9 of 9 at 42.
- R58. Section 2, Herald and game port. The bred planner buys a resource at the market when the next
  building or the waiting troops lack it and no building earns it (simulator r56). The game port
  gains `Commands::buy`, and the survey reads the gold price of each resource from the market. The
  reason: a town stood idle for three days with 3.5k to 4.9k gold on a building that lacked two
  wood (simulator r55), and the market sells wood for gold. A goal that lacks a resource nobody
  earns or sells passes to the next goal (r55).
- R59. Section 2, Threat, and slice S6. The bred planner keeps every hero out of a stronger seen
  enemy's next-day reach outside a town. The rule lives in the month simulator (simulator r57), so
  the forecast and the day's orders agree. A hero stops short, or walks to a held town or to the
  nearest spot the enemy cannot reach. Left for S6: a rival that strikes more than once a night,
  joining the general as an answer, and a town's wall.
- R60. Section 2, Herald. The bred seat's Herald moves a purchase into the hero standing in the town
  at the moment of purchase, as the forecast assumes, and the general's strike waits until the
  purchases are given (simulator r59). A captain also carries a seat's garrison to the general before
  its own targets once the garrison reaches a quarter of the general's army (simulator r58). The
  reason: on 62 of 411 days in `runs/c1-arm28` the plan expected an empty garrison and the game left
  the troops behind.
- R61. Section 2, Judgement's span. The bred seat's tail score credits the gold income it holds past
  the horizon with the stretch it gives hero levels (simulator r60). The plugin passes the 14-day
  look-ahead as the span. The reason: a gold mine or a town paid nothing outside the window, so the
  breeder kept plans that walked past holdings in reach.
- R62. Section 2, Judgement. The bred seat's breeder aims heroes at lookouts in the fog, and a hero
  walks to the last seen tile before it and looks again (simulator r62). The plugin reads
  `VANGUARD_REVEAL`, the price of an unseen tile, and the reveal price default is 0: the replay did
  not show a price of 25 beating 0 by 10% on the first evening. The reason: no plan named land the seat had not seen, so heroes stopped uncovering
  land after the first days.
- R63. Section 2, Judgement. The bred seat's default hero walks past the last seen tile to a lookout
  it has not seen (simulator r63), and the reveal price default becomes 25. The replay put the land
  evening median at 73.5 at a price of 25, against 56.5 at 0. The reason: the default explorer
  skipped every place that was not seen, so a hero with no aim stopped at the edge of sight.
- R64. Section 3 and section 2, Judgement. A general strikes only a guard it outnumbers about two to
  one, and bred caution never falls below 0.9 (simulator r64). The reason: 27% of the bred seat's
  guard fights started below 1.5:1 and cost 38.5% of the army brought, so its heroes earned half
  of Nullkiller2's experience.
- R65. Section 2, Start and Rulebook, and A10. The simulator knows mana, the spellbook and the mage
  guild level (simulator r65). A10 changes: mana and the guild refill are now played, so a plan can
  rest a hero in a guild town. The reason: the bred seat cast no spell and built no guild, because
  no plan could see either.
- R66. Section 2, Herald, Judgement and Breeder. The general buys a spellbook in a guild town and
  learns the guild's spells (simulator r66). The reason: R65 let a plan see the guild, and the book
  is how a guild turns into a stronger fight. Habits gain `book`.
- R67. Section 2, Herald, Judgement and Breeder. The general buys war machines at a blacksmith town
  (simulator r67). The reason: no plan could see the blacksmith, so no general took a ballista into
  a fight. Habits gain `forge`.
- R68. Section 2, Herald and Judgement. The general buys artifacts at merchants (simulator r68). The
  reason: gold that no town could spend sat in the purse while a black market sold might. The
  Herald gains the `Shop` order and `Commands` the `buyArtifact` call.
- R69. Section 2, Herald and Judgement. The general casts Town Portal (simulator r69). The reason: a
  general that walked four days to a town it could reach in an instant lost those days. The Herald
  gains the `Cast` order and `Commands` the `cast` call.
- R70. Section 2, Herald and Judgement. The general casts Dimension Door and Fly (simulator r70). The
  reason: a guard or a long detour stopped a general that held a spell to skip it.
- R71. Section 2, Herald and Judgement. The general casts Water Walk and Summon Boat (simulator r71). The reason: a general
  that held either spell turned back at a shore. Water leaves the out-of-scope list.
- R72. Section 2, Survey. View Air, View Earth and Visions add nothing to the survey (simulator r72). The reason: the
  spells hand the fogged object positions to the AI through a callback that Vanguard does not implement, so a cast
  cannot change what `survey` reads.
- R73. Section 2, General. Every bred plan is led by the seat's strongest hero, and the plan values that hero's levels on every troop the seat holds (simulator r73). The reason: the breeder named no general on most mornings, so the troops stayed spread and the best hero fought 2 guards a week.
- R74. Rejected. Section 2, General. The general would value a fight's experience at what its levels add on every troop the seat holds (simulator r74). The reason: its step rule never took a guard with nothing behind it. The 28-day arm `runs/fight-worth` did worse than r73 alone, `runs/fight-worth-d3`, on every mark (killed 51.7k against 54.2k, top share 0.65 against 0.77, army share 0.57 against 0.70, towns 1 against 1). The rule was removed in the commit that reverts it, and section 2 is as R73 left it.
- R75. Section 2, General and Herald. Second heroes bring their troops to the general whenever they hold a quarter of its army (simulator r75). The reason: the general held 0.53 of the seat's force in week 3 because a fresh game morning lost the carry flag. The 28-day arm `runs/r75-courier` lifted the general's share in weeks 3 and 4 from 0.53 and 0.54 to 0.68 and 0.63 and left the kills where they were: 52.0k against 54.2k, top share 0.79 against 0.77.
- R76. Rejected. Section 2, towns. A town whose plan turns dwellings off would still build them once no income building is left to raise (simulator r76). The reason: the breeder turned them off in two thirds of plans and the purse piled up from day 8. The replay of 108 saved mornings forecast +9.4k of army on day 28, but the 28-day arm `runs/r76-income-done` lost income (5175 against 6000 on day 28) and army (41.2k against 44.3k), and the second arm `runs/r76b-income1x` with income credited at 1 times kept the income loss (5000) with 47.6k of army. The rule was removed in the commit that reverts it, and section 2 is as R75 left it.
- R77. Section 2, Planner and Herald, and section 3, I-strike (R64). A chooser seat plays each round from a Plan made by rule, with no breeder, through the Herald (simulator r77). The Plan names the strongest hero as general, a hall chain then dwellings by level for each held town, and habits with caution 0.9, experience at 2 gold and two heroes. The reason: the bred seats won 0 to 1 of 36 duels against Nullkiller2, and the greedy day that every bred plan starts from needs no breeder to run. A town a known rival can reach and beat (chance at least 0.5 against its garrison) puts a defence target first in the plan of the nearest hero that beats the rival with the garrison at the plan's caution and arrives no later than the rival (simulator r77). A hero with a book that has not learned walks to a held guild that teaches it a combat spell when the visit's worth, `(castMight - 1) * force * armyGold`, per day of walk beats its best default pace. A plan target on a seat that teaches such a hero is no longer spent when the army has nothing to hand over. The Herald's strike bar is now a parameter. The invariant "A general strikes only a guard it outnumbers about two to one (R64)" holds as the default bar of 0.985 and stays a tunable bar, while a bred seat still clamps its caution to 0.985 to 0.995.
- R78. Section 2, Planner, General and Herald (courier, R75, R77). A chooser seat hires up to 3 heroes plus 1 per held town past the first, to at most 8, one courier serves the general, and each spare hero claims a holding or scouts (simulator r78). The reason: on day 28 the chooser held 2.5 dwellings, mines and towns against 7.5 for Nullkiller2's code in the same seat, and explored 0.31 of the map against 0.48, because its second hero carried troops home and its general re-bought at the nearest dwelling. Three rules follow. The hero cap is `Bearing::heroes` (3) plus `Bearing::perTown` (1) for each held town past the first, capped at `Bearing::heroCap` (8). Only the living captain other than the general with the largest army is the courier, so the other heroes never walk to the general's side. A spare hero with no target takes the unowned holding (a mine or town with a daily income, or a town the seat does not hold) with the best value per day of walk whose guard and route guards it beats at the plan's caution, where the value is the daily gold over 14 days plus the town's purchasable troops, and otherwise takes the lookout with the most unseen tiles per day of walk. The courier rule also binds the bred seat, which R75 measured with two heroes only.
- R79. Section 2, Planner and Herald (claim, R78), and the simulator's visit rule. A hero other than the general claims a seen dwelling the seat does not own when it beats the guard at the plan's caution, and visiting a dwelling owns it (simulator r79). The reason: Nullkiller2's scouts take most of its holdings this way, 66 of 176 captures by day 28 were free dwellings, while the chooser held 0 to 2 dwellings because the claim rule valued only mines and towns. Four rules follow. The courier is no longer left out of the claim, because the replay of 106 saved mornings put a dwelling leg on 27 of 174 missed hero-mornings with spares alone and 41 with the courier, and the courier's errand still comes first each order. The dwelling is worth its weekly growth over 14 days in army gold, at least 1000. An unowned dwelling with no stock stays a live plan target, because the plan has to reach it to own it. A visit to a weekly dwelling sets Ours, and the weekly renewal clears Taken and leaves Ours.
- R81. Section 2, Planner and the simulator's day (R78, R79). A chooser seat recruits before it builds each morning and builds the creature dwellings of levels 1 to 4 before its income buildings. The reason: at day 10 a seat running Nullkiller2's code had put a median 8.4k gold into troops and held 16.8k army, while the chooser had put 4.9k and held 7.8k with the same building spend and income, because the build savings floor held back the week's recruits and the hall chain put income ahead of dwellings. Two rules follow. With `Habits::troopsFirst`, which only `choose()` sets, `day()` first recruits and refits at the reserve alone, then builds with what remains, and recruits again after the build. When an income building is among the next two build targets and the purse plus one day's income covers its cost, with resources short counted at market price, the first recruiting leaves that building's gold aside (two day-14 screens of the dwellings-first chain held the income near 1000 a day and the army at 13 to 14k). The hall chain runs base dwelling 1, base dwelling 2, the first income building, base dwelling 3, the second income building, base dwelling 4, the remaining income buildings, then upgrades and higher dwellings, skipping any step missing or built. The bred planner does not set the flag and plays as before.
- R82. Section 2, Planner (fight odds). The bestiary reads a shooter at 1.4 times its AI value, and every army it reads, guard or rival, carries that weight. The reason: Vanguard lost a median 0.51 of the value it killed against shooting neutral guards and 0.28 against melee ones, while Nullkiller2's code in the same seat lost 0.24, because the odds counted a shooter like any creature of equal AI value. Our own hero's force is read by the game's own total strength, not by the bestiary, so it does not move. `Foes::load` passes the creature's shooter bonus to `Bestiary::declare`.
- R83. Section 2, Planner (rivals, A19 and A22 of the simulator record). The simulator's model of enemy heroes takes five open parameters, `Rivalry`, that a fit can set: how many days a rival out of sight is kept, whether a hero inside a town counts, a daily growth rate of rival strength, the strength of a presumed main hero and its daily reach (simulator r83). The defaults keep today's model, so no seat plays differently until a fit sets them. The reason: the forecast of a bred seat misses most where an enemy hero strikes from the fog, and the fixed model cannot be fitted to the games. `VANGUARD_RIVALRY` sets the values in a match and `vanguard_sim misses` replays saved beliefs under a chosen set.
- R84. Section 2, Planner (the chooser's claims and defence, simulator r84). A fitted logistic model, `Hazard`, gives the chance a held place is lost within 7 days from the nearest fresh rival. With a hazard, claim worth is scaled by the chance to keep the place over the claim horizon. With a hazard, defence visits threatened towns in order of income times risk and sends the hero with the best odds, not the nearest one. A town with no fresh rival near it is left alone. With no hazard, plans are unchanged. The reason: the fit shows the loss of a place follows the distance, the odds and the age of its nearest rival, and the chooser spent its heroes without reading that. `VANGUARD_HAZARD` sets the values in a match and `arena/run.py --hazard <file>` passes them.
- R85. Section 2, Planner (the chooser's targets, simulator r85). An optional weighted scorer assigns a target to every hero, the strongest first and the lead included. It rates holdings, guards, rival heroes and home from named features. A hero with no positive score keeps today's choice. With no scorer, plans are unchanged. The weights are meant to be searched. The reason: claim fixes one rule for the spare heroes and never sends the lead or a hero at an enemy hero, so no search can reach those choices. `VANGUARD_SCORER` sets the weights in a match.
- R86. Section 2, Planner (the chooser's prizes, simulator r86). A non-zero prize weight lets the scorer send a hero to piles, chests, artifacts and boosts, priced by their gift. Artifact power is priced against the lead's army. With prize at zero, plans are unchanged.
- R87. Section 2, Planner (the chooser's fog lookouts, simulator r87). A non-zero explore weight lets the scorer send a hero to a fog lookout, worth its unseen tiles. With explore at zero, plans are unchanged.
- R88. Section 2, Planner (the chooser's sales and build order, simulator r89). A horizon H limits the stock a seat keeps for building to the next H builds its gold reaches, with their unbuilt needs, and the chooser raises the marketplace first when the stock outruns that. With H at zero, plans are unchanged. The reason: a seat kept every unbuilt building's cost in stock and sold nothing, so wood and ore sat unsold for weeks. `VANGUARD_HORIZON` sets H in a match.
- R89. Section 2, Planner (the chooser's build order by margin, simulator r90). With margin on and a horizon H, a seat orders its buildings by the army the kingdom's gold buys with each one built, per gold it charges, and it buys troops first only when no building adds army. With margin off or H at zero, plans are unchanged. The reason: the fixed chain builds low dwellings and halls in one order for every town, and gold spent on a hall that cannot pay back inside the horizon buys no army. `VANGUARD_MARGIN` sets it in a match.
- R90. Section 2, Planner (the chooser's day floor, simulator r91). The scorer's days feature counts a walk shorter than the floor F of a day as F days. With F at one, plans are unchanged. The reason: every target inside one day scored as one day, so a hero walked past a near prize to a richer one within the day and collected a third fewer objects per hero than Nullkiller2. `VANGUARD_DAY_FLOOR` sets F in a match.
- R91. Section 2, Planner (the chooser's couriers, simulator r92). A bearing may let every hero but the lead carry troops to it, in place of the strongest one alone, and it sets the share of the lead's army a courier or a town must hold before a delivery, a quarter by default. With both at their defaults, plans are unchanged. The reason: Nullkiller2 meets its own heroes five times as often by day 28 and puts three quarters of its fights on one hero, which reaches two levels more. `VANGUARD_COURIERS` and `VANGUARD_COURIER_SHARE` set them in a match.
- R92. Section 2, Planner (the chooser's roles, simulator r93). Each hero the chooser assigns holds a role: the lead is the general, a hero with at least the collector share of the lead's strength is a collector, and a weaker one is a scout. The scorer may give any role its own weight for a feature, written `role.feature=value`, and a role without one uses the shared weight. With no role keys, plans are unchanged. The reason: the operator plays with a general that fights and grows, collectors that flag dwellings and mines, and scouts that take free loot, and one weight set for every hero made a heavier dwelling weight pull the general off its fights. `VANGUARD_COLLECTOR_SHARE` sets the share in a match, a quarter by default.
- R93. Section 2, Planner (the neighbourhood breeder, simulator r94). A bred seat may search its month with a breeder that ranks plans by what they do on the first day, so a reader sees the choices it weighed and why the first one won. With the Niches breeder, plans are unchanged. The reason: the operator asked to see every chain of actions ranked on real mornings before any full game, and Niches returns one plan with no rivals.
- R94. Section 2, Planner (the rival's boldness, simulator r95). A bred seat expects a rival that could beat one of its heroes or towns to strike on one night in ten, not on every night. The reason: the certain strike foresaw a lost fight on 37% of logged mornings and was followed by one no more often than on any other morning, so a strong rival near home made every plan look lost and the seat sold its gold and fled.
- R95. Section 2, Planner (hire as a choice, simulator r96). A plan may name a tavern hire by day and town, and each morning the search weighs "hire today in this town" as a first move beside each hero's nearest goals. The reason: the operator answers a threat to a town by hiring a hero there, not by sending the nearest hero home, and the habit hire alone could only hire in the first held town on whichever day gold allowed.
- R96. Section 2, Planner (the bred seat's search). The bred seat now plans each turn with the neighbourhood search of R93 in place of the niche breeder. The reason: the neighbourhood search is the one that weighs whole kingdom plans by their first day, hires included, and it is the planner the goal-search bet judges in full games.
- R97. Section 2, Planner (projected potential, simulator r97). A bred seat may judge a plan by what the kingdom could field ten weeks past the plan: the troops it holds after its towns build and buy alone, plus ten weeks of what a week of growth then adds, at the lead hero's might. The arena's ladder now uses it by default. The reason: the game scores only wins, and a measure of the troops kept four weeks out priced a town, a dwelling or a mine at a few weeks of output and a lost fight at its whole cost, so the seat passed the fights and towns that grow a kingdom.
- R98. Section 2, Planner (surplus income, simulator r98). The projected potential also counts, at half, the income a week brings beyond what that week's growth costs and the gold left after the week, as army the kingdom buys in the weeks ahead. The reason: a City Hall already pays for one town's weekly growth, so a Capitol's gold counted for nothing and the seat built it on day 20, where Nullkiller2 earned 4,000 a day by day 14 on one town in 8 of 36 rook games. Gold left over buys hires, outside dwellings, artifacts and the next town's growth.
- R99. Section 2, Planner (home weight, simulator r112). The projected potential may count a troop in a town garrison at less than its strength, by a weight the arena passes as `--home`. The weight is 1 by default, which keeps the old judge. The reason: a judge that pays face value for troops at home gives a plan nothing for bringing them to the general.
- R100. Section 2, Planner (sweep, simulator r115). A bred seat may plan with the neighbourhood that sweeps the head of each build queue, which the arena picks with `--breeder sweep`. The plain neighbourhood stays the default until a series shows the sweep brings the Capitol sooner without losing army.
- R101. Section 2, Planner (hire count, simulator r116). A bred seat's morning carries the heroes it hired since its first morning, and its hire cap counts weeks from day 1. Before this, each morning started the count again, so on the g1h10 games a seat ended day 28 with a median of 6 heroes where the replayed plan kept 2.
- R102. Section 2, Planner (lasting objective, simulator r127). A bred seat may hold one objective across nights: a free town, the troops waiting in one of its towns, or a dwelling. It opens an objective only when the hero named reaches it in at least seven of eight plays, and it takes a town before a delivery and a delivery before a dwelling. It keeps the objective until it is done, until a rival owns it, until more than half the plays fail and no other hero can take over, or until a better one beats it: a higher kind, or a town reached in half the days and at least two days sooner. Each morning replans the rest of the kingdom around it. The general on an objective strikes no other guard on the way, which the herald otherwise does in every round that will look again. `--objective` turns it on in the arena, off by default. The reason: on replayed games the plan named the same free town a few days ahead every morning for up to 16 mornings and never took it, because nothing held the date.
- R103. Section 2, Planner (a late objective is held). A held objective is played five days past the window that opens one, so a hero running late keeps it. Before this, an arrival one day past the window counted as a failed play, and real games dropped such objectives as too dangerous. A delivery now also beats a held dwelling, as R102 states.
- R104. Section 2, Planner and Game (war planner, battle retreat, relay mobilization, and magic, simulator r128). Adds a pure domain battle retreat/surrender rule (`vanguard::decideRetreat`) wired into `VanguardAI::makeSurrenderRetreatDecision`, multi-hero relay `Carry` handoffs with `askFriends=true` pathing and garrison-hero extraction plus town artifact transfer, exact `Town Portal` town selection through `Handover`, `Magic Well`/`Magic Spring` survey parsing, and `--worth war` (`WarWorth` with multi-hero couriers enabled).
- R105. Section 2, Game and Planner (meet-target sidestep guard, default courier floor, and general army focus). `VcmiGame::walk` and `clearWay` take `meetTarget` so `carry` clears intermediate blocking bystanders without asking the recipient hero itself to step off its tile; `orderFromDefault` enforces the same 2,500-strength courier floor as `courier()`; `WarWorth` raises `LeadFocus` to `0.75` and discounts non-general armies (`0.70`) so fighting troops concentrate on the main hero.
- R106. Section 2, Domain, Game, and Planner (magic skill progression, smart retreat/surrender, working adventure spell execution, and `Marshal` planner). Adds pure-domain `vanguard::pickBestSkill` prioritizing magic schools (Earth, Air, Water, Fire), Wisdom, Logistics, combat skills, and Expert completion; updates `vanguard::decideRetreat` so major armies (`>= 8000`) surrender or fight instead of deleting troops on retreat; updates `VcmiGame::cast` to clear visiting heroes off Town Portal destination gates and validate/snap Dimension Door landing tiles; adds independent `vanguard_planner_marshal` (`libs/planners/marshal/`, `--planner marshal`) combining phase-aware town build stop-rules, proactive Marketplace trading, first-class Town Portal/Dimension Door/Fly routing, 2-hop courier relay chains, persistent multi-day strategic goals, and sector-separated scouts.
- R107. Section 2, Survey and Planner (`Marshal` stuck-failure memory, garrison guards, multi-town hero scaling, end-of-turn ambush guard, and pioneer exploration). `Survey.cpp` exposes neutral and enemy `Obj::GARRISON`/`GARRISON2` armies as zone-blocking guards so scouts stop suiciding into them; `MarshalState` records `MoveResult::Stuck` carries, objects, and tiles and triggers same-turn replanning so blocked heroes pick working alternatives; `economy.cpp` hires heroes before secondary town building and scales `targetHeroes` with owned towns up to 8 while keeping secondary town build spend lean; `marshal.cpp` enforces `safeTurnEnd` end-of-day ambush checks for the General and `>= 8k` couriers, shelters stranded `>= 10k` couriers in friendly towns, and dedicates Pioneer scouts to early fog exploration while prioritizing Day-7+ zone breakouts.
- R108. Section 2, Rulebook and Planner (`Marshal` zero-town safety, Mage Guild 4-5 priority, long-range relay & rendezvous, Venture edge-tile stuck matching, and stat/bank focus). Guards `Rulebook::exposed` and `Marshal` against off-atlas (`at == NoNode`) boat heroes and empty `seats` (`seats == 0`) in `economy.cpp`; builds Mage Guild 4-5 before Tier 6-7 upgrades in Capitol and in secondary towns until the General learns Town Portal plus Dimension Door or Fly; widens courier carry range to 8 days, removes the unexposed town-dump loop, adds General rendezvous toward `>= 25%` couriers, matches `Venture` fog-edge tiles in `isNodeStuck`, restores one safe multi-town collector hero, and raises General priority for stat boosters, artifacts, and creature banks.
- R109. Section 2, Domain and Planner (no big-army retreats, doomed-town recruit guard, 2-day courier corridor safety, mana floor for low-knowledge heroes, proactive PvP first-strike, and endgame fog hunting). `retreat.cpp` keeps armies `>= 15k` (and `>= 6k` on level 1-3 heroes) fighting to bleed the enemy when surrender is unavailable instead of deleting them on retreat; `economy.cpp` stops recruiting or hiring suicide defenders in doomed frontline towns; `marshal.cpp` adds a 2-day rival-horizon check (`safeCorridor`) for `>= 12k` couriers, lets Generals with Town Portal collect `>= 18%` garrisons directly, refills mana for `manaCap >= 20` below `35%`/`15` mana while reserving combat mana near rivals, prioritizes proactive General strikes (`140k + guard`, `0.58` town-defense intercept), and keeps one Pioneer scout plus late-game fog hunting active all game to finish hidden enemy towns.
- R110. Section 2, Domain and Planner (General-only surrenders, immediate surrendered-hero tavern rescue, 1-town Capitol recruit safeguard, and 2-day big-courier cap). `retreat.cpp` stops paying surrender ransoms for level 1-4 couriers and caps General surrender ransoms at `0.45x` remaining army (`>= 25k` army, keeping `2500g` re-hire reserve); `economy.cpp` immediately re-hires any tavern hero holding `>= 10k` army before building or recruiting even above `targetHeroes` and restricts `doomedTown` recruit skipping to multi-town kingdoms (`towns >= 2`); `marshal.cpp` caps solo level 1-3 courier marches (`>= 15k` army after day 28) at 2 days while raising General big-garrison pickup value to `1.4x`.
- R111. Section 2, Domain and Planner (weekly owned outside-dwelling harvesting, offensive Town Portal first-strike launches, and even-army first-strike spacing). `marshal.cpp` removes the `m & Ours` block on owned outside dwellings and scores both owned dwellings and refugee camps (`seller`) by their affordable available stock (`3500 + harvestStrength * 2.4`), reserves up to 6k gold in `economy.cpp` when owned tier-4+ dwellings hold unbought stock, adds offensive Expert Town Portal first-strike launches against enemy heroes (`>= 0.58`) and towns (`>= 0.78`) reachable from any held town on the same turn, raises General non-offensive turn-end spacing to avoid `< 0.72` rivals while lowering same-turn attack odds to `0.54`, and restores General surrender ratio (`0.75`, `heroLevel >= 4 || artifacts >= 2`, `>= 18k`) and 4-8 day courier reach after v11's regression.
- R112. Section 2, Survey, Sim, Bridge, and Planner (biconnected choke-zone condensation DAG dynamic programmer and spanning-tree cohort-wave planner `WavePlanner`). Adds standalone `vanguard_planner_wave` (`libs/planners/wave/`, `--planner wave`) paired with fog-legal `ThreatMap`, `FogPin`, `PortalLink`, colocated `Atlas` nodes, `Order::Station`, `Order::Kit` `fullMobilize`, `Herald` `autoRally = false`, garrison and upper-slot `VcmiGame::upgrade`, non-garrisoned `Rulebook::hire` cap, `Survey` `BUILD_AUTO` and blank-kind filtering, and `showWorldViewEx` scouting spell pings. `WavePlanner` condenses `Atlas` via Tarjan articulation points and monster-guarded ways into choke-bounded `ChokeZone`s, solves a multi-zone DAG dynamic program maximizing weekly reproduction flips with active-zone residency hysteresis and frontier wave staging, enforces boundary-only town refits alongside perishable Turn-1 rival-hero decapitation and local `TavernBastion` defense hires, relays rear-town cohorts forward along an owned-town spanning tree rooted at the active frontier hub, weights recursive prerequisite-chain creature capacity builds by weekly cashflow coverage `rho` with Day-21 rare-resource reservation, and closes at most one 100-percent-solvable atomic market escrow per day.
- R113. Bridge, Planner, and Architecture docs (`Herald`, `WavePlanner`, `target.md`). `Herald::give(Station)` and `Herald::give(Kit)` now emit `Step` events with `AimKind::Enlist` (`worth` 0 for `Station`, 1 for `Kit`, `garrisonTaken` carrying `station.inside`) and block same-round `Kit(fullMobilize)` and `Carry` after a failed `Station`. `WavePlanner::takeTurn` replaces the `r == 0` forced-round hack with event-driven `Station`/`Kit` completion and failure tracking without poisoning `stuckTiles_`, guards garrison un-garrisoning against the 8-hero map cap and prior failed `Station`/`Kit` outcomes, enforces `postPurse[Gold] >= reserved[Gold]` in `tryAtomicEscrow`, drops the three unused parameters from `condenseChokeZones` while sorting block nodes canonically by `(z, y, x, id)` before splitting, and adds `vanguard_planner_wave` to `vanguard_sim_cli` in `docs/architecture/target.md`.
- R114. Section 2, Plugin (`VcmiGame::setGarrisoned` and `VanguardAI::showTeleportDialog`). Removes the `cb.dismissCreature` loop from `VcmiGame::setGarrisoned` when `!hero->canBeMergedWith(*town)` and returns `false` instead so town garrison stacks are never destroyed. Changes `VanguardAI::showTeleportDialog` to abort (`-1`) on unclaimed multi-exit teleports instead of defaulting to exit `0`, keeping `0` only when a single exit exists.
- R115. Wave Planner (`libs/planners/wave/src/wave.cpp`). Guards market escrow against multi-resource liquidation dumps by keeping non-zero reserves on non-cost rare (`2`) and basic (`5`) resources, capping sells to at most 2 resource types per turn, and tightening `guild == 1` escrow checks; stops early-returning `planDayWithAtlas` after emitting a scouting cast (`viewAir`, `viewEarth`, `visions`); releases idle garrisoned secondary heroes when `threat.danger(cap.at, 2) == 0` and no bastion/hold applies; extends 1-town bastion and urgent intercept threat horizon from `danger1` to `eta <= 2`; and verifies `Venture` targets are non-wet, in-bounds, walkable, and not recently in `stuckTiles_` before emitting.
- R116. Wave Planner (`libs/planners/wave/src/wave.cpp`, `wave.h`). Removes the `= nullptr` default on `emitRouteStepOrders`'s `stuckTiles` parameter and passes `&stuckTiles_` at both remaining courier relay callers so stuck fog edges cannot be retried across rounds; tracks `stuckHeroTilesToday_` in `WavePlanner::takeTurn` so repeated `Stuck` outcomes on the same `(hero, tile)` stop incrementing `blockedStateChanges`; discounts `Mage Guild 2+` in `rankBuildingChains` (`0.18x`) when `totalDailyGold < 2500` so income upgrades outrank high-tier guilds on a 1,000g/day kingdom; and grants unowned mines a `+2200` pulse bonus and tier-1 precedence when the lead army has `>= 3x` the guard strength.
- R117. Wave Planner (`libs/planners/wave/src/wave.cpp`, `wave.h`). Checks `stuckTiles_` in `emitRouteStepOrders` before emitting `Leg` (with the existing 2-day cooldown) so stuck visible targets are not retried across rounds or the next day; tracks a per-day `claimedTilesToday_` set cleared in `planDayWithAtlas`, populated on `MoveResult::OnTheWay` in `takeTurn`, and seeded into `claimedScoutTargets` so a second scout does not pile onto the same dead-end tile in the same turn; and tightens `maxSaveDays` from `5` to `3` when cheaper builds exist on the same seat so towns do not sit idle for 4-5 days while saving for City Hall.
- R118. Wave Planner (`libs/planners/wave/src/wave.cpp`). Boosts income-chain priority in `rankBuildingChains` (`2.25x` below `2500g/day`, `1.85x` below `4000g/day`, plus higher hall-tier bonuses) so Town Hall, City Hall, and Capitol outrank Tavern, dwellings, and Mage Guild 1 when kingdom gold income is low; drops the `levyReserve` gate on lead-hero `Study` so a spellbookless hero buys a book on its first MG1+ town visit with `>= bookCost` gold; adds a day-14+ outward frontier bonus (`+900 + min(dist, 60) * 25`) while damping already-explored non-renewable home-box targets (`0.25x`) in scout scoring; and skips early (`day <= 21`) non-critical neutral fights whose simulated corridor loss exceeds `35%` of current army mass.
- R119. Wave Planner (`libs/planners/wave/src/wave.cpp`). Exempts pure gold-income chains (`stepSpec.daily[Res::Gold] >= 1000`) from `R117`'s `maxSaveDays = 3` clamp so City Hall and Capitol keep a 5-day save lock while non-income buildings still shorten to 3 days when cheaper builds exist; and reserves `2500g` in `tryHireFieldHero` before hiring a third+ tavern hero when `pos.income[Res::Gold] < 1000` so day-1 multi-hires do not starve Town Hall.
- R120. Wave Planner (`libs/planners/wave/src/wave.cpp`). Computes `earlyHallReserveGold` before `plannedTargetSeat` pre-build troop levies when `!emergencyCombatContact && pos.income[Res::Gold] < 4000` so saving for Town Hall, City Hall, or Capitol is not drained each morning by recruiting before `rankBuildingChains` runs; and centrally filters `Kit` and `Station` orders against `failedKitToday_` / `failedStationToday_` before returning from `planDayWithAtlas` so no call site can retry a failed `Kit`/`Station` on the same hero and seat in the same day.
- R121. Wave Planner (`libs/planners/wave/src/wave.cpp`, `wave.h`). Stops the scout feeding loop and town-garrison stripping by filtering `unguardedScoutCandidates` and scout selection/pickup hops on `threat.danger(node, 2) == 0`, disabling `Kit(fullMobilize=true)` for non-lead scouts and whenever `threat.danger(home, 2) > 0` (keeping `true` only for bastion defense stationing), and tracking `prevHeroPositions_` to impose a 3-day `tryHireFieldHero` cooldown after losing a hero within Chebyshev distance 20 of an owned town and near a live enemy or threatened home town; and gates `Mage Guild 2+` in `rankBuildingChains` behind having at least 4 core creature dwellings built on the seat in addition to `totalDailyGold >= 2500.0` so post-Capitol income converts immediately into weekly troop growth.
- R122. Wave Planner (`libs/planners/wave/src/wave.cpp`). Removes the `pos.day <= 21` cutoff on `R118`'s 35% predicted-mass-loss cap for non-critical neutral fights so mid/late-game lead heroes do not burn their army on bloody neutral stacks before rival contact; and holds the lead hero behind owned walled towns (emitting `Station` when unstationed and adding the town tile to `overnightHoldTownTiles_`) instead of marching out to collect or explore whenever `threat.danger(home, 2) > 1.5 * leadForce` or `threat.danger(firstStep.node, 1) > leadForce`.
- R123. Random Planner (`libs/planners/random/`). Adds a minimal deterministic uniform-random legal-move `Planner` (`--planner random`) linking only `vanguard_domain` so candidate planners can be tested end to end against random play (check #4).
- R124. Utility Planner (`libs/planners/utility/`). Adds a standalone composable dual-utility planner (`--planner utility`, `utility_diag`) linking only `vanguard_domain`, `vanguard_sim`, and `vanguard_bridge`. Uses normalized `[0,1]` response curves (`Linear`, `Power`, `Logistic`, `Inverse`), compensated geometric-mean / dual-utility aggregation, continuous shadow prices (`lambdaGold`, `lambdaTempo`), turn-to-turn inertia, and hero/faction-conditioned continuous profiles (Town Portal, Dimension Door, Fly, Earth Magic, Logistics, Necromancy, Scouting, Artifacts) with zero hardcoded `day`/`income`/`dist` guards.
- R125. Utility Planner live feedback (`libs/planners/utility/`). Passes the `town.buildings` vector index (not `b.id`) to `Raise`, enables `Herald` `autoRally`, and records `MoveResult::Stuck` (`(hero, origin, target)`), `MoveResult::Halted`, `MoveResult::Arrived`, and failed `Build` events from `Herald` so replanning skips unreachable/spent targets without hardcoded day cooldowns. Wires `utility` and `random` into `arena` `PLANNER_CHOICES`.
- R126. RHEA Planner (`libs/planners/rhea/`). Adds a standalone rolling-horizon evolutionary algorithm planner (`--planner rhea`) linking only `vanguard_domain`, `vanguard_sim`, and `vanguard_bridge`. Represents multi-day per-hero macro plans (`Collect`, `Enlist`, `Open`, `Explore`, `Regroup`, `Carry`) and town build priority permutations as fixed-horizon genomes, evaluates sequences against continuous hero/spell/skill/faction profiles and forward-simulated army/income/growth/map/tempo/necro/loss/rival terms with elitism, shift warm-starting, and a hard turn deadline, and reuses the `Herald` closed-loop stuck/halted/visited/failed-build feedback and `autoRally` with `Raise` building vector indices. Wires `rhea` into `plugins/vanguard/VanguardAI.cpp`, `arena` `PLANNER_CHOICES`, and `Makefile` `test-generality`.
- R127. RHEA Planner closed-loop and economy fixes (`libs/planners/rhea/`). Emits `Leg` instead of `Station` for `Regroup` when a hero is not yet on the target town tile and filters `Regroup` by `visitedToday`/`blockedLegs`; gates `Carry` on positive transferable strength (`total - weakest`) so empty scouts stop chasing the lead hero; keys stuck-target pruning by `(hero, target)` to stop burning rounds re-probing unreachable objects from adjacent tiles; and reserves gold toward the next prerequisite-met unbuilt income building before issuing `Levy` orders.
- R128. HTN Planner (`libs/planners/htn/`, `--planner htn`, Bet 3). Implements forward task decomposition across `StabilizeEconomy`, `EmpowerLeadHero`, `WinOrBreakRival`, `ConsolidateFleet`, `ExpandAndHarvest`, and `ScoutFrontier` with `HtnUndoFrame` snapshot/rollback, `maxDepth`/`maxNodes`/`turnBudgetMs` bounds, continuous `HtnProfileWeights` modulated per hero (`buildHeroHtnProfile`), income-building gold reserve before `Levy`, `Raise` vector indices, `Carry` transferable-strength gate, `Leg`-before-`Station` regrouping, target-keyed stuck pruning, and `autoRally = true` in `Herald`.
- R129. HTN stuck-path and economy unlock improvements (`libs/planners/htn/`). Keys `blockedTargets_` by `(heroId, fromTile, targetTile)` so heroes stop wasting rounds re-probing unreachable objects while standing still yet reconsider them if they move; adds prerequisite-unlock NPV bonus in `buildingNpv` and applies the income-building gold reserve before `Call` hero hiring; and extends `ScoutFrontier` to score `NodeKind::Lookout` and frontier nodes when no place target is in reach.
- R130. HTN multi-hop routing, continuous carry trade-off, and army-gated stuck invalidation (`libs/planners/htn/`). Uses `Atlas::far` and `Atlas::next` in `scoreHeroTargets` and `decomposeScoutFrontier` so heroes route across multiple hops to guarded mines, towns, and frontier lookouts instead of only single-hop `Atlas::way` edges. Separates `caution` (non-rival fights) from `strikeBar` (rival fights). Compares a secondary hero's best harvest target against discounted transferable `Carry` value in `decomposeExpandAndHarvest` so troops feed the lead hero when consolidation outweighs harvesting. Keys `blockedTargets_` by `(heroId, targetTile)` and clears a hero's blocked entries whenever its army grows.
- R131. Exact economy knapsack and min-cost flow logistics planner (`libs/planners/flow/`, `--planner flow`). Combines a branch-and-bound multi-dimensional 0/1 knapsack (7-resource budgets, 1-build/town/day mutex groups, prerequisite precedence DAG, discounted NPV valuations) with a successive-shortest-paths min-cost flow solver using Johnson potentials over multi-hop `Atlas::far`/`next` distances, lookouts, rivals, and `Carry` handoffs. Couples economy spending and logistics demand via Lagrangian gold shadow-price updates under a hard `2000 ms` turn deadline and reuses the `Herald` closed-loop execution contract (`Raise` vector index, transferable `Carry`, army-gated target-keyed `blockedTargets_`).
- R132. Flow planner Repair 1 (`libs/planners/flow/src/flow.cpp`). Adds `TargetKind::Station` targets for held towns with positive garrison so idle or weakened heroes walk home and reinforce, routes `TargetKind::Carry` via `Leg` until within 1-day direct range, ranks all unvisited non-globally-blocked lookouts before capping at 36, clears `blockedTargets_` on day rollover so exploration does not stall after losses, and reserves gold for the highest-NPV unaffordable income building in each town before `Levy` while discounting unstaffed garrison levies continuously.
- R133. Flow planner Repair 2 (`libs/planners/flow/src/flow.cpp`). Keeps `blockedTargets_` persistent across days instead of retrying unreachable tiles every morning (clearing on hero army growth or when the assignment graph is completely empty), extends building income NPV annuity to `3 * flowHorizon`, raises prerequisite income-unlock weight from `0.45` to `0.55`, and reduces uncontested fort valuation from `3200` to `1800` per level so economic growth outranks redundant fortifications.
- R134. Progressive-widening PUCT MCTS planner (`libs/planners/mcts/`, `--planner mcts`). Searches typed macro-action sequences (`Build`, `Levy`, `Call`, `Study`, `MovePlace`, `MoveLookout`, `Station`, `Carry`) with deterministic determinized rollouts, progressive widening, and PUCT selection under a `2000 ms` turn deadline. Incorporates `Station` town-garrison regrouping, 1-day `Carry` routing via `Leg`, ranked non-globally-blocked lookouts, income gold reservation with discounted NPV annuity, `Raise` vector-index discipline, and persistent `blockedTargets_` cleared on hero army growth.
- R135. MCTS Repair 1 (`libs/planners/mcts/`). Fixes the prior-scale mismatch where `Build`, `Levy`, `Call`, and `Study` used unitless priors (~1–2) while movement actions used gold-equivalent priors (~1k–30k), causing progressive widening to drop economy and recruitment actions behind the cutoff. Sets all macro-action priors to their gold-equivalent value-per-turn scale, scales the PUCT exploration term by the root candidate reward scale instead of a fixed `1000.0`, and widens default search to `maxIterations = 400`, `pwCoeff = 3.0`.
- R136. Flow Repair 3 (`libs/planners/flow/`). Fixes idle secondary heroes discovered in live `Barren Reverie` traces (only 1 of 4 heroes moved on days 5–10). Checks `atlas.stops(*way)` and colocated guards before adding min-cost flow edges so weak heroes are never assigned legs that `Herald::dares()` silently drops without a `Step` event. Adds per-hero local lookout candidates alongside the global top-36 lookouts so a fog-rich corner cannot starve other heroes. Prices safe positive-reward lookouts with a strictly negative time-discounted edge cost when travel cost exceeds the nominal reward so idle heroes always prefer safe exploration over standing still.
- R137. Flow Repair 4 (`libs/planners/flow/`). Fixes the dwelling ping-pong and income lag discovered in `flow-barren-r4` (where `walked` doubled to 1.45M yet heroes revisited owned empty dwellings 9 times and stalled at 1,250 income). Only credits `u.available` (not `u.growth`) on owned dwellings and skips owned non-`Owned` places with no available gift today. Replaces 1-hop building unlock NPV with a 3-hop discounted BFS over `town.buildings` prerequisites so the economy climbs `Town Hall -> City Hall -> Capitol` instead of sinking resources into high-tier Mage Guilds. Stops clearing `Stuck` (no-path) `blockedTargets_` on small army increases so heroes do not repeatedly retry unreachable tiles.
- R138. Flow Repair 5 (`libs/planners/flow/`). Fixes three defects exposed in `flow-barren-r5`: (1) tracks `visitedPerHero_` across days for `Renewal::PerHero` places so heroes stop revisiting used Learning Stones (17 visits in r5); (2) subtracts `goldValue(spec.cost)` in `buildingDiscountedNpv` and replaces compounding `900 * spec.guild` with marginal guild value (`350.0 * (...)`) so the knapsack maximizes net present value instead of gross value on Mage Guild 1–5; (3) uses `odds_->loss(heroPower, tgt.guard) * heroPower` with `riskAversion = 1.0`, `caution = 0.68`, and `strikeBar = 0.72` so heroes stop bleeding out in pyrrhic 1.05x–1.3x neutral fights.
- R139. Flow Repair 6 (`libs/planners/flow/`). Fixes two defects exposed in `flow-barren-r6` (where `army` reached a new Vanguard record of 46,317 and `income` reached 4,000 via Capitol on day 27, yet lead hero `7893` stuck 84 times on `125,49,0` and zero dwellings above level 1 were built): (1) checks `blockedTargets_` against the resolved `hopNode` tile as well as `tgt.tile` so multi-hop targets whose first hop is stuck are skipped; (2) scales dwelling NPV in `buildingDiscountedNpv` by weekly `goldValue(spec.unitCost) * spec.growth` over `annuity / 7.0` (and fort value over weeks) so mid/high-tier dwellings remain positive-NPV after subtracting build cost.
- R140. Flow Repair 7 (`libs/planners/flow/`). Fixes three defects exposed in `flow-barren-r7` (where Vanguard reached 55.0k vs NK2's 27.0k army on day 28 and 4,700 vs 4,000 income, yet stalled at 0.0128 explored from d14 to d28, stopped building at 0.476 with 36,450 gold unspent, and retried stuck `140,16,0` eight times): (1) stops clearing `blockedTargets_` when `bestFlow.assignments.empty()` while `haltedToday_` or `visitedToday_` is non-empty so end-of-day completion does not wipe unreachable tiles; (2) prices `Carry` by marginal concentration-of-force gain `t * 0.5 * (t / (t + leadForce))` instead of double-counting existing army at `1.15 * t` so weak scouts stay on exploration and dwellings; (3) uses a strategic perpetuity horizon floor (`>= 28` days), existing fort growth multiplier (`1 + 0.5 * min(2, maxFort)`), and `1.15 * unitGold` weekly output in `buildingDiscountedNpv` so high-tier dwellings and forts stay positive-NPV when the kingdom has surplus gold and resources.
- R141. Flow Repair 8 (`libs/planners/flow/`). Fixes the income regression in `flow-barren-r8` (where `R140` cut `140,16,0` stucks from 8x to 1x and `carry` churn from 41 to 5, but inflating dwelling output to `1.15 * unitGold` caused dwellings to outrank `Town Hall -> City Hall -> Capitol`, dropping income from 4,700 to 1,000): restores the `R139` `0.65 * unitGold` dwelling multiplier while scaling `stratAnnuity` to `>= 42` days equally for income and dwellings so `City Hall -> Capitol` strictly outranks dwellings early and high-tier dwellings remain positive-NPV afterward.
- R142. Flow Repair 9 (`libs/planners/flow/`). Fixes why `flow-barren-r9` still built dwellings `37–42` instead of saving for `City Hall -> Capitol` (keeping income at 1,000 for 40 days): `reserveIncomeGold` shielded gold from `Levy` but not from competing lower-NPV `Build` items in the same town. When an unaffordable `daily > 0` building has all non-gold resources covered, lower-NPV affordable buildings below `bestSaveNpv * (1 - discountRate)` are deferred so the town reliably builds `Town Hall -> City Hall -> Capitol` first and then builds dwellings without resetting its gold reserve.
- R143. Flow Repair 10 (`libs/planners/flow/`). Fixes ~75 wasted hero-revisits discovered in `flow-barren-r10` (where heroes walked 1.72M MP, 97% of `Nullkiller2`, yet explored only 0.0275 vs 0.0556 and repeatedly ping-ponged across seen empty/visited places like `4346`, `5165`, `5167`, `5472`, `4309`): (1) removes the `+120.0` free reward on already-seen non-zone places in `rawPlaceReward`; (2) requires unowned non-`Owned`, non-`Other`, non-zone, already-seen places in `placeHasAvailableGift` to have a positive gift waiting; (3) adds `visitedThisWeek_` to skip revisiting unowned `Renewal::Weekly` places within the same week.
- R144. Flow Repair 11 (`libs/planners/flow/`). Stops the day 14–21 stall in `flow-barren-r12` (24 wasted arrivals on owned dwellings `5472`, `4346`, `5473`, +282k MP walked with 0 battles won, 0 builds, and +0.0001 explored, delaying `City Hall` d14->d25 and `Capitol` d20->d31) and the intra-day rival-tile multi-hop bounce in `flow-barren-r11` (`96,45,0 <-> 95,46,0` 3x on d28): (1) records all arrived `Renewal::Weekly` places in `visitedThisWeek_` regardless of ownership so owned dwellings whose waiting stock is unbought are not revisited every day of the same week; (2) skips multi-hop edges whose intermediate `hopNode` is an `Owner::Other` `Place` already in `visitedToday_`.
- R145. Flow Repair 12 (`libs/planners/flow/`). `flow-barren-r13` (`R144`) hit `4,600` income by d21 (beat `Nullkiller2` `4,350`), `0.667` built by d35 (beat `Nullkiller2` `0.561`), `65,959` army (+31% over `r12`), and `222.1 ms avg / 699 ms max` turn, but suffered `61` stuck attempts (vs `27` in `r12`, `5464` 15x, `4334` 14x, `5450` 9x, `7031` 7x) and `0`-round days `[10, 13, 17]` because empty-assignment days wiped `blockedTargets_` every other day. Moves `blockedTargets_.clear()` to the week rollover (`week != lastWeek_`) and removes the empty-assignment wipe so stuck targets are skipped for the rest of the week and re-checked once a week as armies and map state change.
- R146. Flow Repair 13 (`libs/planners/flow/`). `flow-barren-r14b` (`R145`) eliminated all `0`-round days (`[]`), reached `66,856` army (63.5% of `Nullkiller2` `105,279`), `1,793,756` walked (114% of `Nullkiller2`), `0.615` built (beats `Nullkiller2` `0.561`), and `377.1 ms avg / 864 ms max` turn, but spent `52/75` stuck attempts on the same 3 tiles (`4334` 18x, `5464` 17x, `4352` 17x) because `blockedTargets_` was keyed by `(hero, tile)` and heroes swapped stuck targets within the same turn (`7893 <-> 8046`). Adds shared `stuckTiles_` cleared on week rollover so a tile that returns `MoveResult::Stuck` is skipped by every hero for the rest of the week.
- R147. Flow Repair 14 (`libs/planners/flow/`). `flow-barren-r15` (`R146`) cut `stuck` attempts 3.3x (`75 -> 23`, `4334` `18 -> 1`, `5464` `17 -> 4`, `5450` `9 -> 4`), hit `0.649` built (beats `Nullkiller2` `0.568`) and `257.7 ms avg / 885 ms max` turn, and exposed why `Vanguard` stalled on d7–d21 (`0` orders on days `[7, 11, 12, 13, 14, 17, 18, 19]`, `spentArmy` frozen at `1,650` vs `Nullkiller2` `8,460`, `0.0108` explored): `levyGoldCap = purse - reserveIncomeGold` froze all troop recruitment while saving for `City Hall`/`Capitol` even when heroes had zero safe reachable targets. Tracks `blockedOutLastTurn_` (true when `bestFlow.assignments.empty()` with live heroes) and drops `levyReserve` to `0` while blocked so recruitment breaks out of the guard pocket before resuming income saving.
- R148. Flow Repair 15 (`libs/planners/flow/`). Lowers default `FlowOptions::caution` from `0.68` to `0.50` after `flow-barren-r16` (`R147`) went `14/14` (`100%` win rate, zero losses) while leaving winnable guards untouched. `flow-barren-r18-c50` hit **70,035 army** (+126% vs `r16`, 47.2% of `Nullkiller2`), **60,255 spentArmy** (+69%), **4,350 income** (beat `Nullkiller2` on d28), **50,500 spentBld** (beat `Nullkiller2` 50,000), `13/13` wins (`0` losses), `27` carries, `0` empty days, and `249.2 ms avg / 766 ms max` turn. (An earlier combined `delayCost` + high-`Carry` experiment was reverted after `flow-barren-r17b` dropped income `4,000 -> 1,000`.)
- R149. Flow Repair 16 (`libs/planners/flow/`). In `flow-barren-r18-c50`, 4 tiles behind guards (`136,23`, `140,16`, `140,29`, `142,33`) caused `23/39` (`59%`) of all `stuck` attempts because `stuckTiles_` cleared unconditionally on week rollover even when no guard was cleared, and never cleared immediately when a guard fell. Retains `stuckTiles_` across week rollovers and clears both `stuckTiles_` and `blockedTargets_` immediately on arriving at any guarded place (`p.guard > 0`).
- R150. Flow Repair 17 (`libs/planners/flow/`). `buildingDiscountedNpv` treated `BuildingSpec::fort` as a tier index (`0..2`) instead of the canonical percentage (`50` for Citadel, `100` for Castle in `Survey.cpp` and `Rulebook`), inflating Citadel/Castle NPV **50x–100x** (`540,000` / `1,080,000` vs `City Hall` `37,000`) and causing `flow-barren-r19` to build Citadel on d1 and Castle on d11 ahead of `Town Hall` / `City Hall` (delaying `City Hall` d11->d15 and `Capitol` d15->d20). Converts `fort` via `clamp(fort, 0, 100) / 100.0` for `fortMult` and incremental `(clamp(spec.fort) - clamp(maxFort)) / 50.0` for fort build value. (An earlier `visitedThisWeek_` rule for `Explore` tiles was reverted after `flow-barren-r20` regressed `explored 0.0392 -> 0.0206` and `army 60.2k -> 23.2k`.)
- R151. Flow Repair 18 (`libs/planners/flow/`). Tests raising default `FlowOptions::caution` from `0.50` to `0.62` after `flow-barren-r21` (`R150`) tied `Nullkiller2` (`80,487` vs `80,516` army, `9` dwellings, `1,555,144` walked) despite taking `40,131` battle casualties and a hero wipe on `d18` (`4,334` vs `4,278`).
- R152. Flow Repair 19 (`libs/planners/flow/`). Fixes the mid/late-game exploration stall discovered in `flow-barren-r22-c62` (seat 0: `explored` flatlined at `0.0222` from d28 to d40 while army climbed `26.7k -> 105.5k`) and `flow-barren-r22-c62-swapped` (seat 1: `explored` flatlined at `0.0209` with `0` battles from d28 to d40 while army climbed `31.7k -> 92.7k`): `rawPlaceReward` priced a seen `p.zone` guard at a flat `350.0`, while `casualtyCost = odds_->loss(heroPower, tgt.guard) * heroPower` scaled linearly with our army size, making even trivial 6:1 zone-opening fights (`60k` vs `10k`, `loss = 0.0217`, cost `1,300`) strictly negative-reward and permanently sealing the starting pocket. Scales seen `p.zone` unlock value continuously with guard threat size (`(550.0 + 0.45 * guard) * (0.7 + 0.3 * logisticsWeight)`), keeping `caution`, `riskAversion`, `discountRate`, and `travelCostPerDay` fully active.
- R153. Flow Repair 20 (`libs/planners/flow/`). Adds Marketplace surplus-resource trading (`Sell` orders) driven purely by live economy state: when a held town has a built `market`, reserves `bestKnap.spent[r] + maxUnbuiltCost[r]` (the maximum cost in resource `r` of any unbuilt building across held towns) and liquidates surplus resources (largest surplus first) only when `bestGoldBlockedGold + unboughtLevyGold > postKnapGold`, using live `start.rules.sale` prices. Counts `Sold{done=true}` as progress in `takeTurn` so the newly raised gold is spent on the next round of the same turn. Closes the `tradeVolume = 0` vs `Nullkiller2` `20k–31k` gold gap found in `flow-barren-r23-zone` (`w:95 m:98 o:102 s:67 c:46 g:95`) and `flow-barren-r23-zone-swapped` (`w:143 m:96 o:68 s:113 c:160 g:103`). (An earlier Chebyshev-nearest Voronoi blocker-scoped `stuckTiles_` clearing experiment was reverted after locking reachable tiles behind unrelated guards.)
- R154. Flow Repair 21 (`libs/planners/flow/`). Addresses the 2x–4x `MaxHeroLevel` and `TotalExperience` gap found in `flow-barren-r25-market` (`lvl 5`, `xp 5,767` vs NK2 `lvl 13–14`, `xp 27,805`) and `flow-barren-r25-market-swapped` (`lvl 3`, `xp 6,099` vs NK2 `lvl 11–13`, `xp 28,097`): (1) replaces the decaying `Carry` reward `t * 0.5 * (t / (t + leadForce))` with linear marginal reinforcement value `t * 0.35 * max(0.5, lead.might)` so couriers keep feeding a growing lead hero while tiny scout stacks stay below large fog lookouts; (2) adds a continuous combat-XP concentration bonus `0.15 * guard * clamp(heroForce / leadForce, 0, 1)` on guarded `Place` edges so battles and hero XP naturally flow to the strongest hero.
- R155. Flow Repair 22 (`libs/planners/flow/`). Filters out `Place` targets whose guard no active hero can beat (`odds_->chance(maxActiveHeroPower, p.guard) < minProb`) before sorting by `(isRival, rawPlaceReward)` and truncating at `maxTargets` (48), so unapproachable over-guarded places never evict feasible dwellings, mines, or winnable guards while keeping target count bounded and `Flow*` fast.
- R156. Flow Repair 23 (`libs/planners/flow/`). Uses `PlaceSpec::guardExperience` (`max(0.15 * guard, 1.2 * guardExperience) * forceShare * (0.7 + 0.3 * earthMagicWeight)`) on guarded `Place` edges so the lead hero prioritizes genuinely high-XP battles instead of a flat guard-strength proxy, and records `{hero, tile}` in `blockedTargets_` on `MoveResult::Halted` so heroes stop retrying the same guard-halted tile on consecutive days until a guard is cleared.
- R157. Flow Repair 24 (`libs/planners/flow/`). Tracks `activeTarget_` per hero across rounds within the same day (set on `MoveResult::OnTheWay`, cleared on `Arrived`, `Stuck`, `Halted`, `HeroLost`, and day rollover) and applies a scale-invariant `1.35x` continuity multiplier to the hero's in-progress target reward so heroes stop oscillating between competing targets mid-route.
- R158. Flow Repair 25 (`libs/planners/flow/`). Fixes the `Lookout` candidate filter from `info.kind != NodeKind::Lookout && !info.frontier && info.unseen <= 0` to `!info.frontier && info.unseen <= 0` so fully seen non-frontier `Lookout` nodes stop receiving phantom exploration reward, and scales `Lookout` reward by frontier/fog novelty (`fogScale` 1.25 fog / 1.0 frontier / 0.75 seen, frontier bonus 900) so scouts push into unseen frontier instead of revisiting explored interior tiles.
- R159. Flow Repair 26 (`libs/planners/flow/`). Tracks failed `AimKind::Carry` steps by `{hero, targetHero}` in `blockedCarries_` (cleared on week rollover and guard win alongside `blockedTargets_`) instead of inserting default `Tile{0,0,0}` into `stuckTiles_` and `blockedTargets_`. Prevents repeated stuck-carry loops on held-out maps (`ppmap144` had 32 stuck carries and `Shattered Odyssey` had 8).
- R160. Flow Repair 27 (`libs/planners/flow/`). Clears `stuckTiles_` on week rollover alongside `blockedTargets_` and `blockedCarries_` so Day 1 `no path` failures do not permanently ban tiles for the entire game when a player has not yet beaten a guard.
- R161. Flow Repair 28 (`libs/planners/flow/`). Checks direct `atlas.way(origin, lt.node) != nullptr` first and falls back to a deadline-guarded bounded `atlas.far` probe (`48` global, `16` per hero) instead of Manhattan distance when filling `Lookout` candidate caps, and changes `Lookout` reward from linear `unseen * 130 + 900` to concave `sqrt(unseen) * 180 + 300` (scaled by `fogScale` and `logisticsWeight`). Prevents unreachable fog lookouts behind walls or borders from crowding out all reachable exploration targets (0 `explore` orders on `Dire Bounty` s1 and `Shattered Odyssey` s0), avoids unbounded Dijkstra probes blowing the turn deadline on large maps, and keeps reachable frontier lookouts from outscoring real places.
- R162. Flow Repair 29 (`libs/planners/flow/`). When a town has a marketplace and no building was selected by the knapsack, checks the highest-NPV prerequisite-ready building blocked on missing non-gold resources; if `postKnapGold` covers both the building's gold cost and the market purchase price of all missing resources, emits `Buy` for each deficit followed by `Raise`. Eliminates gold hoarding when wood/ore/rare resources stall construction (`ppmap144` s0 ended d40 with `31,098` gold, `2` ore, `8` wood).
- R163. Flow Repair 30 (`libs/planners/flow/`). Raises default `FlowOptions::maxHeroes` from `4` to `8` (bounded by `start.rules.heroCap`), groups `Call` orders into one shared mutex group per turn so at most one hero is hired per planning step, and scales hero-hire NPV continuously by `sqrt(heldTowns) * 0.82^max(0, heroCount - heldTowns)`. Lets multi-town kingdoms expand to 6–8 heroes for exploration, dwellings, and carry chains instead of stalling at 4 heroes against `Nullkiller2`'s 6–8.
- R164. Flow Repair 31 (`libs/planners/flow/`). Gates tavern `Call` candidates on `hireValue > start.rules.hireCost[Res::Gold]` instead of relying on the knapsack's Lagrangian `goldShadow` (which starts at `0.0` on iteration 0 and is clamped to `0.6`). Prevents negative-NPV hero spam on single-town kingdoms (`Dire Bounty` s1 rushed to 8 heroes by day 7 with `income=1,000`, draining early gold into tavern hires instead of army and falling to `pBat=1/36`).
- R165. Flow Repair 32 (`libs/planners/flow/`). Lowers the `buildingDiscountedNpv` strategic annuity floor from `42.0` days (6 weeks) to `28.0` days (1 month). Stops marginal dwellings and upgrades from outscoring live `Levy` troop recruitment (`1.34/g` vs `1.15/g`) while keeping income buildings (`City Hall`/`Capitol`, `4.60/g`) dominant and high-tier dwellings positive-NPV when surplus gold remains. Fixes the systemic `spentBld` vs `spentArmy` imbalance across all 4 maps (`Shattered Odyssey` s1 spent `86,000` on buildings vs `Nullkiller2`'s `52,000` and only `87,040` on army vs `125,605` despite `7,000` vs `4,000` income).
- R166. Flow Repair 33 (`libs/planners/flow/`). Scales tavern `Call` `hireValue` continuously by daily gold income relative to hero hire cost: `clamp(sqrt((dailyGoldIncome / hireCostGold) / 0.8), 1.0, 1.5)` (computed from held towns' built buildings and owned places' `gift.daily[Res::Gold]`). Eliminates the 1-town `H=3` ceiling after Capitol (`Shattered Odyssey` s0 `r40` ended d40 with `17,620` unspent gold at `H=3` and `income=4,000`) while keeping early `1`-town `income=1,000` kingdoms capped at `H=3` and scaling `2`-town `income=4,000–6,500` kingdoms up to `H=7–8`.
- R167. Flow Repair 34 (`libs/planners/flow/`). Aligns `findLeadHero` with `VanguardAI`'s continuous hero-level score (`heroForceOf(h) * (1 + 0.15 * extraLevels) + 18000 * extraLevels`) while keeping raw `heroForceOf` for combat odds. Prevents newly hired level-1 couriers carrying fresh town troops from stealing the `Carry` receiver, `Book` buyer, and `forceShare` XP anchor from an experienced main hero (`Shattered Odyssey` s1 `r41` stayed frozen at `MaxHeroLevel=3` from d10 to d40 despite `+6,776` XP gained).
- R168. Flow Repair 35 (`libs/planners/flow/`). Emits `Kit{heroIdx, seatIdx, 0, -1, true}` instead of `Station{heroIdx, seatIdx}` when a hero stands at a held town with garrison troops, so `fitExpedition(..., fullMobilize=true)` picks up the garrison without attempting `setGarrisoned(..., true)` (which failed on unmergeable slots in `Shattered Odyssey` s1 `r43` d36). Also prevents `MoveResult::Stuck` on `AimKind::Enlist` from inserting the town tile into `stuckTiles_`, which had permanently blacklisted both held towns across days 37-39 (`+39,720` spent on army, hero army only `+6,922`).
- R169. Flow Repair 36 (`libs/planners/flow/`). Tracks `enlistedToday_` per `{hero, townTile}` (cleared on day rollover) so a hero runs `Kit` at a town once per day instead of spinning `enlist -> arrived` in place every round at `dist=0`, while leaving the town open to other heroes and future days. Also scales `TargetKind::Carry` target slots for the lead hero to `clamp(heldTowns, 1, 3)` so multi-town empires can dispatch multiple couriers in parallel.
- R170. Flow Repair 37 (`libs/planners/flow/`). Replaces flat `TargetKind::Carry` reward `t * 0.35 * leadMight` with continuous relative-might concentration gain `t * clamp(leadMight / heroMight, 1.0, 2.0) * 0.55` (strictly below `Station`'s `1.15` so couriers still enlist towns first before carrying troops to the lead hero).
- R171. VCMI Battle Evaluation (`libs/sim/`, `libs/planners/flow/`, `plugins/vanguard/`). Adds pure-C++ `VcmiOdds` matching Nullkiller2's `isSafeToVisit` (`ours > safeAttackRatio * theirs`, default `1.1`) and `AINodeStorage::evaluateArmyLoss` (`min(1.0, (theirs / ours)^2)`), adds `FlowOptions::maxArmyLossRatio` (`0.25`, matching `nkai-settings.json` `maxArmyLossTarget`, scaled by `heroPower / totalHeroPower` for non-rival fights when the player holds at least one town), and wires `VcmiOdds` into `FlowPlanner` in `VanguardAI.cpp` while leaving active combat to `BattleAI`.
- R172. External Dwelling NPV Valuation & Casualty Calibration (`libs/planners/flow/`). Replaces flat `giftWaiting(p) * 180.0` in `rawPlaceReward` with continuous per-unit access surplus `unitStrength * 0.25` (falling back to `180.0` when `unitStrength == 0`) over `available` units plus discounted weekly `growth * weeks` for unowned dwellings, preventing gross recruitment strength from ignoring gold cost and outscoring real casualties. Tightens `FlowOptions::riskAversion` from `1.0` to `2.0` and `FlowOptions::maxArmyLossRatio` from `0.25` to `0.12` so neutral fights whose quadratic `VcmiOdds::loss` underestimates real `BattleAI` melee trades (e.g. `golemFactory`, `cerberus`, `cloudTemple` losing `0.43x–0.92x` of enemy strength in Barren `r48`) are deferred until the hero outnumbers the guard comfortably.
- R173. Kingdom Troop Concentration (`CarrySource`, `libs/planners/kingdom/`). Pivots active optimization to `Kingdom` (already 3–3 on army, 4–2 on income, 4–2 on guards beaten vs `Nullkiller2` across 3 held-out maps × 2 seats, `<= 1,535 ms/turn`, zero hardcoded `day <= N` thresholds) after `FlowPlanner` trailed `Kingdom` on both `Barren s0` and `ppmap144 s0` despite passing all `Flow*` checks. Adds `CarrySource` proposing `AimKind::Carry` strictly from weaker heroes to the strongest lead hero (`outranks`), valued continuously by `hero.strength * GoldPerStrength * (hero.strength / leader.strength)` plus any territory gate unlocked by combining armies, preventing ping-pong by construction and scaling down empty scouts without threshold guards. Dispatches `game.carry(aim.hero, aim.target)` inside `Kingdom::march()` and bans the `(hero, target, tile)` pair on arrival for the remainder of the turn.
- R174. Kingdom Conversion Fixes (`libs/domain/`, `libs/planners/kingdom/`, `plugins/vanguard/`). Diagnosed from `r51-s0` full-game logs (`ppmap144`: 39/39 stuck aims were zero-cargo `Carry`; `barren`: lead hero ping-ponged between dwellings `4341` and `4358` after full slots prevented recruitment; enemy heroes were invisible to `Kingdom`). Adds `cargoStrength` and `carriesArtifacts` to `domain::Hero` so `CarrySource` skips single-stack couriers and values transfers by movable cargo. Remembers failed `Enlist` arrivals in `Kingdom` keyed by `(hero, dwelling)` until that hero's strength changes. Adds `PrizeKind::Hero` for exposed enemy heroes outside towns and applies zero-sum denial (`2x` daily value) for enemy `PrizeKind::Town` captures in `Yield::prize()`.
- R175. Kingdom Fight Margin, Explore Cap, and General XP (`libs/planners/kingdom/`, `plugins/vanguard/`). Diagnosed from `r52` duels (`duel201-s0` L d25, `duel205-s0` L d63, `duel206-s1` L d15, `barren-s0` d40): `StrengthForecast(1.5)` accepted neutral fights with 41-71% actual losses (`8849/13188` on `duel205-s0`, `1968/2776` on `duel206-s1`); `ExploreSource` multiplied starting-zone prize density by up to 121 unseen tiles (`worth 29k-44k` for 6-7 day walks leaving home undefended on `duel206-s1`); hardcoded `day >= 15` forced 6/6 gold chests on `barren-s0` (`L2` vs `L11`) and `duel205-s0` (`L4` vs `L9`). Raises `makeKingdom()`'s `StrengthForecast` margin from `1.5` to `2.0`, caps `ExploreSource` per-tile worth at `2 * unseenPerTile`, and removes the `day >= 15` gate so the general picks XP whenever liquid gold covers the chest's gold value (`>= 1500`).
- R176. Kingdom Cross-Round Target Reservation (`libs/planners/kingdom/`). Diagnosed from `r53` `duel201-s0` logs (days 51-64): `post()` deduplicated targets only within a single round, so once a hero went `OnTheWay` and entered `excluded`, the next round of the same turn forgot that target and sent 2-3 heroes marching 3-6 days toward the exact same mine (`1126`, `1331`, `1047`, `997`, `1340`) or explore tile. Tracks `reserved` target keys `(kind, target, tile)` across rounds of a turn in `Kingdom::march()` for every non-`Carry` aim that returns `MoveResult::OnTheWay`, keeping couriers free to converge on the lead hero while preventing duplicate walks.
- R177. Kingdom Linear Carry Valuation (`libs/planners/kingdom/`). Diagnosed from `r54` `duel201-s0` (8 retreats of un-grouped `3k-6k` heroes against a `19.8k-29.6k` enemy hero) and `duel202-s1` (all 3 surviving heroes at level 1 on day 125): `CarrySource` multiplied `cargo * GoldPerStrength` by `cargo / leader->strength`, so reinforcing a `100k` main hero with `10k` troops scored only `500` gold (far below flagging a `14,000` mine). Since `R174` already skips single-stack scouts via `cargoStrength`, removes the `cargo / leader->strength` factor so `CarrySource` scores on the same `cargo * GoldPerStrength` scale as `GatherSource`.
- R178. Kingdom Lead Hero Stability by Level (`libs/domain/`, `libs/planners/kingdom/`, `plugins/vanguard/`). Diagnosed from `r55` `duel205-s0` logs: `outranks()` ranked heroes strictly by raw `strength`, so couriers picking up town troops repeatedly took over as the `Carry` receiver (`1868 -> 1957 -> 1975`), fragmenting XP and artifacts across three `L4` heroes instead of snowballing one main hero. Adds `level` to `domain::Hero` (filled by `VcmiGame`) and orders `outranks()` by `(level, strength, -id)`.
- R179. Kingdom Enemy-Hero Town-Threat Denial (`libs/planners/kingdom/`). Diagnosed from `r56` `duel202-s1` (1.24M vs 0 army at day 200 after recapturing town `1147` three times because weak enemy hero `1851` retook it while `1935` walked 6 days to a `3,510`-gold dwelling) and `duel201-s0`/`duel205-s0`/`duel206-s1`. `CollectSource` now adds a continuous threat-denial value `max_{T: enemy beats garrison} (horizonDays * 2000) / (1 + chebyshevDist(enemy, T))` for visible enemy heroes (`PrizeKind::Hero`, `Owner::Other`) so strong heroes intercept threats to owned towns instead of leaving them exposed.
- R180. Kingdom Exact Regroup Carry Valuation (`libs/domain/`, `libs/planners/kingdom/`, `plugins/vanguard/`). Diagnosed from `r57` held-out duels (`s207`-`s212`, `11-96` stuck carries per game; e.g. `s210` hero `1696` chased leader `1695` 13 times handing off `0` troops because `1695` held 7 full stacks stronger than `1696`'s stacks, then immediately handed `24,703` troops and `2` artifacts to `1763` once `1695` fell). Adds `stacks`, `keepSlot`, and `armySlots` to `domain::Hero` (filled by `VcmiGame`). `CarrySource::propose` now runs `vanguard::regroup()` when both heroes carry stack data, bids the actual net strength gained by the leader, and skips the carry when `netGain <= 0` and no transferable artifacts remain.
- R181. Kingdom Continuous Enemy-Hero Danger Field (`libs/planners/kingdom/`). Diagnosed from `r58` held-out duels (`s207`-`s212`): `R180` cut `carry_stuck` from `256` to `6` (-97.7%), exposing that every lost game suffered `0-2` attacker losses vs `20-159` defender losses (including `10-36` midgame army losses of `15k-97k` strength against NK2's stronger main hero). `Kingdom::march` now applies a continuous potential-field delta `enemyDanger(hero, tile) = max_{E beats hero} (hero.strength * GoldPerStrength) / (1 + chebyshevDist(tile, E))` relative to `hero.tile` across all proposed aims so outnumbered heroes evade stronger visible enemy heroes instead of walking into them.
- R182. Kingdom One-Sided Danger Penalty & Carry Rank Fallback (`libs/planners/kingdom/`). Diagnosed from `r59` held-out duels (`s207`-`s212`): `R181` cut `lost_ours` by 47-66% (`207-s0`: `1326k->704k`, `211-s0`: `2267k->908k`, `209-s0`: `299k->102k`), but its `here - there` worth bonus inflated tiny nearby collects (`0.18d` -> `worth 56k`), pulling heroes away from army consolidation and causing earlier collapses. Removing the `here - there` inflation keeps the pure `there > here` risk penalty, and `CarrySource::propose` now falls back down the hero rank order to the highest-ranked receiver that gains net strength from `regroup()` (or receives artifacts) when the #1 leader's slots are full of stronger stacks.
- R183. Kingdom Fair-Match Danger Test & 1.3x Battle Margin (`libs/planners/kingdom/`). Diagnosed from `r60` (`2/12` wins, `att_L=0` across all 12 duels): `enemyDanger` reused the `2.0x` attack forecast, treating weaker enemy heroes (e.g. `201k` vs our `400k`) as lethal predators and paralyzing our main army (`214-s1` had `417k vs 319k` at d70 yet took 0 moves on days 69-70 in `6-9 ms`). Likewise `206-s1` (`11k`) refused to retake an enemy-held town (`6.6k`) before the 7-day townless clock ran out. `enemyDanger` now treats an enemy hero as a predator only when `ownGuard > hero.strength`, and `makeKingdom()` lowers `StrengthForecast` margin from `2.0` to `1.3`.
- R184. Restore 2.0x Battle Margin with Fair-Match Danger (`libs/planners/kingdom/`). Diagnosed from `r61` (`R183`): the fair-match `enemyDanger` check (`ownGuard > hero.strength`) lifted survival across eval maps (`201`: 53->99, `202`: 104->150, `205`: 106->WIN d74, `206`: 23->76, `213`: 42->129) and won `212-s1` (d111), but lowering `StrengthForecast` from `2.0` to `1.3` pushed attacker defeats from `0/12` (`r60`) to `7/11` (`r61`) and `hero_lost` from `1/6` to `9/6` on held-out seeds. Restoring `StrengthForecast(2.0)` while keeping the fair-match `enemyDanger` separates attack-commit safety margin from retreat-threat detection.
- R185. Prioritize Frontline Towns by Enemy-Hero Threat (`libs/planners/kingdom/`). Diagnosed from `r62` (`R184`, `2/10` finished wins): `stats.csv` shows Vanguard matches or leads NK2 in army and exploration at day 14 in 5 of 6 duels, then loses town count and income between days 14 and 42 (`209-s0` `hero 1823` spent days 23-39 ping-ponging empty town `1292` while `Outlay::hires` and `Outlay::garrisons` spent gold in arbitrary `byId` order). Both `Outlay::hires` and `Outlay::garrisons` now sort towns by descending enemy-hero threat `max(ownGuard / (1 + dist))` with `id` as tie-breaker, directing reinforcements and new heroes to threatened frontline towns first.
- R186. Hire at Safest Town & Continuous Lanchester Danger (`libs/planners/kingdom/`). Diagnosed from `r63` (`R185`, `0/3` finished on `208-s1, 209-s0, 210-s1` vs `r60`'s `2/4` wins on the same seeds): sorting `Outlay::hires` by descending threat spawned naked level-1 heroes directly at threatened frontline towns where NK2 immediately killed them (`210-s1`: `115` hires / `287.5k` gold burned vs `32` in `r60`'s win; `esc=58` vs `12`). Meanwhile `R184`'s binary cliff (`ownGuard > hero.strength`) ignored `0.5x-0.99x` enemy heroes entirely, doubling escapes and halving neutral battles (`208-s1`: `27/65` vs `40/39`). `Outlay::hires` now sorts by ascending threat (`bySafe`) while `Outlay::garrisons` keeps descending threat (`byThreat`), and `enemyDanger` replaces the binary cliff with continuous Lanchester-square risk `min(1, (ownGuard / hero.strength)^2)`.
- R187. Recruit Army Before Rehiring Extra Heroes (`libs/planners/kingdom/`). Diagnosed from `r64` (`R186`, `0/4` held-out despite matching NK2 dead-even at d70 on `208-s1`: `436k vs 447k`, `3/3` towns, `0.64 vs 0.61` explored, `esc=4`): `Outlay::hires` ran before `march`, `builds`, and `garrisons` and unconditionally spent every 2,500g rehiring dead scouts up to `cap = 8`, starving army recruitment to `0g` for 22 straight days (`208-s1`: `87` hires / `218k`, `210-s1`: `236` hires / `590k`, `209-s0`: `122k` tavern fees vs `102k` army gold!). Matching `chooseBuild`'s existing `spare` pattern, `Outlay::hires` now reserves the cost of all unbought town recruits before paying for additional heroes when `count > 0`, and `Outlay::garrisons` holds `hireCost` only when `heroes == 0`.
- R188. Do Not Hire Extra Heroes at Exposed Towns (`libs/planners/kingdom/`). Diagnosed from `r65` (`R187`, `3/12` wins + `1` dominant `4/2` draw): every winning or drawing game had `hires <= 34` and `h/a <= 0.15`, while the largest outspend losses still bled gold on multi-hire rehire loops (`215-s0`: `166` hires / `415k` gold, `48` multi-hire days, `d61+ = 135` hires, `PvP 11-168`; `202-s1`: `101` hires / `252k`; `210-s1`: `72` hires / `180k`). `Outlay::hires` now skips towns where a visible enemy hero on the same layer exceeds `town.garrisonStrength` when `count > 0`, while still allowing emergency hiring when `count == 0`.
- R189. Fallback From Danger-Paralysis Instead of Freezing (`libs/planners/kingdom/`). Diagnosed from `r66` (`R188`, `0W 2D / 8`): `R188` slashed tavern rehire bleed (`215-s0` `166 -> 24`, `202-s1` `101 -> 9`, `210-s1` `72 -> 26`), flipped `202-s1` PvP from `39-122` to `42-24`, and exposed `6–49` completely idle 1-round turns per game (`idle_1r`). Subtracting `there - here` scaled by full `heroValue` from `aim.losses` pushed all aims to `rate() <= 0.0`, which `rank()` erased so threatened heroes froze on their tiles instead of moving. `Kingdom` now tracks aims that were profitable before the `enemyDanger` penalty (`aim.rate() > 0.0`) and assigns any idle hero its highest post-danger `rate()` unreserved aim from that set after `post(rank(...))`.
- R190. Value Destroying Enemy Hero Armies (`libs/planners/kingdom/`). Diagnosed from `r67` (`R189`, `2W 0D 10L / 12`): across all 12 games Vanguard leads NK2 at day 28 (`64.8k/62.8k` army, `2.25/2.00` towns, `5.42/4.83` heroes, `7.6k/7.0k` income) and even dominates day 42 on `207-s0` (`T=4/2, Neu=35/34, L=9/7, exp=0.61/0.47`) and `215-s0` (`179k/71k` army, `T=3/1`), yet still loses because `Yield::prize` returns `0.0` for `PrizeKind::Hero && owner == Owner::Other`. Without crediting the destroyed enemy army, `CollectSource` assigns negative net rate to beatable enemy heroes away from unguarded towns and sends main armies to collect small chests instead. `CollectSource::propose` now adds `prize.ownGuard * GoldPerStrength` to `aim.worth` for visible enemy heroes (still gated by `StrengthForecast(2.0)`).
- R191. Lower Kingdom Battle Margin to 1.5x Default (`libs/planners/kingdom/`). Diagnosed from `r67` (`R189`, `2W 0D 10L / 12`) and `r68` (`R190`, `0W 2D 9L 1TO / 12`): Vanguard matched NK2 dead-even at day 28 (`arm=64.8–70.3k` vs `62.8–70.1k`) yet lost 100% of games where `Neu < NK2` (21/21) and won 100% where `Neu > NK2` (2/2), while lagging at 0.43x–0.46x NK2's `TotalExperience` by day 42 and getting trapped at `Neu=1/70` (`0.08` explored) on `216-s1`. `makeKingdom()` now uses `StrengthForecast(1.5)` (the class default in `judgement.h`, capping estimated Lanchester losses at 25.5% instead of 13.4% at `2.0x` and avoiding `R183`'s `1.3x` `att_L` spike at 36.1%).
- R192. Rank Carry Receivers by Delivery Rate (`libs/planners/kingdom/`). Diagnosed from `r69` (`R191`, `1W 2D 9L / 12`): only 207 of 892 carry aims arrived (`23.2%` completion, `77.0%` empty handovers), and 66 of 68 PvP losses in days 1..45 were defending engagements where NK2's main hero caught lone L1/L2 couriers carrying `20k–43k` (`12%–24%` of total army) after they chased a distant highest-ranked leader (`4.26d -> 4.34d -> 4.54d` or switching to `7.66d`). `CarrySource::propose` now scores every reachable higher-ranked receiver with positive net `regroup` gain (or artifacts) and picks the highest `rate()` (ties broken by `outranks`), enabling emergent hero chains toward nearby stronger heroes instead of aborting or marching across the map.
- R193. Dispatch Carry Aims Before Receivers and Replan Fed Receivers (`libs/planners/kingdom/`). Diagnosed from `r70` (`R192`, `2W 0D 4L / 6` on `s207..s212`): `80.3%` of `Vanguard carry:` handovers (`539/671`, and `294/330` in `211-s0`) still ended with zero troops and zero artifacts delivered because `Kingdom::march` dispatched `posted` strictly by `rate()`, letting higher-rate receivers walk away before their courier attempted delivery and leaving arriving receivers to execute stale pre-handover aims. `Kingdom::march` now orders `posted` with a stable topological pass so `AimKind::Carry` aims execute before their receiver's aim (with cycle fallback), and skips a receiver's remaining pre-handover aim in the same round after a `Carry` arrives so the next round re-plans the receiver with its new army.
- R194. Credit Carrying Army That Unlocks Beating an Enemy Hero (`libs/planners/kingdom/`). Diagnosed from `r71` (`R193`, `2W 0D 9L / 11`): on `208-s1` d64, Vanguard had 394k combined army across three heroes (`1886` 197k, `1896` 116k, `1952` 81k) within 8 tiles of NK2's 293k main hero (`2025`), yet `CarrySource::propose` only credited unlocking static `situation.land.gates` and gave zero credit for unlocking fights against `PrizeKind::Hero && Owner::Other`, so `1952` walked off to collect a minor prize while NK2 killed each hero in isolation. Extracted `enemyHeroWorth()` from `CollectSource::propose` and added the matching unlock check in `CarrySource::propose` when `candidate->strength` loses to an enemy hero but `candidate->strength + candidateCargo` wins under `forecast.meet()`.
- R195. Remove Hard `gain * 4 < hero.strength` Cliff in `GatherSource::propose` (`libs/planners/kingdom/`). Diagnosed from `r71` and `r72` `216-s1`: Vanguard recruited level-5 and level-6 troops into its starting town (`town 1542`) on day 50 with four idle heroes trapped in the starting zone, yet `GatherSource::propose` discarded every gather aim whose gain was under a quarter of `hero.strength`, freezing the kingdom for 50+ days. Removed the hardcoded cliff so gathering competes purely on value per day and gate-unlock credit.
- R196. Measure `enemyDanger()` Distance in Days via `hero.traits.pace` (`libs/planners/kingdom/`). Diagnosed from `r72` battle logs: Vanguard lost almost every hero on defense (`atk=0/def=44` in `205-s0`, `atk=0/def=59` in `207-s0`, `atk=0/def=27` in `208-s1`, `atk=1/def=26` in `209-s0`, vs `atk=1/def=8` in `217-s0` where Vanguard reached `T=4/1` and `1006k` vs `792k`). Dividing by raw tiles `1 + dist` treated an enemy 8 tiles away (half a day's march) as 9x less dangerous than an adjacent one, letting main armies walk into one-turn NK2 snipes. Converting distance to `dist / pace` prices threat risk in days with no magic thresholds.
- R197. Expose `Obj::GARRISON` and `Obj::GARRISON2` in `VcmiGame` (`plugins/vanguard/`). Diagnosed from `r74` `216-s1` (also `Neu=1` in `r72`/`r73`): `hero 1832` sat inside `town:dungeon` at `12,5,0` accumulating `253k` army for 84 days behind a `garrisonVertical:normal` at `14,10,0` until Nullkiller2 broke it from the outside on day 84. `Survey.cpp` already exposed armed hostile garrisons as `monster` gates, but `VcmiGame.cpp` ignored `Obj::GARRISON`/`Obj::GARRISON2`, leaving hostile armed garrisons absent from `guards` and friendly/empty garrisons marked `Ground::Blocked`. Register hostile armed garrisons in `guards`/`guardAt` and `monsterAt()`, set `view.ground = Open` for friendly/allied or empty garrisons, and populate `view.guard` from `guardAt[pos]`.
- R198. Price `GatherSource` by exact `regroup()` net gain (`libs/domain/`, `libs/planners/kingdom/`, `plugins/vanguard/`). Diagnosed from `r75` dominant draws `207-s0` (`2534k/58k`) and `208-s1` (`2170k/69k`): heroes with full 7-slot armies repeatedly returned to own towns for leftover weaker stacks (`hero 1839 gather 1088 worth 75588 -> 67413 in 0.00 days`, `hero 1907 gather 1537 worth 135610 -> 126687 in 0.00 days`, then walking 7 days to `1333`) because `GatherSource::propose` used raw `town.garrisonStrength`. Add `Town::garrisonStacks`, fill it in `VcmiGame::townOf` when there is no garrison hero, and reuse `regroupNetGain()` in both `GatherSource::propose` and `CarrySource::propose` (same origin fix as `R180`).
- R199–R200 reverted (`r77`/`r78`). Adding `hiddenTownWorth * (count / totalUnseen)` in `ExploreSource::propose` regressed matched 12-game win count from `5W 3D 4L` (`r76`) to `1W 2D 9L` (`r78`: wave-1 duel `0W 1D 5L`, held-out `1W 1D 4L`). Restored `ExploreSource::propose` to `R198`.
- R201 reverted (`r79`). Assigning `GatherSource` to courier heroes starved the main hero in early game (`0W 2D 4L / 6` held-out vs `2W 2D 2L / 6`).
- R202 reverted (`r80`). Persisting `OnTheWay` aims in `Kingdom::committed` without full invalidation regressed matched 12-game result from `5W 3D 4L` (`r76`) to `3W 1D 8L` (`r80`).
- R203. Bound `townExposed` by one day's march (`libs/planners/kingdom/`). `R188`'s `townExposed` checked `prize.ownGuard > town.garrisonStrength` across the entire map layer with no distance check, locking Vanguard at `H=1` for 30–100 straight days in `207-s0`, `208-s1`, `211-s0`, and `209-s0` once any strong enemy hero existed. `Outlay::hires` now takes `enemyReach` (supplied by `Kingdom::takeTurn` as the max `hero.traits.pace` in tiles/day) and marks a town exposed only when a stronger enemy hero on the same layer is within `enemyReach` Chebyshev tiles.
- R204 reverted (`r82`). Making `enemyDanger` symmetric (`else if(there < here) aim.worth += (here - there)`) won `3W 0D 3L / 6` on held-out (`s201, s203, s204`) but collapsed `0W 0D 6L / 6` on wave 1 (`3W 0D 9L / 12` vs `R203`'s `4W 2D 6L / 12`; `202-s1` flipped from d105 W to d193 L with `def=0/185`). Restored `R203`.
- R205. Evaluate town sieges with VCMI's `CCreatureSet::getArmyStrength(int fortLevel)` composition penalty (`libs/domain/`, `libs/planners/kingdom/`, `plugins/vanguard/`). In `r81` (`R203`), town sieges caused 7 of 13 total offensive losses (54%) and over 2x the losses of all 499 monster battles, including 100% wipes at `4.3x–9.6x` raw strength because `VcmiGame.cpp` only added `*1.10+500 / *1.20+1500 / *1.35+3000` to `prize.ownGuard` and ignored attacker flying/shooter composition. `Stack` now carries `flying` and `shooter`, `Prize` carries `fortLevel` (`0..3`), `VcmiGame.cpp` drops the ad-hoc additive fort bonus, and `siegeStrength(hero, fortLevel)` scales attacker strength by the exact VCMI formula (non-flying stacks divided by `fortLevel`, non-flying non-shooter stacks divided again by `fortLevel`) in `CollectSource::propose` and `Sketch::fight`. Empty towns (`ownGuard == 0`) remain free. On matched `r83`, town siege average losses dropped from `21.5%` (`6L`) to `12.3%` (`3L`) while captures rose from `81` to `110`.
- R206. Price permanent `Boost` rewards from their actual magnitude instead of a flat `500.0` gold (`libs/domain/`, `libs/planners/kingdom/`, `plugins/vanguard/`). Across `r83` held-out games on days 30–70, Vanguard's heroes trailed Nullkiller2 by nearly half in every stat (`lvl=3.5 vs 5.2`, `atk=2.4 vs 4.4`, `def=1.9 vs 4.1`, `pwr=2.7 vs 5.0`), losing equal-army battles such as `r83-201-s0` d67 (`288k` lost to `59k`). `Prize` now carries `primaryPoints` and `experience`, `VcmiGame.cpp` extracts primary stats, XP/levels, Pandora's Box resources, artifact prices, and creature AI values from `CRewardableObject`, `Yield::prize` prices XP at `1.5` gold/XP (matching Heroes III Treasure Chests), and `CollectSource::propose` prices primary stats proportionally to `hero.strength` (`500 + primaryPoints * 0.05 * hero.strength * GoldPerStrength`). On matched 12 games (`r84`), Vanguard scored `6W 1D 5L` (`3W 1D 2L / 6` held-out with wins on all 3 held-out maps, `3W 0D 3L / 6` wave-1) vs `r81` `4W 2D 6L / 12` and `r83` `2W 2D 7L / 11`.
- R207. Surface guarded `CRewardableObject` sites (Dragon Utopia, Creature Banks, Crypt, Griffin Conservatory, guarded Pandora's Box) as `PrizeKind::Boost` with `ownGuard` (`plugins/vanguard/`). Previously `isBoost` returned `false` whenever `!reward.guards.empty()`, so Vanguard visited zero Dragon Utopias, Creature Banks, and guarded Pandora's Boxes across all `r83` held-out games. `Foes::strength` now accepts `std::vector<vanguard::Troop>`, `VcmiGame::prizeOf` skips `rewardable->wasVisited(player)`, sets `ownGuard` to the maximum guard strength across guarded `EVENT_FIRST_VISIT` entries, and averages numeric rewards (`resources`, `primaryPoints`, `experience`, `grantedArtifacts`, `creatures`) across those entries so multi-tier banks are neither ignored nor over-credited. On matched 12 games (`r85`), Vanguard scored `5W 3D 4L` (`1W 2D 3L / 6` held-out, `4W 1D 1L / 6` wave-1, fewest losses of any batch at 4/12, matching `r84` at `6.5/12 = 54.2%`). On 6 unseen games (`s206, s213, s214` swapped), Vanguard scored `2W 1D 3L` (`7W 4D 7L / 18 = 50.0%` total across 9 maps, 0 turns over 18s).
- R208. Rejected (reverted): replacing `StrengthForecast::meet` loss share `1 - sqrt(1 - ratio^2)` with `ratio^2` lowered RMSE on `r84`/`r85` wins (`0.1208 -> 0.1116`), but collapsed matched 12-game `r86` results from `54.2%` (`r84` `6W 1D 5L`, `r85` `5W 3D 4L`) to `25.0%` (`3W 0D 9L`; `2W 0D 4L / 6` held-out, `1W 0D 5L / 6` wave-1) by over-penalizing mid-range fights (`r = 0.5–0.7`) and yielding map tempo to Nullkiller2. Code restored to `1 - sqrt(1 - ratio^2)`.
- R209. Rejected (reverted): pricing hero replacement cost (`hireCost`) into `enemyDanger` and enforcing `!townExposed` when `count == 0` tied `r87` held-out (`1W 2D 3L / 6`, including a d57 win on `204-s0`, though hires only dropped `217 -> 179` and retreats rose `89 -> 104`) and regressed wave-1 from `4W 1D 1L` (`r85`) to `1W 0D 3L` (2 canceled after 420s), while `r87-209-s0` stayed at `43` hires because `enemyReach` defaults to `1.0` when `heroes == 0`. Code restored to `R207` (`5385ef2`).
- R210. Stop forcing negative-rate danger fallbacks, stop double-counting the target enemy hero in `enemyDanger`, and charge full exponential threat exposure when stepping closer (`libs/planners/kingdom/src/kingdom.cpp`). Across 17 finished 4v4 XL games against Nullkiller2 (`0W 17L`), Vanguard lost `92.9M` (`86.1%` of all losses) in `def_vs_hero` battles (`19W 4,022L`, `3,849` below `0.50` ratio) while attacking enemy heroes only `559` times (`96.2%` win rate). `Kingdom::march` previously collected aims pushed to `rate() <= 0.0` by `enemyDanger` into a `fallback` list and executed them anyway, called `enemyDanger` without excluding `aim.target` (double-counting an attacked enemy hero at `dist = 0` on top of `CollectSource`'s `lossShare`), and only added the diluted marginal delta `there - here` with `1 / (1 + distDays)` decay so weak heroes still walked into lethal range for small chests. Removing `fallback`, passing `ignoreHeroId` for `AimKind::Collect`, switching decay to `exp(-max(0, distDays - 1) * 2)` (full risk inside one turn's reach, rapid decay beyond), and charging `there` when `there > here` keeps threat avoidance continuous, parameter-free, and quiet at long range while refusing steps into immediate lethal reach.
- R211. Discount `aim.worth` by survival probability `(1 - pLose)` when `enemyDanger` rises (`libs/planners/kingdom/src/kingdom.cpp`). In `R210` `seed-1001..1003`, Vanguard still lost main armies (`red hero 6989` `49k` at d42 taking `open 7082` worth `159,729`g, `red hero 6909` `88k` at d58 taking `collect 7039` worth `44,464`g) because `heroValue` (`0.5 * hero.strength`) was smaller than the undiscounted reward of a town or gate, leaving `aim.rate() > 0` even at `pLose = 1.0`. `enemyDanger` now returns `{risk, loss}` where `risk = pLose` of the highest-loss threat, and `Kingdom::march` scales `aim.worth *= (1.0 - there.risk)` alongside `aim.losses += there.loss` whenever `there.loss > here.loss`, matching expected value `(1 - p) * reward - p * loss` with no threshold constants.
- R212. Evaluate `enemyDanger` at the hero's estimated turn-end tile as well as `aim.tile` (`libs/planners/kingdom/src/kingdom.cpp`). In `R211` `seed-1001..1003`, 16 of the top 18 `def_vs_hero` losses (`>= 50k`) happened `on the way` to a multi-day target (`1.26–8.89` days away), because `enemyDanger` only checked the far `aim.tile` and missed enemy reach at the tile where the hero ends today's turn. `stepTile` linearly interpolates from `hero.tile` to `aim.tile` by `1.0 / aim.days` when `aim.days > 1.0` on the same layer, and `Kingdom::march` applies the higher-loss danger between `aim.tile` and `stepTile` with no new thresholds or parameters.
- R213. Section 3 `View` and `Kingdom::march`. Expose `View::turnEndTile(ObjectId hero, Tile to)` so `Kingdom::march` evaluates `enemyDanger` at the pathfinder's actual turn-end tile instead of a straight-line interpolation (`libs/domain/`, `libs/planners/kingdom/`, `libs/bridge/`, `libs/testing/`, `plugins/vanguard/`). `R212`'s straight-line `stepTile` missed obstacle detours, cross-layer teleports, and partial remaining movement points (for example `seed-1003` blue hero `7103` on d44 aiming north-east `95,123 -> 108,92` but ending south-east at `98,127,0`). `VcmiGame::turnEndTile` reuses the cached `CPathsInfo` from `daysTo` and walks `theNodeBefore` back to the last `turns == 0` node matching `VcmiGame::walk`, `ScriptedGame`, `Stage`, and `Sketch` return their exact pathfinder turn-end tiles, and `Kingdom::march` keeps `stepTile` only as a fallback when `turnEndTile` returns `std::nullopt`.

Lookups resolved:

- L1. VCMI loads an AI only from its own `AI` library folder. A mod cannot carry one. The
  `--ai` option is declared and never read (`clientapp/EntryPoint.cpp:155`). The arena patch
  wires it to seats, so two AIs can share a game.
- L2. Yes. The server keeps one record per player per day and can write them as CSV
  (`lib/gameState/GameStatistics.cpp`). Only a chat command triggered the write.
- L3. A game runs with no window. It never stops: nothing sets the flag the headless loop
  waits on (`clientapp/EntryPoint.cpp:394`). The arena patch ends the process at a day limit
  or at the first win and writes the CSV.
- L4. See R2. The stock AI does the same (`AI/Nullkiller2/AIGateway.cpp:524-540`).
- L5. The game's pathfinder gives, per hero and tile, the days to reach it. A path ends on
  the guard's tile, marked as a battle. Land behind the guard is not reached through it
  (`lib/pathfinder/PathfindingRules.cpp:300-310`).

Parts:

| Part | Verdict | Where |
|---|---|---|
| Sight | New. The game's view arrives through one adapter | `core/sight`, `plugin/` |
| Judgement | New | `core/judgement` |
| Intent | New | `core/intent` |
| Hands | New. The game's commands leave through the same adapter | `core/hands`, `plugin/` |
| Arena | Reshape. VCMI has the game, the seats and the daily records. It lacks the day limit, the seat choice and the series | patch on VCMI branch `arena`, `arena/` |

Concepts:

| Concept | Verdict | Note |
|---|---|---|
| Territory, Gate, Frontier | New | Built by a flood over the seen tiles. The game gives each tile's state and its guard |
| Prize | New | From the game's list of visible objects |
| Journey | Exists | The game's pathfinder. The test variant counts steps |
| Threat | New | Later slice |
| Forecast | Exists as a formula | The stock AI compares hero strength times army strength with the guard's strength. It is the first variant |
| Muster, Yield, Purse | New | |
| Bestiary | New | `core/bestiary`. The plugin fills it once from the game's creature list and keeps it for the match (`plugin/Foes`). The kingdom is rebuilt every turn, so what a lost attack taught lives beside it, not in it |
| Regroup | New | `core/regroup`. The plugin reads both armies, asks for the shifts and sends each as a split, a swap or a merge (`plugin/Troops`). It runs for a garrison taken, a garrison left and a meeting at a gate. A purchase with no free slot asks the same rule which stack to dismiss |
| Passage | New | `core/passage`. The plugin builds the floor from the walker's own paths, closes the tile of every hero of ours, names the tiles the target is entered from, and walks each asked hero to the first refuge it reaches this turn (`plugin/VcmiGame`). When an asked hero stays, the plugin stops asking and walks the walker to the tile Passage names behind it (R38). |
| Aim, Ranking, Posting, Outlay | New | |
| Errand, Order, Answer, Turn | New | The stock AI's query pattern is the domain fact behind R2 |
| Match | Reshape | VCMI's test-map start plus the patch |
| Scoreboard | Exists | VCMI's daily records |
| Series, Verdict | New | A script over matches |
| Traits | Reshape | The hero record held a strength and the move points left. It gains the tiles a day and the factor on army strength (`core/include/vanguard/types.h`) |
| Boon, Projection, Choice | New | `core/foresight` |
| Books | New | `core/books`. What a purchase, a sale and a guard's post do to a purse and a stock. The sketch and the scripted map of the tests both keep their accounts by it, so the two cannot drift |
| Sketch | New | `core/foresight`. The scripted map of the tests is a second game with its own rules. The Sketch is not built on it, because a test map invents its facts and a sketch copies them |

What the existing system has that the design lacks:

- A battle AI. Out of scope by decision.
- Markets. Outlay sells through them since R18.
- Hero levelling choices, artifacts and spells. Revised by R19: the design missed a concept
  here. Each is weighed by Foresight. The stock AI scores each skill from a table per hero
  role. That table is the rule-per-case shape claim 7 rejects.
- The stock AI's danger cache and its tile-by-tile path store. Waste here, by F8's pattern.

Claims against the existing system: the stock AI follows claims 1 to 6. The design follows
1, 2 as revised and 6, and rejects 3 and 4.

## 5b. What must not move

| Receiver | Gets today | Enforced by | Before | Holds when |
|---|---|---|---|---|
| The player's installed game, saves and settings | Untouched files | The arena mounts them read-only | No write | No write |
| A stock AI in the patched build | Plays as in 1.7.5 | Nothing | Slice 0 measures its scoreboard | The patch acts only when an arena option is given |
| The person waiting on a turn | A stock turn takes 1 to 18 seconds | The Turn's budget | 1 to 18 s | Our turn stays under 18 s |
| The machine's other work | Cores and memory | Nothing | Slice 0 measures a match's time and memory | One match at a time, under 4 GB |

| The kingdom's standing against the stock seats | Army share 0.99, 1.29 and 0.98 at days 14, 24 and 28 on the first map (R22) | Nothing | Measured, `runs/series-onescale` | No share falls by more than 0.2, the spread of a series mean (added, R19, revised, R22) |

The second row is kept on purpose: the patch reads only its own options. Foresight spends
from the third row. Each projection is timed, and the time is written to the log beside the
pick. The fifth row is kept on purpose too: counting skills in a hero's strength changes
which fights the live kingdom takes, so S7 re-reads it.

## 6. Slices

- S0. Referee. Two stock AIs play to day 28 with no window, and the scoreboard prints.
  Touches Match and Scoreboard. Done when a match on the generated 180 map and on one
  corpus map each print weekly rows per seat, and the match's time and memory are known.
- S1. Seat. Our AI sits in a seat, ends each turn and answers every question. Touches Turn
  and Answer. Done when a 28-day match with our AI in one seat ends with no hang.
- S2. Collect. A hero walks to the free prizes of its home land. Touches Territory, Prize,
  Journey, Yield, Ranking, Posting, Errand and Order. Done when our seat's resources and
  mines at week 2 exceed the same seat under the empty AI, and the core's tests pass with
  no game.
- S3. Open. The kingdom buys troops and buildings, and a hero fights the guards the forecast
  says it beats. Touches Gate, Frontier, Forecast, Muster, Purse and Outlay. Done when by
  week 4 our seat has won a fight against a guard and seen more of the map than the stock AI
  from the same seat, on both maps.
- S4. Spread. More heroes, town captures, exploration past the first gate.
- S5. Verdict. A series with seats swapped against the stock AI, then against the stock AI
  with Boost AI.
- S6. Defend. Threat and the answer to it.
- S7. Level-up. A hero offered two skills takes the one whose projection leaves the kingdom
  worth more. Touches Traits, Boon, Sketch, Projection, Choice and Answer. Done when the
  core's tests show a hero with a long free road ahead taking pace and a hero just short of
  a rich guard taking might, and a series logs each pick with its time.
- S8. Spell. Town Portal is one more way to travel in the Sketch, open only when the hero
  knows the spell and has the mana. Wisdom, the magic school and the mage guild then gain
  worth through projections that reach it.
- S9. Set. A boon that applies once every part of a set is held. A part then has worth
  before the set is complete.
- S10. Build order. The town's next building is chosen by projecting the whole kingdom.

Each done-when also re-reads the rows of 5b: the mounts stay read-only, the longest turn of
our AI stays under 18 seconds, and the match stays under 4 GB.

## 7. Assumptions

- A1. Boost AI's advantage can be given to some seats only. Decided: S5 plans a mixed match.
  Basis: none. VCMI has a per-player handicap, and the mod edits the difficulty table for
  every AI. If wrong: Verdict compares two matches against the same third opponent.
- A2. A 56-day match on a 180 map ends within half an hour. Decided: one match at a time.
  Basis: none until S0. If wrong: Series uses smaller maps or fewer days.
- A3. The seat's view of the game is the rule of fairness. Decided: R3. Basis: the stock AI
  has the same view. If wrong: Forecast must work from the size words a human sees.
- A4. The stock battle AI wins the fights a strength comparison says it wins. Decided:
  Forecast's first variant. Basis: the stock AI uses the same comparison. If wrong: the
  played-out variant moves forward from F4.
- A5. A day-limited score stands in for a win. Decided: Scoreboard and Verdict before S5 use
  weekly rows. Basis: the eight-week reading that started this work. If wrong: S5 plays to
  the end.
- A6. The game is not repeatable from a seed in an arena match. Decided: Series averages
  over maps and seats. Basis: none. If wrong: one match per pairing is enough.
- A7. The build made from source does not crash at headless start as the installed one
  did. Basis: none until S0. If wrong: S0 debugs the crash first.
- A8. Seven projected days separate a good offer from a poor one. Decided: S7 projects
  seven days per offer. Basis: none. A hero levels about once every three days in the
  first month. If wrong: Projection takes more days, and the turn budget sets the limit.
- A9. One hero played alone on the sketch ranks its offers as the whole kingdom would.
  Decided: S7 leaves the other heroes out, so every offer is over-credited alike. Basis:
  none. If wrong: the Sketch carries every hero, at several times the cost.
- A10. An effect the traits cannot state is worth nothing in S7: luck, morale, sight,
  rough ground, spell power, the magic schools. Decided: such an offer wins only a tie
  with another offer of its kind (revised, R21). Mana and the mage guild refill are played (R65).
  Basis: the invariant that a boon is never a guess. If wrong: each effect waits for the
  slice that plays its mechanism, as S8 does for spells.
- A11. A projection may price the unseen land as Yield does, per tile revealed. Decided:
  the sketch reveals open ground around the hero and Projection credits it. Basis: the
  live kingdom explores at the same price. If wrong: pace is over-credited on maps whose
  fog hides little.
- A12. A projection starts the hero on a full day. Decided: the day's leftover steps are
  not copied. Basis: the two offers start alike. If wrong: Traits carries the steps left.
- A13. A hero's pace is its day of movement on plain ground, in tiles. Decided: the
  plugin reads the land movement limit and divides by the cost of one plain step.
  Basis: the sketch walks one tile per step and knows no terrain. If wrong: rough ground
  is over-walked in every offer alike, and a terrain skill needs the sketch to carry
  the ground's cost.
