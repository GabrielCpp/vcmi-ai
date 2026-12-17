# Heroes III digest for the adventure-map AI

Sources, cited by page:
- P = Prima's Official Strategy Guide (file `HOMM_3_Guide.pdf`), printed page numbers.
- GS = GameSpot Unofficial Game Guide (file `Heroes_of_Might__Magic_3_Manual.pdf`), page numbers equal PDF pages.
- GS has no map-objects chapter. Object data comes from P Appendix B.
- P Appendix B lists guard types and reward types but no creature counts. Read counts from VCMI's data, not from here.
- The OCR of P tables is noisy. Only legible values are kept. Treat numbers as the original game's, and check VCMI 1.7.5 where it differs.

## 1. Movement and the map

- Hero movement points come from the slowest creature in the army (P p.97).
- Speed 3-4 gives 15 tiles, 5 gives 16, 6-7 gives 17, 8 gives 18, 9-10 gives 19, 11+ gives 20 (P p.97).
- Dropping one slow stack from the army can add a whole day of reach over a week.
- Logistics adds +10/20/30% movement (P p.25).
- Pathfinding lowers rough-terrain cost (P p.98). Cost per tile for none/basic/advanced/expert:

| Terrain | None | Basic | Adv | Expert |
|---|---|---|---|---|
| Dirt, grass, lava, subterranean, water | 100 | 100 | 100 | 100 |
| Rough | 125 | 100 | 100 | 100 |
| Sand, snow | 150 | 125 | 100 | 100 |
| Swamp | 175 | 150 | 125 | 100 |
| Cobblestone road | 50 | 50 | 50 | 50 |
| Dirt road | 75 | 75 | 75 | 75 |
| Gravel road | 65 | 65 | 65 | 65 |

- A hero's native terrain gets a bonus that Pathfinding does not stack on (GS p.117).
- Roads are worth routing along: a cobblestone tile costs half a grass tile (P p.98).
- Boarding or leaving a boat burns the rest of that day's movement (P p.98).
- A boat costs 1000 gold plus 10 wood at a shipyard. A town shipyard costs 2000 gold plus 10 wood (P p.98, 110).
- Castle, Fortress and Necropolis can build a shipyard on a shore (P p.110).
- Loose boats on the map are free. An enemy can use a boat you leave behind (P p.98).
- Navigation adds +50/100/150% movement on water. GS rates it almost useless (GS p.118).
- A whirlpool destroys half of the weakest stack, rounded up. Keep a lone level-1 stack as the victim (P p.99).
- The Sea Captain's Hat protects against whirlpools (P p.346).
- Monoliths: one-way (pink, tan, blue) and two-way (green, red, purple). Several exits mean a random one (P p.98).
- Subterranean gates lead to the nearest gate on the other level (P p.98).
- Town Portal and Dimension Door are the only other ways between levels.
- Fly and Dimension Door cross barricades and wandering monsters (P p.99).
- Mountains, forests and the map edge block movement (P p.96).
- Vision radius is 5 tiles. Scouting adds +1/2/3 (P p.96-97).
- The shroud is per player. The AI explores like a player and does not cheat on vision (P p.181).
- The last visiting hero flags a location (P p.99).
- A player with no town for 7 continuous days is eliminated (P p.99-100).
- Limits: 8 heroes per player, 7 troop stacks per hero (P p.8, 12).

## 2. Map objects

Source for the whole section is P Appendix B p.349-351 unless marked.

### 2.1 Income sites
- Gold mine gives 1000 gold per day.
- Ore pit and sawmill give 2 per day. Crystal cavern, gem pond, sulfur dune and alchemist lab give 1 per day.
- Mines pay daily. Flag mines before picking up loose resources, because a mine flagged a day earlier yields an extra day (P p.186-187).
- Resources matter mostly early, then gold does (P p.100).
- Abandoned mine: beat the troglodytes to bring it into production of a random resource.
- Windmill: 3-6 of one random resource other than wood or ore, once a week. A hero must visit each week (P p.100).
- Water wheel: 500 gold in week 1, then 1000 gold per week.
- Mystical garden: 50% 5 gems or 50% 500 gold, once a week.
- Campfire: 400-600 gold plus 4-6 of another resource, one time.
- Sea chest: 20% nothing, 70% 1500 gold, 10% 1500 gold plus an artifact.
- Skeleton holds an artifact 20% of the time. Warrior's tomb gives an artifact and costs -3 morale.
- Flotsam, wagon, shipwreck survivor and derelict ship are one-time pickups.
- Chests give gold or experience. Choose experience when the visitor is the general (P p.101).
- Loose artifacts and resources go to the first visitor.
- Cartographer sells the map for 1000 gold. Obelisks reveal the puzzle map.
- Pillar of fire and redwood observatory reveal about 20 tiles.
- Magic well restores spell points. Magic spring doubles them for a visitor (P p.62).

### 2.2 Stat and skill sites
- Once per hero: Garden of Revelation (+1 knowledge), Marletto Tower (+1 defense), Mercenary Camp (+1 attack), Star Axis (+1 power), Learning Stone (+1000 experience).
- Arena gives +2 attack or +2 defense.
- Library of Enlightenment may give +2 to a primary skill.
- School of War costs 1000 for +1 attack or defense. School of Magic costs 1000 for +1 power or knowledge.
- Tree of Knowledge grants a level, and may ask for gold and gems.
- University costs 2000 and teaches one secondary skill.
- Witch hut teaches a random skill, never Leadership or Necromancy. Visit with a secondary hero first, then keep the general's slot free (P p.101).
- Scholar teaches a skill or a spell, once.
- Shrines teach one spell of level 1, 2 or 3. The visitor needs Wisdom for level 3.
- Altar of Sacrifice trades creatures or artifacts for experience. Good heroes give artifacts, evil heroes creatures, neutral either.
- Send the hero who profits. A one-time stat site wasted on a scout is lost for the general.
- Experience sites help most when the hero is close to a level threshold.

### 2.3 Luck, morale and movement sites
- Temporary luck or morale: buoy, faerie ring, fountain of fortune, idol of fortune, mermaid, rally flag, swan pond, temple, fountain of youth, watering hole, oasis.
- Visit one just before a fight it would decide, since the bonus lasts until the next battle (P p.350).
- Movement bonuses: stables +6 for the week, oasis +8, watering hole +4, fountain of youth +4, rally flag +4, lighthouse +5 for ships (P p.350).
- Siren: lose 30% of each stack. Avoid with weak armies.
- Pyramid: fight 40 gold golems and 20 diamond golems for a level-5 spell, once, then -2 luck.

### 2.4 Creature banks (guard type to reward)
- Crypt: undead guards, artifacts and gold.
- Cyclops stockpile: resources.
- Dragon fly hive: wyverns join the winner.
- Dragon utopia: dragons guard treasure.
- Dwarven treasury: gold and crystal.
- Griffin conservatory: angels join.
- Imp cache: gold and mercury.
- Medusa stores: gold and sulfur.
- Naga bank: gold and gems.
- Derelict ship: water elementals.
- Shipwreck: wights.
- Banks do not refill on a clock. Clear each once.
- Counts and exact rewards are not in the sources. Use VCMI's data.

### 2.5 Dwellings and army sites
- Flag a dwelling and its creatures join the weekly growth for you to buy there.
- Dwellings of level 5+ creatures keep guards that must be beaten first (P p.101).
- Flagging a dwelling of a creature your own town makes adds production to that town (P p.101).
- Unbought creatures accumulate in a dwelling. Population rises weekly (P p.101).
- Refugee camp holds a random creature that changes each week.
- Hill fort upgrades base creatures. Blacksmith sells war machines.
- Elemental conflux dwellings are neutral dwellings for the elemental creatures.
- Garrisons hold troops. A hero can leave troops in a flagged garrison.
- Prison frees a hero. Tavern, den of thieves, black market and trading post follow the town buildings.
- Border guard and keymaster's tent open the matching gates. Seer's hut gives quests.

### 2.6 Wandering monsters
- Hostility 1 always joins. 2-3 may join for gold. 10 always fights. 4-9 depend on army strength, Diplomacy and same-town creatures (P p.102).
- Size words: Few 1-4, Several 5-9, Pack 10-19, Lots 20-49, Horde 50-99, Throng 100-249, Swarm 250-499, Zounds 500-999, Legion 1000+ (P p.102).
- The Visions spell shows the exact count and whether a troop joins (P p.66).
- Leave a monster that blocks an enemy route. Remove one that blocks yours (P p.188).

### 2.7 The grail
- Obelisks reveal the puzzle map, which shows the grail's spot.
- The grail lies within a 3x3 area at the map centre and never within 9 tiles of the edge (P p.103).
- The Grail building gives +50% creature growth and +5000 gold per day, one per player (P p.112).

## 3. Dwellings and growth

- Each creature generator produces on day 1 of each week (P p.110).
- Unrecruited creatures stay and stack up. Leave them in the town and recruit when a threat comes (P p.110, 191).
- Keep a gold reserve to buy them (P p.191).
- Citadel gives +50% production on the town's lowest dwelling. Castle gives +100% (P p.110).
- Fort is needed before any dwelling, Citadel before Castle. Castle costs 5000 gold, 10 wood, 10 ore (P p.110).
- Attack monsters and towns on day 7 before growth. A town taken on day 7 hands you its day-1 production (P p.188).
- Level 3 and 4 creatures are weak until stacks reach about 30. Stockpile them (P p.190).
- Heroes with creature specialties raise only low-level stacks, so they suit early starts (GS p.107).
- Growth artifacts, worn by a hero inside a town: Legs of Legion +5 level-2, Loins +4 level-3, Torso +3 level-4, Arms +2 level-5, Head +1 level-6 per week (P p.348).
- The sources do not name the combined Statue of Legion or Cloak of the Undead King. Take the pieces as the rule.
- Inferno with the Grail makes every week a Week of the Imp (P p.112).

## 4. Towns

### 4.1 Halls and gold
- Village hall 500 gold per day. Town hall 1000 (cost 2500). City hall 2000 (cost 5000, needs Town Hall, Blacksmith, Mage Guild I, Marketplace). Capitol 4000 (cost 10000, needs City Hall and Castle) (P p.108).
- Only one Capitol per kingdom (P p.108).
- Estates adds +125/250/500 gold per day to its hero (P p.21).
- A treasury or a gold hero (+350 per day) rivals a mine (GS p.107).
- Artifacts of income: Endless Purse +500, Bag +750, Sack +1000 per day (P p.346).

### 4.2 Mage guild
- Maximum guild level: Castle IV, Fortress III, Stronghold III, the rest V (P p.113, GS p.133).
- A guild offers 5 level-1, 4 level-2, 3 level-3, 2 level-4, 1 level-5 spells. The Tower Library adds one per level (GS p.134).
- A hero visiting a guild learns every spell he can and gets full spell points (P p.62).
- A spell book costs 500 gold at a guild (P p.62).
- Wisdom is needed for spells above level 2: basic for 3, advanced for 4, expert for 5 (P p.62).
- Without a guild level that carries it, a town type never gets some spells. Town Portal and Dimension Door are out of reach for Castle, Fortress and Stronghold (GS p.133-135).

### 4.3 Build order
- Fast capitol: D1 Town Hall, D2 Mage Guild I, D3 Blacksmith, D4 Marketplace, D5 City Hall, D6 Citadel, D7 Castle, D8 Capitol (P p.122).
- Balanced: D1 Town Hall, D2-3 dwellings, D4 Citadel, D5 Mage Guild, D6 Blacksmith, D7 Marketplace, D8 City Hall (P p.122-123).
- Decide the military or economic opening within two days, from nearby chests and resources (GS p.13-14).
- Do not over-build a town an enemy can take. Treat a captured town as a mine (P p.188).
- On a large map, develop a forward town.
- Fast routes to a top creature: Stronghold reaches the Behemoth in about 3 days, Fortress reaches wyverns in 2 days through the lizard den, Tower reaches nagas by week's end (P p.116-121).
- Full build costs in gold: Castle 95500, Rampart 80500, Tower 108500, Inferno 115000, Necropolis 102000, Dungeon 116000, Stronghold 91000 (GS p.38).
- GS town ranking: Castle, Dungeon, Rampart, Tower, Necropolis, Stronghold, Inferno, Fortress (GS p.38).
- Main resources: Castle wood and ore, Dungeon wood, ore and sulfur, Rampart wood, ore and crystal, Tower ore and gems, Necropolis ore and mercury, Stronghold wood, ore and crystal, Inferno mercury, Fortress wood, ore and sulfur (GS p.38).

### 4.4 Special buildings
- Resource silo gives 1 per day. Castle, Fortress, Necropolis, Stronghold: wood and ore. Dungeon: sulfur. Inferno: mercury. Rampart: crystal. Tower: gems (P p.112).
- Rampart Mystic Pond gives 1-4 random resources weekly.
- Dungeon Mana Vortex doubles a visiting hero's spell points. Academy of Battle Scholars gives +1000 experience once per hero. Portal of Summoning recruits from external dwellings.
- Fortress Cage of Warlords gives +1 defense once per hero.
- Inferno Order of Fire gives +1 power once per hero. Castle Gate teleports between Inferno towns.
- Tower Wall of Knowledge gives +1 knowledge. Lookout Tower and Library follow.
- Stronghold Hall of Valhalla gives +1 attack once per hero (GS).
- Necropolis Cover of Darkness, Skeleton Transformer and Necromancy Amplifier.
- Castle Stables give movement. Lighthouse helps ships. Brotherhood of the Sword gives morale.
- Blacksmith machine: Ballista in Castle and Dungeon, First Aid Tent in Fortress, Necropolis and Rampart, Ammo Cart in Inferno, Stronghold and Tower (P p.110).
- Marketplace trades always lose value. More marketplaces worsen the rate. Artifact merchants exist in Tower and Dungeon (P p.109-115).
- Tavern: hero costs 2500. Two heroes per tavern, one native to the town type. A retreated hero returns to the tavern until the week ends (P p.8-9).
- Thieves' guild reports grow with the number of taverns owned.
- Grail effects by town: Castle Colossus (+2 morale), Dungeon +12 power garrison, Fortress +10 attack and defense garrison, Inferno Week of the Imp, Necropolis Soul Prison and +20% necromancy, Rampart +2 luck, Stronghold +20 attack garrison, Tower Skyship with +15 knowledge garrison and a reveal of the map (P p.112-121).

## 5. Heroes

### 5.1 Growth
- Experience equals the hit points of defeated creatures (P p.11).
- Level thresholds: 1000, 2000, 3200, 4500, 6000, 7700, 9000, 11000, 13200, 15500, 18500, 22100, 26420. Beyond that each step is 1.2 times the last (P p.11).
- A level-up gives +1 to a primary skill by class odds and a choice of 2 secondary skills (P p.11).
- A hero holds up to 8 of 28 secondary skills.
- Attack and defense add to every creature in the army. Knowledge times 10 is the spell point maximum. Power sets spell strength (P p.62).

### 5.2 Classes (start attack/defense/power/knowledge, and level-up odds in the same order) (GS p.106-107)

| Class | Start | Odds |
|---|---|---|
| Knight | 2/2/1/1 | 34/45/10/10 |
| Cleric | 1/0/2/2 | 20/15/30/35 |
| Ranger | 1/3/1/1 | 35/45/10/10 |
| Druid | 0/2/1/2 | 10/20/35/35 |
| Alchemist | 1/1/2/2 | 30/30/20/20 |
| Wizard | 0/0/2/3 | 10/10/40/40 |
| Demoniac | 2/2/1/1 | 35/35/15/15 |
| Heretic | 1/1/2/1 | 15/15/35/35 |
| Death Knight | 1/2/2/1 | 30/25/20/25 |
| Necromancer | 1/0/2/2 | 15/15/35/35 |
| Overlord | 2/2/1/1 | 35/35/15/15 |
| Warlock | 0/0/3/2 | 10/10/50/30 |
| Barbarian | 4/0/1/1 | 55/35/5/5 |
| Battle Mage | 2/1/1/1 | 30/20/25/25 |
| Beastmaster | 0/4/1/1 | 30/50/10/10 |
| Witch | 0/1/2/2 | 5/15/40/40 |

- Odds flatten after about level 9 or 10 (GS p.107, P p.11).
- Class by town: Castle Knight and Cleric, Rampart Ranger and Druid, Tower Alchemist and Wizard, Inferno Demoniac and Heretic, Necropolis Death Knight and Necromancer, Dungeon Overlord and Warlock, Stronghold Barbarian and Battle Mage, Fortress Beastmaster and Witch.
- Might classes take attack and defense and make army-builders. Magic classes suit spell-driven fights and Wisdom.

### 5.3 Specialties (GS p.107-109)
- Creature specialty: +1 speed on that creature, plus attack and defense per level. Worth a start only for level-1 or level-2 creatures.
- Spell specialty starts with the spell (Solmyr: chain lightning).
- Resource specialty gives +1 resource per day. A gold specialty gives +350 per day: Caitlin, Clavius, Octavia, Nagash, Damacon, Jenova, Aine.
- Skill specialty gives +5% per level to one skill.
- GS recommended starts include Piquedram, Gretchin, Tyraxor, Drakon, Galthran, Valeska, Shakti, Melodia, Xyron, Aislinn, Deemer, Solmyr, Cyra, Thant, Mephala, Gunnar, Lord Haart and every merchant.

### 5.4 Roles (P p.8-10)
- General: carries the army and takes all chests' experience and the stat sites.
- Scouts: fastest creatures only, explore, flag mines, grab loose items. Leave treasure chests for the general (P p.101).
- Garrison commander and troop transporter: move troops to the general, never fight.
- Two or three heroes early. Move all troops to the general.
- A scout must not end its day near an enemy town (P p.189).
- Surrender or retreat teleports a hero back to a town (P p.189).
- Army morale by number of town alignments: 1 gives +1, 2 gives 0, 3 gives -1, 4 gives -2, 5 gives -3, 6 gives -4, 7 gives -5 (P p.13).
- Undead have no morale. A mixed living and undead army takes -1. A Bone Dragon gives the enemy -1 (P p.13).

### 5.5 Secondary skills (P p.17-26, GS p.110-120)
- Archery +10/20/30% ranged damage. Armorer cuts damage taken by 5/10/15%. Offense +10/20/30% melee. Resistance gives 5/10/20% to resist spells.
- Leadership +1/2/3 morale. Luck +1/2/3 luck. GS ranks both as the best non-magic skills (GS p.112-114).
- Leadership does not work for Necromancer or Death Knight classes (P p.21).
- Necromancy raises 10/20/30% of the dead. Artifacts add 5, 10 and 15% (P p.346).
- Estates +125/250/500 gold per day.
- Learning +5/10/15% experience.
- Logistics +10/20/30% land movement. Pathfinding see section 1. Scouting +1/2/3 radius. Navigation +50/100/150% on water.
- Diplomacy: 25/50/100% of fleeing monsters join, surrender cost -20/40/60%. One hero is enough.
- Eagle Eye learns enemy spells at 40/50/60%.
- Intelligence +25/50/100% spell points. Mysticism +2/3/4 spell points per day.
- Scholar swaps spells up to level 2/3/4. One hero is enough.
- Sorcery +5/10/15% spell damage. Wisdom lets a hero learn level 3/4/5 spells.
- Each school (Air, Earth, Fire, Water) boosts its spells and cuts their cost by one point per spell level (P p.63).
- First Aid heals 50/75/100 hit points. Artillery and Ballistics need war machines. Tactics sets placement.

## 6. Artifacts (P Appendix A p.345-348)

- All four skills: +1 Armor of Wonder, +2 Sandals of the Saint (8000), +3 Celestial Necklace of Bliss (12000), +4 Lion's Shield of Courage (16000), +5 Sword of Judgement (20000), +6 Helm of Heavenly Enlightenment (24000).
- Attack: Centaur's Axe +2, Blackshard +3, Greater Gnoll's Flail +4, Ogre's Club +5, Sword of Hellfire +6, Titan's Gladius +12 with -3 defense.
- Defense: Shield of the Dwarven Lords +2, Shield of the Yawning Dead +3, Buckler of the Gnoll King +4, Targe +5, Shield of the Damned +6, Sentinel's Shield +12 with -3 attack.
- Dragon set: Dragon Scale Shield +3/+3, Dragon Scale Armor +4/+4, Red Dragon Flame Tongue +2/+2, Quiet Eye of the Dragon +1/+1 on attack and defense.
- Power: Breastplate of Petrified Wood +1, Rib Cage +2, Scales of the Greater Basilisk +3, Tunic of the Cyclops King +4, Breastplate of Brimstone +5, Titan's Cuirass +10 with -2 knowledge.
- Knowledge: Helm of the Alabaster Unicorn +1, Skull Helmet +2, Helm of Chaos +3, Crown of the Supreme Magi +4, Hellstorm Helmet +5, Thunder Helmet +10 with -2 power.
- Power and knowledge: Dragonbone Greaves +1/+1, Dragon Wing Tabard +2/+2, Necklace of Dragonteeth +4/+4, Crown of Dragontooth +4/+4.
- Land movement: Boots of Speed, Equestrian's Gloves. Sea: Sea Captain's Hat (also whirlpool immunity), Necklace of Ocean Guidance. Boots of Levitation and Angel Wings give water or flight movement.
- Creature speed: Necklace of Swiftness +1, Ring of the Wayfarer +1, Cape of Velocity +2. Health: Ring of Life +1, Ring of Vitality +1, Vial of Lifeblood +2.
- Resources +1 per day: Cart of Ore, Cart of Lumber, Vial of Mercury, Ring of Sulfur, Ring of Gems, Crystal Cloak.
- Spell points: Charm of Mana and Mystic Orb of Mana +1 per day, Talisman of Mana +2 per day.
- Spell duration: Collar +1, Ring +2, Cape +3. School orbs add 50% damage. School tomes grant the whole school. Spellbinder's Hat casts all level-5 spells.
- Surrender cost: Statesman's Medal, Diplomat's Ring, Ambassador's Sash.
- Scouting +1: Speculum, Spyglass.
- Orb of Inhibition and Shackles of War stop retreat and surrender. Recanter's Cloak blocks spells above level 3. Pendant of Courage gives +3 luck and morale.
- Artifact merchants sell at 10000 gold and up (P p.115). Black market sells artifacts.

## 7. Adventure-map spells

- Dimension Door (level 5, 25 points, air): teleport to a visible unoccupied tile in the screen. 2/3/4 casts per day at basic/advanced/expert. Each cast costs 3 tiles of movement, 2 at expert (P p.67, GS p.123-124).
- Fly (level 5, air): cross any terrain, end on land. 60% of movement at novice, 100% at expert (GS p.124).
- Town Portal (level 4, 16 points, earth): teleports the hero to the nearest allied town and costs 3 hexes of movement at basic. Advanced and expert choose the town (P p.75, GS p.126).
- A garrison hero does not count as occupying a town for the portal (GS p.126).
- Town Portal then Dimension Door lets a hero refill troops at home and come back in about two days instead of a week (GS p.126).
- Water Walk (level 4, 12 points): water movement at 60/80/100% of normal, must end on land (P p.94).
- Summon Boat (level 1, 8 points): 50/75/100% chance. The hero stands on the shore. Advanced builds a new boat if none exist (P p.89).
- Scuttle Boat (level 2, 8 points): 50/75/100% chance to sink an empty boat. Traps enemies on islands (P p.90).
- View Earth (level 1, 2 points): loose resources, then mines at advanced, then the terrain at expert. Cast early to pick mines to flag (P p.73).
- View Air (level 1, 2 points): artifacts, then heroes, then towns (P p.64). Use it before a risky move that leaves territory weak.
- Visions (level 2, 4 points): wandering troop size and whether it joins. Advanced shows hero stats and armies. Expert shows town garrisons. Range is power, 2x power, 3x power, at least 3 tiles (P p.66).
- Disguise (level 2, 4 points): for one day the enemy sees the strongest creature in your army, then zero counts, then the best of your oldest town. The AI avoids fights it thinks it cannot win (P p.65).
- Movement spells can upset map balance, so some scenarios remove them (P p.99).
- Town Portal at advanced or expert teleports a hero and army to a threatened town (P p.193).

## 8. General-purpose combat spells (power, cost and tiers from GS p.124-134, P p.64-94)

- Haste (level 1, air): +3 speed on one unit, +5 on every unit at expert.
- Slow (level 1, earth): slows enemies, 50% at expert.
- Bless (level 1, water): maximum damage on one unit. Expert blesses all units.
- Curse (level 1, fire): minimum damage on an enemy.
- Stone Skin (level 1, earth): +3 defense, +6 on all at expert. Shield (level 1, earth) cuts melee damage 15% or 30% at expert.
- Air Shield (level 3, air): cuts ranged damage 25% or 50% on all at expert.
- Cure and Dispel (level 1, water): cure heals up to power x 5 + 10 and clears effects.
- Precision (level 2, air): +3 ranged attack, +6 at advanced, all ranged at expert.
- Fortune (level 2, air): +1 luck, +2 for all at expert.
- Mirth (level 3, water): +1 morale, +2 for all at expert. Capped at +3.
- Prayer (level 4, water): +2 attack, defense and speed. +4 on all at expert.
- Teleport (level 3, water): moves one unit anywhere. Helps slow units.
- Hypnotize (level 3, air): takes a stack of up to power x 25 + 10 hit points.
- Anti-Magic (level 3, earth): immunity to spells up to level 3, all spells at expert.
- Resurrection (level 4, earth): power x 50 + 40 hit points, permanent at expert (power x 50 + 160).
- Damage: Lightning Bolt (power x 25 + 10 to +50), Chain Lightning (power x 40 + 50 to +100, hits up to 5 stacks), Meteor Shower (power x 25 + 25), Armageddon (power x 50 + 30, hits both sides), Implosion (power x 75 + 100 to +300, one stack), Ice Bolt (power x 20 + 10).
- Spell points matter for the map: a hero who casts in every fight needs a guild visit or a Magic Well often.
- Combat spells decide which fights a hero can win, so a magic hero's value is not in his army alone.

## 9. The AI's behavior (P p.181-186)

- The built-in AI values exploring and loose items (P p.181).
- It avoids a hero that it expects to lose 25% or more against. It attacks only when it expects to win with under 25% losses at hard and above (P p.183).
- Blocking heroes can herd the AI (P p.184).
- Easy and normal AI attack fights they cannot win.
- A fleeing AI hero can be caught with a bait hero, then the army is moved over (P p.185).
- Let the AI develop a town you want, then take it (P p.190).
- The AI avoids a hero that Disguise made look strong (P p.65).

## 10. Opening and mid-game advice (P p.186-193, GS p.13-14)

- Days 1-2: explore fast with every hero, flag mines first, take sawmills and ore pits (P p.186-187).
- Take an underdefended neutral town and treat it as a gold mine (P p.188).
- A scout holds a pass while the general clears the way. Leave monsters that block enemy routes (P p.188).
- Transfer all troops to one general. Keep other heroes as scouts and transport (P p.8-10).
- Attack on day 7 and recruit on day 1 or after a threat appears (P p.188-190).
- Sell surplus resources at a marketplace, accepting the loss (P p.191).
- Mid-game: build super scouts, keep two or three strong heroes, open few fronts, eliminate weak players first (P p.192-193).
- Visit one-time stat sites with the general. Visit witch huts and universities with a secondary hero first (P p.101).
- Weigh a fight by the guard's strength against the prize. Banks of dragons and golems reward only a strong army.
- Skip fights that cost more than the creatures joined or the gold gained.
- Fight guards that block a mine, a dwelling or the path to the enemy early, since growth makes them stronger by spread rather than stronger by week.
- Difficulty gives the AI bonus resources (P p.12). Human starting gold falls by level from 30000 to 10000 and then to 0 on the hardest.
