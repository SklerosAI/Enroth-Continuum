# MM6 houses and services

How the port routes MM6 houses, what each service does, and how hirelings, street NPCs and resting work, with the
MM6.exe facts behind the rules.

## Overview

MM6 houses run in their own window classes under `src/GUI/UI/Houses/MM6*.cpp`, not the MM7 house screens. The base
class `GUIWindow_MM6House` (`MM6House.h`) lists the people in the house and its exit to another map. Selecting the
proprietor shows the service menu, selecting an NPC shows its topics, and selecting the exit asks whether to take it.
Subclasses handle shops and spell guilds (`MM6Shop`), mercenary and thieves' guilds (`MM6SkillGuild`) and stables and
boats (`MM6Transport`). Temples, taverns, banks and training halls are handled in `MM6House.cpp` with rules in
`MM6Temple`, `MM6Tavern` and `MM6Training`.

`mm6EnterHouse` is the MM6 `enterHouse`. It refuses with a status line, before touching party or UI, when the house
has no room, its room media can't load, or it would show nothing at all.

Many MM6.exe addresses for these routines are in the `@offset` tags of the functions.

Leaving a house plays the closing-door sound after the final menu backs out. The farewell follows MM6.exe
`0x496310`: temples always say goodbye; banks and magic shops do so after a transaction. Weapon and armor shops
and general stores use the purchased-service farewell after a transaction. A browsing party with over 10,000 gold
gets the rude farewell and delayed party reaction. Backing out of a submenu does not play an exit farewell.

## House data

`2devents.txt` has 557 houses. `initializeHouses` (`src/Engine/Tables/HouseTable.cpp`) reads the shared columns, and
`mm6::decodeHouseServiceData` (`src/GUI/UI/MM6HouseServiceData.h`) keeps MM6's own meaning of the rest:

| Column | MM6 meaning |
|---|---|
| Type | House type label, see below |
| Val | Price factor for every service of the house |
| A | Stock or skill text. In MM7 this is a skill price multiplier. |
| C | Stock refresh interval in days for shops. Some rows hold a route or arena note. |
| Open, Closed | Open from the start of the open hour to the end of the hour before closing, across midnight when needed (`isHouseOpen`) |
| Pic, Map, Restrictions, Text | The house's exit to another map, see below. MM7 doesn't use these. |

`parseHouseType(label, GameTitle::MM6)` maps MM6's labels. MM6 adds a general store, an Element guild, a Self guild,
mercenary and thieves' guilds, throne rooms, the city council (a separate town hall type), circus, jail, seer, and
plain-house labels for tents, wagons, dungeon and castle entrances and similar. An unknown MM6 label is invalid, where
MM7 falls back to the mercenary guild. Unit test `MM6HouseType_ut.cpp` pins the routing.

MM6 temples and training halls don't read the restriction and max-level text in `2devents.txt`. Their limits are
hard-coded by house id in MM6.exe (`templeOffersHeal`, `trainingMaxLevel`).

### House exits

Columns 20 to 22 give a house an exit to another map (`MM6HouseExit.h`). The original reads each cell with `atoi`,
so text reads as the number it starts with. The exit is listed after the people and appears only once its quest bit
is set. A restriction of `-n` picks the n-th arrival point of a table MM6 keeps for the Free Haven sewer. Any other
restriction arrives at the map's Party Start. Taking an exit autosaves, leaves the house and starts the transition.

## Service menu rules

- The menu is hidden from an active character who can't act at weapon, armour and magic shops, the general store,
  guilds, mercenary and thieves' guilds, stables, boats, taverns and training. The panel shows the "in no condition"
  line instead, and the menu returns on the first frame with a character who can act. Temples and banks don't check.
- Every shop screen also refuses a click from a character who can't act, with the error sound. This is vanilla
  MM6.exe, so it has no config flag.
- Right-clicking an item on a shop screen shows its info box (0x495F60): the shelf item on the buy screens, the spell of
  the book on Buy Spells, and the backpack item on the other screens. The box (0x41C440) lets the active character
  identify and repair the item with his skills. With `gameplay.fix_incapacitated_skill_identify` (default on) a
  character who can't act doesn't, GrayFace's W28. Vanilla MM6.exe only checked that someone was selected.
- The focus colour starts on the first option and follows the mouse every frame. Arrow keys don't move it in a house.
- A looping room movie can be told to finish its pass, and some rooms move on to another house once the movie ends
  (`roomAfterMovie`). A `MoveNPC` event can stop the loop.

## Shops

### Prices

`MM6ShopPrices.h` holds MM6's formulas. Unlike MM7, reputation plays no part.

- Merchant percentage: `(3, 4 or 5 by mastery) * (Merchant level + hireling points) + 7`, and 0 when the points are
  0. Hireling points: Trader 4, Merchant 6, Gypsy 3, Negotiator 4, Duper 8, each profession counted once.
- Item value: base value plus 100 per point of a standard bonus. A special bonus adds its value when above 10 and
  multiplies the base otherwise.
- Buy: `value * Val` less the merchant percentage, never below the item value.
- Sell: `merchant% * value / 100 + value / (Val + 2)`, between 1 and the value. A broken item fetches 1 gold. A general
  store pays half.
- Identify: `Val * 50`. Repair: `value / (6 - Val)`. Both take the merchant discount but not below a third.

### What shops buy

MM6 decides by house id, not by type (`shopTradesItem`). Weapon shops take single-handed weapons through bows, armour
shops armour through boots, magic shops items with no weapon or armour skill, and general stores anything. Items 430 to
435 and above 445 are taken by no shop.

Vanilla MM6.exe let a weapon shop or the general store buy a blaster for 1 gold. With
`gameplay.fix_shops_buying_blasters` (default on) a shop refuses to buy an item with base value 0, as the GrayFace
patch does.

### Sounds and speech

MM6.exe's shop click handler (0x4A4CA0) answers each click with a line from the active character, a shop sound or
both, and the port matches it:

| Screen | Done | Turned down |
|---|---|---|
| Buy, Special Items | Speech 75 | Short purse: house sound 2 and "You don't have enough gold". Full pack: speech 15 and "Pack is full!" |
| Buy Spells | Nothing | Short purse as above. Full pack: nothing. |
| Sell | Speech 77 | An item the shop doesn't deal in, or a blaster with `fix_shops_buying_blasters`: speech 79 and the error sound |
| Identify | Speech 73 and "Done!" | Already identified: speech 76. Not dealt in: the error sound and speech 79. Short purse: house sound 2. |
| Repair | Speech 74 and "Good as New!" | Not broken: speech 76. Not dealt in: the error sound and speech 79. Short purse: house sound 2. |

House sound 2 is the shopkeeper's not enough gold line, `30000 + 100 * room sound group + 2`. A sale doesn't play a
sound: the 479 pushed next to it at 0x4A54C4 is the bottom row of the z-buffer clear 0x48DF90. The error sound is
sound 27.

### Footer and status line

A shop screen's footer is the status line's own spot. MM6.exe draws both the same way, the footer picture at (0, 352)
and the text centred in 450 pixels plus 11, at y 355. The status line is drawn by the hover update 0x41F190, which the
main loop calls at 0x453ACE before the frame is drawn, and on a full redraw at 0x43515E. The house window is drawn later
in every frame, by the window pass 0x40FC60 at 0x4352F0, and the shop screens draw the footer and their "Select the item
to ..." prompt there unconditionally (0x4A02B1 and 0x4A0832 in the weapon shop). The prompt wins every frame, so the
status lines a shop sets, "Done!", "Good as New!", "You don't have enough gold" and "Pack is full!", never reach the
screen in MM6.exe. The port draws in the same order, the status bar in `Engine::DrawGUI` and then the shop window in
`GUI_UpdateWindows`, and shows the same thing.

### Merchant lines

With the mouse over an item, a shop screen has the shopkeeper quote it in the right panel, centred on y 225 in white,
from `merchant.txt` (MM6.exe's shop screen draws, 0x49A4A0, 0x49FF40, 0x4A1040, 0x4A1970 and the guild's 0x49B790).
The buy screens, Buy Spells included, quote the shelf item, and the other screens the backpack item. MM6.exe picks the
line at 0x485120:

- An item outside the shop's kind gets line 4 ("Sorry, I am a %28..."). The kind goes by shop type: a weapon shop takes
  item types 0 to 2, an armor shop 3 to 9, a magic shop and a spell guild items 436 to 445 or with the Misc skill, and a
  general store anything. This is looser than the trade check, which goes by house id.
- On the sell screen, items 430 to 435 and above 445 get line 5 ("... beyond my meager knowledge").
- A character without the merchant skill of his own gets line 1. Hirelings still lower the quoted price.
- Otherwise line 3 when the price equals the item value, line 2 when it doesn't.

The codes are expanded by 0x489CF0: `%24` is the item name in pale yellow, `%25` the full price before the merchant
discount, `%27` the price the character pays or gets, `%28` the shopkeeper's title from `2DEvents.txt` and `%29` the
identify price. A general store quotes half for a sale. On the identify screen an identified item shows its name alone,
and on the repair screen an item that isn't broken shows nothing. MM6.exe also puts the name of the shelf item under
the mouse on the status line (0x41F420), on Buy Items only, and the footer prompt covers it in the same frame like any
other status line, so the port doesn't draw it.

With `gameplay.fix_shops_buying_blasters` a blaster gets line 5 on the sell screen, so the quote matches the refusal.
GrayFace hooks this at 0x48519A for the sell screen only, and the port gives the general store's half price sale the
same line.

### Stock and refresh

- Stock lives in MM6's own layout: 120 physical rows of twelve 28-byte item records (`MM6ShopStockFields.h`). Shop rows
  1 to 47 and spell guild rows 119 to 140 each have a 64-bit refresh deadline (`MM6ShopGuildClockFields.h`). Shop 47
  and guild 119 address the same physical slot.
- Stock generation rules are read from MM6.exe (`decodeShopStockRules`). Weapon, magic and general shops have one rule
  row, armour shops a second one for slots 4 and up.
- Stock refreshes when a buy screen opens after the deadline. The next deadline is now plus the house's day interval.
  A shop refresh regenerates both banks, a guild refresh only its spellbooks.
- With the opt-in `ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY=1` (set by Atlas, see [Mods and Atlas](mods-and-atlas.md)) the
  first buy screen of each visit refreshes even before the deadline, through the same generator, and writes the
  ordinary next deadline. Later buy screens of that visit follow the deadline again. Without it the schedule above is
  the vanilla one.
- Generation draws from the MM6 gameplay LCG through the MM6 item generator, and every generated slot is identified.
  Slots past the visible count keep their bytes. With `gameplay.fix_item_generation` (default on) every candidate of
  the random item roll gets its own chance, as GrayFace does.
- A spell guild of one school offers its first books. A guild of several schools picks a school per slot first.
- New Game starts with an empty stock image and zero deadlines, so every shop fills on its first visit.
- Stock and clocks are saved in EC6 (`SHOP` and `SCLK`). See [MM6 save format](mm6-save-format.md).

## Guilds

- Spell guilds (`MM6Guild`) serve only members, checked by the guild's membership award. Members buy spellbooks and
  learn the guild's skills that their class can learn.
- A stale spell-guild request for a skill already known shows global.txt status 403 and plays error sound 27,
  without taking gold or replacing the skill. MM6.exe handles it at 0x49BB1A. The menu still hides known skills.
- MM6.exe's house frame dispatch at 0x497FDD sends native room types 5 to 16 to the spell guild routine 0x49B790,
  whose ordinary learn path at 0x49B9CC has no character speech. Room types 17 and 18 use the skill guild routine 0x49C420,
  whose learn path at 0x49C712 plays house sound 2.
- The separate generic client-click message 81 calls 0x4A4CA0 through 0x42B37D. Its learn states 36 to 66 use
  speech 78 at 0x4A4D09, with status 403 and error sound 27 for a known skill. Ordinary per-frame guild learning
  does not call that handler. Player reachability of the generic learn path is unverified.
- Mercenary and thieves' guilds (`MM6SkillGuild`) teach five skills each, chosen by house id. The price is 250 times
  Val at a mercenary guild and 100 times Val at a thieves' guild, with the merchant discount floored at a third.
  Learning sets the skill to 1. A short purse plays one house sound, a skill the class can't learn plays the error
  sound. A member who knows every skill the guild can teach is sent elsewhere by class name, from `global.txt` for
  the 18 MM6 classes and from `className` for the Minotaur Cleric classes.
- Membership comes from NPC topics 381 to 397, which MM6 answers in the executable, not in `global.evt`. Joining takes
  the price from MM6's table, gives every character the membership award through the award variable write (chime and
  reaction for each), clears the recruiter's third topic and plays the joined speech on the active character.
- Expert teachers are the even topics 200 to 258, master teachers the odd topics 201 to 259. Masters check a per-skill
  set of rank, stat, class or honorary award, reputation, fame or item requirements. The Light and Dark masters need
  effective reputation of at least 1000 or at most -1000.

## Temples

- Heal clears every condition and restores HP and SP, then puts back conditions this temple can't cure. Temple Baa
  can't cure dead, stone or eradicated, Temple Stone cures everything, every other temple can't cure eradicated.
- Donate takes Val and raises reputation by 200, to at most 200. Temple Baa takes it back.
- Each character has a byte-sized donation counter for the visit, reset on house entry (MM6.exe 0x43C445). A paid
  donation compares that counter to the zero-based day of the month mod 7, then increments it. A matching donation
  gives cumulative blessings at effective reputation strictly above 200, 400, 600, 800 and 1000 (0x49DD99): Guardian
  Angel, Wizard Eye, Day of the Gods, Hour of Power and Day of Protection. The spell level is day mod 7 plus 1, at
  Master, without spending a character's mana or giving spell recovery. Temple Baa changes reputation afterwards.
- Guardian Angel and Wizard Eye last an hour per level (0x426B97, 0x4242F6). Day of the Gods gives all seven individual
  stat buffs to every character, power 10 plus four times level, for four hours per level (0x428A43).
- Master Hour of Power (0x428DA4) gives Bless, Heroism and Stone Skin at power level plus 5, and Shield at power zero.
  They last 64 plus 60 times level minutes. Haste lasts 64 plus 12 times level minutes and skips weak characters.
  The native duration multiplier is twelve, while the power uses the unmultiplied level.
- Day of Protection (0x4295FE) gives the party's five protections, Wizard Eye and Feather Fall at power four times
  level for level plus four hours. These temple effects do not admit the spells as player casts.
- Guardian Angel keeps persisted party slot 8, exposed as `mm6::guardianAngelBuff`. MM6's party slot does not confer
  the shared Haste recovery cut or expiry weakness. MM6 Haste is a character buff. Party buff popup labels use the
  MM6 spell names. Protection from Magic is resistance in MM6 and has no MM7-style remaining charge counter.

## Training

Halls cap levels by house id. The price never drops below a third of the full price. The first level bought in a visit
moves time to 9 am a week after the next dawn and rests the party.

## Taverns

- Rent Room takes the price, leaves the house and sleeps until 6 am without eating food (`tavernRoomRestMinutes`).
- Fill Packs fills food up to the tavern's Val, or refuses when the packs already hold that much.
- Have a Drink costs 1 gold. Half the drinks give the got-drunk reaction, a third of those leave the character drunk,
  and a quarter of the others add 5 to 10 to a random stat bonus.
- Tip the barkeep costs 1 gold after a drink at that tavern. The barkeep tells one piece of the region's news, picked
  once per tavern and kept. A region is a map's 1-based position among the base maps of the Games LOD directory, and a
  region without news tells region 1's.
- The per-tavern drink bits and picked tips are in EC6 `PART`.

The added Arcomage topic follows those four native services without changing them. Its submenu offers the inherited
OpenEnroth card game at all 21 taverns, championship progress and, at A Lonely Knight in New Sorpigal, a reward chest.
MM6 uses the unchanged Harmondale match preset. It has no imported deck quest. Original MM7 minigame images and sounds
are read by reference from the explicitly configured `ENROTH_MM6_ARCOMAGE_MM7_DATA` root, without copying game files.
The Play option explains the missing dependency when that reference is unavailable.

Only actual match results record venue victories. MM6's independent ledger never indexes MM7 or MM8 awards and wins.
The New Sorpigal chest stays locked until all venues are defeated. Its native chest window temporarily owns one
Magister's Ring and allows taking, not depositing or rerolling. Closing it restores the tavern and removes the
transient chest before map-save owners can see it. Viewing an unclaimed chest does not consume the reward. Taking the
ring records the durable claim, so reopening, repeated victories and map regeneration cannot generate another ring.
Championship progress appears in the native quest book without occupying any vanilla quest-bit slot.

The adapters are [MM6Arcomage.cpp](../src/GUI/UI/Houses/MM6Arcomage.cpp) and
[Arcomage.cpp](../src/Arcomage/Arcomage.cpp). The independent save owner is described in
[the save format](mm6-save-format.md).

## Banks and town halls

- Deposit and Withdraw take a typed amount and move all of it when the amount is more than the party has or holds.
- Town hall bounties (topic 399) roll a monster per hall per month. Killing it pays 100 gold per monster level with the
  hireling share, gives every character the bounty award, and adds the level to reputation. The three MM6 halls use the
  first three town hall slots of the shared bounty arrays.

## Throne rooms and the jail

MM6.exe's house entry (0x43C300) checks the room type once the house is open. A throne room (room type 20) entered with
a stored reputation of -1000 or worse becomes the jail, house 167 (0x43C598). Hirelings don't adjust the reputation
here, unlike event variable 215. The six throne rooms are houses 154, 156, 158, 160, 162 and 164 (Castle Ironfist,
Newton, Temper, Stone, Fleise and Stromgard), rooms 18 to 23 in MM6.exe's room table. `SpeakInHouse` events on `outc1`,
`outc2`, `outd1`, `outd3` and `oute2` enter them, and no MM6 script enters house 167 itself.

The sentence (0x43C5C4) adds a year to the clock and clears every character's recovery and daily casts, dead ones
included. It runs no party rest, so health, mana, conditions, buffs, food and the hirelings' daily abilities are left
alone. A year moves neither the hour nor the day of the month, so the new day check (0x4881C4) doesn't fire. Reputation
goes to 0, the prison terms count goes up, and every character gets award 83, "Served %u Prison Terms", through the
award variable write, with its chime and reaction. Like the other counter awards it isn't listed on the character screen
yet, see [awards](mm6-characters-items-spells.md#awards).

The jail is room 47, with no proprietor, no residents and no exit. With nobody selected its panel shows npctext.txt text
173, "For your numerous crimes and evil deeds, you have been sentenced to one year in prison.", centred in pale yellow
(0x49812D). It is entered even when its movie can't play. Leaving it returns the party to the map it was on. MM7's jail
in `UIHouses.cpp`, triggered by the fine and with a full heal, isn't reached by MM6. GrayFace's MM6 patch leaves the
jail alone.

## Stables and boats

`MM6Transport` shows a stable or boat as a menu. The route tables come from MM6.exe (`decodeTransportRules`): 36 routes
and three slots for each of the 21 stables and boats. Stables are houses below 57, boats the rest.

- A slot shows its route on the route's weekdays (day of month modulo 7), when the route has no quest bit or the party
  has it, and not twice in a row.
- The price never drops below a third of the full price. House 59 is free.
- Trip days drop for a hired sailor, navigator, pirate, horseman or explorer, to at least 1.
- Paying passes the trip's days with MM6's [travel rest](mm6-travel-and-maps.md#travel-rest), then the party arrives
  at the route's point.
- `gameplay.fix_travel_autosave` (default on) writes the autosave before the fare and the days. Vanilla wrote it after,
  so loading it lost the fare and the days without the trip.
- `gameplay.fix_travel_speech_delay` (default on) leaves as soon as the horseman's or boatman's farewell (the room's
  sound 2) ends, capped by the vanilla 1.5 s for a coach and 2.5 s for a boat. The party's travel speeches 71 and 72
  have no voice line in MM6.exe.
- Stables take part in the price-fixing quest. Each agrees once, and when all nine have agreed the quest is done.
- With nobody able to act, a stable or boat shows no price and no routes.

See [travel and maps](mm6-travel-and-maps.md) for the arrival side.

## Hirelings and professions

- Two hireling slots. Hiring follows MM6.exe 0x4A3B69. Found gold pays `(salaries / 100) * gold / 100`, at least 1
  (0x41EFA5). Fees are truncated to whole hundreds before multiplying by the gold. MM7 keeps its own formula.
- Profession effects the port uses: merchant points (above), travel days (above), effective reputation for event
  compares and teachers (Bard +200, Pirate, Gypsy, Duper and Burglar -200 each), a hired Enchanter's +20 resistance,
  diplomacy bonuses for Counselor, Barrister and Negotiator, and weapon skill points (Arms Master 2, Weapons Master 3,
  Squire 2) in the attack, melee damage and shooting bonuses, with the Squire's 2 in every armor class term
  (`MM6CombatRules.h`, MM6.exe 0x483930). With `gameplay.fix_weapon_skill_hirelings` (default on) the weapon points
  also shorten Expert sword, axe and bow recovery, as GrayFace does.
- Abilities used from a hireling's topics (MM6.exe 0x4A2AB0) don't go through the cast queue. The Acolyte (42) and
  the Piper (43) give all four characters Bless or Heroism at Master with power 5 for two hours, with no cost and no
  recovery (`mm6::castHirelingBuff`). The Gate Master (41) opens the Town Portal screen with the hireling as caster
  and keeps his ability until the party travels. The port turns him down while MM6's Town Portal isn't admitted.
- Event variables 214 and 223 hire, dismiss and test hirelings, see [MM6 events](mm6-events.md).

### House residents who join

A resident joins when its `npcdata.txt` Join column is 1 (`NPCData::canJoin`, MM6.exe NPC field 0x1C). In the shipped
`npcdata.txt` 173 of the 398 NPCs join. All of them have a profession and live in plain houses on the outdoor maps, two
of them in New Sorpigal: Naomi Highland the Healer (house 475) and Orville Corvair the Scholar (house 476).

- MM6.exe builds a resident's topics at 0x4998A0: the profession's topic of the day when it has a profession, Join when
  it joins, its news when its News column is set, then its events A, B and C. The port follows that order and answers
  the weekday topic from `proftext.txt` and news from `npcnews.txt`.
- The News column enables news at native NPC offset 0x20. Offset 0x38 caches the chosen row. House entry picks news
  with the same map-local rule as a street conversation (0x43BC20). Old EC6 saves that stored the enable flag in the
  cache field are normalized on house entry, keeping the save format and the resident's other fields unchanged.
- Join (0x49671B) shows the profession's join text with More Information, when the profession has a benefits text, and
  Hire (0x499730). More Information swaps the join text and the benefits (0x496782). Escape goes back to the topics.
- Hire (0x4967E3) does what the street NPC hire (0x4A3B69) does, and the port runs the street hire for it. A full
  party is turned away with a status line. Otherwise the party pays the profession's `npcprof.txt` Cost, a Burglar
  nothing. A party short of gold gets a status line, speech 38 and the join text again. A hired resident takes the first
  free slot and speech 61 plays. The house then rebuilds its list without it (0x43C140 skips hired NPCs) and backs out.
- Backing out (0x4A4AA0) leaves a house that has one person left, and shows the list otherwise. A house whose only
  resident was hired stays open with no one in it, and is empty when entered again. Dismissing the hireling (0x4A3CF0)
  clears its hired flag, which lists the resident in its house again.

## Street NPCs

Map load gives a generated street NPC to each peasant actor that carries an NPC link (see
[combat and monsters](mm6-combat-and-monsters.md)). The generator draws a portrait from MM6's male and female tables
in one random call (`MM6StreetNpcPortraits.h`). The sex, which also picks the name list, comes from a byte per monster
ID at MM6.exe 0x4BF8B4 (read at 0x469210): the Peasant F1 and F2 families are women, Peasant M1 men
(`mm6::nativeStreetNpcSex`). That table sits one ID below the `monsters.txt` rows, 120 to 131 are female where the
Peasant F rows are 121 to 132, which leaves the three street families alone.

The conversation (`MM6StreetNpcTalk.h`) opens in one of three modes, chosen at its start from fame, reputation and the
NPC's state:

- Topics: the profession's topic of the day (`proftext.txt`), Join, and the news (`npcnews.txt`, picked once per NPC
  from the current map's rows). Join leads to More Information and Hire.
- A fame refusal.
- Beg, Threat and Bribe. Whether the NPC goes along depends on its personality (`npcBTB.txt`). Each costs reputation,
  `max(0, base - D)` with base 10, 50 and 20. A bribe costs `max(10, (100 - D) * (bribes + 1) * 50 / 100)` gold.
  Diplomacy D is `(Diplomacy level + 4 Counselor + 8 Barrister + 4 Negotiator) * (2, 3 or 4 by mastery)`.

Begged, bribed and threatened states live in the street NPC table, which MM6 regenerates on every map load and never
saves. The party's bribe count is saved in `PART`. Per the owner's 2026-11-22 decision, the port also clears a
regenerated MM6 street NPC's news cache on map load so its next conversation picks the current map's news. Vanilla
keeps that cache across regeneration. An MM6 New Game clears the table.

MM6 refuses to open a street NPC conversation with nobody active, and so does the port.

## Rest

- `mm6::hostileMonstersNearParty` (MM6.exe 0x42A680) refuses rest when a monster that isn't friendly, dying, dead or
  removed is within 2560 units indoors or 5120 outdoors, by MM6's octagonal distance. Hostility uses
  `isMonsterHostileToParty`.
- Resting on volcanic ground costs 4 food (`foodRequiredForTile` reads the MM6 tile's tileset). Without food the rest
  refuses with the error sound and no speech.
- A rest encounter needs a monster that can act and isn't a peasant (`restEncounterCanSpawn`). Waits never roll one.
- When a wait ends everyone wakes.
- The day changes at 3 am by MM6's rule (`MM6NewDay.h`). Reputation decays by 1% a day, truncated, clamped to plus or
  minus 1500, and days without rest bring weakness, hunger, death and insanity. `gameplay.fix_new_day_at_month_start`
  (default on) starts a new day when a jump crosses 3 am into the next month, which vanilla skipped.
- `mm6::restAndHealDetachedParty` applies a full rest to a party copy for the border confirmation.

## Source

- [MM6House.h](../src/GUI/UI/Houses/MM6House.h), [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp),
  [MM6Shop.cpp](../src/GUI/UI/Houses/MM6Shop.cpp), [MM6ShopPrices.h](../src/GUI/UI/Houses/MM6ShopPrices.h),
  [MM6ShopStock.h](../src/GUI/UI/Houses/MM6ShopStock.h), [MM6Guild.h](../src/GUI/UI/Houses/MM6Guild.h),
  [MM6SkillGuild.h](../src/GUI/UI/Houses/MM6SkillGuild.h), [MM6Temple.h](../src/GUI/UI/Houses/MM6Temple.h),
  [MM6Training.h](../src/GUI/UI/Houses/MM6Training.h), [MM6Tavern.h](../src/GUI/UI/Houses/MM6Tavern.h),
  [MM6Transport.h](../src/GUI/UI/Houses/MM6Transport.h), [MM6TransportRules.h](../src/GUI/UI/Houses/MM6TransportRules.h)
- [MM6HouseServiceData.h](../src/GUI/UI/MM6HouseServiceData.h), [HouseTable.cpp](../src/Engine/Tables/HouseTable.cpp),
  [MM6StreetNpcTalk.h](../src/GUI/UI/MM6StreetNpcTalk.h), [MM6NpcDialogue.h](../src/GUI/UI/MM6NpcDialogue.h)
- [MM6HouseExit.h](../src/Engine/MM6/MM6HouseExit.h), [MM6ShopStockFields.h](../src/Engine/MM6/MM6ShopStockFields.h),
  [MM6ShopGuildClockFields.h](../src/Engine/MM6/MM6ShopGuildClockFields.h),
  [MM6ShopRefreshBoundary.h](../src/Engine/MM6/MM6ShopRefreshBoundary.h),
  [MM6StreetNpcPortraits.h](../src/Engine/MM6/MM6StreetNpcPortraits.h), [MM6PartyRest.h](../src/Engine/MM6/MM6PartyRest.h),
  [MM6NewDay.h](../src/Engine/MM6/MM6NewDay.h), [MM6PartyBuffs.h](../src/Engine/MM6/MM6PartyBuffs.h)
- Unit tests: [src/GUI/UI/Houses/Tests](../src/GUI/UI/Houses/Tests), `MM6HouseServiceData_ut.cpp`,
  `MM6HouseType_ut.cpp`, `MM6HouseExit_ut.cpp`, `MM6Shop*_ut.cpp` in `src/Engine/MM6/Tests`
- Game tests: `GameTests_MM6Houses.cpp`, `GameTests_MM6HouseExit.cpp`, `GameTests_MM6Jail.cpp`,
  `GameTests_MM6Transport.cpp`, `GameTests_MM6Hirelings.cpp`, `GameTests_MM6NpcDialogue.cpp`,
  `GameTests_MM6StreetNpcs.cpp`, `GameTests_MM6FirstCombat.cpp` (rest) in [test/Bin/GameTest](../test/Bin/GameTest)

See also: [Events](mm6-events.md), [Travel and maps](mm6-travel-and-maps.md), [Save format](mm6-save-format.md), [Media and UI](mm6-media-and-ui.md), [GrayFace](mm6-grayface-patch-reference.md)
