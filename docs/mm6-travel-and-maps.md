# MM6 travel and maps

How the port loads MM6 outdoor and indoor maps, keeps their state across visits, and moves the party between them,
with the MM6 map formats where they differ from MM7.

## Map list and naming

MM6 has 67 maps in `mapstats.txt`: 15 outdoor maps and 52 indoor ones.

- Outdoor maps are named `outXY.odm` with column `X` in `a` to `e` and row `Y` in `1` to `3`. New Sorpigal, the start
  map, is `oute3`. The base map is `.odm`, the per-save state is `.ddm`.
- Indoor maps are `.blv` with state in `.dlv`. Names are short stems such as `dNN` dungeons, `tN` temples, `cdN`
  castles, and named maps like `hive`, `pyramid` and `sewer`.
- Map entries in the MM6 LOD archives have an 8-byte header (compressed size, decoded size) followed by zlib data
  (`decodeMM6ArchiveEntry` in `MM6Archive.h`). MM7 uses a 16-byte wrapper. Two shipped base maps, `cd3.blv` and
  `d08.blv`, have a bad zlib checksum trailer, and only those two get a raw-DEFLATE fallback with full length checks.
- The tavern news region and the transport routes number maps by their 1-based position among the base maps at the
  front of the Games LOD directory, not by `mapstats.txt` row.

`tools/run_mm6_map_sweep.py` runs `MM6MapSweep.DISABLED_EnterTickAndFireEvents` on every map, one headless process per
map, and reruns a map without actors, without the timer wait, or past a failing event to sweep the rest. Results go to
an ignored folder under `local-game-data/`.

## Outdoor format

`decodeOutdoorBase` and `decodeOutdoorDelta` (`MM6OutdoorWire.h`) parse the decoded payloads with exact-end checks and
keep every byte, including fields with no known meaning, so the port can write them back unchanged.

`.odm` base:

| Part | Layout |
|---|---|
| Header | 160 bytes, then four 4-byte tile selectors, then three 128 x 128 byte maps (height, tile, attributes) |
| Models | Count, 188-byte headers, then per model its vertices (12 bytes), 308-byte faces, 2-byte face order, 10-byte texture names and BSP nodes |
| Decorations | Count, 28-byte records, then 32-byte names |
| Decoration PIDs | Count, 2-byte ids, then a 128 x 128 x 4 byte map |
| Spawn points | Count, 20-byte records |

`.ddm` delta, in order:

| Part | Size |
|---|---|
| Reset header | 8 bytes: respawn count and last respawn day |
| Visibility | Two 88 x 11 byte arrays |
| Actors | Count, then 548-byte records |
| Ground items | Count, then 100-byte records |
| Chests | Count, then 4,204-byte records |
| Persistent bytes | 200 bytes. The first 100 are the event map variables. |
| Visit block | 56 bytes: last visit time, the sky shown on that visit, fog fields |

MM6 lacks the 32-byte header extension MM7 puts after the reset header. Actor, ground item and chest records are
smaller than MM7's (548 against 836, 100 against 112, 28-byte items against 36). Unknown bytes ride along in
`mm6DeltaBytes` on `OutdoorLocation` and `IndoorLocation`.

### Terrain

- Each `.odm` has four tile selectors. MM6.exe adds a cell's local tile id to the selected record's signed 16-bit
  base to get the global tile id. The port uses those bases directly. Converting them through MM7's tileset enum
  collapsed MM6 road and terrain types into dirt and gave `pending` textures.
- `TileData` keeps the raw MM6 tileset and variant alongside the shared classification. The raw pair is not a unique
  art key, so the global tile id stays the identity.
- Seasons: the shared season pass changes only grass. For MM6, every tile whose normalized tileset is unchanged keeps
  its authored id, also after the transition pass. MM6's own seasonal display policy has not been traced.
- MM6 land and road bitmaps are 128 x 128, as is the water. The OpenGL terrain path reserves texture unit 1 for MM6
  land so it doesn't share the water unit.
- Walk sounds and the food cost of resting come from the MM6 tile's raw tileset (`walkSoundForTile`,
  `foodRequiredForTile`).

### Sky, sun and fog

- `mm6::outdoorSky` (`MM6OutdoorSky.h`) picks the sky the way MM6's loader does. The first visit shows `sky01`, a
  revisit on the same day of the month shows the stored sky, any other day a random `skyNN`. The `.odm` sky name plays
  no part.
- The sun follows the shared formula from 5:00 to 21:00. Vanilla MM6.exe could keep the light of an earlier daytime
  hour for the first minute after 5:00. `gameplay.fix_sunrise_light` (default on) stores the minute by night too, as
  GrayFace does.
- Fog lives in the map's visit block, bytes 20 to 31: the weather flags (bit 0 is fog), then the distances where the fog
  starts and where it is thickest. Loading an outdoor map takes the fog from there (`0x47BC49`). A new day outdoors
  (`0x4883D3`) and a trip across a map border (`0x42C248`) roll it again (`0x47C270`), from a table of light, medium and
  dense fog chances in `MM6.exe` at `0x4C1F18`, one row per outdoor map picked by the map name's fourth and fifth
  characters. Light fog runs from 4096 to 8192 units, medium up to 4096 and dense up to 2048. A clear roll keeps the
  old distances. `mm6::rollOutdoorFog` in `MM6OutdoorFog.h` holds the rule, and the roll writes the visit block so the
  delta saves it.

### Landing and falls

MM6.exe's outdoor party move (0x464E40) lands a party only on the floor that was under it at the start of the frame.

- At the start of a frame a party standing at or below its floor plus one after a fall of more than 512 takes fall
  damage (0x464F85). A fall that ends on rising ground leaves the party below the ground there, and it lands here.
- A move that takes the party below the start-of-frame floor puts it one above that floor (0x4668E2), even where the
  ground at its new position is higher or lower. The next frame lifts it onto a higher ground or lets it fall to a
  lower one. The fall is measured to where the move left it, below the floor.
- A rising party's fall starts from its highest point (0x465D27).
- The damage is a tenth of the character's maximum HP, times the fall, over 256, for every character. It isn't
  resisted. Feather Fall prevents it, and so does flag 0x100 after the Jump spell or the end of a flight.

The port follows this under MM6 (`MM6PartyFall.h`, hooks in `ODM_ProcessPartyActions`). Tests: `MM6PartyFall.*`.

## Indoor format

`MM6IndoorSnapshot` (`src/Engine/Snapshots/MM6IndoorSnapshot.h`) reads `.blv` and `.dlv`:

- MM6's 80-byte face is MM7's face without its leading 16-byte float plane. The plane is derived from MM6's
  fixed-point one. Faces carry six variable short arrays of `vertex count + 1` entries.
- Rooms keep the 116-byte grouping. A zero first BSP index with no nodes becomes the renderer's -1.
- Decorations are a 28-byte record and a 32-byte name. Lights are 12 bytes and become white lights with MM6 radius and
  brightness. Spawn points are 20 bytes.
- The `.dlv` holds the same 548-byte actors, 100-byte ground items and 4,204-byte chests as outdoors, 200 fixed 80-byte
  door records plus their variable arrays, and 875 visibility bytes. The 200 persistent bytes and the 56-byte visit
  block follow, as outdoors.
- Empty decoration slots in a room's render list are skipped.

## Respawn and refill

On load, a map whose last respawn day is 0 starts from the base delta in the LOD. A map whose refill interval
(`mapstats.txt` days) has passed since its last respawn also starts from the base delta, but keeps its respawn
counters, its revealed map cells and its visit block. MM7 and MM8 maps keep their last visit time and weather record
the same way. Loading a save never triggers a timed respawn. Otherwise the parked or saved delta
loads as it is.

## Leaving and returning

Every map change runs `mm6::leaveMap` (`MM6MapTransition.h`) before the target loads. It parks the map the party leaves
for the session:

- its delta with the live chests, doors, visibility and respawn counters,
- the visit block stamped with now and the sky shown (`recordMapVisit` in `MM6MapVisit.h`, as MM6's save routine stamps
  it),
- the actors and ground items, which encounters and drops grow past the delta's own records, and the event variables.

On return the parked delta loads instead of the LOD's, and `restoreParkedMap` puts back the lists, unless the map just
respawned. A map whose state can't be parked logs a warning and comes back as last saved.

A save holds every parked map plus the active one (`captureSessionMaps`). The runtime lists go into the required EC6
`PRKM` section (`MM6ParkedMapSection.h`). A loaded save replaces the parked set, so its active map loads the way a
same-session return would. New Game and Load forget all parked maps and timer firings (`forgetParkedMaps`). See
[MM6 save format](mm6-save-format.md).

Party death saves the death map before the week passes, so its last visit is the time of death. See
[combat and monsters](mm6-combat-and-monsters.md).

## Outdoor borders

Walking off an outdoor map's edge offers the neighbouring map (`MM6OutdoorBorderTravel.h`):

- The edge is at plus or minus 22528 on each axis. The neighbour moves the column letter or the row digit, both at a
  corner, and each crossed axis wraps by one map width. There are no special edges. Off the 5 x 3 grid, nothing is
  offered.
- MM6.exe offers only when the party isn't in water damage, airborne or standing on water
  (`borderOfferPartyFlagsPermit`). Its confirmation separately refuses a flying party.
- In vanilla, flying low over an edge cleared those flags and offered a trip that then did nothing. With
  `gameplay.fix_flying_border_offer` (default on) the offer also checks flying, as GrayFace does.
- MM6.exe also offers the trip to a party in which no character can act. Its frame runs the party death check (in
  0x4880A0) before the party moves and the border check (0x45C560) after, and the dialog pauses the game timer that
  gates the death check. A fall that knocks out the whole party as it lands past the edge gets the dialog. Accepting
  it, the trip's rest wakes the party, and the autosave holds the knocked-out party, which dies as soon as it's loaded
  and wakes at New Sorpigal. A party knocked out by a fall just inside the edge can walk over it on the next frame, the
  frame it dies, and in the port the dialog then stayed open over the party at New Sorpigal. With
  `gameplay.fix_knocked_out_border_offer` (default on, not a GrayFace fix) the offer also needs a character who can
  act, so the party dies at the edge.
- The border check (0x45C560) runs after the party moves (0x464E40) and clamps a refused party back to the edge.
  MM6.exe lands a falling party on the floor under it at the start of the frame (0x4668E2), not on the ground it moved
  over, so a party that falls onto the edge line lands on the edge line's ground and walks over on the next frame. See
  [Landing and falls](#landing-and-falls).
- Travel takes 5 days, less 1 for a Guide, 2 for a Tracker, 3 for a Pathfinder and 1 for an Explorer, at least 1.

Confirming (`confirmBorderTravel`) parks the map, autosaves, then applies the trip on a copy of the party
(`MM6OutdoorBorderConfirmation.h`). The trip's days pass with the travel rest below, then the party rests once more if
it has any food, eats one food per day, and is left Weak if the food ran short. Characters who just became Weak say so.
The party arrives at the wrapped position, and its height is set from the target terrain once the map has loaded.

In MM6.exe, loading that autosave opens the travel dialog again at once. MM6.exe's confirmation (the case at
0x42C03B) calls its save routine 0x44F320 before the trip's days pass and before X and Y wrap. The save routine writes
the position the last drawn frame recorded (party offset 0x3C, copied every frame by the draw routine 0x435130) and
then puts the live one back. At least one frame is drawn between the crossing and the click on Yes, so the save holds
the party past the edge. Nothing on load clamps it, and the border check 0x45C560 offers the trip again. GrayFace
leaves this alone.

With `gameplay.fix_border_autosave` (default on, an owner decision rather than a GrayFace fix) the autosave stands the
party inside every edge it crossed, both at a corner, on the terrain (`borderAutosavePosition`). The edge is a terrain
tile boundary, and the party goes to the middle of the tile next to it, 256 units in, unless it can't stand there: on
water, on a slope too steep to stand on, or within its radius of a model's bounding box or of a decoration that blocks
movement. Then it tries the middle of the next tile in, one tile at a time straight across the map, and with nowhere to
stand all the way across it stays at the edge, where the dialog's No leaves it. Loading the autosave doesn't offer the
trip, and the party can walk away from the edge or back over it. Only the autosave's position changes, the trip, the
arrival and the parked map are the same. Without the flag the port saves the live position past the edge, which is
MM6.exe's.

On all 15 outdoor maps, along every edge that leads somewhere, sampled every 64 units where the ground inside the edge
is dry, most crossings get the tile next to the edge. The deepest is the twelfth tile in, on outa2's east edge, and none
stays at the edge. A crossing that needs a deeper tile can end up on a hilltop above the slope the party walked down.

## Travel rest

MM6.exe passes the days of a border trip, a coach or boat trip (0x49D9B0) and a training stay (0x49A040) through one
routine, 0x496180. It advances the clock and the calendar, clears both hirelings' daily ability, runs the party rest
0x484D40, then clears every character's recovery and daily spell casts (0x4962D6). The party rest resets the party and
character buffs and the temporary bonuses, and for each character who isn't dead, stoned or eradicated clears
Unconscious, Drunk, Fear, Sleep and Weak and restores HP and SP. Poison and disease then cut both to a half, a third or
a quarter by severity, and Insane leaves no SP. Recovery and the casts are cleared for dead characters too. Travel
never keeps a character's recovery.

The coach, the boat and training call the shared `restAndHeal(Duration)`, which does the same. The border trip does it
on its party copy.

The travel rest also marks the party as rested (0x4962CC), and so does closing the rest screen, see
[Nicolai's disappearance](mm6-events.md#nicolai-disappears-after-a-rest).

## Released items

MM6.exe's release path at 0x41FE70 throws the held item toward the horizontal mouse position, using the angle helper
at 0x45B880. The helper measures the pointer from the viewport center against depth 2000, initialized at 0x420CD2,
and the throw adds that angle to the party yaw at 0x42008A. The port follows it for MM6. MM7 keeps its forward throw.

## Other ways between maps

| Route | Where |
|---|---|
| Event `MoveToMap` (doors, teleporters, dungeon exits) | [MM6 events](mm6-events.md). An all-zero position means Party Start on another map, or stay put on this one. |
| Indoor entry and exit dialog | `MM6TransitionDialog`. Exit pictures 1 to 8 index MM6's own icon table, 0 is no icon. Text comes from `trans.txt`. |
| House exits | `MM6HouseExit.h`, see [houses and services](mm6-houses-and-services.md) |
| Stables and boats | `MM6Transport`, see [houses and services](mm6-houses-and-services.md) |
| Party death | Respawn on `oute3`, see [combat and monsters](mm6-combat-and-monsters.md) |

### Town Portal

Town Portal is cast from MM6's Water spellbook. Normal fails indoors. On a successful roll of 10 percent per Water
skill point, Normal and Expert return to the last town where the party entered a house. The six town destinations
come from `MM6.exe` 0x4C1F98, the cast path is 0x425D3E. A party with no recorded town uses New Sorpigal's destination.
MM6.exe instead indexes the row after the table before replacing the map ID with New Sorpigal.

Master opens MM6's town map with all six destinations. The button boxes come from 0x4BCAE4 to 0x4BCB08 and their
routing from 0x42E5E3. Picking a town takes 20 SP. A Gate Master opens the same map, takes no party SP or recovery and
uses his daily ability only when a destination is picked. Walking into any house in one of the six towns records the
last town, including a closed house, as at 0x43C3D8. The optional `LTWN` save section preserves it. Older saves have no
recorded town.

`gameplay.fix_travel_spells` defaults on. The Master town map pauses the game and takes recovery only when a town is
picked. It autosaves only when the destination is a different map, before its SP and recovery are taken. With the flag
off the map is unpaused, casting takes recovery before the map opens and picking a town also autosaves within the
same map.

### Lloyd's Beacon

Lloyd's Beacon opens MM6's own place and recall book. The cast routine at 0x425F6D gives each skill point one hour
at Normal, one day at Expert and one week at Master. The two maps named by the checks at 0x425FAF refuse the cast
without cost. The book's slot count comes from the caster's own Water mastery, one, three or five, at 0x40DC48.
Its picture and border positions are read from the executable's tables at 0x4BCABC and 0x4BCAD0. The place and recall
backgrounds and their placement follow 0x40DB65 and 0x40C8B0.

The slot click at 0x42E16F charges SP and recovery for either setting or recalling a beacon. Closing the book or
recalling an empty slot costs nothing. Setting stores the party's map, position, facing, expiration and a 92 by 68
preview. Recalling on the same map moves the party directly. Recalling to another map leaves and loads the maps
normally. Opening the book clears expired beacons, as at 0x40DCC1.

`gameplay.fix_travel_spells` moves Lloyd's cross-map autosave ahead of its SP and recovery charge. With the flag off
the autosave keeps those costs, as in vanilla. The optional `BEAC` save section preserves every character's beacons
and previews. Older saves have no beacons. Both v5 first-map and v7 session saves preserve beacons and the recorded
Town Portal town. A beacon does not change which save format the first-map capture can represent.

## Map timers

Map scripts' `OnTimer` and `OnLongTimer` triggers get their first alarm from the map's last visit in the visit block.
In MM6.exe only an `OnLongTimer` without a half-minute interval can fire at once on entry, when the map was never left
or was left a day or more ago. Every other timer gets a calendar alarm from now. A daily timer's hour byte is used as
is, so an hour past 23 means that many hours after the next midnight.

`gameplay.fix_map_timers` (default on) applies GrayFace's timer fix. Rules and the `TIMR` save section are on
[MM6 events](mm6-events.md#triggers-and-timers).

## Doors and indoor faces

- Doors use the shared door code. The 80-byte MM6 record has the MM7 width. With `gameplay.fix_door_state_switch`
  (default on), door action 3 switches a door even while it moves, as GrayFace does (`mm6::switchDoorEvenIfMoving`).
- Pressure plates: MM6.exe runs the event of a plate the party steps on, and also of a plate face the party collides
  with that isn't its floor, every frame it pushes against it. MM6 maps have wall and ceiling plates that rely on this
  (doors, teleports, traps, a password question). The port runs the wall plate event at the end of the frame
  (`Indoor.cpp`). MM7 still ignores wall plates.
- Event face changes (texture and attribute bits) address faces by global index, see [MM6 events](mm6-events.md).
- No save section stores indoor face changes. A face change survives only when the map's reload script reapplies it.
  `MM6IndoorFaceOverrides.h` keeps only the override types.

## Decorations

MM6.exe treats 14 decoration rows as interactive (`isInteractiveDecoration` in `MM6Decorations.h`). With no map
event, clicking one runs global event `decorVars[eventVarId] + 400` and hovering names it by that event's topic. On
respawn, `decorationGlobalEvent` picks the first event with MM6.exe's own odds. `ChangeEvent` (opcode 42) rebinds it.

MM6 decoration collisions follow the feet-centre height check at `0x45F180`, so hanging lights and cages do not
block a party walking underneath. Ground-level solid decorations still block movement. Mouse picking and the
other titles' collision rules are unchanged.

## Chests

Shipped maps have 20 chest records each, 4,204 bytes: a 4-byte header (id, flags), 140 item slots of 28 bytes, then
140 signed 16-bit grid cells (`MM6ChestPlacement.h`, `MM6ChestGridWire.h`). MM6's map writer saves the whole in-memory
record, grid included. MM6.exe reads only the first 81 cells, the 9 x 9 grid. Every other access to the grid indexes
it by the chest's width times height, and the map loader and writer copy the record whole (checked in the disassembly
around 0x41de90 to 0x41f4d1). The other 59 cells hold our later chest pages, see [Placement](#placement).

### Generation

Random chest items are generated for all 20 chests when a map loads (`tryActiveChestMapLoad` in
`MM6ChestMapLoadRoute.h`, called from `Engine.cpp`). The live route is admitted for the first map of a New Game and for
the target of a map change. Any other load keeps the blocking guard, and the MM7 generator throws for MM6. A map
change that skipped `mm6::leaveMap` used to end there. `startMapTransition` now also runs it for a reload of the map
the party stands on, and the Town Portal and Lloyd's Beacon books run it before their map change.

- Shipped chests hold fixed item ids and random markers -1 to -6. MM6 has a seventh row that always gives tier 7.
- The generator draws once before scanning. Each marker rolls 1 to 5 attempts and remaps its tier with MM6's own 7 x 7
  table against the map's treasure level. The first attempt reuses the previous probability roll, only extra attempts
  draw a new one. Below 20% gives nothing, 20% to under 60% gold, 60% and up an item.
- The item picker draws an artifact candidate from MM6's 30 artifacts on every call. At tier 6 a 5% roll gives it, if
  not yet generated and under the cap of 13. The All Artifacts mod replaces that test with "not yet collected", see
  [Mods and the Atlas](mods-and-atlas.md#all-artifacts-for-mm6). Otherwise it draws against the weights of regular items
  1 to 399, each at exactly its weight. MM6.exe gives item 1 one chance more and the last weighted item one less, see
  [characters, items and spells](mm6-characters-items-spells.md).
- Draws use the MM6 gameplay LCG. MM6's initial seed is not known, so the port seeds it once from platform entropy at
  New Game and saves the LCG state in `CHST`.

### Placement

The chest grid is 9 x 9 with fixed pixel offsets, as MM6's chest UI hard-codes. `dchest.bin` carries unused 14 x 10
metadata. Items are placed once in shuffled order, with a footprint of `(pixels - 14) / 32 + 1` cells per axis from the
icon size. In MM6.exe an item that doesn't fit keeps its slot with no cell and is never shown. With
`gameplay.fix_chest_overflow` (W13) such a chest is laid out again, artifacts and quest items first, then the most
valuable, packed into rows when that shows more of them. What still has no room goes on a second page, and on further
pages once that is full, each filled in row order, most valuable first. A chest whose items all fit has one page and
looks and draws exactly as in MM6.exe.

- The chest screen shows a page button above the exit button, the page number and MM6's `con_arrr` arrow, only while
  the chest has more than one page. It turns to the next page, and from the last back to the first. Items are taken
  from any page.
- Each item on a later page takes one of the 59 spare grid cells, as `1 + slot + 140 * cell`, in page order, and the
  first item of each page after the second is negated (`encodeChestPages`). So a chest holds 59 items past its first
  page, on as many pages as they need. Anything past that would stay hidden, as in MM6.exe. Taking the last item of a
  page closes the page up.
- Real data, 1,000 rolls of every chest of all 67 maps, each placed with the chest random state the generation left:
  35,512 of the 357,324 chests that got items have more than one page, on 52 maps. 790 have three pages, 24 have four,
  none more. The most items past a first page is 19, and no item stays hidden.

### Taking items

MM6.exe's chest click (0x41F080) finds the item under the cursor and hands it over. A gold pile (item type 18) goes
to the gold-find routine 0x41EDE0 instead, the one every shared gold find uses: Factor, Banker and Pirate bonuses, the
hirelings' share, the "You found ... gold" status line and sound 200. The port does the same through
`Party::foundGold`, and the chest takes the pile out with the credited gold in one staged step (`takeMm6ChestItem`).

Right-click identification and repair update the live item and its native chest condition word together. Other
item fields, opaque bytes, chest RNG and reroll eligibility remain unchanged; inspection does not claim the loot.
The port supports Space to collect one item from the current page and Control+Space to collect across pages.
Both use the same native pickup transaction as a mouse click. Items go to the active backpack when space permits;
an item that does not fit remains on the cursor. Taking loot ends that chest's reroll eligibility.
The interaction press that opens an MM6 chest is consumed until release. Holding Space through the opening cannot
also take loot; a new press inside the chest still collects one item, or all pages with Control. The guard follows
the mapped interaction key and gamepad button.

A held item can be returned to an empty area of the current chest page. The placement stages the live chest and
native map record together, carrying all 28 item bytes through the move. Occupied cells, an oversized item or a
full record/page table refuse without changing the chest or cursor. Depositing an item also claims the chest's
reroll result, so the added item cannot become part of a new randomized layout.

Chest types 1, 2 and 6 put their grid at (18, 30), the others at (42, 34) (`MM6ChestTypeLayout.h`). The click, the
hover name and the right-click info box all map the cursor through the chest's own type. Of the 53 maps a game test
could enter (all but the 14 dungeons no map script leads to), d04, d08, d09, d11, t2 and t7 have chests of types 2
and 6, and none has type 1.

### Traps

A chest is trapped when flag bits 0 and 1 are both set (`MM6ChestTrapDecision.h`).

- Disarm score (`chestDisarmScore`): Disarm Trap level, doubled for each of artifact 410 worn as a cloak, artifact 415
  in either hand and any unbroken item of Thievery, plus 4 for a Tinker, 6 for a Locksmith and 8 for a Burglar, times
  2, 3 or 4 by mastery.
- With a score above 0, the trap is disarmed when `score + random(10) > 5 * map difficulty`. Otherwise a random fire,
  electricity, cold or poison trap goes off. MM6's cold and electric trap sprites (812, 813) are swapped against their
  MM7 names.
- When the trap sprite expires within 1024 units of the party, each character takes `5 + Nd20` of that element, with N
  from the map's trap dice. A character with Perception avoids it when `random(perception + 20) > 20`, using the raw
  skill byte with its mastery bits.

### Artifacts in unopened chests

An artifact a chest's generation puts on the found list carries condition bit `0x400` in its item record until the
chest's first opening places it on one of the chest's pages. With `gameplay.fix_unopened_chest_artifacts` (W12, default on), a timed
respawn takes the marked artifacts of the map's old chests off the found list before the chests generate again, so
they can be rolled again. Event opcode 69 does the same for one chest.

## GrayFace travel and map fixes

| Fix | Flag or place |
|---|---|
| Map timers count from their last firing (W1) | `gameplay.fix_map_timers` |
| Sunrise light at 5:00 (W5) | `gameplay.fix_sunrise_light` |
| Coach and boat autosave before the fare (W7) | `gameplay.fix_travel_autosave` |
| Travel speech delay (W8) | `gameplay.fix_travel_speech_delay` |
| No border offer while flying (W9) | `gameplay.fix_flying_border_offer` |
| Ground items don't leak between maps (W11) | By design, each map rebuilds from its own data |
| Artifacts in unopened chests can be found again after a respawn (W12) | `gameplay.fix_unopened_chest_artifacts` |
| Chest items that have no room go on a second page (W13) | `gameplay.fix_chest_overflow` |
| Sprite and texture animation frame timing (W24) | Shared code |

Open: GrayFace's map data fixes (W29, the Free Haven Smuggler's Guild door, is in GrayFace's patched `Outc2.odm`).
The full list is on the [GrayFace patch reference](mm6-grayface-patch-reference.md).

## Indoor slope and doorway clearance

MM6 keeps indoor floors with an upward normal of at least 0.5 stable. The original fixed-point comparison is
`0x8000` at `MM6.exe 0x464456`. The Abandoned Temple's secret-door ramp lies within that range. Applying the shared
MM7 threshold prevents ordinary walking and jumping from reaching the door.

MM6's upper collision sphere has half the lower radius, using integer division, and its center is 32 units below
party height. Original setup is at `0x4644AE` through `0x464554`. This allows the native narrow secret doorway to be
entered with ordinary party height. MM7/MM8 retain their existing dimensions and slope threshold. The real-map
regressions in [GameTests_MM6Dungeons.cpp](../test/Bin/GameTest/GameTests_MM6Dungeons.cpp) cover both approach modes,
closed-door and solid-wall blocking, and rejection of steeper neighboring rock. They disable actors and start below
the ramp to isolate movement. See the [installed repair record](mm6-campaign-status.md#december-16-abandoned-temple-movement-repair)
for delivery checks and the remaining ordinary owner retest.

## Source

- [MM6MapTransition.h](../src/Engine/MM6/MM6MapTransition.h), [MM6MapVisit.h](../src/Engine/MM6/MM6MapVisit.h),
  [MM6ParkedMapSection.h](../src/Engine/MM6/MM6ParkedMapSection.h),
  [MM6MapTimerSection.h](../src/Engine/MM6/MM6MapTimerSection.h)
- [MM6OutdoorWire.h](../src/Engine/MM6/MM6OutdoorWire.h), [MM6OutdoorSky.h](../src/Engine/MM6/MM6OutdoorSky.h),
  [MM6OutdoorBorderTravel.h](../src/Engine/MM6/MM6OutdoorBorderTravel.h),
  [MM6OutdoorBorderEligibility.h](../src/Engine/MM6/MM6OutdoorBorderEligibility.h),
  [MM6OutdoorBorderConfirmation.h](../src/Engine/MM6/MM6OutdoorBorderConfirmation.h),
  [Outdoor.cpp](../src/Engine/Graphics/Outdoor.cpp)
- [MM6IndoorSnapshot.h](../src/Engine/Snapshots/MM6IndoorSnapshot.h),
  [MM6IndoorWorldPlan.h](../src/Engine/MM6/MM6IndoorWorldPlan.h),
  [MM6IndoorFaceOverrides.h](../src/Engine/MM6/MM6IndoorFaceOverrides.h), [Indoor.cpp](../src/Engine/Graphics/Indoor.cpp)
- [MM6Decorations.h](../src/Engine/MM6/MM6Decorations.h), [MM6Archive.h](../src/Engine/MM6/MM6Archive.h)
- [MM6ChestPlacement.h](../src/Engine/MM6/MM6ChestPlacement.h), [MM6ChestGridWire.h](../src/Engine/MM6/MM6ChestGridWire.h),
  [MM6ChestTrap.h](../src/Engine/MM6/MM6ChestTrap.h), [MM6ChestTrapDecision.h](../src/Engine/MM6/MM6ChestTrapDecision.h),
  [MM6ChestDisarmScore.h](../src/Engine/MM6/MM6ChestDisarmScore.h),
  [MM6ChestTypeLayout.h](../src/Engine/MM6/MM6ChestTypeLayout.h),
  [MM6ChestSeedAndOwnership.h](../src/Engine/MM6/MM6ChestSeedAndOwnership.h), [Chest.cpp](../src/Engine/Objects/Chest.cpp)
- [MM6TransitionDialog.h](../src/GUI/UI/MM6TransitionDialog.h), [GameConfig.h](../src/Application/GameConfig.h)
  (`gameplay.fix_*`)
- Game tests: `GameTests_MM6MapTravel.cpp`, `GameTests_MM6MapVisit.cpp`, `GameTests_MM6Transition.cpp`,
  `GameTests_MM6Chest.cpp`, `GameTests_MM6Decorations.cpp`, `GameTests_MM6WallPlate.cpp`, `GameTests_MM6Dungeons.cpp`,
  `GameTests_MM6MapSweep.cpp` in [test/Bin/GameTest](../test/Bin/GameTest)
- Tools: [run_mm6_map_sweep.py](../tools/run_mm6_map_sweep.py)

See also: [Events](mm6-events.md), [Houses](mm6-houses-and-services.md), [Save format](mm6-save-format.md), [Combat](mm6-combat-and-monsters.md), [GrayFace](mm6-grayface-patch-reference.md)
