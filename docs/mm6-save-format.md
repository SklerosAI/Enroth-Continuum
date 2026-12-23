# MM6 save format

How the MM6 port saves and loads a game: the `.ec6` container, its sections and versions, the write and load paths,
the slot policy, and what a save does and doesn't hold.

The MM6 port has its own save format. It does not read or write original MM6 `.mm6` saves, and it never touches the
MM7 `.mm7` saves or the MM7 profile. An importer for original saves would be a separate feature, no native MM6 save
was ever inspected.

## Container

Every MM6 save is one EC6 container, encoded and decoded by `mm6::encodeSaveContainer` and
`mm6::decodeSaveContainer` in `MM6SaveContainer.cpp`. All integers are little-endian.

File header, 24 bytes:

| Offset | Size | Field |
|---|---|---|
| 0 | 8 | Magic `EC6SAVE\0` |
| 8 | 2 | Container version, 1 to 7 accepted by the container layer |
| 10 | 2 | Flags, must be 0 |
| 12 | 2 | Section count, 1 to 32 |
| 14 | 2 | Reserved, must be 0 |
| 16 | 4 | Total file size, must equal the real size |
| 20 | 4 | CRC-32 (IEEE, reflected `0xEDB88320`) of everything after the header |

Each section follows with a 16-byte header and its payload:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | Tag, four characters from `A-Z`, `0-9` and `_` |
| 4 | 2 | Flags. Bit 0 is "required", every other bit must be 0 |
| 6 | 2 | Reserved, must be 0 |
| 8 | 4 | Payload length, at most 32 MiB |
| 12 | 4 | CRC-32 of the payload |

Limits: the file is at most 64 MiB, tags are unique, and nothing may follow the last section. The decoder checks the
header, every section header and both checksums before it returns anything. A required section with a tag outside
the container's known-tag list is refused. An optional section with an unknown tag is kept as opaque bytes.

The container layer only frames bytes. Which sections a given version must hold is checked one level up by the
manifest decoders (`decodeRawSave`, `decodeSessionSave`, the v3 to v6 decoders and the slot shells in
`MM6AtomicSaveFile.cpp`). Those decoders want an exact section set. A missing, extra or duplicate section is refused,
and so is a required section marked optional or the other way round. The v5 slot shell accepts optional `LTWN`,
`BEAC` and final `THMB` after its 26 required owners. The v7 slot shell also wants `PRKM` after the 19 raw owners, then
paired `GNPC` and `RNGS` when present, followed by optional `TIMR`, `ARTC`,
`CHRL`, `LTWN`, `BEAC`, `ARCO` and `THMB` sections in that order. The pair uses required owner flags, but older v7 saves without
both owners remain readable. A partial or misordered pair is refused.

### Section payloads

Every payload except `ACTR` and `THMB` starts with its own one-byte payload version, separate from the container
version. `ACTR` starts with the four bytes `ACTR` instead. `THMB` is a fixed-size RGBA image without a payload header.
Decoders accept exactly the version they write. There is no migration between payload versions, a save with any other version byte is refused. Changing a payload layout means bumping its
version byte and deciding what happens to saves written before, see [Changing a section](#changing-a-section).

## Container versions

| Version | Sections | Status |
|---|---|---|
| 1 | 18: the v2 set with logical `ITEM` and `HELD` v1 in place of `INVR` and raw `HELD`, and no `SHOP` | Not written by the game. `KnownSaveFields` and the v1 atomic writer only serve unit tests. |
| 2 | The 19 raw owners, see below | Never written as a file by the game. It is the core of v3 to v7, and the new game stages its first save as v2 bytes in memory. |
| 3 | v2 + `ACTR`, `GNPC`, `RNGS` (22) | Only nested inside v4 and v5. |
| 4 | v3 + `EVRT` (23) | The first-map anchor kept in memory, see [First-map saves](#first-map-saves-v5). |
| 5 | v4 + `SPRT`, `ARTR`, `DECR`, then optional `LTWN`, `BEAC`, `THMB` (26 to 29) | Written: a save on the first map of a session that never left it. |
| 6 | Outdoor: v5 + `VIST` (27). Indoor: v2 + `GNPC`, `RNGS`, `EVRT`, `IFOV`, `IACR`, `ISCR`, `IDCR`, `IDRT`, `ISRT`, `IART` | No codecs. An unused outdoor slot shell and writer remain. |
| 7 | v2 + `PRKM`, optional resume pair and suffixes (20 to 29) | Written: every other save. `SESSION_SAVE_VERSION`. |

A slot file on disk is always v5 or v7. The slot shell (`decodeNumberedSlotShell`) picks v7 when the container version
is 7 and v5 otherwise, and both validators run the full staging pass before a file is trusted.

## Section table

The 19 raw owners, in file order. `RawSaveFields` holds their decoded form.

| Tag | Payload ver. | Codec | What it stores |
|---|---|---|---|
| `PART` | 6 | `MM6CoreSaveFields.cpp` | Party scalars, see below |
| `CHAR` | 4 | `MM6CoreSaveFields.cpp` | Four characters, see below |
| `QEST` | 1 | `MM6DurableSaveFields.cpp` | Quest bits 1 to 512, autonote bits 1 to 208, award bits and character event bits per character |
| `EFFT` | 1 | `MM6DurableSaveFields.cpp` | The 19 condition clocks of each character |
| `INVR` | 1 | `MM6RawInventoryFields.cpp` | Each character's 138 native 28-byte MM6 item records, 126 grid index words and 16 equipment index words, kept bit for bit |
| `HEAD` | 1 | `MM6SaveMetadata.cpp` | Display name, active map file name, playing time |
| `TIME` | 1 | `MM6SaveMetadata.cpp` | Simulation clock ticks. The frame delta and OS tick are not saved |
| `UIST` | 1 | `MM6SaveMetadata.cpp` | Active character (must agree with `PART`) and a reset-transient-UI flag |
| `VISU` | 1 | `MM6SaveMetadata.cpp` | The 50 active screen overlays. A v7 save writes an empty list, hit flashes over actors don't survive a load |
| `MAPS` | 1 | `MM6MapSaveFields.cpp` | The native `.ddm`/`.dlv` delta of all 67 maps of the title, as archive entries, see below |
| `RESC` | 1 | `MM6NpcSaveFields.cpp` | All 501 NPC records, 51 NPC group words and the active count, as a port-defined record, not a native layout |
| `RSTS` | 1 | `MM6ResistanceSaveFields.cpp` | Base and bonus values of the 11 resistance channels per character |
| `HELD` | 2 | `MM6RawHeldItemSaveFields.cpp` | The cursor item as one native 28-byte record, empty with free hands. A load puts it back on the cursor |
| `BUFF` | 1 | `MM6BuffSaveFields.cpp` | 20 party and 4 × 24 character buff slots: expiry, power, mastery, overlay, caster, GM flag |
| `HIRE` | 1 | `MM6HirelingSaveFields.cpp` | The two hireling NPC copies, their display names and their sacrifice timers |
| `RCVR` | 3 | `MM6RecoverySaveFields.cpp` | Recovery clocks, daily spell counters, event clocks and the Armageddon state, see below |
| `CHST` | 1 | `MM6ChestSaveFields.cpp` | The chest-generation LCG state, the 30 generated-artifact flags, and the active map's decoded delta as the source for later chest writes |
| `SCLK` | 1 | `MM6ShopGuildClockFields.cpp` | 68 refresh deadlines: shop rows 1 to 47 and guild rows 119 to 140. Shop 47 and guild 119 share a slot, as they do in the original |
| `SHOP` | 1 | `MM6ShopStockFields.cpp` | 120 × 12 native 28-byte shop and guild stock records, the physical layout the original new-game initializer fills |

Details for the rows above:

- `PART`: gold, food, bank gold, playing time, position, yaw and pitch, active character, vertical velocity, flight Z,
  water and lava timer, fall start Z, flying, the two party flag words, fine, deaths, prison terms, bounties
  collected, reputation, bribes, the tavern drink bits and the 21 tavern tips. Then the bounty of each of the three
  town halls (New Sorpigal, Misty Islands, Silver Cove), each as the time of its next monster roll, the monster and
  its killed flag. The capture refuses bounty state in the inherited fourth and fifth town hall slots.
- `CHAR`: name, sex, class, face, voice, level, experience, HP, SP, skill points, 7 base stats, 31 skills, 99
  learned-spell flags, stat bonuses, AC, level and age modifiers, birth year, the 7 pure-stat-potion flags, quick
  spell, spellbook page, and 8 raw runtime bonus bytes whose original meaning is unknown.
- `MAPS`: the active map's entry is the delta it would be parked with now. A visited map's entry is the delta it was
  parked with. A map the party never entered keeps its shipped delta.
- `RCVR`: last regeneration, days without rest, recovery and turn-based recovery per character, the daily Divine
  Intervention, Armageddon and Fire Spike counters, the 59 event clocks (10 counters, 29 history, 20 others), and the
  Armageddon timer, damage and push count. Its playing time must agree with `PART` and `HEAD`.

Added by v3 to v7:

| Tag | Payload ver. | Codec | In | What it stores |
|---|---|---|---|---|
| `ACTR` | magic | `MM6ActiveActorSection.cpp` | v3+ | The active map's whole actor list in PID order |
| `GNPC` | 1 | `MM6GeneratedNpcSaveFields.cpp` | v3+, v6 indoor | Generated NPC rows of the active map, joined to their actor slots |
| `RNGS` | 1 | `MM6GameplayRngSaveFields.cpp` | v3+, v6 indoor | Gameplay random generator state |
| `EVRT` | 2 | `MM6EventRuntimeSaveFields.cpp` | v4+, v6 indoor | Per visited map: respawn count and day, map and decoration variables, decoration bindings |
| `SPRT` / `ISRT` | 1 | `MM6V5SpriteRuntimeFields.cpp` | v5+ / v6 indoor | Runtime fields of ground sprites that the native record narrows |
| `ARTR` / `IART` | 1 | `MM6V5ActorRuntimeFields.cpp` | v5+ / v6 indoor | Runtime fields of actors that the native record narrows |
| `DECR` | 1 | `MM6V5DecorationRuntimeFields.cpp` | v5+ | Outdoor decoration runtime state |
| `PRKM` | 1 | `MM6ParkedMapSection.cpp` | v7, required | The live lists of the active map and every visited map, see below |
| `TIMR` | 1 | `MM6MapTimerSection.cpp` | v7, optional | Per map, when each of its four periodic event timers last fired |
| `ARTC` | 1 | `MM6ArtifactCollectionSection.cpp` | v7, optional | The 30 picked-up flags of artifacts 400 to 429, the cap's count and the All Artifacts mod's ledger |
| `CHRL` | 1 | `MM6ChestRerollSection.cpp` | v7, optional | The chests the chest reroll mod can still reroll, each with its loot layout |
| `LTWN` | 1 | `MM6LastTownSection.cpp` | v5 and v7, optional | The last town whose house the party entered, as a canonical lower-case outdoor map file name |
| `BEAC` | 1 | `MM6BeaconSection.cpp` | v5 and v7, optional | Up to five beacons per character, with destination, expiration and a 92 by 68 RGBA preview |
| `ARCO` | 1 | `MM6ArcomageSection.cpp` | v7, optional | The 21-bit Arcomage championship victory mask and permanent Magister reward claim |
| `THMB` | None | `MM6SaveThumbnailSection.cpp` | v5 and v7, optional and final | A 150 by 112 RGBA viewport preview for the save and load menus |

`PRKM` holds, per map of the session and sorted by name: the map name, the 75 map and 125 decoration event
variables, the actor list as full actor images, and the ground-item sprite list. Each item's fields follow its actor or
sprite image, except the item record's pad byte, which only the image holds. MM6's own records set it, the seven
Temple Gongs in `t6.blv` have `0x80` there.

`SPAW` (`MM6SpawnedActorSection.cpp`) has a codec and unit tests but is in no manifest. `VIST`, `IFOV`, `IACR`,
`ISCR`, `IDCR` and `IDRT` are only known tags, with no codec. `ITEM` and v1 `HELD` belong to v1 only.

`PRKM` must round-trip exactly. The encoder re-decodes its own output and refuses a payload that doesn't come back
byte for byte, and the decoder refuses a payload that doesn't re-encode to the same bytes. Map names in `PRKM` and
`TIMR` are canonical lower-case `.odm`/`.blv` names.

`TIMR` arrived after v7 shipped, without a container version bump. It is written optional, after `PRKM`, so a v7 save
without it still loads, and its maps then start with no recorded firings. It only matters with
`gameplay.fix_map_timers`, see [Travel and maps](mm6-travel-and-maps.md).

`ARTC` came later the same way, after `TIMR`. It is written only once the ledger started, when the party picked up an
artifact or the All Artifacts mod was consulted, so a game with neither saves the same bytes as before. A save without it loads with an empty ledger. A first-map
v5 save has no `ARTC`, see [Mods and the Atlas](mods-and-atlas.md#all-artifacts-for-mm6).

`CHRL` follows `ARTC` the same way, written only when a chest can be rerolled. Its payload is the version byte, a
16-bit count, then per chest, sorted by map name and chest index: the map name with a length byte, the chest index and
140 signed slot bytes (a marker -1 to -7, 0 for empty, 1 for a fixed item). The decoder refuses an unsorted or
duplicate chest, a layout without a marker and trailing bytes, so a payload re-encodes to the same bytes, and the
encoder decodes its own output before it returns. See [Mods and the Atlas](mods-and-atlas.md#chest-reroll).

`LTWN` follows `CHRL` in v7 and `DECR` in v5, and is omitted before any town is recorded. A missing section means
no recorded town. Its payload is a version byte, a one-byte name length and the town's map file name. Staging checks
that the map belongs
to MM6's six Town Portal destinations before publishing it.

`BEAC` follows `LTWN` and is omitted when no beacon is set. A missing section loads an empty beacon set. Its version
byte and one-byte count precede at most 20 entries ordered by character and slot. Each entry holds the owner and
slot, a canonical map file name, expiration ticks, finite position, facing, the additional native word and the fixed-size
RGBA preview. Staging resolves every map name and builds all previews on detached state before publishing the party.
The v2 manifest still refuses beacons. First-map v5 saves preserve the last town and beacons in optional `LTWN`
and `BEAC` sections while retaining their generated NPC and random-state owners. Both formats share the same detached
beacon staging and capture, including the previews.

`ARCO` follows `BEAC` and is omitted before any recorded victory or reward claim. Its six-byte payload is version 1,
a little-endian 32-bit victory mask for taverns 92 through 112, and one boolean claim byte. Bits outside the 21 venues,
a nonboolean claim, a duplicate owner or another payload version refuse the save before publication. Older v7 saves
without the section load an empty championship owner. Championship state forces a v7 save even on the first map.

`ARNA` follows `ARCO` and holds version 1 plus the four native byte-sized Arena win counters, Page through Lord.
It is omitted while all counters are zero. Missing sections in older files load zero wins. Duplicate, required,
wrong-version and wrong-size owners refuse before publication. Nonzero Arena counters force a v7 save even on the
first map. Native rank awards remain in each character's ordinary award bits. Arena fights cannot be saved in progress,
and leaving the Arena does not replace the previous autosave with an Arena slot.

The trilogy's compatible MM6 identities are Magister 299, Architect 399 and Warlord 581. The first two reuse unused native
rows. Only the explicit compatible artifact identity 581 extends the plain item and cursor adapters. It must have a ring
artifact template and cannot acquire standard or special enchantment semantics. Native random generation and shop
stock ranges remain unchanged. Owning 581 also forces v7. Character transfer and foreign-ring acquisition remain future
work, described in [the trilogy collection](arcomage-three-rings.md).

`THMB` follows every gameplay section and contains exactly 67,200 bytes, with red, green, blue and alpha bytes
per pixel in top-to-bottom row order. Saves without it load with no preview. The codecs retain it for canonical
round trips, but live staging does not publish it as gameplay state. Saving captures the world viewport after the
gameplay candidate is built, then the normal atomic writer commits both together. A capture failure omits the
preview. Replacement keeps the complete previous primary, including its preview, as the backup. The load list
continues to admit validated primary slots only, without silently restoring a damaged primary from its backup.

### Native map deltas

`MAPS` and `CHST` carry original-format MM6 map deltas, not a port format. A decoded delta is: an 8-byte reset
header (respawn count and last respawn day), the revealed-map bits, counted actor records of 548 bytes, counted ground
item records of 100 bytes, counted chest records of 4,204 bytes (header, 140 item records of 28 bytes, 140 grid
cells), indoors the door block, then 200 persistent event bytes and a 56-byte visit block (last visit time, sky name,
fog). MM6 deltas have no per-face attribute or decoration flag section, unlike MM7. A chest item record can carry the
GrayFace chest artifact condition `0x400`, see
[Travel and maps](mm6-travel-and-maps.md#artifacts-in-unopened-chests). A chest's grid cells past the first 81, which
MM6.exe never reads, hold its later pages, see [Travel and maps](mm6-travel-and-maps.md#placement). The delta codecs live in `MM6OutdoorWire.cpp`
and the indoor world plan. [Travel and maps](mm6-travel-and-maps.md) owns the details.

## What is and isn't saved

A v7 save holds the 19 raw owners, every map's delta and every parked map's live lists. A load rebuilds the active map
from its parked delta and lists, the same way the party returning to a map in the same session does. The active map's
generated NPC pool and the gameplay random endpoint are also captured in paired `GNPC` and `RNGS` owners. Saves written
before the pair was added omit both and retain native NPC generation and random-state behavior on load.

Not held by a v7 save:

- Carried items without their native record. `INVR` keeps each item's 28-byte record, and the capture
  (`captureBoundedInventory` in `MM6BoundedInventoryProjection.h`) writes it back for items without a bonus, gold,
  artifacts and relics 400 to 429 (`MM6PlainItemProjection.h`), items with a standard bonus
  (`MM6StandardItemProjection.h`) and items with any of the 58 special bonuses the generator gives
  (`MM6SpecialItemProjection.h`). A capture writes back only the fields a projection maps, the identified and broken
  bits, a wand's charges, a gold pile's amount and a standard bonus. Every other byte, the chest artifact condition
  `0x400` among them, goes back as it came. An item that came without a record, or whose record the projections
  don't accept, makes the capture throw and the save is refused. Items on the ground and in chests are not limited
  this way, they ride in `PRKM` and the map deltas.
- Indoor face changes. v7 has no `IFOV`, so a face change survives only when the map's reload script reapplies it.
- Transient state: screen overlays, an in-flight map change (refused), the turn-based queue and frame timing.

A save in turn-based mode is an ordinary save, and every load comes back in real time. MM6.exe clears the party's
turn-based flag (0x908E30) at 0x45395A, in the routine that enters the game after a New Game or a load, read
statically. Its only other writes to the flag are the mode toggle (0x42B142, 0x42B15C) and the party reset
(0x453E32). Whether MM6.exe's own Save menu is open to turn-based mode was not traced.
A load over a running game ends that game's turn-based mode and any rest in progress first
(`loadSlotOverSession`). The quick load key works from the rest screen, so that is where a rest in progress meets a
load. Nothing saves in the middle of a rest: the rest screen takes no save input and closing it finishes the rest, and
the `RCVR` capture still refuses that state.

A save with an item on the cursor is always v7, a first-map v5 save admits only an empty cursor.

A first-map v5 save is the exception where the actor, sprite and decoration runtime sections hold the active map
directly instead of `PRKM`.

## Saving

Entry points, all in `src/GUI/UI/MM6SaveLoadMenu.cpp` and reached from `src/Engine/SaveLoad.cpp` when the title is MM6:

| Path | Function | Slot |
|---|---|---|
| Save menu | `mm6SaveFromMenu`, then `saveFirstMapManualSlot` | The selected `saveNNN.ec6`, or the first free one |
| Autosave | `mm6AutoSave`, then `saveSessionSlot` | `autosave.ec6` |
| Quick save, F5 | `mm6QuickSave`, then `saveSessionSlot` | `quicksaveN.ec6`, rotating with `gameplay.QuickSavesCount` |
| Crash autosave | `writeCrashAutosave`, then `saveSessionSlot` | `crashsave.ec6` |

`mm6::saveSlot` in `MM6FirstMapManualSave.cpp` does the work. It needs an armed session (see below) and a profile root.
Then it either captures a first-map v5 save or, when there is no anchor, an item is on the cursor or the v5
capture refuses, calls `captureSessionSave` for v7, and commits the bytes through `writeNumberedSlotCandidate`. It never
throws. It returns one of:

| Outcome | Meaning | Menu message |
|---|---|---|
| `MANUAL_SAVE_COMMITTED` | New primary and backup are durably in place | `LSTR_GAME_SAVED` on the status bar |
| `MANUAL_SAVE_REFUSED` | Nothing written: unarmed session, no root, or state the save can't hold | "This game can't be saved here yet" |
| `MANUAL_SAVE_NOT_WRITTEN` | The write failed before the primary was replaced, the slot is unchanged | "Save failed, the slot was not changed" |
| `MANUAL_SAVE_UNCONFIRMED` | The write failed after the primary may have been replaced | "Save could not be confirmed..." |

A failed quick save rolls the quick-save index back. An autosave that isn't committed shows the same message and error
sound, and gameplay goes on. Without a profile root (a RAM user filesystem, as in game tests without a test profile)
it is only logged.

An autosave, crash save or quick save file that doesn't pass the checks below, damaged or of another version, doesn't
block its slot. Once the new save is durable, the shared writer moves it into the profile's
`quarantined-saves/save-NNNN` folder with a `notice.json`, and Atlas reports it. A numbered slot with such a primary
still refuses, and the player can pick another one. Files named `<file>.set-aside-N` from older builds stay where they
are.

`captureSessionSave` is read-only. It refuses when no map is settled, a map change is pending, the
item on the cursor has no native record, or the map cache shape changed. It takes the raw owners from the session template (the owners
the session was created or loaded with), overwrites every owner it can capture live, captures every map with
`captureSessionMaps` (the active map parked as leaving it now would park it), fills `MAPS` from the parked deltas and
`pMapDeltas`, and builds `CHST` from the active delta. The inventory capture keeps the template's native item records
for items that didn't change.

### Arming

A session can be saved only once it is armed (`isManualSaveArmed`). A new game arms itself when the first map is ready
(`armNewGameSessionAtFirstMap`), and a load arms the loaded session. A new game whose first save couldn't be staged
stays unarmed and shows "This party can't be saved yet". Starting a new game or loading disarms the old session.

### First-map saves (v5)

A new-game session starts with a v4 anchor in memory (`armFirstMapManualSave`): the staged new-game owners plus the
native actor slots, `ACTR` and the `EVRT` decoration bindings of the first map, `oute3.odm`. While the party has never
left that map, a save is a v5 save built from the anchor (`writeV5FirstMapNativeLiveSave`). The first `leaveMap`
drops the anchor and every later save of the session is v7. Loading a v5 save restores the anchor, so a session loaded
on the first map saves v5 again until it leaves.

A v5 save keeps the first map's ground items and actors in their native slots, so it can't hold a picked-up ground
item, whose slot is emptied, or an added one. When the v5 capture refuses, `saveSlot` writes a v7 save of the session
instead, the same save it writes after the party has left. This also covers an item held on the cursor. The new v7
capture retains `GNPC` and `RNGS`, but has no `DECR`. Of the first map's decorations only their event variables are
kept, in `PRKM`, as for every map of a v7 save. A session loaded from it has no anchor and saves v7.

### Autosaves

The port autosaves through `autoSave()`:

- After a new game, once the party stands on the first map (`Game.cpp`).
- On a change to a different map through `startMapTransition`: map-change events, dungeon doors, house exits and
  coach and boat trips. The active map is parked first, so the autosave sees it as left.
- On Town Portal and Lloyd's Beacon, whose books call `autoSave()` themselves. The capture parks the active map the
  way leaving it would.
- On a confirmed walk across an outdoor map border, before the trip's days, rest and food apply
  (`confirmBorderTravel`). With `gameplay.fix_border_autosave` the party stands inside the edge in it.
  Without the flag it's still past the edge and loading it offers the trip again, as in MM6.exe, see
  [outdoor borders](mm6-travel-and-maps.md#outdoor-borders).
- With `gameplay.fix_travel_autosave`, a coach or boat trip pays its fare and spends its days after the autosave, so
  loading the autosave doesn't lose the fare.

No autosave is written while the Hive finale is underway, or in a session that isn't armed.

## Loading

| Path | Function | Notes |
|---|---|---|
| Main-menu Load | `loadGame`, then `mm6::loadFirstMapManualSlot` | Throws on a bad slot, the caller abandons the load |
| Escape-menu Load, in-game quick load | `mm6LoadOverGame`, then `mm6::loadSlotOverSession` | Stages first. A slot that can't be staged leaves the running game as it was |

Main-menu quick load is refused for MM6.

A load runs in two phases. Staging reads the primary, decodes it and builds every owner against the loaded tables and
archives without touching the running game: `stageSessionSave` for v7, `V5FirstMapLoadAttempt::fromNativeSlot` for v5.
Staging checks that every map is in the title's map table, that every item is an MM6 item template, that the
active map has `PRKM` lists, and that the raw owners agree with each other (clocks, active character, active map,
chest delta). When the v7 resume pair is present, staging also validates generated NPC rows and their links against the
active `PRKM` actors and `HEAD` map, and validates the gameplay RNG type before publication. Publication then replaces
the party, NPCs, timer, overlays, map deltas, chest and shop owners and the
parked maps, and requests the active map as a savegame load. A load over a running game drops its parked maps and
anchor only after staging succeeded. A throw during publication leaves the session partial and is reported as an
error.

The staged v7 NPC rows replace native NPC generation after the parked actors are restored. The one-shot gameplay RNG
endpoint is restored after native map setup and before authored map-load events. Other native setup still runs. Ending
the session or replacing a load discards any pending replay.

Headless input checks save with a held item, start a fresh party and load through the menu, then compare the generated
owner, a generated actor's dialogue name and topics, and the serialized RNG endpoint at post-world admission. Gino's
bribe and topics survive both before and after this fix. Separate real-input coverage saves a live Cold Beam, checks its
admitted projectile and target state, and observes ordinary damage without a second mana charge or duplicate impact. The
projectile state was already represented by `PRKM`, so this is continuation coverage rather than a projectile
serialization repair. Later damage rolls may differ because the menu helpers advance different world frames.

## Slots and atomic writes

Saves live in `<profile>/saves/`. The profile root is the MM6 user path resolved at startup
(`setStartupNativeProfileRoot`), including an explicit `--user-path`. By default it is
`~/Library/Application Support/Enroth Continuum/Profiles/MM6` on macOS and `~/.enroth-continuum/mm6` on Linux. A RAM
user filesystem gives no root and no saves.

`isMM6SaveSlot` admits four name forms: `saveNNN.ec6`, `autosave.ec6`, `crashsave.ec6` and `quicksaveN.ec6`. Each slot is a primary
file and a `<slot>.bak` backup.

Write rules (`MM6V5FirstMapNativeSlotPolicy.cpp` and the shared `atomic_save::writeAtomicSaveSlot` in
`src/Engine/AtomicSaveFile.cpp`, the same writer MM7 and MM8 use):

1. The candidate passes the v5/v7 slot shell and the full staging validator.
2. An existing primary or backup that isn't a valid v5 or v7 save doesn't read as a save. A numbered slot whose
   primary doesn't read, or whose only file is an unreadable backup, refuses the write before any file changes. A
   non-regular file or a symlinked `saves` folder refuses every slot.
3. The candidate goes to a temp file in the same folder, is fsynced, closed and read back. The readback must match
   byte for byte.
4. An autosave, crash save or quick save retains its unreadable files, and every slot retains an unreadable backup
   behind a valid primary, see `atomic_save::retainSaveFile`.
5. A valid primary goes through a second temp file that is renamed over `<slot>.bak`, then the folder is fsynced. A
   valid backup with no primary stays the backup.
6. The temp file is renamed over the primary and the folder is fsynced again.

A crash leaves either the old primary, or the new primary with the old one as backup. The fault seam
`atomic_save::AtomicSaveStep` lets unit tests stop at each step. The writer is POSIX only and throws on Windows.

Read rules: listing and loading never repair disk. The load list (`listV5FirstMapNativeSlots`) shows the slots whose
primary or backup passes the full validator, and the menu sorts them by display name. A slot whose primary fails
loads from its valid backup. A slot with neither is left out.

## Changing a section

- A new field in an existing section: bump that section's payload version byte, update encoder, decoder and capture,
  and decide what happens to saves with the old byte. Today they are refused, nothing migrates.
- A new section that old saves can live without: add it optional and after the existing ones, the way `TIMR` was
  added. Teach `decodeV7SlotShell` and `decodeSessionSave` to accept it present or absent. Optional sections need no
  entry in the container's known-tag list.
- A new required section: add its tag to `KNOWN_TAGS` in `MM6SaveContainer.cpp`, raise `MAX_VERSION`, bump
  `SESSION_SAVE_VERSION` and the slot shell, and accept or refuse the old version on purpose.
- Keep the decoder strict: exact sizes, bounded counts, canonical names, and every check before any owner is
  assigned.

## Source

- [MM6SaveContainer.cpp](../src/Engine/MM6/MM6SaveContainer.cpp) container framing and known tags
- [MM6SessionSave.h](../src/Engine/MM6/MM6SessionSave.h) v7 encode, decode, stage, capture, publish
- [MM6RawSaveFields.h](../src/Engine/MM6/MM6RawSaveFields.h) the 19 raw owners
- [MM6V5SaveFields.h](../src/Engine/MM6/MM6V5SaveFields.h), [MM6V4SaveFields.h](../src/Engine/MM6/MM6V4SaveFields.h), [MM6V3SaveFields.h](../src/Engine/MM6/MM6V3SaveFields.h) first-map save layers
- [MM6ParkedMapSection.h](../src/Engine/MM6/MM6ParkedMapSection.h), [MM6MapTimerSection.h](../src/Engine/MM6/MM6MapTimerSection.h),
  [MM6ArtifactCollectionSection.h](../src/Engine/MM6/MM6ArtifactCollectionSection.h),
  [MM6ChestRerollSection.h](../src/Engine/MM6/MM6ChestRerollSection.h),
  [MM6LastTownSection.h](../src/Engine/MM6/MM6LastTownSection.h), [MM6BeaconSection.h](../src/Engine/MM6/MM6BeaconSection.h) optional save sections
- [MM6SaveThumbnailSection.h](../src/Engine/MM6/MM6SaveThumbnailSection.h) optional viewport preview codec
- [MM6BeaconRuntime.h](../src/Engine/MM6/MM6BeaconRuntime.h) shared v5/v7 capture and detached preview staging
- [MM6FirstMapManualSave.h](../src/Engine/MM6/MM6FirstMapManualSave.h) arming, save and load entry points
- [MM6V5FirstMapNativeSlotPolicy.h](../src/Engine/MM6/MM6V5FirstMapNativeSlotPolicy.h) slot names and slot policy
- [MM6AtomicSaveFile.h](../src/Engine/MM6/MM6AtomicSaveFile.h) atomic writer and slot shells
- [MM6MapTransition.h](../src/Engine/MM6/MM6MapTransition.h) map parking used by save and load
- [MM6RawV2Admission.h](../src/Engine/MM6/MM6RawV2Admission.h) beacon and face refusals
- [MM6SaveLoadMenu.cpp](../src/GUI/UI/MM6SaveLoadMenu.cpp) menu, autosave and quick save
- Unit tests: [MM6SaveContainer_ut.cpp](../src/Engine/MM6/Tests/MM6SaveContainer_ut.cpp),
  [MM6AtomicSaveFile_ut.cpp](../src/Engine/MM6/Tests/MM6AtomicSaveFile_ut.cpp),
  [MM6ParkedMapSection_ut.cpp](../src/Engine/MM6/Tests/MM6ParkedMapSection_ut.cpp),
  [MM6MapTimerSection_ut.cpp](../src/Engine/MM6/Tests/MM6MapTimerSection_ut.cpp),
  [MM6RawSaveFields_ut.cpp](../src/Engine/MM6/Tests/MM6RawSaveFields_ut.cpp) and one `_ut.cpp` per section codec
- Game tests: [GameTests_MM6SaveThumbnails.cpp](../test/Bin/GameTest/GameTests_MM6SaveThumbnails.cpp),
  [GameTests_MM6Autosave.cpp](../test/Bin/GameTest/GameTests_MM6Autosave.cpp),
  [GameTests_MM6SaveAnywhere.cpp](../test/Bin/GameTest/GameTests_MM6SaveAnywhere.cpp),
  [GameTests_MM6Save.cpp](../test/Bin/GameTest/GameTests_MM6Save.cpp). The `DISABLED_` fresh-process pairs run
  through [run_mm6_firstmap_gate.py](../tools/run_mm6_firstmap_gate.py)

See also: [MM6 travel and maps](mm6-travel-and-maps.md), [MM6 port architecture](mm6-port-architecture.md),
[Testing](testing.md), [Source and privacy](source-and-privacy.md), [Open questions](open-questions.md)
