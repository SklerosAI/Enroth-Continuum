# MM8 data and rules

What the MM8 data files and executable contain, how each differs from what our MM7 and MM6 loaders read, and what
that means for the amount of new code an MM8 runtime needs.

## Evidence and boundary

The initial format survey was checked on 2026-11-27 against the owner's GOG installation of MM8 in
`Game Data/MM8`, with the MM7 and MM6 installations as controls, at source revision `4d1e9c714`. Survey checks were
read-only: archive directories, decompressed entries, exact-consumption readers for maps and tables, an instruction
scan of every event script, and byte reads of the executable. No game ran as part of that survey. Later rule and
runtime sections link their current source and controls. Current acceptance belongs to the [MM8 status](mm8-status.md)
page. A claim that only rests on the public MMExtension reference says so.

Exact consumption proves record framing and sizes. It does not prove what each field means. Field meanings below
come from content checks (a position equal to its initial position, counts that sum to a section length, values in
range) and from MMExtension. Which fields an MM8 rule actually reads is settled only by the MM8 executable and by
runtime tests.

The private evidence, decoded copies and the reader scripts are under
`local-game-data/mm8/plan-research-2026-11-27/`, indexed from `local-game-data/private-wiki/mm8/STATUS.md`. Nothing
extracted from the game is on this page beyond sizes, counts, addresses and descriptions of rules. Source line and
call-site counts that would go stale are in the private `code-census-4d1e9c714.md` beside the evidence.

## How much is new

MM8's files are close to MM7's. Most formats are MM7's with different bounds and identifiers, and the genuinely new
formats are few. Framing says nothing about rules, so the rules row lists candidates, not established reuse:

| Area | Reuse MM7 | Parameterize | New |
| --- | --- | --- | --- |
| Archives | Compression, image, sprite and palette decoding | Archive roles per title | The `MMVIII` language-archive directory entry and payload header |
| Binary tables | 9 of 13 tables | Tile table chosen per map | Monster and sound descriptor structs, both from a 64-byte name |
| Text tables | About 15 tables | About 12 tables, mostly array bounds and blank rows | `roster.txt` and `pcnames.txt` parsers |
| Maps and deltas | Every section but five | Outdoor header size, tile table selector | Sector, light and actor structs, map-note section |
| Events | `.str` and most opcodes | Variable IDs, character selectors, three operand layouts | Six MM8 opcodes, used by 58 records |
| Rules | Candidates only: each MM7 rule primitive needs a same, different or unknown verdict | Class, skill and spell tables from the executable | Racial abilities, five-member party with a roster |
| Interface | Widgets, rendering, hit-testing | Every resource name and position | MM8 screens that MM7 lacks, such as the inn |

The MM6 port is the yardstick for what to avoid, see [Lessons from the MM6 port](#lessons-from-the-mm6-port).

## Archives

MM8 keeps graphics in `bitmaps.lod`, `icons.lod` and `sprites.lod` and maps in `games.lod`, like MM7. Text tables,
event scripts and binary tables move to `Data/EnglishT.lod`. Sounds and some interface art move to
`Data/EnglishD.lod`. There is no `Sounds` folder and no `audio.snd`. Movies are `Anims/mightdod.vid` and
`Anims/magicdod.vid`. Music is MP3 in `Music`.

[GameMovieArchives.h](../src/Media/GameMovieArchives.h) selects each title's native VID pair before `MPlayer`
opens it. MM8's owned movie entries resolve through the shared `.bik`/`.smk` lookup. MM6 keeps exact extensionless
names and MM7 keeps its original archive preference. These checks establish lookup, not decoded playback.

The two `English*` archives use a different LOD layout, version string `MMVIII` with root directory `language`:

- A directory entry is 76 bytes: a 64-byte name, then offset, size and a zero word, as `LodFileEntry_MM8` in
  [LodSnapshots.h](../src/Library/Lod/LodSnapshots.h) reads it. In `EnglishD.lod` 350 names are longer than 16
  bytes. Every full name is unique and the directory is sorted case-insensitively, so there are no native duplicate
  names to resolve and readers keep strict duplicate checks.
- An entry payload starts with a 96-byte header: a 64-byte name, then the same 32 bytes as the tail of
  `LodImageHeader_MM6` (data size, decompressed size, flags). Most entries are compressed sounds and tables. Some
  are interface images with a real width and height. `lod::convertLanguageEntry` in
  [LodFormats.cpp](../src/Library/LodFormats/LodFormats.cpp) shortens the header to the 48-byte form, after which
  the ordinary decoders read every entry of both archives. Only an archive of version `MMVIII` gets the conversion.
  `LodTool` applies it unless asked for raw entries.

`games.lod` map entries use the usual compressed header and decode today.
[GameResourceArchive](../src/Engine/Resources/GameResourceArchive.cpp) selects icons for MM6 tables/events,
events for MM7 and EnglishT for MM8. Reads convert language headers only when the archive version requires it.
[GameSoundArchive](../src/Media/Audio/GameSoundArchive.cpp) retains MM6/MM7 SND reading and reads MM8 WAV payloads
from EnglishD. The ordinary ResourceManager and AudioPlayer use these providers. Localized image selection still
needs title-specific UI bindings, rather than an unconditional EnglishD override of ordinary icons.
MM8 sound descriptors omit the `.wav` suffix that their archive entries carry. The sound provider resolves either
form case-insensitively. The table's null sentinel has no sample and is not a missing gameplay sound.

## The executable

The GOG installation has three executable files, and only one holds rules:

| File | What it is |
| --- | --- |
| `MM8.exe` | A 12 KB launcher. It starts `MM8-Rel.exe` and exits. |
| `MM8.ICD` | The retail SafeDisc image of the same build. Its code and data sections are encrypted, so table reads return noise. |
| `MM8-Rel.exe` | The decrypted game, version 1.0 (file version 1.0.0.1, PE timestamp 2000-02-10), image base `0x400000`. |

`mm8::Executable` in [MM8Executable.h](../src/Engine/MM8/MM8Executable.h) accepts exactly this `MM8-Rel.exe`, as
[MM6 accepts one build](mm6-executable-rules.md#accepted-executable). It recognizes the file by its PE timestamp and
image size, which also tell the launcher, `MM8.ICD` and the 1.1 `mm8.exe` apart, and its refusal names whichever
of those it found. `MM8-Rel.exe` is read from the MM8 data folder.

Every MM8 address in MMExtension and in the GrayFace patch belongs to a different build, the version 1.1 `mm8.exe`
that GrayFace Patch 2.5.7 installs over the launcher. It is a relink, not a byte patch, and its data section starts
`0x2000` lower. There is no constant offset between the builds. Each table was found in `MM8-Rel.exe` by searching for
the 1.1 table bytes and confirmed by an equal count of code references in both builds. A diff of the rule-data
region with pointers masked finds one rule difference: Psychic Shock's damage dice, which 1.1 fixes.

Rule tables located in `MM8-Rel.exe`, with the 1.1 address for cross-checking against MMExtension:

| Table | 1.0 address | 1.1 address | Shape | MM7 counterpart in our source |
| --- | --- | --- | --- | --- |
| HP base, SP base, HP per level, SP per level | `0x4FF9EC`, `0x4FF9FC`, `0x4FFA0C`, `0x4FFA1C` | `0x4FD9DC`, `0x4FD9EC`, `0x4FD9FC`, `0x4FDA0C` | 16 bytes each, by class | Arrays in `Character.cpp` |
| Starting stats | `0x4FFA2C` | `0x4FDA20` | 16 classes × 7 stats × 4 bytes | `StatTable` in `Character.cpp`, by race |
| Starting skills | `0x4FFBEC` | `0x4FDBE0` | 8 families × 39 skills, 0 none, 1 choosable, 2 given | `pSkillAvailabilityPerClass` in `mm7_data.cpp` |
| Mastery caps | `0x4FFD24` | `0x4FDD18` | 16 classes × 39 skills, 0 to 4 | `skillMaxMasteryPerClass` in `mm7_data.cpp` |
| Weapon recovery | `0x4FFF94` | `0x4FDF88` | 13 × int16 | `base_recovery_times_per_weapon_type` |
| Spells | `0x4F6860` | `0x4F4870` | 133 rows of 20 bytes | `pSpellDatas` in `Spells.cpp` |
| Spell sounds and objects | `0x50012E`, `0x4F6638` | `0x4FE12A`, `0x4F4648` | 132 × int16, 137 × 4 bytes | Source arrays in `Spells.cpp` |
| House movies | `0x4F86A0` | `0x4F66D8` | 161 rows of 16 bytes | `pAnimatedRooms` in `UIHouses.cpp` |
| Transport routes and index | `0x502D98`, `0x5030B8` | `0x500DF8`, `0x501118` | 25 × 32 bytes, 20 × 4 bytes | `Transport.cpp` |
| Town portal | `0x4FEA98` | `0x4FCA88` | 6 × 20 bytes | `TownPortalBook.cpp` |
| Shop item kinds and levels | from `0x5027A4` | from `0x5007F0` | see private notes | `Shops.cpp` |
| Guild cost, training caps, guild spells | `0x502CD0`, `0x502CFC`, `0x5031D8` | `0x500D30`, `0x500D5C`, `0x501238` | integer arrays | `NPCTopics.cpp`, `Training.cpp`, `MagicGuild.cpp` |
| Player faces, face animations, voice counts | `0x4FEB88`, `0x4FF670`, `0x4FF0B0` | `0x4FCB78`, `0x4FD660`, `0x4FD0A0` | 30 pointers, 110 × 8, 49 × 30 | Arrays in `mm7_data.cpp` |
| Condition order, condition and ageing modifiers, stat bonus steps | `0x4FFFB0` to `0x5000F0` | not in MMExtension | see private notes | `Conditions.cpp`, `Character.cpp` |

The last row was found by value. Those six tables hold the same values as the MM7 tables OpenEnroth hardcodes.
The spell-point switch at GOG `0x48F61D` uses a class-indexed byte table at `0x48F6AE`. Its branches select
Intellect for Necromancer, Dark Elf and Dragon, Personality for Cleric, Minotaur and Vampire, or no mana for Knight
and Troll. `ClassRules` decodes that dispatch and refuses unknown branch indexes. Regeneration was not found as a table.

`mm8::decodeTravelRules` in [MM8TravelRules.h](../src/Engine/MM8/MM8TravelRules.h) reads the travel tables. Stables
and boats share one 25-row route table (MM7 has 35 rows), each row holding a 1-based `mapstats.txt` row, seven day
flags tested as day of the month modulo 7, travel days, arrival position and yaw, and a quest bit where 0 means always
open. The departure code at `0x4B761B` travels at least one day, arrives level and applies no hireling reductions. The
house route table is indexed by house minus 54 and by dialogue choice, with 255 for no route. Houses 54 to 62 are
stables and 63 to 73 boats, and the departure sound follows the same split. The original reads day flags past the
table for an empty choice before checking for 255, so a consumer checks 255 first. Town Portal rows hold the arrival
position, yaw, pitch and map. Each town's quest bit is an immediate in the click handler at `0x431BA4`, which the
decoder reads there, and the icon positions are separate X and Y tables at `0x503B48` and `0x503B54`. MM8 has no icon
size tables. Lloyd's Beacon keeps the queued source rank for its seven-days-per-rank duration. The native book
reads retained learned Water mastery independently for capacity: none/Novice1, Expert3 and Master/Grandmaster5
(`0x42A0B6`, `0x4D4296`). A scroll's source rank/mastery does not grant extra learned slots. The source controls
declare their skill, scroll and placement fixtures. Focused actual-input and fresh-process controls pass.

MM8 Town Portal moves within the current map without a departure autosave (`0x431C0E..0x431C59`). Cross-map
Town Portal retains the native save call before leaving the map (`0x45E3D2`). A held Town Portal scroll is
consumed when accepted into the cast queue. Its rank 5/Master cast can fail; failed rolls and alert refusal
spend no SP and set no recovery. Native successful opening sets source-mastery recovery, including when the player
then closes the book. Closing does not refund the scroll or attempt the destination charge. Picking an unlocked
town attempts 20 SP after the departure save and after publishing the hop, including for scrolls (`0x431CE7`).
If fewer than 20 SP remain, the native payment helper leaves SP unchanged and the hop still commits (`0x42637D`).
The passing actual-input and ordinary-file controls declare scroll, RNG and fountain-permission fixtures.
Refused-caster controls retain a supplied conscious companion to isolate refusal from actual party defeat.
The default-on `fix_mm8_town_portal_recovery` defers recovery until a destination commits, so cancellation costs no
action. Disabling it retains native opening recovery and skips a second destination recovery. Scroll consumption
and the native destination payment order remain unchanged. Native/GF cancellation and committed recovery have
bounded actual-input and ordinary-file acceptance, separate from complete travel-source catalogues.

The decoder also reads the fare instructions. The base is 25 for stables or 50 for boats, multiplied by
the house's price multiplier before Merchant discount and the one-third floor.

MM8's departure at `0x4B761B` pays before its platform-time delay. The cross-map autosave call at `0x4B77DF` follows
payment and precedes the elapsed-time/rest call at `0x4B7850`. Reloading that autosave therefore retains the paid
fare and the departure's wounds and buffs, without a queued ride. Transport consumes no food. By default
[Transport.cpp](../src/GUI/UI/Houses/Transport.cpp) follows GrayFace instead and takes a cross-map fare after the
autosave, so the autosave keeps the fare. Disabling `gameplay.fix_travel_autosave` restores the native order. MM7
retains its existing pre-fare boundary. [Transport controls](../test/Bin/GameTest/GameTests_MM8Transport.cpp) exercise the 22 scheduled route
records, refuse insufficient gold, retain the two unscheduled referenced entries as unavailable and check native
arrival position, yaw, pitch and fall-start height. Calendar, route permissions, door/arrival placement and attack
protection are explicit fixtures. Permission flags precede map entry so native reload scripts reveal gated ships.
These checks do not establish walked acquisition, every house-choice instance or complete travel acceptance.

The native save routine `0x45E3D2` takes a mode in ECX and a reset flag in EDX. Mode 0 only refreshes the working
session, mode 1 also copies it to `saves\autosave.dod` and mode 2 to `saves\quiksave.dod`. Eleven calls reach it.
Mode 1 comes from the new party at `0x45F87C` (with reset), the foot border at `0x4310EE`, Lloyd's Beacon recall at
`0x4319D2`, cross-map Town Portal at `0x431C59`, the cross-map transport branch at `0x4B77DF`, the house exit
message 191 at `0x431617`, the shared map-change routine `0x447F80` at `0x448066` and the fatal-error prompt at
`0x4664B9`. Mode 0 comes from party defeat at `0x462A2D` and from the Save menu at `0x45F078`, which then copies the
slot. Mode 2 is F5 at `0x42FE0C`. The shared routine serves both a confirmed door dialog (message 411, after the
map's leave scripts at `0x430E39`) and a script's direct `MoveToMap` (before the leave scripts, which run when the
script ends at `0x446729`). It saves only when the destination names another map. Houses 191 and 192 are the only
MM8 houses with an exit picture and no MM8 script enters either with `SpeakInHouse`, so message 191 is unreachable
with shipped data. The new party's save holds `out01.odm` at `(3766, 7649, 545)` with yaw 512 and fall-start
height 1248, while the only `Party Start` decoration in `out01.odm` is at `(3560, 7696, 544)`.

Leaving `d42.blv` through `0x447F80` walks the party five days home before the save (`0x447FA9..0x448052`), with the
foot border's rest, ration and weakness rules. The only `MoveToMap` in `d42.evt` is exit event 501, with no dialog.
[startMapTransition](../src/Engine/Engine.cpp) walks after the departure is staged, so a destination that fails to
load also returns the days and the food. Durable Arena saves stay refused.

The foot-border routine at `0x48A53C` uses three 13-by-4 byte tables: destination at `0x4FE960`, days at
`0x4FE994` and arrival marker at `0x4FE9C8`. Columns are north, south, east and west. Outdoor filename numbers
select rows and targets, independently of shared map IDs. Zero means no connection. Strict coordinates beyond
22528 select an edge, with west/east preceding south/north at corners. The time getter at `0x442BE0` clamps to at
least one day and has no MM7 hireling reduction. Outdoor files without a declared connection decline foot travel.

The native marker routine at `0x44808D` uses the first matching decoration. MM8 outdoor arrivals retain its
original height instead of applying MM7's forced-ground workaround. The outdoor loader clears arrival coordinates,
yaw and pitch at `0x45FE18..0x45FE42` before marker lookup, so an absent marker leaves the cleared origin rather
than the previous map's position. Four shipped long-way borders name a side without a marker: Ironsand Desert north
and Murmurwoods north to Alvar's north side, Ironsand Desert east to Shadowspire's east side and Murmurwoods west to
Garrote Gorge's west side. The default-on `gameplay.fix_mm8_markerless_border_arrival` puts the party 512 units
inside that edge instead, at the spot nearest the edge's middle with no water, shore, lava, model or steep slope
within 256 units, facing into the map. A missing party start still uses the native origin. Confirmation clears horizontal velocity at `0x43108F..0x431095` before its
departure autosave and subsequent time, healing and food handling. Reloading the saved departure coordinates can
therefore offer the same border again without consuming food or healing the party during load.

Native indoor and border confirmation widgets at `0x4D366D..0x4D38CE` use localized normal, pressed and hover art.
Their positions are stacked at `(516, 391)` and `(516, 431)`. The shared transition screen selects these controls
only for MM8, preserving MM6's separate dialog and MM7's side-by-side controls. See
[border and arrival controls](../test/Bin/GameTest/GameTests_MM8BorderTravel.cpp).

MM8's indoor confirmation lookup at `0x4425C4` scans 14 filename pointers at `0x4F90DC`. The source
[transition rules](../src/Engine/MM8/MM8TransitionRules.h) retain the placeholder at native index 6. The constructor
increments a found index for its one-based transition-text row. Unknown filenames use the ordinary house/leave
policy rather than MM7's unrelated special-map list. The constructor's comparison at `0x442611` supplies the
house-animation marker for a still image. Such entries and special destinations skip house movies. Same-map
filename `0` retains the current title. The update at `0x4429D5` draws the small picture after the full panel frame.

MM7's script corrections for its `d20` exit and `d25` random route are scoped to MM7 indoor execution in
[EvtInterpreter.cpp](../src/Engine/Evt/EvtInterpreter.cpp). An MM8 event keeps its original placement even when
its filename or event number coincides with MM7's, or a previous indoor filename remains cached outdoors.
[Dungeon controls](../test/Bin/GameTest/GameTests_MM8DungeonTravel.cpp) exercise authored input and fields with
explicit map/door/camera and progression fixtures. They do not establish natural acquisition or all changed-world
connections.

`mm8::decodeSpellPresentation` in [MM8SpellRules.h](../src/Engine/MM8/MM8SpellRules.h) reads spell sounds and sprite
objects by MM8 spell number, as the monster spell routine (`0x404E2F`) and the cast queue (`0x42685F`) index them, so a
consumer looks them up by MM8 number, not through `mm8::engineSpell`. By number they equal MM7's for spells 1 to 99.
Numbers 133 to 137 name projectiles outside the declared spell sound rows. Number 133 is the bow's arrow
(`0x42E5D2`) and 137 the Dragon classes' ranged attack. The player damage code at `0x437A9B` treats 134 like MM7's
flaming arrow, 135 like MM7's blaster and 136 as a physical bow hit. Launches for 134 and 135 remain unresolved.
Primary inspection identifies a separate native event-136 cannonball route with gravity and area impact. Its damage
and sound lookups reach adjacent table data. The dedicated owner uses the explicit `SelectedGog` compatibility
policy described under [native event cannon](#native-event-cannon). The player-bow branch does not establish its
event behavior.

`mm8::decodeCombatRules` in [MM8CombatRules.h](../src/Engine/MM8/MM8CombatRules.h) reads the weapon recovery,
condition order, condition and ageing modifier and stat bonus tables, which equal the MM7 tables OpenEnroth hardcodes.
Recovery is indexed by the item's skill (`0x48F237`). Items parse only staff to plate as skills, so the last slot is
never read, and an unarmed attack with the Unarmed skill reads the dagger slot. MM8-Rel.exe scales a stat by the single
most important condition (`0x48FD62`) and by the first age bracket whose threshold is above the age (`0x48FD79`). The
GrayFace patch's mm7.exe does the same at `0x48E9EC` and `0x48C93B`. OpenEnroth's MM7 `GetActualStat` multiplies all
conditions and applies an age bracket from its threshold on, one bracket later than the exes.

`mm8::decodeServiceRules` in [MM8ServiceRules.h](../src/Engine/MM8/MM8ServiceRules.h) reads the shop, guild and
training tables, indexed by MM8 house id, the row number of `2dEvents.txt`. MM8 keeps MM7's ranges: weapon shops 1 to
14, armor shops 15 to 28, magic shops 29 to 41, alchemists 42 to 53, training halls 89 to 101 and guilds 139 to 172.
The exe picks a shop row by house id range, not by house type, and fills as many slots as a byte per house type says.
Each slot rolls one of its row's item kinds at the row's treasure level through the item generator at `0x4552CA`.
Armor slots 0 to 3 use the first of two rows. An alchemist's first six slots hold fixed items. After generating
standard magic shop stock the exe replaces clubs with an empty potion bottle, which MM7 doesn't do. The exe reads
standard alchemist levels six bytes into the magic shop levels (`0x50294E`), in 1.0 and 1.1 alike, and the twelve-entry
table after the magic levels is never read. GrayFace Patch 2.5.7 doesn't fix this, and the decoder returns what the
exe reads. Native shop refresh at `0x4BD5A1` uses a strict deadline comparison. Equality preserves both banks. Once
past the deadline, the buy-menu selection regenerates standard stock before special stock and schedules the next
refresh from the current clock and the venue interval. Unused physical tail slots remain untouched. Weapon-shelf
placement uses its own random draws even when no stock refresh is due.

MM8 alchemy houses close without a farewell or delayed rude reaction. The native farewell dispatcher uses the
original room type directly and excludes alchemy, while weapon, armor and magic shops retain their gold and
per-visit transaction rules. The [house dialogue journey](../test/Bin/GameTest/GameTests_MM8OpusDialogue.cpp)
checks actual exits, purchases, stock inspection, re-entry, optional exit rotation and resident refresh.

The decoded membership-cost table retains topic keys 400 to 410 rather than house keys. Those inherited keys
are not mastery prerequisites in MM8. Native mastery topics 300 to 416 take the title-owned teacher route first,
including the overlapping numbers. Original teacher requirements check class, ability to act, learned skill,
rank/mastery, three Master base-stat thresholds and carried gold. Promotion affects the class ceiling. Authored
map doors can impose separate quest access. Membership-free mastery and novice guild learning have actual input
controls in [teacher tests](../test/Bin/GameTest/GameTests_MM8MasteryTeachers.cpp) and
[service tests](../test/Bin/GameTest/GameTests_MM8Services.cpp).

A guild's spell count is how many
spells of each school it sells, not a mastery: every house of type 12 to 15 stocks books for all twelve schools from
the first that-many spells. The training cap is read unsigned, so the no-limit hall decodes as 65535, and a character
trains while below it. The `2dEvents.txt` parser at `0x4414E8` types a house by the first three letters of its Type
column, so a Spell Shop gets type 14, the Elemental Guild's. Spell Shop rows have a spell count of 0, which the guild stock
code divides by. No enter-house record in the 62 MM8 event scripts names a Spell Shop house, read with MM7's record
layout for that opcode.

MM8 level training at `0x4B5A92` advances whole minutes: the native wait to 5 am, another four hours and seven
training days. Its helper at `0x4948F7` chooses the following dawn from 5 am onward and subtracts the current minute.
Sub-minute clock ticks remain intact. The per-visit maximum of occupied members' trained-level counts decides when
another week is charged. Other members catching up within that visit consume gold without advancing the clock.
[Training.cpp](../src/GUI/UI/Houses/Training.cpp) uses the title-owned minute rule for MM8 and retains MM7's exact
clock and venue shifts. Entry, quotes, refusal and week ownership have focused input coverage in
[the training tests](../test/Bin/GameTest/GameTests_MM8Houses.cpp).

Both titles read their executable through [PeImage](../src/Library/Pe/PeImage.h), a reader by virtual address.
`mm8::decodeClassRules` in [MM8ClassRules.h](../src/Engine/MM8/MM8ClassRules.h) reads the class tables above, HP
and SP to mastery caps, by MM8's own class and skill numbers, and refuses out-of-range starting-skill and mastery
values. Translating them into the engine's `Class` and `Skill` values is a later step.

GOG `0x49170C` starts creation with 15 attribute points for the protagonist, then applies the selected class's
base/cost/gain tuples across seven stats using signed division truncated toward zero. Below base, the exchange
rates reverse. The plus button at `0x491516` requires the full cost and refuses a step beyond the maximum; the minus
button at `0x491385` refuses a step below base minus two. Troll Might and Endurance advance by two: their maximum
is 35, so the reachable endpoint is 34. The port follows these rules in
[MM8CreationRules.h](../src/Engine/MM8/MM8CreationRules.h).

Independent [native point units](../src/Engine/MM8/Tests/MM8Executable_ut.cpp) bind all 49 legal starting stat cells
and cover refunds, inverse purchases, caps, affordability and signed rounding. The
[creation input controls](../test/Bin/GameTest/GameTests_MM8RegisteredCreation.cpp) replay every legal family and
stat through their refund and cap ledgers, including a full-cost witness before each cap refusal. They check all
eight asymmetric one-point-short cases, visible pool text, Clear and unchanged character owners. Otherwise valid
creation refuses both positive and negative remaining points and requires two optional skills at exactly zero.
The negative overspend is a declared fixture; its repair uses the actual Minus button. Each of the seven legal
families enters the first map with its exact independently specified allocation. Two hidden Troll views show cap
refusal with points remaining and the zero-point ready state. This closes CLASS-03's native point gate;
starting skill/item/spell coverage is described below; imported saves and campaign acceptance remain separate.

## Binary tables

The deserializers in [TableSerialization.cpp](../src/Engine/Snapshots/TableSerialization.cpp) read counts and then
the counted records, and must consume the whole entry. Most have one count. `dsft` has a frame count and an index
count. The verdicts below are about framing. Field meanings still need checking where a consumer reads them.

The [private resource ledger tool](../tools/mm8_resource_ledger.py) reads the installed MM8 data and writes its
reports to `ENROTH_MM8_LEDGER_DIR`. It records source framing, decoded fields and runtime evidence separately.
Static references and literal candidates describe the search scope. The ledger lists the limits of the search
and surfaces unclassified findings for private review.

| Table | MM7 record | MM8 record | Verdict |
| --- | --- | --- | --- |
| `dchest`, `doverlay`, `dpft`, `dtft` | MM7 | MM7, same contents | Reuse |
| `ddeclist`, `dift`, `dobjlist`, `dsft`, `dtile` | MM7 | MM7, different counts | Reuse |
| `dtile2`, `dtile3` | absent | MM7 tile record | Reuse the tile parser. Each outdoor map picks `dtile`, `dtile2` or `dtile3` by a byte of its header. |
| `dmonlist` | 152 bytes | 184 bytes | `MonsterDesc_MM8`, a 64-byte name. 198 records numbered from 1, as MM6 numbers its monsters. |
| `dsounds` | 120 bytes | 152 bytes | `SoundInfo_MM8`, a 64-byte name, without MM7's sound-ID corrections. Ten voice sounds share id 0 with the `null` record, which keeps it. |

## Native book text layout

MM8's quest page uses `irbgrnd` and its `irb-2` header at the 640×480 canvas origin. Its `book2.fnt` title starts at
absolute (175,60), rather than inheriting MM7's centered title. Quest body text uses `autonote.fnt` in (90,90,360,300),
with divider bars at x150. The ordinary native page-fit comparison uses the 300 field after adding the current
text origin and height. It is distinct from the full geometric bottom at 390.

History and notes keep their native centered title frame (80,0,400,480) at y55 and body origin (90,90), width360.
History cuts its 300-unit height to whole `autonote.fnt` lines. The map title uses (185,45,300,60), with the native
264-square map canvas at (151,128) and coordinate text at (220,460). The title/body fonts remain native.

The original Notes loop can draw a long paragraph past the paper edge before it checks page fit. The default-on
`gameplay.fix_mm8_notes_page_fit` checks a paragraph's full glyph height before drawing or counting it. If the next
paragraph would cross y390, it moves intact to the next page. No text is clipped or removed. Off retains the native
overflow route. Original native paragraphs fit individually on an empty page. This correction does not split a
custom paragraph longer than a full page. The populated input matrix covers all native paragraphs in all six
categories, in both modes, preserving exact wording, order and duplicate occurrences across page turns.

MM8 history continuation skips exactly one native page of wrapped lines and begins after its separating newline.
The shared legacy page helper subtracted a line from the skip interval and retained the newline, repeating a line
and shifting the next page down. The MM8-owned correction follows the original MM8 slice routine, with no flag.
Its original 300-pixel frame advances 20 rows at 15 pixels for the native 18-pixel font. The native renderer permits
full font cells to extend three pixels beyond the nominal text frame, so the layout witness records that native
cell envelope separately. It does not delete the twentieth row or assume those pixels are transparent. A separate
input case compares the complete rendered line sequence with the original formatted entry, without using the page
slice helper as its oracle. Legacy MM7 page slicing remains a separate native-audit follow-up.

`MM8CodexBooks.NativeQuestTextUsesItsOwnScrollCoordinatesAndHeader` checks actual book input, independently pinned
native coordinates and glyph bounds, the header/divider artwork and page return. The exact hidden book capture
uses one initialized game with declared native quest bits, history dates and note visibility, then reviews populated
quest/history pages and all six note categories. These supplied visibility flags are not earned campaign progress.

## Text tables

Line splitting into fixed arrays pads short rows and drops long ones, so an extra column doesn't make a parser
fail. It doesn't make the columns mean the same thing either, which is a per-table check. Identifiers beyond an MM7
array bound and empty number cells do make parsers fail.

History rows outside the 29-entry array are rejected before either string is written. The shared spell parser skips
out-of-range indices and MM8 additionally skips unmapped racial slots. `rnditems.txt` remains backed by its input
through both the item and enchantment sections.

| Table | MM8 versus MM7 | Verdict |
| --- | --- | --- |
| About 15 tables, listed below | Same layout | Reuse |
| `global.txt` | IDs to 757. Of MM7's 0 to 676 only 31 and 33 change meaning. 677 to 692 name classes, 693 to 695 racial abilities. | Loaded, see below |
| `class.txt` | Same rows and columns, 16 real classes. MM8 reads descriptions from the first 16 rows only. | Loaded |
| `skilldes.txt` | 39 skills in MM8's order. MM8 reads columns 1 to 5 and takes names from `global.txt`. | Loaded |
| `spells.txt` | 132 spells in 12 schools. IDs 100 to 132 are the Dark Elf, Vampire and Dragon schools, 22 of those slots unused. A few changes within 1 to 99. | Translate spell IDs |
| `items.txt`, `rnditems.txt` | A note line above the header, items to 802, ores as gems, four padding lines in `rnditems.txt` | Loaded, see below |
| `monsters.txt`, `hostile.txt`, `placemon.txt` | Fewer real monsters, new attack-preference letters, 67 monster types, unique names to 130 | Title bounds, blank rows, preference letters |
| `autonote.txt`, `trans.txt`, `npcdata.txt`, `npctext.txt` | IDs beyond MM7's fixed arrays | Loaded, arrays reach MM8's rows |
| `2devents.txt` | Same columns. A proprietor-picture column MM7 leaves empty is filled. New house types: spell shop, elemental guild, the inn. | New house types |
| `npcdist.txt`, `npcnames.txt`, `npcprof.txt` | Absent | Skipped for MM8. Street NPC generation refuses MM8. |
| `roster.txt` | MM8 only. A header row, then 51 numbered character records with stats, skills, spells and equipment. | Loaded by `mm8::parseRoster` |
| `pcnames.txt` | MM8 only. Random names by class family and sex. | Loaded by `mm8::parsePcNames` |

Running each MM8 table through the loader `Engine::SecondaryInitialization` calls showed which shapes hold, and every
table it loads now reads MM8's data. `mapstats.txt` numbers 76 rows, but only the first 61 name a map, one per map in
`games.lod`. The other rows are unused slots the loader skips. Two `spcitems.txt` enchantments change their target
monster kind, so the slaying logic keyed on them is title data.
The native weapon slaying reader in [MM8WeaponSlaying.h](../src/Engine/MM8/MM8WeaponSlaying.h) reads original
creature ranges, enchantment comparisons and artifact exceptions. Melee resolves the physical main-hand owner,
while offhand and bow retain their separate native exceptions. The first matching enchantment/artifact branch
owns the result, including a nonmatching target. MM7 creature ranges and artifact identities remain in the MM7
consumer. Actual positive and negative hits cover all four native branches in each of the three weapon roles.
Native outgoing hit rolls succeed at their threshold as well as above it (`0x425F2B..0x425FF4`). MM8 uses that
inclusive comparison, while MM6/MM7 retain their existing comparison. Native incoming rolls add one before their
strict comparison (`0x4260F3..0x42618D`). Monster Hour of Power gates armor through its own active flag but reads
the Shield buff's power. Greater Stoneskin replaces that contribution, and Halved Armor changes natural armor
before the buff contribution. Native below/equality attacks exercise these distinct armor terms.
Native projectile impact estimates current party-to-impact distance with the sorted integer-axis approximation
at `0x437A2B..0x437A67`. Below 2560 uses close hit accuracy. Longer admitted impacts use medium accuracy, while
impacts at or beyond 5120 additionally require full actor AI. Ordinary impacts do not supply distance mode three.
MM8 retains that approximation, since true length changes diagonal hit decisions. MM6/MM7 keep their prior math.
Native monster hit accuracy chooses the greater Hour of Power/Bless contribution, adds and consumes monster Fate,
and uses its plus-one strict boundary. Personal Fate does not change native MM8 hit rolls. Historical Grandmaster
Unarmed grants rank-percent evasion against arrows even while a weapon is equipped (`0x438B05..0x438B2D`). The native
melee consumer has no Unarmed evasion branch (`0x438678..0x438685`). MM7 retains its separate melee evasion policy.
Native defensive skill AC includes Staff from Expert, Sword/Spear at Grandmaster, Shield/Leather doubled from
Master, and ordinary Chain/Plate rank. Historical Dodging works without armor, and at Grandmaster with Leather.
Functional shields, Chain and Plate block that Dodging contribution. Broken or carried equipment contributes none.
Native physical armor reduction uses the original binary32 operands at `0x48EA73` and `0x48EA8F`, followed by
truncation toward zero. Master Plate uses one half. Grandmaster Chain uses the stored approximation of 0.6667,
which differs from an exact two-thirds fraction at larger damage values. The title-owned
[armor reduction reader](../src/Engine/MM8/MM8ArmorReduction.h) preserves those coefficients with overflow-safe
integer arithmetic. MM7 keeps its existing formulas. MM6 returns through its separate incoming-damage consumer.



`monsters.txt` writes grandmaster as "GM", has blank rows after its 198 monsters, and names eight spells MM7's monster
table doesn't. Three efreeti rows have "0" in the fly column. MM8-Rel.exe at `0x454256` compares that cell with "n"
only, so they fly. `placemon.txt` numbers unique monsters to 130.

Original target selection at `0x425AC2` matches native class pairs and current portrait sex, excluding paralyzed,
unconscious, dead, petrified and eradicated occupied members. Sleeping members remain eligible. At `0x425BC7`
each set preference bit replaces the candidate bank, so the last recognized bit wins for combined masks. If that
bank is empty, the original rebuilds it from every eligible occupied member. Authored preferences have one bit,
while declared combined masks exercise the supported rule separately. MM8 applies this replacement without
changing MM6/MM7 collection. See [native actor consumers](../test/Bin/GameTest/GameTests_MM8ActorAI.cpp).


MM8-Rel.exe's monster spell routine (`0x404E2F`) casts Poison Spray as one bolt at novice and a spray of 3, 5 or 7
above it, Heal as 5 + skill times d(mastery + 1), and Spirit Lash, Inferno and Prismatic Light as one hit on every
party member or on the target monster. Implosion, Mass Distortion, Paralyze and Day of the Gods have no case and lose
the turn. The spell picker (`0x425DB4`) takes the target distance: Spirit Lash only within 384 units, heals only when
hurt. A skill without mastery bits counts as novice (`0x456F57`). The name parser (`0x453404`) matches monster spells
by their first word, so "Day of the Gods" reads as Day of Protection, which is what `out07.odm`'s clerics carry.

Native monster summoning checks the destination's indoor sector and compares its floor with the summoner's
current elevation (`0x44E9ED..0x44EA33`). The 64-unit indoor summon radius controls horizontal placement, not the
floor-query height. MM8 keeps the source-height rule on elevated and deep floors. See
[declared actor program consumers](../test/Bin/GameTest/GameTests_MM8ActorAI.cpp).

The original monster preference parser preserves a numeric suffix (`0x45442F..0x45444F`). Ordinary queued melee
selects one recipient and dispatches damage once (`0x437526..0x437545`), while an ordinary projectile resolves one
explicit or selected recipient (`0x438A83..0x438AA9`). Queued area and instant spell paths iterate the occupied-party
count (`0x437707..0x43775B`, `0x405ED5..0x405EFE`). Multishot uses separate special-ability fields. MM8 retains the
numeric suffix as compatibility metadata without adding a primary-attack fanout rule. See
[target and program controls](../test/Bin/GameTest/GameTests_MM8ActorAI.cpp).

Native death clears the actor buff bank before creating its explosion packet (`0x40315D..0x403169`). The packet
retains the dead actor source and special ability. Party splash instead queues the primary ability, while hostile
actor receivers use the packet's special dice. Those two damage routes must remain distinct. The original special
parser examines the whole quoted source cell, so the selected death sources retain physical damage despite their
trailing elemental labels. See [earned native program consumers](../test/Bin/GameTest/GameTests_MM8ActorAI.cpp).

Native actor dice damage (`0x439B44`) halves primary dice for Dark Grasp, divides the dice by active Shrink power,
clamps that subtotal to at least one, then adds bonuses. Secondary and special dice share Shrink and the minimum,
while spell abilities return their separate spell calculation. Direct melee and actor-to-actor receiving divide
by Shrink again after that calculator. Projectile receiving does not have this second division
(`0x438AAE..0x438C45`). The different complete paths retain the original double application where present.
See [paid receiver controls](../test/Bin/GameTest/GameTests_MM8Overlays.cpp).

Native party Sparks starts every ray at age zero (`0x428B81`) before the mastery fan loop
(`0x428BDD..0x428C3C`). The creation routine copies that source age before computing muzzle position and velocity.
There is no per-ray random age draw. MM8 preserves this full default lifetime and the resulting gameplay RNG
trajectory. MM7 keeps its existing randomized birth age. See
[paid lifetime and travel consumers](../test/Bin/GameTest/GameTests_MM8ProjectileJourney.cpp).

Wing Buffet uses the original integer-root remainder adjustment (`0x4516C1`) before making its normalization
divisor odd and taking the fixed-point inverse. Some vectors mask that adjustment while others change the actual
push. Actor and world-sprite receivers share it. Existing source, local collector bounds, line of sight and the
sprite's absolute-height quirk remain separate. See
[paid Wing consumers](../test/Bin/GameTest/GameTests_MM8SpellsB.cpp).


`gameplay.fix_unimplemented_monster_spells` keeps monsters from picking Implosion, Mass Distortion and, in MM8,
Paralyze, and `gameplay.fix_monster_missiles` reads MM8's `Rock` and `FireAr` missiles, as the GrayFace patch does.

Default-on `gameplay.fix_half_height_spell_aim` includes native Dragon attack 137 as well as Acid Burst, Blades,
Flying Fist, Toxic Cloud and Shrapmetal. The original GOG cast queue calls direction selection at `0x4269D1`
(`0x4043DC`), using the shared height/3 origin; Dragon 137 instead launches from height/2 at `0x426E08..0x426E12`.
GrayFace 2.5.7's MM8 `FixDragonTargeting` hook at MM8 1.1 `0x426145` explicitly includes 137 and temporarily scales party
height before that direction call, then restores it. The fork uses the same scoped correction. Disabling the existing
switch retains the original aim origin; neither launch height nor damage changes. Native Blaster 135, also listed in
the hook, has no ordinary legal MM8 equipment route covered here. The authored `MM8MonsterImpacts` control uses real
third-portrait Dragon A-input, a native 60-high Rat Form target and a 160-high Fire Lizard control under both settings.
At default party height 192 the shared height-plus-radius collision cylinder can admit both rat trajectories; the
discriminating miss/hit comparison therefore declares the existing party-height setting 960, preserving original
target bounds. It does not claim a default-height native-off miss. Its impact and restored configured-height
predicates have bounded actual-input and ordinary-file acceptance, separate from full aiming/collision catalogues.

The existing monster spray consumer retains the selected spell ability on every projectile and passes it through
party collision to that actor's corresponding spell row. This agrees with GrayFace's MMCommon `FixMonsterSpells`
ability-byte hook and `FixShrapmetal` unsigned spread-angle hook (MM8 1.1 `0x404D8C`, `0x40531F`). The existing area
consumer uses each occupied party slot exactly once. Original GOG `0x405EE0` instead pushes the retained ID from the
occupied array; GrayFace's corresponding MM8 1.1 `0x40546F` patch pushes the loop slot. Reintroducing that unsafe original
indexing for noncontiguous rosters is outside this boundary. The authored incoming spell 2 spray/fan and two/five-member
area-impact controls distinguish these already-correct consumers from the earlier monster-to-monster spell-slot
checks. Spell choices, survivable bodies and occupancy are declared fixtures; actual AI windup and collision/effect
consumers supply the damage. These bounded incoming-impact controls pass. They introduce no new provider or save
owner and do not establish complete spell/source or natural encounter catalogues.

MM8 Acid Burst's original `spells.txt` damage-school token is `none`, which the native parser treats as Physical.
Default-on `gameplay.fix_mm8_acid_burst` applies GrayFace M14 when the spell table loads. It maps only native spell 29's
literal case-insensitive `none` token to Water. Explicit custom school tags and other spells retain their parsed
damage kinds. Turning the setting off restores native Physical damage. Pure parser callers default to native
semantics unless they opt in, and MM7 ignores the MM8 option. The projectile impact consumer reads that parsed
damage kind for target resistance. The source controls use ordinary learned-book targeting with declared caster,
placement and target-resistance fixtures. They do not establish full Water-school or save-lifecycle acceptance.

`items.txt` has a note line above the header and numbers items 0 to 802, item 0 empty. MM8-Rel.exe's parser near
`0x455E20` reads 803 records, and its equip-stat chain gives "ore" the gem stat (`0x4561E1`). `rnditems.txt` pads its
802 rows with four tab-filled lines before the enchantment chances, which the parser at `0x456699` skips. `ItemTable`
stores rows up to `ITEM_LAST_TABLE_ROW` (802) for every title, and MM8 item ids are MM8's own numbers, as MM6's are.
`ITEM_LAST_VALID` stays 799 for shared legacy ranges. MM8's explicit live definitions and typed item, graph and world
codecs admit native IDs through802. MM7's wetsuit patch and general artifact bonus table are not applied to MM8.

MM8's generic artifact and Relic attribute switch at `MM8-Rel.exe` `0x490954` owns native definitions500..537.
The title-owned typed rules preserve flat stat/resistance changes, the independent Armsmaster contribution and
replacing half-rank magic-school sources. Adverse Relic effects apply while equipped even before identification.
Broken and backpack items supply none. The later five Special definitions use `initializeSpecialItem` and their
ordinary/special enchantment fields instead of this switch. MM7's artifact map remains separate.

Native Bow attribute44 adds4,8,5 for the three selected artifact sources. Its live caller uses the same typed
rules and retains the learned-skill gate. Native standard skill attributes16..23 take the largest functional
ordinary enchantment strength rather than adding sources (`0x490590..0x4905C1`). Artifact flat contributions fold
in equipment order under the original policy. Native502's Armsmaster contribution already has an independent
accumulator in the original and remains independent in either policy. Half-rank school contributions replace one
separate pool shared with special enchantments. They read stored raw rank, so a saved63 contributes31 before the
separate effective-rank cap. An unlearned skill gains no equipment bonus.

Default-on `gameplay.fix_mm8_artifact_skill_stacking` keeps artifact flat skill deltas independent of the ordinary
maximum. GrayFace's `FixArtifactBonuses1/2` hooks (1.1 `0x48E659` and `0x48EC2D`) save the accumulator before the
artifact, then move its delta to a separate pool. Disabling the option restores the original ordered fold. For
example, artifact+8 followed by ordinary+10 yields10 instead of18. The native skill effects remain active in either
mode. Actual equipment controls cover legal class/body/skill prerequisites, identification/broken states, native
attribute leaves, raw-rank endpoints and mixed ordinary/artifact pools. Ordinary-file continuation retains the
selected Relic owner and derives its effects after fresh loading. Natural acquisition and complete weapon,
enchantment, temporary-effect and campaign catalogues remain separate.
See [native rules](../src/Engine/MM8/MM8ArtifactEffects.cpp),
[attribute controls](../test/Bin/GameTest/GameTests_MM8EquipmentSelection.cpp),
[skill consumers](../test/Bin/GameTest/GameTests_MM8SkillCorpseOwner.cpp) and
[file continuation](../test/Bin/GameTest/GameTests_MM8ItemContinuationProfile.cpp).

Default-on `gameplay.fix_mm8_monster_corpse_attack` implements GrayFace H12 only for real-time actor-target melee.
The original GOG routine queues the completed blow at `0x402244` and falls through `0x40224E` into another decision
before deferred damage resolves. The next-actor loop starts at `0x40272A`. GrayFace's corresponding MM8 1.1 hook at
`0x4021F0` redirects to next-actor `0x4026DD`, sets native state 1 (`Tethered`, not `Standing`) and action step to
`max(0, length−1)`. The fork does those same writes and advances to the next actor, preserving the action length.
Disabling the option retains same-frame decisions. Party-target melee and turn-based dispatch keep their existing
paths. The authored `MM8MonsterCadence` gates require a real learned Berserk cast followed by an actual AI kill,
the exact post-blow boundary, subsequent damage to another living actor and an ordinary party-melee control.
These are distinct from the earlier remote-party check whose victim died through a declared windup fixture.

H4's old compare patches are not a safe source-identity policy for the fork. Original GOG `0x43794A..0x437970`
constructs a native retained-body pointer for 0..49 but has an ineffective invalid-source error condition. The MM8 1.1
patches at `0x436E8B` and `0x436EA5` change the upper compare and error branching. The existing typed world-source
resolver instead validates against the actual retained owner count, independently of occupied-party positions.
The `MM8ProjectileOwner` witness retains roster49 with an explicitly supplied legal native Dark Elf appearance,
preserves the original Dragon bow-refusal control, launches a real arrow and swaps its bow through normal
inventory input, dismisses it with the actual two-click character-record control and lets the projectile hit after
compaction. Bow physical damage uses the retained body's impact-time equipment; the projectile's launch-time item
copy still owns its separate secondary-hit payload. The acceptance fixture declares a stationary target action
window, a native signed-byte hit reserve and a sequential hit draw; launch, inventory swap, dismissal, flight and
impact still use ordinary input and consumers. This is new acceptance for existing source resolution, not a
literal unsafe index50 route, a new save owner or fresh-file acceptance. Its actual-input and impact controls pass.
It does not establish the original Dragon recruit's authored career.

MM8 enchanting potions clean an expired temporary payload before checking target eligibility. Native item IDs 64
and 65 are ordinary crossbows and are eligible. Unbroken weapon equip types 0 to 2 below item 500 accept a potion only
when no standard or special enchantment remains (`0x4167A1..0x41680D`). The native route consumes a potion even on an
improper real target. GrayFace P7 preserves it instead, selected by default-on `gameplay.fix_mm8_wasted_item_potions`.
No-target and incapacitated-character guards preserve both inputs in either mode. Supported fields are validated
before expiry cleanup or consumption.

Temporary Fire Aura and Vampiric Weapon expire only after their deadline. Their actual hit consumer clears expiry
before applying added damage or lifesteal (`0x4383DA`, `0x456F74`). Grandmaster enchantments remain permanent.
Native lifesteal heals one fifth of resisted physical damage, capped by one fifth of the target's remaining HP,
with a minimum of one when physical damage is nonzero (`0x437E21`, `0x437F3F`). Caster maximum HP remains the final
cap. Unused expired item payloads can remain in an ordinary save until a consumer examines them.

Native destructive potion mixing removes both inputs once. Its first three explosion levels deal 10 to 20,
30 to 100 or 50 to 250 Fire damage before equipment consequences. Level 4 calls the native Eradicated condition
handler, which clamps positive HP and SP to zero (`0x4161B7`, `0x49365B` and `0x49369D` to `0x4936C1`). The mix
adds no separate HP/SP write. The break helper considers physical item IDs 1 to 151, including packed and equipped items
(`0x415B98`). Break-all preserves Hardened in both settings. For limited break counts, the native route tests a
sequential candidate's hardening before drawing a random target, which can break a different Hardened item.
Default-on `gameplay.fix_mm8_alchemy_hardened_items` applies GrayFace M21's selected-target guard. Turning it off
restores the native guard and random-draw timing. These source and ordinary-file controls use declared item, skill,
roster, safe-site and RNG fixtures. They do not establish natural recipe acquisition or full item/spell coverage.

The default-on `gameplay.fix_mm8_spear_replacement` distinguishes replacing the main-hand spear from keeping it
while adding an offhand weapon. A sword or dagger may replace a low-mastery spear; an actual offhand addition
still needs Master Spear and that weapon's dual-wield mastery. Disabling the switch retains MM8's original
replacement refusal. MM7 keeps its existing correction and MM6 keeps its existing equipment rules.

Default-on `gameplay.fix_mm8_troll_plate_armor` refuses body armor with the Plate skill on Troll faces 22 and 23,
including characters with a different class. Native roster equipment uses the same restriction. Custom recruit kits
and character creation grants start in the backpack. Loading an older save moves equipped Troll plate into the
wearer's backpack at the same physical record index. If the armor cannot fit, load with the setting disabled and
make room before enabling it again.

MM8-Rel.exe reads 550 `npcdata.txt` rows (loader at `0x47766D`). Rows 501 to 527 are real NPCs, and the runtime NPC
arrays hold 551 entries for MM8. `npctext.txt` has more rows than the executable reads, 1000 (loader at `0x4774AD`),
and the topic table holds 1000 entries. MM8's 551 NPC records don't fit MM7's 501-record `npcdata.bin` or MM6's NPC
save section. Saving refuses a table of the wrong size, so MM8 needs its own NPC save layout.

MM8-Rel.exe names class N by `global.txt` id 677 + N (table at `0xBB2ECC`, filled at `0x451ADE`, indexed by the
character's class byte). Its skill names come from a 39-entry table at `0xBB2F58` in MM8's order, which uses MM7's ids
for the shared skills, 693 to 695 for the racial abilities and 234 for Regeneration. Its spell school table at
`0x51920C` uses MM7's nine ids, then 693 to 695. The engine's own strings occupy ids 677 to 692, so MM8's strings from
677 on never enter the string table, and `Localization` names MM8 classes and skills from these tables. MM7 classes,
Diplomacy and Thievery have no name in MM8. MM8 keeps a single ending text in both of MM7's ending ids.

MM8 also ships the source spreadsheets of its binary tables (`sounds.txt`, `sft.txt` and others). The engine reads
the binary tables and doesn't need them. `quest.txt` beside `quests.txt` looks like a leftover and nothing needs it.

## Maps and deltas

A reader with our MM7 layouts consumes every MM7 map and delta file exactly. The same reader with five MM8 changes
consumes every MM8 file in `games.lod` exactly, and without them none. Each changed size was moved by two and four
bytes and then failed, so the sizes are the only fits near MM7's.

| File | Changed section | MM7 | MM8 | What changes |
| --- | --- | --- | --- | --- |
| `.blv` | Sector | `0x74` | `0x78` | A 32-bit field after the flags, zero in all shipped sectors. MMExtension calls it the EAX environment. |
| `.blv` | Light | 16 | 20 | A light group ID is appended. MM8's ToggleIndoorLight switches a group, MM7's switches one light by index. |
| `.dlv`, `.ddm` | Actor | `0x344` | `0x3CC` | Monster info grows to `0x60` with 16-bit resistances, and the buff array grows from 22 to 30 slots. |
| `.dlv`, `.ddm` | Map notes | absent | 100 × 306 bytes | A new section after the weather block, the automap notes. Every shipped record is empty. |
| `.odm` | Header | 176 | 180 | A 32-bit field at the end, zero everywhere. The last byte of the description picks the tile table. |

The weather block keeps its size. Bytes MM7 leaves unused hold MM8 environment flags and a ceiling height. Faces,
vertices, BSP nodes, decorations, spawn points, chests, sprite objects, doors, outdoor models and terrain maps keep
MM7's layouts. GOG's tile lookup at `0x47FE7D` confirms that MM8 uses the ODM's authored global tile bases.
Local values below 90 are already global. Values 90–197 select three 36-tile ranges. Values 198–255 select the
fourth range, including the bytes the shared legacy helper treats as reserved. The map header selects its own
`dtile`, `dtile2` or `dtile3` bank before terrain reconstruction. The bank is replaced, never appended to the old one.
[MM8OutdoorTiles.h](../src/Engine/Graphics/MM8OutdoorTiles.h) owns that bounded projection. MM7 seasonal substitutions
are not applied to MM8's authored IDs. Native-code and owned-map checks do not establish rendered acceptance.

The world codec is therefore MM7's with three new structs, a new section and two parameters.
`IndoorLocation_MM8` and `OutdoorLocation_MM8` in [CompositeSnapshots.h](../src/Engine/Snapshots/CompositeSnapshots.h)
read the base maps. They convert MM8 sectors and lights to their MM7 form so the MM7 reconstruction builds the map, and
keep the light groups and the tile table choice beside them. The runtime `BLVLight` carries the group.
`IndoorDelta_MM8` and `OutdoorDelta_MM8` read the deltas the same way. An MM8 actor converts to its MM7 form: a
resistance of 65000 becomes the 200 that means immune, and a value MM7 can't hold is refused. The eight extra buff
slots in the initial survey were not admitted while active. Later title-owned actor state retains supported native
resistance/buff fields and explicitly refuses unsupported state. Current admission follows source and tests rather
than that original reader limitation.

Indoor/outdoor runtime owners already retain the complete raw map-note bank and independent trailing count.
Current/parked map snapshots and ordinary MM8 session files preserve those bytes. Notes are not dropped merely
because the map changes or the game saves. The typed editor below adds mutation and presentation to that existing
owner. `Indoor.cpp` and `Outdoor.cpp` choose MM8 readers by title, and the title-owned session codec composes their
native deltas. Genuine original-save import and continuation remain separate compatibility acceptance.

### Shared interface art

`gameplay.fix_mm8_interface_resources` uses the localized MM8 Exit control from `EnglishD.lod` in shared
interface windows and skips initialization of unused hireling arrows. The option defaults on and is read at
interface initialization. Turning it off restores the legacy requests for the missing art.

### The Arena's wall torches

The Arena, `d42.blv`, places 31 decorations named `torch01` in its hall, decorations 1 to 31 of its 32, all with the
invisible flag in both `d42.blv` and `d42.dlv`. MM8's `ddeclist.bin` has no `torch01`, nor does its `dsft.bin` or its
`sprites.lod`, and no MM8 event script sets a decoration sprite to it. Vanilla therefore shows none of them. MM7 ships
the torch: its decoration list gives `torch01` an orange colored light of radius 512, and it has an eight-frame
`torch01a`–`torch01h` animation in `dsft.bin`, the eight 128×128 sprites in `sprites.lod` and their palette `pal001`
in `bitmaps.lod`. MM8's `bitmaps.lod` has no `pal001` and no MM8 sprite frame names palette 1.

`gameplay.fix_mm8_arena_torches`, on by default, lights them from an original MM7 installation, read in place. Atlas
names its MM7 data root in `ENROTH_MM8_MM7_DATA` when MM7 data is ready, as it does for MM6's borrowed Arcomage art.
[MM8ArenaTorch.h](../src/Engine/MM8/MM8ArenaTorch.h) reads the decoration, its frames, sprites and palette when the
resources open. The resource manager serves those sprites under an `mm7/` prefix, and startup appends the decoration
and its frames to MM8's tables. Only then does the `arenaTorches` map fix in
[MM8MapFixes.h](../src/Engine/MM8/MM8MapFixes.h) clear the 31 invisible flags in the recognized `d42.blv` and
`d42.dlv`. Without the option, without MM7 data, or when the MM7 data lacks any piece, the map stays as shipped and
the torches stay hidden. A missing piece is logged as a warning. The borrowed Arena torches are walk-through and
use MM7's orange color when colored lights are enabled.

### Native map-note editing

The note bank has one hundred 306-byte records and a separately maintained count. Never normalize the count from
active entries while reading. Native user insertion chooses the first inactive slot and preserves its padding and
ID. Edit writes text through its NUL while retaining the untouched tail. Delete clears the record except padding,
sets both coordinates to 32767 and decrements the independent count. Native authored IDs and user IDs select their
respective map pins. The original editor limits new text to 297 bytes, leaving a NUL in the 298-byte field.

The typed [map-note owner](../src/Engine/MM8/MM8MapNotes.cpp) operates over the existing raw bytes. The
[map book](../src/GUI/UI/Books/MapBook.cpp) displays and picks native pins, with later overlapping slots winning.
Save, Delete and Cancel are distinct. Their native bindings pass the localized-art argument through
`0x4C4CDC`, like the native Close button. Both up/down images and hit bounds use the localized icon loader.
Draft publication checks the original map and raw owner before mutation.
MM8 indoor scales 384 and 768 use the original effective values 350 and 680. Other titles retain their own scale.
The current editor uses the existing native ASCII input mode. Untouched raw note bytes retain their original data.

Independent owned-executable methods establish these rules. Literal, input and current/parked-file controls
exercise their named boundaries. Natural dungeon access, every presentation scale and original-save compatibility
remain separate. See [status](mm8-status.md) for executed results.

### World map frame

With `gameplay.fix_mm8_world_map_frame` enabled by default, the Map Book fits the entire MM8 Town Portal map and
its town highlight inside the transparent opening of the WORMAP compass frame from MM8's `icons.lod`. The party
arrow follows the same map coordinates at its normal size. The obelisk tab switches between the two pages.
Disabling the option restores the full-screen world map.

### Untextured faces

Of the 47 indoor maps in MM8's `games.lod`, only the Necromancers' Guild, `d19.blv`, has solid faces without a
texture, 14 of them. The engine draws such a face with the `pending` bitmap, the missing-texture pattern. Twelve are
ends and undersides of dormitory furniture. The other two are the floor and the ceiling of a slit, 384 units wide and
128 high, between the block over the north stair alcove and the ceiling of the room. The ceiling face is in plain view
from the alcove floor.

Default-on `gameplay.fix_mm8_necromancers_guild_slit` draws those two faces with a plaster bitmap of our own,
[mm8-necromancers-guild-slit.png](../resources/images/mm8-necromancers-guild-slit.png). It applies when the map loads,
and only to a map with the original face count whose two slit faces are still bare. The bitmap holds no game art.
[mm8_slit_texture.py](../tools/mm8_slit_texture.py) draws it from seeded noise, with the size, mean colour, contrast
and grain of the plaster ceiling the slit opens in, so the renderer files it in the same texture array. With a
replacement world artwork pack it is enlarged by `graphics.world_texture_scale` so that it tiles as before. Off keeps
the shipped faces and their placeholder.

Default-on `gameplay.fix_mm8_necromancers_guild_furniture` fills the twelve dormitory faces with an original
[wood bitmap](../resources/images/mm8-necromancers-guild-furniture.png). It checks the original face count and
requires all twelve furniture faces to still be bare. It applies on map load, independently of the slit fix.
[mm8_furniture_texture.py](../tools/mm8_furniture_texture.py) draws tileable grain from seeded noise at the size
and aggregate colour and contrast of the adjacent bookcase bitmap. The same world texture scale applies to the wood.
[GameTests_MM8Round52World.cpp](../test/Bin/GameTest/GameTests_MM8Round52World.cpp) checks each fix on and off.

## Events and strings

The default-on `gameplay.fix_mm8_two_map_hunts` requires both halves of the Dire Wolf Den and Ravenshore, Ogre Fortress
and Alvar, Dragon Hunter's Camp and Garrote Gorge, and Dragon Cave and Garrote Gorge hunts to be clear. The original
leave and timer events keep their quest gates and completion messages. They use the active map's actors and the
other map's parked `.dlv` or `.ddm` actor records. An unvisited map has yet to generate its encounters, so its initial
delta cannot count as a clear. Existing saves can carry disabled summons planted by the original checks. The fixed
checks recognize those actors by their saved state and spawn origin. Turning the option off restores the original
half-bit and summon scripts.

`.str` files are unchanged. Every MM8 `.evt` file frames cleanly under MMExtension's MM8 instruction layouts, and
`EvtInstruction::parse` reads them all with `GameTitle::MM8`. The MM8 differences, and where they stand:

| Item | MM8 | Parsing | Execution |
| --- | --- | --- | --- |
| MoveToMap | House ID is 16-bit | Read | Shared handler |
| IsActorKilled and its topic form | One more byte before the jump target, counting invisible actors as dead | Read into `invisible_as_dead` | MM8 actor predicate |
| InputString | The question layout MM6 already has | Read into `question_descr` | MM8-owned prompt, answer branches and NPC return |
| SummonItem | First operand is an item ID, including random-item codes | Read into `item` | MM8 item generation and native item binding |
| StopAnimation, CheckItemsCount, RemoveItems, SpecialJump, IsTotalBountyHuntingAwardInRange, IsNPCInParty | Title-owned layouts | Read, refused in other titles | Explicit MM8 handlers |
| Variable IDs | Skills in MM8's numbering, then MM7's numbers plus two | Translated by `mm8EvtVariable` | Skill storage and explicit roster membership/recruit/dismiss dispatch |
| Character selector | 0 to 4 are the five slots, then all, random and current | Translated by `mm8EvtTarget` | Occupied targets, with an explicit empty fixed-slot policy below |
| ChangeEvent | Piecewise decoration-to-event mapping | Read | Native decoration-state mapping |
| ToggleIndoorLight | Light group | Read | Group-wide MM8 dispatch |

[MM8EvtDialect.h](../src/Engine/Evt/MM8EvtDialect.h) holds the translations. Skill numbers go through
`mm8::engineSkill` in [MM8Skills.h](../src/Engine/MM8/MM8Skills.h). Unsupported execution throws if reached.
Parsing alone never certifies the MM8 handlers. The [status page](mm8-status.md) owns executed coverage. General MM8
admission remains closed. The title-locked source helper supports an explicitly selected isolated native profile,
while the installed preview remains RAM-only.

Default-on `gameplay.fix_mm8_silent_npc_greeting_saves` admits explicit numbered greeting rows with blank text to the
frozen save domain. A Necromancers' Guild event assigns such a greeting. The greeting stays silent and its ID
survives a save and reload. The resource bundle selects the option when it loads. Turning the option off restores
the text-only definition rule. Missing table rows and live NPC edits do not add definitions.

GrayFace S30 enables native event skill selectors `0x61..0x66`: Perception, Regeneration, Disarm Traps, Dodge,
Unarmed and Identify Monster. Default-on `gameplay.fix_mm8_event_skills` admits their Compare, Set, Add and Subtract
operations. Turning it off retains the native unhandled-selector no-op and default comparison. Regeneration uses
its MM8 stored-skill owner, never MM7's skill array. Valid stored skill values continue to load with the option off.
The bounded input controls use operands where native and shared typed arithmetic agree. Raw byte/bit arithmetic,
mastery-only and endpoint differences remain separate from this selector/ownership contract.

Default-on `gameplay.fix_door_state_switch` also applies to MM8. Door action 3 maps a closed/closing door to ordinary
Open, and an open/opening door to ordinary Close, as GrayFace P15 does. Reversal preserves progress through the
existing speed/time conversion. Turning the option off leaves action 3 without a direction effect. MM6 keeps its
existing adapter and MM7 is unchanged. The MM8 controls use a declared replacement mod-script payload on real native
face geometry. No shipped action 3 route or natural dungeon progression is claimed.

The default-on `gameplay.fix_mm8_decoration_id_interaction` ignores a decoration's native ID when deciding whether
it is an interaction target. The original GOG picker at `0x4C0A08` accepts any nonzero ID before testing its actual
event at `0x4C0A0A` or intrinsic interaction at `0x4C0A1A`. The pinned GrayFace 1.1 hook at `0x4BE379` skips only
the first test. ID-only Space selection in MM8 requires both this switch and `gameplay.fix_decoration_interaction_obstruction`
to be off.

Default-on `gameplay.fix_space_wall_candidates` makes MM7 and MM8 skip an event face when a different face wins its
Space ray. The winning wall shields the event, and a separate usable item, face, actor or decoration can still win
the Space selection. The original MM7 and MM8 executables reject that mismatched ray at `0x4C121C` and `0x4C1456`.

Outdoor Space and viewport clicks use the ordinary interaction distance for faces and billboards on either side
of a hill. Face geometry still shields events from both inputs.

Default-on `gameplay.fix_decoration_interaction_obstruction` lets MM7 and MM8 Space see faces through decoration
billboards and lets a viewport click pass through scenery with no event or intrinsic interaction. Decorations
with an interaction remain candidates in their ordinary depth order.

MM8 keeps MM7's split of the hundred map-block variables into 75 map variables and 25 decoration variables. Its
Compare path maps variables 125 to 224 to map-variable byte `v - 125`, and decoration state starts at byte 75
(`0x44F66C`). So the plus-two shift translates every map-block variable, decoration ones included.

[MM8EvtRules.h](../src/Engine/Evt/MM8EvtRules.h) holds MM8's special opcode rules, read from MM8-Rel.exe's
event interpreter (jump table at `0x446744`). A decoration's event byte is piecewise: events 268 to 289 are states 0
to 21 and events 531 to 570 are states 23 to 62 (`0x44F5B2`, `0x44F614`). SummonItem rolls a random item of kind
`code % 1000` at level `code / 1000` when the code is above 1000, and marks the item identified. InputString answers
compare with `_stricmp`, ASCII case only. ToggleIndoorLight switches every light of a group, and `d10.evt` switches
three groups no light belongs to, which does nothing. StopAnimation pauses the door named by the operand's low byte
until its next ChangeDoorState. IsActorKilled adds a policy matching unique names, and counts disabled actors as dead
when its extra byte is set. CheckItemsCount counts an equipped item only when its id equals the range's first id, and
RemoveItems takes the held item, then each member's backpack and equipment in order. The bounty range compares
unsigned. IsNPCInParty checks whether a roster character can act, not whether it is in the party. The "Players"
variable compares party membership, `Add` recruits into the first free slot and sets quest bit `400 + index`, and
`Subtract` takes a party slot. SpecialJump launches the party as sprite object 570. Its runtime and session owners
retain carried motion until collision or native input release.

Empty fixed slots default to no character recipient under `gameplay.fix_mm8_empty_event_targets`. Disabling the fix
selects native storage record zero and never substitutes the first occupied identity. The port also permits an
inactive zero recipient in this compatibility mode. That is broader than the selected original Set/Add callees,
which check occupied membership after the dispatcher's fallback. Party-owned operations retain one dispatch even when a corrected
fixed slot is empty. Character rewards, class changes and experience do not gain phantom recipients. Inactive
compatibility recipients skip portrait animation while retaining the operation's sound and state effects.

Question continuations enter a fresh event interpreter and reselect the implicit recipient. An earlier explicit
ForPartyMember selection is not retained across the yield. ShowFace and ReceiveDamage use their own operands,
independently of that inherited selector. Native-off ReceiveDamage with its active operand and no selected member
skips damage and continues the event. The default inactive-party correction retains its eligible entry stand-in.
The cached entry stand-in also supplies the actual member during synchronous OpenChest admission and Disarm.
That call restores an originally empty HUD selection on success, refusal or exception. The fifth event selector
maps to occupied slot four. If same-event dismissal retires the cached slot, chest admission refuses before
using it, without a new random choice. That bounded safety refusal is port policy; native/GF retirement semantics
are not established. This adapter is MM8-only and uses the existing inactive-party-event option; native-off
chest admission still refuses no selection. Untrapped contact and ownership input probes cover this composition;
trapped chest and no-eligible event domains retain separate gates.

Native EVT Set Class to Lich transforms stored state independently of the previous native class. It floors the four
unsigned elemental base resistance words at 20, writes Mind/Body base words as 65000, saves current appearance as
previous appearance, and chooses Lich face/voice from current face sex. Repeating Set repeats the transformation and
overwrites appearance history. Add Class changes identity only. Neither operation heals, resets learning, converts
jars or clears Zombie. Explicit custom promotion edges keep their declared preserve-current behavior, including
appearance, regardless of native wire shadow.

Native class instructions prepare all selected identities and Set-specific fields before publication. Portrait and
reward feedback follow publication. Changed session, conversation, UI, map or nested event execution stops the old
instruction and its remaining script. A valid owned prompt continuation can still resume its native class change
after returning to the game screen. These guards provide instruction atomicity, not rollback of earlier quest steps.

MM8.exe's character Subtract at `0x44A0FE` has no Class case. An event that subtracts a class keeps every class,
gives no feedback and continues with its next step. No shipped MM8 script subtracts a class. The port follows the
executable, and class-event admission does not count the instruction as a class write.

MM8 item-variable Subtract takes a matching held item before selecting a character. Otherwise it searches the active
member's backpack grid and equipment, then the occupied party. Backpack order follows owned grid anchors in row-major
order, followed by native equipment slots. This differs from physical item-record order. With no active member the
port safely scans occupied inventories. It does not reproduce the original adjacent-memory reads from an active
index of zero or nonpositive raw grid links. Native-only events and scoped promotion staging share this selector.

MM8's class/award/experience event reward cue is native sound ID 205, verified against the selected executable and
sound provider. [MM8EventFeedback.h](../src/Engine/MM8/MM8EventFeedback.h) owns this title-specific identity.
MM6/MM7 retain their existing reward ID.
Temple healing independently selects native sound ID 135 at executable address `0x4B8186`. The title-owned
[service cue](../src/Engine/MM8/MM8ServiceFeedback.h) and actual temple-input sound tape agree with the selected
executable and provider. Interrupted rest independently selects native sound ID 160 at `0x432538`. Its input sound
tape reaches the original encounter entry. The shared encounter ID is absent from MM8's sound provider. MM6/MM7
keep their existing identities. Spell presentation and other direct UI sound callers have separate policies.

Semantic interface cues use the typed `InterfaceSound` overload, with MM8 identities owned by
[MM8Sounds.h](../src/Engine/MM8/MM8Sounds.h). Coin, turn-based start/end, chest, drink, eat and book open/close cues
select their native samples. Page turns, fizzle and quest confirmation use the same typed boundary, while Arcomage
maps its thirteen legacy event cues separately. Raw `SoundId` playback remains a native-ID API, including native 200
rather than the MM7 coin meaning of 200. Native reward 205 stays raw. MM6/MM7 semantic cues keep their existing IDs.
Routing tests observe playback requests and attempts, not heard audio.

MM8 has no separate MM7 status-background texture. Its forced shop/guild prompts restore the native Basebar status
strip before drawing, so an earlier HUD status message cannot remain beneath the new text. MM6/MM7 retain their
existing backgrounds.

The default-on `gameplay.fix_mm8_status_text_width` fits regular and forced status text to the native 450-pixel
single line before centering it. The default-on `gameplay.fix_mm8_item_popup_bounds` clamps the item popup's
horizontal position to the render canvas, so it keeps the cursor's row. Without it the message box moves an
off-canvas popup to the left edge and below the cursor.

The shared unimplemented-monster-spell filter excludes MM8 Paralyze while its default-on fix is enabled. With the
fix off, the native cast completes without Paralyze or MM7 Dispel effects. The actual-caster control waits for cast
completion before checking retained buffs and conditions. This does not establish every monster or turn-based variant.

Native NPC topic dispatch carries copied NPC/topic identity, the actual house or street surface, map and
resource/session/conversation generations. Visibility and selection validate that provenance. A pending PressAnyKey
or indoor entry/exit window owns a private single-use continuation receipt. It records the live state at yield
without rewriting the selected topic's origin. Cancellation retires the receipt, and confirmation validates and
consumes it before event or placement effects. The [architecture](mm8-architecture.md#event-and-dialogue-ownership)
describes this boundary.

InputString copies its one-based NPC prompt and both zero-based current-map answer strings before yielding. Global
EVT questions still read answers from the current map. Matching folds ASCII case only and keeps whitespace. Enter
chooses the matching or incorrect continuation. Escape always chooses incorrect. The input owner limits answers to
fifteen characters. The NPC body shows only the question, while the bottom status row shows only the typed answer.
Underlying topic clicks cannot alter the pending question. Both answer receipts are claimed before input starts,
and the unchosen receipt is retired on submission. A valid reply returns to the same concrete NPC conversation and
rebuilds its updated topics. New windows, map changes or stale owners cannot restore the old surface.

## Identity spaces

The engine enums are numbered as MM7 data numbers them, and they are already a union across titles. MM6 uses
`SKILL_DIPLOMACY` and `SKILL_THIEVERY`, which MM7 never does, through the same `Skill` enum. MM8 renumbers enough
that no MM8 data number can be taken as an engine value:

| Space | MM7 | MM8 |
| --- | --- | --- |
| Classes | 36 vanilla values in nine four-tier families, plus the fork's Dragoon family | 16 values in eight two-tier families, see below |
| Races | Human, Elf, Goblin, Dwarf | No race table. Starting stats are by class. |
| Skills | 37 visible, Identify Item at 21 | 39. Dark Elf, Vampire and Dragon abilities take 21 to 23, Regeneration is 30, ordinary skills after Dark Magic shift. |
| Spells | 99 in nine schools of 11. Engine IDs 100 to 102 are projectile pseudo-spells | 132, the racial schools above 99, colliding with the projectile IDs |
| Event variables | MM7 numbering | MM7's plus two from `0x69` up |
| Items, monsters, houses, NPCs, maps | MM7 enums | Different contents and bounds. Maps are known by file name. |

The MM8 class families are Necromancer, Cleric, Knight, Troll, Minotaur, Dark Elf, Vampire and Dragon.

For classes, skills and spells, append the new MM8 meanings to the engine enums and translate native numbers once,
at decode, with one table per space per title. MM7's translation is the identity, so MM7 saves, traces and tests never
move. Loops over a whole enum range consult a per-title set of the values that exist, which MM6 also needs.
`getTier1Class` and the other four-tier arithmetic become lookups in a class-family table.

Classes and skills follow the same pattern. MM8's 16 classes are `CLASS_MM8_*` values in MM8's own order, and its
three racial abilities and Regeneration are new `Skill` values. Both sit past `CLASS_LAST` and `SKILL_LAST`, so no
MM6 or MM7 table, loop or save covers them. `mm8::engineClass`, `mm8::nativeClass`, `mm8::engineSkill` and
`mm8::nativeSkill` in [MM8Classes.h](../src/Engine/MM8/MM8Classes.h) and [MM8Skills.h](../src/Engine/MM8/MM8Skills.h)
translate in both directions. The native portrait cycle permits the seven unpromoted non-Dragon classes at creation.

Spells are translated this way today. `mm8::engineSpell` in [MM8Spells.h](../src/Engine/MM8/MM8Spells.h) keeps
MM7's numbers for 1 to 99 except three reordered Mind spells and two MM8 spells in MM7's Summon Elemental and
Sacrifice slots, which get new engine values. The twelve racial spells get engine values 105 to 116, past the
projectile pseudo-spells, and the 21 unused racial slots map to nothing. MM7's spell ranges, and with them
`bHaveSpell` and the saves, are unchanged. MM8-only learned spells have separate Character storage and checked
accessors. The MM8 spellbook, normal casting and quick-key admission use that translated domain. The book has 111
defined spell positions across twelve pages. New characters remember their first learned school, while later book
reopening retains its valid remembered page. See [spellbook behavior](mm8-architecture.md) for active versus retained
inspection and unavailable-school policy. These consumers do not expand MM6/MM7's legacy learned-spell array.

Large data spaces, such as items, monsters, NPCs and maps, don't get an enum value per MM8 record. They use per-title
catalog indexes with generic metadata, and maps are looked up by file name, as MM6 does. MM8 item N is not MM7 item
N even where both are swords. Every existing special case keyed on an MM7 item, artifact, monster, house or map needs
an explicit MM8 verdict.

## Characters and party

From the MMExtension reference, the MM8 character record is `0x1D28` bytes against MM7's `0x1B3C`. The listed
differences are a 32-byte name, a biography, 39 skills, 132 spell bits, 27 buffs and a voice field. Inventory and
equipment keep MM7's sizes. The party holds a 50-record character array and five active indexes into it, where MM6
and MM7 hold four characters inline. The executable confirms the five-member constant and class tables. The source now projects native character and
party records through lossless backing records and separate fork companions behind the isolated profile boundary.
Character backing is `0x1D28` bytes in [MM8CharacterRecord](../src/Engine/Snapshots/MM8CharacterRecord.h). Complete
imported-native campaign continuation remains unverified.

Native kill XP at `0x4255C0..0x4256B5` first divides the reward among eligible occupied members, then applies
each member's Learning bonus. Unconscious, dead, petrified and eradicated members receive no share.
The original adds into signed64 experience and caps nonnegative results at 4,000,000,000 (`0x425678..0x42569D`).
The [MM8 reward consumer](../src/Engine/Party.cpp) preserves valid high-bit balances and this cap instead of
narrowing through the shared signed32 setter. Actual kill controls cross the signed32 boundary, reach the cap
exactly, exceed it and repeat a kill at the cap. They compare every retained XP owner.

Ordinary party damage and both lethal Pain Reflection paths pass the live actor EXP dword to that allocator
(`0x438106`, `0x4388FC`, `0x438D82`). A different live amount therefore changes the reward. Native Reanimate
preserves that field, so another earned death can award XP again. Stable dead-world updates cannot.
Armageddon deliberately differs: `0x401BE5` tests the live field as a gate, then `0x401BEB..0x401BF5` reloads the
monster-table reward before the allocator call. Its amount remains static. See
[distinguishing earned-death consumers](../test/Bin/GameTest/GameTests_MM8SystemsCombat.cpp).


The rules that follow from the executable tables:

- Each class has one promotion, so families have two tiers.
- Starting skills come per family, starting stats per class. Species follows class.
- The Dragon family can learn its racial ability and a handful of non-combat skills, and no weapon, armor or magic
  school skill.
- `roster.txt` is the party's 50-character array at new game. MM8-Rel.exe's loader at `0x49680A` reads records 0 to
  49 by position into roster index 0 to 49, so the shipped file's 51st record is never read. Record 0 is the
  protagonist placeholder that creation overwrites, apart from its biography. Index n carries quest bit 400 + n,
  which is set when the character leaves the party. Records 1 to 49 join through NPC topic 600 + n or an event `Add`
  on variable `0x13E`, both through `0x48DC48`. An item cell is the item number plus 1000 times the treasure level
  MM8 rolls its enchantment at. `pcnames.txt` gives creation a random name by class family and sex (`0x48FC58`).

Blaster, Dodging and Unarmed retain native skill storage and visible learned-row identities, but the original
sixteen-class mastery table grants none of them. Their supplied-grant skill-panel checks establish retained-state
compatibility. They do not establish ordinary native learning or class eligibility. See
[batched skill consumers](../test/Bin/GameTest/GameTests_MM8SystemsSkills.cpp).

Training ceilings, stored learning and runtime spell access remain separate. Class queries and mastery help
show current and promoted acquisition ceilings. Native spellbook tabs use the stored school skill, while learned
book/quickspell use has its own known-spell and effective-mastery checks. A class ceiling does not erase historical
stored learning. Class, learned skills, known flags, remembered page and quickspell have independent native saved
fields. See [native spellbook](../src/GUI/UI/MM8Spellbook.cpp) and
[progression projection](../src/Engine/Snapshots/MM8CharacterSnapshot.cpp).

Native starting-skill codes are unavailable, optional and required (`0`, `1`, `2`). Independent owned units bind
all eight families and 39 skills. The seven ordinary starting families each have two required and nine optional
choices. Actual creation input selects and removes every optional row, keeps required skills, refuses a third
optional and preserves all unavailable cells. Native post-creation grants scan learned skills independently.
Utility-skill bottle/reagent contributions add, including duplicates; Alchemy itself has no starting-item grant.
The directly known first spell and the carried book for the second spell are separate owners. Carrying the book
does not teach its spell.

Eight legal completed creations cover every nonempty grant branch reachable through ordinary creation. Their
fixed item multisets, reagent multiplicities, identification, known-spell sets and full vitals are checked against
an independent native reference. One generated ring remains within its native item/enchantment domain; exact
generation and full RNG parity remain open under ITEM-13. The verified typed-choice rule is described below. A hidden Cleric pair shows the ready state
and actual initial inventory. See [skill/grant units](../src/Engine/MM8/Tests/MM8Executable_ut.cpp) and
[creation input](../test/Bin/GameTest/GameTests_MM8RegisteredCreation.cpp).

Dragon has no ordinary starting face or optional creation choices. Its legitimate initial owner is an authored
roster record. Independent units bind all four nonempty authored Dragon/Great Wyrm records; blank placeholders
are excluded. An original NPC offer and Join, reached through a declared actor-binding dialogue surface, preserve the base
Dragon's authored skills, items, known Fear, identity and inventory fields. Natural dungeon access is not claimed.
Opening C immediately shows its Dragon page and Fear without prior Inn inspection. The
native roster initializer sets the first learned page across all twelve schools. The port now fills its MM8-owned
page field and retains the legacy field's nine-school bound. This fixes the observed wrong Fire page and missing
Fear button. It does not rewrite a previously saved remembered page or add a profile migration.
The base Dragon's low-tier equipment permits plain results. Higher authored Dragon equipment uses the native
forced-enchantment producer. Its ring and amulet fields require an eligible standard or special enchantment at
the authored tier. The initial producer preserves fixed items, skills, spells and retained character bindings.
See [generation modes](#typed-item-generation).
See [authored roster units](../src/Engine/MM8/Tests/MM8RosterRules_ut.cpp),
[recruitment input](../test/Bin/GameTest/GameTests_MM8Recruitment.cpp) and [roster initialization](../src/Engine/Party.cpp).

`Party::pCharacters` now owns its records through `PartyCharacters`. Its range interface exposes occupied members;
MM8 has 50 roster records and at most five occupied slots, while MM6/MM7 retain four records and four occupied slots.
Roster storage is explicit, and active indexes resolve through that container's validated roster indexes.
Copies own active and inactive records independently. Same-sized move publication retains live Character addresses.
Legacy snapshot codecs refuse an MM8 roster even when it currently has four occupied members. Recruitment, native
save codecs and the remaining fixed-four runtime consumers are still open.

MM8-only learned skills have a separate four-entry Character array, accessed through the shared skill getters and
setters. The legacy learned-skill array, visible-skill ranges and snapshot segments retain their original bounds.
MM8-only learned spells likewise have separate storage and checked accessors; projectile pseudo-spells cannot be learned.

The native creation controls cycle faces 0–23 and derive their class through the original executable's face dispatch.
That permits the seven unpromoted non-Dragon classes. Dragon faces lie beyond the creation cycle. Portrait stems,
face classes and face/voice sex dispatch are read from the original executable; unknown dispatch targets refuse.
Creation stat exchange, skill ordering, class base stats and HP/SP queries now have MM8 consumers. The original reset
sets birth year 1152. A separate creation window uses these rules for one protagonist, with normal name, skill and
stat-button input. Its post-creation equipment, book and racial-spell grants come from the native executable dispatch.
Creation displays each raw attribute with its signed engine parameter bonus, such as `15 (+1)` or `12 (-1)`.
The annotation follows point edits and class changes without changing allocation costs or thresholds. The same
display is used by MM6 and MM7. MM8 widens its counter backing and moves the plus controls within the left pane;
the displayed number and its stat-help hit area share the space between the actual minus and plus buttons.
Holding the right mouse button over a selected or available MM8 skill shows its
mastery descriptions in white for the current class, yellow for an explicit promotion and red when unavailable.
Registered class forms use their own mastery caps and promotion targets, rather than those of their native shadow.
The active native name widget has a 31-byte bound and Escape cancels the whole creation screen. The port prefills
its editor from the retained name, preserves an active draft on refocus and commits Return text verbatim, including
empty names and spaces. Completing otherwise valid creation reads the current draft without requiring Return.
The name stages with starting inventory, spells and vitals after the existing session, resource, class, appearance,
stat and skill checks. A refused or cancelled creation does not publish an unconfirmed draft. Destroying the creation
window ends its own text-input session before the window is released.
The [name-input controls](../test/Bin/GameTest/GameTests_MM8RegisteredCreation.cpp) exercise prefill, refocus, blank
admission, confirmation, the ASCII length boundary, cancellation, stale-owner refusal and clean reentry while
preserving the protagonist's identity. The native editor accepts exactly printable ASCII bytes 32–126. Committed
platform text supplies those bytes; physical letter keys do not also append text. The 31-byte limit applies to
insertion and appending, while overwrite can replace a byte inside a full name.

Home and End, Left/Up and Right/Down, Backspace, Delete and Insert follow the original edit widget. Its native
font advances drive the 120-pixel viewport, including five-byte scrolling, insertion moving to the end when
over width, and Delete retaining the existing viewport. Return and same-widget refocus retain caret, viewport
and overwrite mode. Clicking the field focuses it without selecting text or positioning by mouse X.
The hidden long-name and literal-`null` views verify clipping and visible glyphs. The field restores its window's
prior platform text-input state on confirmation, cancellation or retirement. Legacy MM6/MM7 editing remains
on its original key path; their creation windows now retire their own text owner before destruction.

The prototype new-game path stages MM8 archive deltas in memory and selects `out01.odm`, without a MM7 save.
The headless input test exercises creation, first-map entry, walking, turning and house entry/exit. Broader gameplay,
rendered presentation, recruitment and persistence remain unverified.

## Typed item generation

MM8's typed generator scans native item IDs 1 through 499 in order and retains matching candidates with zero
treasure-level weight. The original positive-total choice selects the first cumulative weight at or above the
raw bounded value. GrayFace S17 adds one to that value after the draw. The MM8 factory selects this correction
through `gameplay.fix_item_generation`, which defaults on. Setting it off selects the explicit vanilla comparison
route. MM6 keeps its existing control and MM7 behavior is unchanged.

The original GOG dispatch table at `0x455991` sends both native selectors46 and47 to its Gem branch at `0x45541A`.
MM8 accepts selector47 at its factory and active actor-reference boundary. The shared MM6/MM7 selector dispatch
is unchanged. Both native delta formats retain the value. Ordinary save, fresh-process continuation and retained
verification consume the restored actor selector through the real factory. Unsupported selector48 still refuses
active actor admission before publication. No save layout or public ABI field changes.


The same original dispatch leaves selector29 on an unmatched type28 branch. MM8 therefore keeps its empty-pool
item1 fallback without a choice draw. It does not inherit the shared MM7 Club selection. Native Misc22 continues
to include the two Club-tagged templates. Both selectors29 and47 are consumed after actual save/continuation.

The native catalog matrix reconciles every original template and all loaded enchantment definitions against
independently parsed owned tables. It checks the original base catalog separately from effective templates with
the three deliberate Arcomage ring overlays. All native selector/tier combinations use independently derived
candidate families under both selection and forced-enchantment modes. Existing complete footprint, generated-item
and artifact controls supply their separate owners. This closes ITEM-01 catalog disposition. Full original RNG
stream parity, producer quantities and acquisition remain separate requirements.

S17 affects typed positive-total selection. A nonempty typed zero-total pool selects its first match without a
choice draw in either setting. An empty typed pool falls back to native item 1. The ANY-item and
standard-enchantment selectors compare their raw remainder against inclusive cumulative weights, so only roll zero
can land on a zero-weight candidate, the first one, when its weight is zero. By owner decision B93, the enabled
`gameplay.fix_item_generation` moves that roll to the first positive-weight candidate. Every other roll keeps its
native result and both selectors keep their draw count. With the flag off, roll zero selects the first item or
attribute even if it has zero weight. Special-enchantment selection remains one-based in both settings.

The original loader reads all 72 special-enchantment definitions but limits random generation to the first 71.
The factory applies that generation limit under both settings and leaves the last definition loaded for authored
uses and other consumers. This does not establish the corresponding behavior of every spell consumer.

The named MM8 forced-enchantment entry point serves authored roster initialization, exhausted-artifact chest
fallback and encoded SummonItem. It shares ordinary generation's staged 36-byte finalization and publishes once.
It preserves the original zero-chance early returns. Equipment with a positive standard chance consumes the
initial chance draw and an additional draw over its standard and special outcomes. Weapons retain their initial
chance draw but can continue to special selection after that roll fails. Other categories keep their native rules.

Fixed authored roster IDs rebind the generated item after generation without undoing its draws. A selected item's
type can determine later potion, wand or enchantment draws. The known forced-mode producer calls do not change the
ordinary API, generate replacements during restoration or migrate existing inventory and stock records.

Owned boundary controls and declared zero/empty pools distinguish the default-on and vanilla routes. Declared
pools do not establish an ordinary all-zero venue. The bounded gate does not establish the original CRT stream,
every random pool or exclusion, complete gold/quantity behavior or full ITEM-13 closure. Fresh-process continuation
is required again when the codec, restoration, item publication or affected save transaction changes, or a
continuation failure appears.

See [typed selector](../src/Engine/MM8/MM8TypedItemGeneration.h),
[factory](../src/Engine/Tables/ItemTable.cpp),
[fix control](../src/Application/GameConfig.h),
[owned and declared unit controls](../src/Engine/Tables/Tests/MM8ItemTable_ut.cpp),
[factory and creation input](../test/Bin/GameTest/GameTests_MM8ItemLifecycle.cpp),
[profile continuation](../test/Bin/GameTest/GameTests_MM8ChestProfile.cpp) and
[legacy factory controls](../test/Bin/GameTest/GameTests_1500.cpp).

World treasure uses the original chest treasure-range table (`0x44EA87..0x44EABF`), including native level seven
on the two lowest map levels. Generated artifacts keep their item payload through sprite publication
(`0x44EC0B..0x44EC8F`). Exhausted artifact pools return without a fallback. Gold still uses the authored spawn tier,
and the ordinary family selection spans twenty-seven entries. These native producer rules do not assert a
bit-for-bit CRT stream or complete ITEM-13 acceptance.

## Artifact combat and falling effects

MM8's on-hit artifact dispatch is distinct from MM7's named-item constants. The original GOG dispatcher at
`0x438403..0x43849B` supplies Light, Dark, Fire, Body and Air damage, including fixed damage and health-drain
cases. [MM8ArtifactEffects](../src/Engine/MM8/MM8ArtifactEffects.h) holds those typed rules. Unmatched IDs continue
to the generic special-enchantment consumer. MM8 does not take MM7's hardcoded Iron Feather, Ghoul's Bane,
Ullyses or Old Nick branches. This correction is unconditional in MM8.

`gameplay.fix_mm8_artifact_damage_ranges` defaults on and includes the intended upper endpoints, changing native
10..19, 6..11 and 4..9 rolls to 10..20, 6..12 and 4..10. The independent default-on
`gameplay.fix_mm8_elderaxe_damage` changes native item504's additional damage from Fire to Water. Disabling either
option restores only its original MM8 rule. Fixed-damage and drain-only cases consume no additional damage roll.
These rules do not replace the separate native Bow skill bonuses or establish a complete artifact-stat catalog.

Native selected-weapon Swift checks at `0x48F557..0x48F585` use MM8 item IDs. MM7's Puck500 alias does not confer
Swift on an MM8 sword. `gameplay.fix_mm8_herald_boots` defaults on and lets functional boots518 select the same
20-tick reduction bucket as a Swift weapon. The reductions do not stack. Disabled, the boots confer no recovery
reduction. Backpack and broken items confer neither effect.

Native MM8 initial landings (`0x4730F5`, `0x47419A`) and falling-speech checks (`0x4739BF`, `0x474E03`) recognize
functional enchantment72 and cloak522. They remain protected with the correction disabled. The outdoor
post-collision damage paths (`0x475959`, `0x475CCB`) omit those personal checks. Default-on
`gameplay.fix_mm8_feather_fall` repairs that omission. It does not turn personal protection into a party-wide
spell, disable the party's Feather Fall, change the damage formula or alter the sibling-title rules. MM7's
Hermes529 and Lady's Escort536 identity aliases do not protect MM8 wearers or parties.

The [rule controls](../src/Engine/MM8/Tests/MM8ArtifactEffects_ut.cpp) and
[ordinary equipment, impact, attack and fall fixtures](../test/Bin/GameTest/GameTests_MM8ArtifactEffects.cpp)
separate the source and options. Fixtures explicitly supply acquisition, native legal skills and fall-start
geometry. They do not establish natural artifact acquisition, all fall physics, installed acceptance or a complete
artifact catalog. Source authoring is separate from centrally executed validation.

## Native periodic recovery and condition protection

Divine Restoration preserves the original Dead, Petrified and Eradicated onset times while clearing the other
condition banks. At zero HP, a later native frame can add Unconscious again when Endurance plus HP is positive,
including on a Dead or Eradicated body. Potion continuation checks preserve the terminal timestamps and bound the
new Unconscious onset independently. See [condition transactions](../test/Bin/GameTest/GameTests_MM8SystemsConditions.cpp)
and [frame updates](../src/Engine/Engine.cpp).

MM8's periodic update treats equipment, the Body Regeneration spell and the Regeneration skill as independent
sources. The original GOG equipment branch at `0x493CED..0x493D61` recognizes HP artifacts509/520 and SP artifact513.
Only native equipment IDs through151 read ordinary regeneration enchantments. MM7's Ethric515, Hermes529,
Mind's Eye532 and Hero's Belt535 identities do not supply MM8 drain or recovery effects.

The native skill branch at `0x493E47..0x493E9F` adds1/2/3/4 HP according to Novice/Expert/Master/Grandmaster,
independent of skill rank. The Body spell adds its own power. The HP checks at `0x493D76`, `0x493DE5` and
`0x493E82` refuse dead and eradicated recipients, while the SP increment at `0x493EDE..0x493F0A` has no matching
HP terminal-state gate. Only occupied bodies receive these updates. Positive HP can wake an unconscious recipient.

The fork retains its existing elapsed-five-minute aggregation and saved last-regeneration timestamp. It also
retains `regen_stacking` and `regen_keeps_overflow`. With stacking disabled, at most one equipped HP source and
one SP source contribute. Skill and Body spell remain independent additions. With stacking enabled, every
qualifying equipped item contributes. These options are fork extensions, separate from the original single-update
control flow. New item, skill or timer state is not added to the save format.

MM8's condition dispatch at `0x493735` gives equipped artifacts a separate protection table. Sleep checks518/534,
Fear534/537, poison and disease511, paralysis511/534 and petrification534. Insanity has no artifact protection
in this dispatch. Standard protection enchantments remain separate. Broken and backpack items are not worn
protection. MM7's Yoruba505, Cloak530, Ghoul507 and Kelebrim520 aliases do not protect MM8 recipients.

Protection from Magic's corrected poison behavior remains enabled by default. The MM8-only
`gameplay.fix_mm8_protection_from_magic_poison` option controls the original difference. Native
`0x4934E4..0x49351E` spends a charge, then checks equipment and can still apply poison. GrayFace2.5.7 replaces
its1.1 branch at `0x4917C0` with a jump to the common consume-and-block path at `0x49193A`. Disabling the option
restores that native charge-before-equipment behavior for all three poison severities. Other conditions retain
the existing spell policy. Explicitly unblockable condition calls bypass the blocker in either setting.

See [periodic rules](../src/Engine/MM8/MM8RegenerationRules.h),
[condition rules](../src/Engine/MM8/MM8ConditionRules.h),
[scheduler](../src/Engine/Engine.cpp), [blocker](../src/Engine/Conditions.cpp),
[ordinary waits](../test/Bin/GameTest/GameTests_MM8Regeneration.cpp),
[actual special attacks](../test/Bin/GameTest/GameTests_MM8ConditionEquipment.cpp) and
[fresh-file continuation](../test/Bin/GameTest/GameTests_MM8RegenerationProfile.cpp).
Fixtures declare legal equipment/skill/promotion prerequisites, survivable HP and repeated condition onsets.
Original Sleep special-attack rows are absent. Sleep/Fear equipment rules have table-level controls, while
original Fear sources have separate actual onset witnesses. The remaining original special sources use actual
melee onsets with declared legal victim prerequisites and exact retained ownership. Disease severities retain
the unconditional inherited M29 correction: Disease1/2/3 reach their matching severity, and Poison2/3 are not
swapped. This corrects original Disease1/severe, Disease2/3/no-effect and swapped Poison2/3 behavior. The separate
Protection from Magic poison option controls blocking rather than emulating those severity bugs.
These witnesses do not establish natural acquisition or every artifact and condition combination.

## Merchant pricing

MM8's native Merchant calculation at `0x491F98` multiplies learned ranks by mastery and adds effective-rank bonuses
such as Glamour once. The shared MM7 calculation over-multiplied Glamour at Expert and Master. MM8 pricing now
separates the learned contribution from the effective bonus while retaining registered effective-rank caps and
stored learned state. MM6/MM7 retain their existing calculation.

MM8 shop buying truncates the venue-scaled base before applying Merchant and charges at least one gold. Selling
truncates the venue base and Merchant contribution separately. MM6/MM7 keep their existing pricing.

[Shop rules](../src/Engine/MM8/MM8ShopRules.h) separate merchant feedback from transaction acceptance. Native MM8
accepts ordinary artifacts beyond MM7's cutoff but refuses the later special-artifact range. The default-on
`gameplay.fix_mm8_artifact_shop_services` removes that later cutoff for identification, repair and trade. As the
GrayFace patch does, it refuses zero-value sales while allowing eligible identification and repair. Disabling the
option restores the native cutoff. Category refusal precedes stolen-item feedback. The corrected zero-value sale
refusal follows category validation and precedes stolen-item feedback.

An independent held cursor survives poor, full-inventory, paid and repeated shelf clicks across all four native
shop families and both banks. Script Set/Add/GiveItem publication first stows an old held source in an active
member's inventory with space, or drops that exact record when none fits, before publishing the new reward cursor.
Kernel matrices cover occupied sizes one through five and every available-recipient position. Original ore topic
input composes the same conservation with native prerequisite consumption and a no-ore repeat that grants nothing.
These source/transaction fixtures do not establish natural campaign acquisition. See
[shop controls](../test/Bin/GameTest/GameTests_MM8Shops.cpp),
[publication kernels](../test/Bin/GameTest/GameTests_MM8ItemProducers.cpp) and
[native topic input](../test/Bin/GameTest/GameTests_MM8FortunesTurn.cpp).

Magic-shop compatibility uses the stored item-definition skill before the combat Club preference. Native parsing
recognizes twelve trained item-skill keywords and assigns other tokens, including Club, to Misc40
(`0x45620F..0x45639E`). Both the original quote (`0x491D3D`) and action (`0x4BDCA8`) accept that category.
The port's hidden Club tag retains this compatibility in both combat-alias settings. Trained Mace items remain
incompatible. The sale, identification and repair paths consume the same original item identity.
The existing three-phase shop profile retains both Club sources before services, applies paid identification and repair
after a fresh load, then checks their opaque item flags and completed states after another fresh load.

The original alchemy recipe quote and action gates disagree. A native recipe can receive a sale quote while the
transaction handler refuses it. This quirk remains separate from the artifact correction. The original alchemist
stock-level table overlap described above is also preserved.

Native tavern food prices use the venue multiplier cubed, its original floating-point scale and the Merchant
modifier with the native lower price bound. Purchase replaces food with the venue capacity. Full packs are refused
before payment is checked, and insufficient payment changes neither food nor gold. Input covers all eleven authored
inns with explicit skill, buff, reputation, resource, placement and protection fixtures. Native speech selectors are
checked through requests. Audible hardware output and natural campaign acquisition remain separate acceptance.

## Interface art and media names

The default-on MM8 `gameplay.fix_mm8_title_menu_buttons` restores the original title menu positions and normal
button art. MM8 registers the four three-state widgets at `0x4C7500..0x4C7678`. Their art is 106 by 32 pixels.

The default-on MM8 `gameplay.fix_mm8_save_menu_hover` selects the original Save, Load, Cancel and scroll-arrow
highlight images under the pointer. The native panel registers the Cancel and arrow states at
`0x4D01C4..0x4D0391`, the Load states at `0x45D925..0x45D94A` and the Save states at `0x45DD34..0x45DD58`.

The default-on MM8 `gameplay.fix_mm8_inn_button_hover` draws the native highlight for the Inn's Exit and Hire
buttons and its roster arrows. The original registers their states at `0x4CAEF9..0x4CAF90` and
`0x4CB1C3..0x4CB23D`.
MM8's default-on `gameplay.fix_mm8_ending_certificate_order` draws and saves the winner certificate after the
ending movie finishes or is skipped. The five-second input delay starts when the certificate is ready. The original
calls the movie at `0x4BFA95` and loads the certificate background at `0x4BFA9D`. Turning the option off prepares
the certificate during the map transition.

MM8's default-on `gameplay.fix_mm8_biography_line_breaks` treats a paired carriage return and line feed as a
single line break when drawing the retained recruit's full biography. The stored biography keeps its original bytes.

MM8's `gameplay.fix_mm8_book_tabs` option restores the four animated side tabs on the map, quest, history and
notes books. It defaults on. The selected tab keeps its book open, while the corresponding key still toggles it.
The original native artwork advances every 100 ms. The Notes archive contains an additional frame that the native
book-frame loader does not select. Disabling the option retains the previous key-only book navigation.

Fewer than a third of the interface image names that shared GUI code requests by literal exist in MM8's archives.
A few more resolve after dropping MM7's `-a`, `-b` and `-c` alignment-theme suffix, which MM8 doesn't use. The
majority are absent: the main HUD frame and its buttons, menus, rest, save and load, the party-creation class
icons, minimap zoom and the character-screen tabs. MM8 ships replacement art under other names, some of it in
`EnglishD.lod`. An explicit localized-image provider and separate asset cache can read that archive without changing
the ordinary icons source or resolving same-name entries implicitly. The MM8 main-menu descriptor now uses this
provider for its native title background and buttons. Other screen bindings still need integration.
The source rest window now binds its localized panel and three-state buttons explicitly, uses four-digit sky
frames and keeps native text positions aligned with the control rectangles. Baked button labels are not redrawn
with the shared font. Input covers all eleven authored inn doors and a native Exit pixel, with late-map placement,
protection, wounds and funds declared as fixtures. Its paid-room clock uses the original minute calculation and
5 am cutoff; MM7's three night-inn shifts do not apply to MM8. Ordinary Wait Until Dawn uses the same whole-minute
calculation without the room's extra hour. Healing rest ends the first 20 of each occupied member's 27 personal buffs
before terminal-condition checks (MM8-Rel.exe `0x491B7F`). Personality, Speed, Resist Water, Water Walk, Glamour,
Levitate and Mistform outlast it. Inactive roster records remain untouched.
Input controls cover food refusal, exact meal consumption and wait-state preservation with explicit roster, buff,
wound, food and encounter-suppression fixtures. Random rest encounters require an eligible map actor under the
original native-family and CanAct gates. Outdoor encounter placement rejects water and model bounds using the
original distance approximation and margin. A successful interruption wakes one occupied member and spends an hour
plus zero to five minutes without food or healing. Input controls force the encounter roll and declare actor,
protection and geometry fixtures. Exact placement/RNG parity, unforced encounter rates, complete racial-rest policy
and broader interface bindings remain open. Neither the native rest food at `0x41F3C0` nor the native rest heal at
`0x491B34` has a race or class branch. Every race eats the ground's meal and wakes at its own full hit and spell
points, as `MM8Rest.EveryRaceRestsOnTheSameMealAndWakesFullyHealed` checks.

MM8 rest food uses the tile's original terrain identity, not its normalized shared tileset. The native dispatch at
`0x48A8FB` charges four food for terrain type 3 even when conversion labels it dirt. MM7 follower and rebuilt-castle
adjustments do not apply. A paid inn displays zero required food, matching its original free-food window flag.
Native terrain-provider units, physical rest-button input and all eleven authored inn doors cover these rules with
explicit terrain placement, actor removal, protection, food and NPC-registration fixtures.

MM8 also ships twelve spellbook school sets against MM7's nine.

The startup calendar epochs are explicit: MM6 1165, MM7 1168 and MM8 1172. The shared new-game timestamp still
represents January 1 at 09:00 in each title's year.

NPC portraits are numbered with four digits in MM8 and three in MM7, so the `npc{:03}` name format in the dialogue
code needs a title width. The house proprietor/resident path now selects four digits for MM8.
MM8 has no image for most MM7 portrait numbers.
Default-on `gameplay.fix_mm8_missing_portrait_fallbacks` selects the shipped placeholder for absent MM8 NPC portrait
slots 0 and 1 and for the two empty party face sets. The paperdoll keeps its equipment visible for those face sets.

House animation lookup reads MM8's native 161-record movie table, including proprietor portraits and room sound sets,
for house entry and movie restoration. Native house type 14 translates to Spell Shop. MM6/MM7 retain their existing
lookup, and an invalid MM8 movie index or type refuses instead of selecting MM7 metadata. Movie resolution checks
cover referenced ordinary houses. Unused records and dungeon pseudo-houses can name no shipped movie.
House entry and exit pass through input in the headless test. Visible playback and audio remain unverified.

MM8-Rel.exe draws its HUD from `icons.lod` only. Its icon loader takes a flag that tries `EnglishD.lod` first, and
only localized screens such as rest, options and the title screen set it. The HUD is a 640x29 top bar with the buff
panels, food and gold, compass and four buttons, and a 640x114 base bar at y 367 with five party slots and the minimap.
The executable still requests several MM7 HUD names that neither MM8 archive has, and gets its placeholder for them.
[MM8HudLayout.h](../src/GUI/MM8HudLayout.h) holds MM8's names and positions, and its tests pin each position to the
executable.

Default-on `gameplay.fix_mm8_calendar_resources` gives the calendar the native scroll background and localized close
button used by MM8's other books. The heading uses the localized Calendar label. The installed MM8 archives have
neither the MM7 calendar background nor the MM6 moon images.

With `gameplay.fix_mm8_minimap_hint_center` enabled by default, minimap clicks use the drawn center at (560, 425)
with the default `gameplay.fix_mm8_minimap_centering`. Disabling minimap centering puts the drawn center at (566, 425).
Disabling hint centering restores MM8's hint origin at (564, 425). A click hint displays for two seconds before the
date line returns.

## Shared code audit

At the planning baseline, `GameTitle` has two values and shared title branches use binary `if` or ternary dispatch.
The initial foundation adds MM8 identity and explicit startup switches, with runtime admission refused before
profile/data initialization. Remaining gameplay consumers still need an audit of these patterns:

| Pattern | Risk if MM8 reaches this consumer |
| --- | --- |
| `== GameTitle::MM6`, MM7 in the `else` | The MM7 arm, wrong for paths, saves, archives and map IDs, and unverified for every rule. |
| `!= GameTitle::MM6` | MM7 behavior, including the MM7 profile and party setup. |
| `== GameTitle::MM7` or `!= GameTitle::MM7` | The MM6 or "neither" arm. Some are engine fixes MM8 may want. Others are MM7 content and mod gates that rightly exclude MM8. |
| Title-aware helpers and loaders | Whatever the helper's `else` does. |
| Parameters defaulting to `GameTitle::MM7` | MM7 whenever a caller forgets the title. |

World preparation dispatches MM8 chest generation explicitly. Its original routine at `0x44EC9D` reads the
executable treasure-range table and carries the latest additional loot-choice roll into subsequent markers,
including markers in later chests. Before any additional attempt, markers share the initial choice. A full physical
record store prevents the additional choice draw. GOG 1.0 and official 1.1 independently establish that contract.
First-marker gold is identified, while additional gold is not. Native gold IDs and the separate 43-artifact generated
ledger avoid MM7 item identities and legacy save fields. Focused controls cover carry in both directions, quantity
and capacity boundaries, all six gold endpoint ranges and every decoded treasure-range pair. Direct-provider order
does not establish GrayFace's separate optional marker-reordering behavior or complete loot-stream parity.
Native chest input and port-produced continuation have bounded acceptance in [status](mm8-status.md#native-chest-transactions-and-canvas).
See [Chest.cpp](../src/Engine/Objects/Chest.cpp) and [MM8ChestRules.cpp](../src/Engine/MM8/MM8ChestRules.cpp).
The MM6 chest guard remains closed outside its validated transaction, and unknown MM8 event layouts still refuse.

The cheapest way to make the third title explicit:

- A constexpr per-title traits table for the facts that are data: CLI name, data-path keys and validation list, user
  path, config and log names, start year, archive roles, VID names, music folder, save extension and LOD version,
  party capacity, class tiers, executable name and accepted fingerprints. Scattered checks in `GameStarter`,
  `PathResolver`, `OpenEnrothOptions`, `GameTestOptions`, `ResourceManager`, `MediaPlayer`, `AudioPlayer`,
  `SaveLoad`, `UISaveLoad` and `MainMenuState` map onto it. The repo already uses this shape for interface resources,
  such as `mainMenuResources(title)`.
- No single "MM6 or not" predicate for behavior. Renaming the binary `else` would keep MM8's routing implicit. Each
  behavior site gets a policy for its mechanism: a traits field when it is data, a title-owned function when the rule
  differs, or a direct MM7 call recorded as verified-same in the rule-site ledger. Unknown sites refuse MM8 until
  decided. MM7 content and mod gates stay `== MM7`.
- Remove the defaults so every loader call names its title.
- One locked-title build define in place of `EC_MM6_ONLY` and `EC_MM7_ONLY`, so the MM8 helper is a CMake target,
  not another `#if` ladder.

## Lessons from the MM6 port

The MM6 port is large, and its save code is the largest single part of it. MM6 is an older engine generation, so
much of that work has no MM8 counterpart. Where MM6 paid for a choice MM8 can avoid:

| MM6 cost | Weight | MM8 choice |
| --- | --- | --- |
| A custom `.ec6` container grown through seven save versions | The largest part of the port | Settle the save format before the first slot. Native MM8 layout first, as MM7 does. |
| An executable reader tied to one hash | Small | Share it, see [The executable](#the-executable). |
| Helpers that throw unless passed `GameTitle::MM6` | Hundreds of guards | Fail closed through a ledger of MM8 rule sites marked same as MM7, different or unknown. Unknown is refused at runtime. |
| `ForTest` seams to stop the engine where input can't reach | Moderate | Prefer tapes and input. Add a seam only when no tape can observe the state. |
| Single-row helpers and per-opcode files | The MM6 `Evt` and `GUI/UI` families | One decoder per table and one dispatch per event dialect. |

Worth copying unchanged: the `MM6` suite prefix and runner filter, input-driven game tests, rules read from the
player's own executable, and `gameplay.fix_*` flags for patch fixes.

MM8 water-hazard exemption at `0x494480` names its own functional artifact identity, not the MM7 identity with
the corresponding role. Ordinary Water Walking equipment and the personal buff keep their independent gates.
The MM8 branch does not inherit MM7's wetsuit exemption. Original Water-resistance and corrected water-damage
policy remain separate from the equipment exemption.

MM8 monster Dispel admission scans all native personal buff slots, including the three racial extensions.
Its completion clears the party bank and each failed-save member's complete personal bank. The native save
bound halves the combined Personality/Intelligence bonuses with arithmetic signed shift, rather than halving
each bonus separately. The original selected monster catalogue contains no authored Dispel caster. Supported
branch tests therefore declare a Dispel program on an original native body and retain actual AI completion,
without claiming a natural encounter. MM6/MM7 keep their existing branches.

MM8 wand attacks conserve their source when the port queue refuses admission. Successful dispatch retains the
native one-charge debit. Original queue admission clears its old entries, and public attack guards reject
unavailable turn phases before dispatch. A saturated port queue is therefore an explicit port-state boundary,
not a naturally available original-game refusal path.

Native MM8 chest opening checks the trap flag and twice the current map's Disarm difficulty. After the trap bit
clears, it does not require a separate persistent lock. Trap damage at `0x43726D` uses all four native elements,
base damage plus the map's D20 dice and the strict Perception roll boundary. Its inclusive range check at
`0x43730F` uses the original integer octagonal approximation. The MM8 consumer retains this approximation rather
than substituting Euclidean distance. MM6/MM7 retain their prior range branch.

MM8's native character healing at `0x48EBF7` refuses Dead/Eradicated banks, caps at the full native maximum
and wakes an unconscious member only after health becomes positive. The supported stored Zombie bank does not
add MM7's half-health healing cap. Healing Touch and Power Cure share this consumer. Shared Life retains its
separate eligible-group distribution, excluding Dead, Petrified and Eradicated members.

Divine Intervention restores active members while retaining the supported stored Zombie bank. It refuses a caster
with three daily uses before payment, increases that caster's age modifier by ten up to 120 and leaves inactive
bodies untouched. Soul Drinker distributes its visible-target count pool among members who can act. An immune
or overkilled visible target still contributes to that pool. Lifedrain clips healing by pre-hit target health and
actual damage, each divided by three, with a minimum of one for positive damage and a full maximum-health cap.

Targeted control uses each original damage channel and native living/undead eligibility. Successful Charm,
Berserk and Enslave/Control Undead clear their conflicting control banks, while immune or forbidden targets
retain them after native payment. Reanimate accepts nonpositive-HP Dead/Dying actors at its mastery level cap,
clips restored HP to ten times that cap and does not assign a new personal summoner.

Native Spirit Lash damage at `0x43969B` rolls two four-sided dice once, multiplies their sum by skill level and
adds ten. MM8 uses that scalar rule while MM6/MM7 retain their own consumers. Its endpoints can match the inherited
per-skill dice formula even when interior damage and the number of random requests differ. Bounded method checks
remain separate from actual book, target and area-effect contacts.

Native target confirmation sets 300 ticks of recovery at `0x4314FC..0x431503`. The setter at `0x48FBFD` clamps
negative input and only increases current recovery. Final spell recovery at `0x42DE28..0x42DE88` uses that same
setter after its own nonnegative clamp and mode scaling. A confirmed target can therefore retain the staged
recovery even when a later ordinary spell-point check refuses the effect. Target cancellation before confirmation
is a separate boundary.

Native MM8 Telekinesis target confirmation starts caster recovery and selects the next ready member before its
chest event. The selected member supplies the Disarm score. With no ready member, the native chest handler refuses
before trap handling. Original target confirmation at `0x4314FC..0x431503`, recovery selection at
`0x48FC1F..0x48FC46` and the chest guard at `0x4200F3..0x4200F9` retain this ordering. GrayFace's S22 hook removes a
recovering-portrait selection refusal on the already-open chest screen at its separate 1.1 address `0x420F1F`.
The port applies that branch under its existing default-on inactive-player option, retaining native-off refusal
and zero-recovery sleeping selection. This comparison option is a port policy; official S22 is unconditional.
S22 does not remove the chest admission guard or define an implicit fallback body. The bounded native
Telekinesis fixture supplies two healthy occupied bodies and observes the recipient handoff. It does not establish
solo inactive chest access.

MM8 projectile creation supports all five occupied positions. The original creation method at `0x42EAEA` uses
24 units at facing plus a quarter-turn for positions 0 and 1, 8 units forward for position 2, and 24 units at
facing minus a quarter-turn for positions 3 and 4. Non-character creation has no offset. The fork's creation
argument is occupied position plus one, while the projectile source PID retains character identity independently.
MM6/MM7 retain their four-position switch. MM8's native aiming method uses a different offset table and is not
changed by this creation repair. The fifth-position wand continuation exposed the previous four-position abort.

Original MM8 house entry at `0x443F4B..0x4443F4` prepares the requested house without MM7's fine-controlled
throne-room prison diversion. A retained positive fine does not advance a year, clear the fine, increment prison
terms or grant prison awards when entering a council house. The actual two-input comparison keeps that declared
retained payload separate from naturally earned fines. MM7 retains its existing diversion and MM6 uses its own
entry route. See [house comparison](../test/Bin/GameTest/GameTests_MM8HouseFine.cpp).

MM8's turn-based projectile distance retirement at `0x472C92..0x472D2C` applies only to a packet carrying
`SPRITE_HALT_TURN_BASED`. After ordinary physics, it compares absolute integer coordinate deltas using the native
sorted-axis approximation `a + (11*b >> 5) + (c >> 2)` and retires strictly beyond 5120. Remote crew-timer
cannonballs carry no halt flag and retain their ordinary lifetime. MM6/MM7 retain the existing temporary-descriptor
and Euclidean distance rule. The actual timer and paid diagonal-flight comparison observes both boundaries
without writing source age, pending counts or retired state. See
[projectile journey](../test/Bin/GameTest/GameTests_MM8ProjectileJourney.cpp).

MM8's default-on `gameplay.fix_mm8_inactive_players_acting` permits a recovering character who can act to be
selected and inspected. Ordinary Attack dispatch selects an available party member when the inspected member
is recovering. It still refuses when everyone is recovering. Incapacitated portrait selection retains its existing
behavior. The five-position input fixture declares its retained roster, recovery and equipment prerequisites.

Default-on `gameplay.fix_mm8_town_portal_autosave` independently gives a cross-map Town Portal departure save
zero character recovery while preserving live timing. The existing default-on dialog recovery policy already
reaches that save with zero recovery. The separate snapshot option also covers native opening recovery without
altering spell-point payment, held-source consumption, turn state or same-map save conservation.

Default-on `gameplay.fix_mm8_additional_monster_projectiles` permits monster Fire Spike, Deadly Swarm and Flying
Fist projectiles. Their native-off dispatch returns without a projectile or sound, as the original bare-return
branch does. Caller-owned casting windup and recovery remain. The actual AI fixture supplies these spell slots
explicitly. It does not claim an original naturally occurring caster or heard audio acceptance.

MM8 startup parses monster projectile names through the existing default-on `gameplay.fix_monster_missiles`.
`FireAr` maps to the flaming-arrow projectile and `Rock` to the Earth projectile. Off mode leaves those two
unrecognized, while canonical `ARROWF` and `EARTH` remain supported. This changes projectile selection, not the
attack row's damage type. The actual attack-two AI acceptance fixture retains parsed projectile fields and
supplies only selection, placement and target prerequisites. It does not establish naturally encountered combat
or every monster projectile family.

MM8 incoming damage at `0x48E967` reads the matching seven-channel resistance getter. A zero resistance skips
Luck and resistance RNG entirely at `0x48E9D0`. Otherwise the divider is `max(1, resistance + Luck bonus + 30)`,
and up to four successful saves halve the damage. Light, Dark, Magic and Physical damage have no matching
character resistance getter. Luck alone supplies no resistance to them. Native Lich damage negation at 65000
precedes the saves. With `gameplay.fix_mm8_vampire_mind_immunity` disabled, Vampire Mind's 65000 getter
retains ordinary saving throws. The default-on correction negates Mind damage for native Vampire and Nosferatu.
It preserves registered forms' explicit high-resistance policy and other classes' imported large resistance words.
The special-condition routine at `0x48ED43` instead uses the ordinary Luck-plus-attribute/resistance save,
including 65000. Neither that route nor the selected SetCondition handler at `0x4933B2` adds a class-only absolute
condition gate. Equipment protection and Protection from Magic remain separate. Damage reductions and the
fork's optional resistance-bonus addition retain their own consumers.
[Actual contact controls](../test/Bin/GameTest/GameTests_MM8SystemsCombat.cpp) use hit recovery to distinguish
immunity from a miss and retain the existing MM6/MM7 damage policies.

MM8 incoming missiles apply independent native halves for personal Shield, functional Shielding and Storm
enchantments, and each functional hand shield with Grandmaster Shield. The original `0x438B7E..0x438BEF` path
has no party-wide Shield test or MM7 artifact-ID cases, so the Shield spell's party buff does nothing there.
Default-on `gameplay.fix_mm8_shield_spell` lets the party buff halve missiles as the same layer as personal Shield.
The corrected MM8 consumer leaves the sibling rules unchanged. Its actual-arrow fixtures supply legal skill, equipment and personal-buff prerequisites.

Two independent default-on data options apply only to recognized original MM8 files with exact hash and
structural guards. `gameplay.fix_mm8_juggernaut_radius` changes the three audited monster-description radii from
175 to 166. The original indoor doorway fixture uses that actual geometry. Fresh ordinary-file restore preserves
the serialized actor radius verbatim, even under the opposite startup option. Ordinary map re-entry runs actor
preparation and derives the radius from the currently selected description table. Stored radius, fresh restore and
ordinary re-entry are separate witnesses when the option changes. This adds no new saved-state owner. See
[the file-boundary controls](../test/Bin/GameTest/GameTests_MM8MissileDataProfile.cpp).

`gameplay.fix_mm8_trash_perception` changes the audited trash-heap skill selectors to Perception and unifies their
failure message reference. Event 282 still grants its one native random reward and changes to repeat event 284.
The skill check determines disease and failure feedback, not reward eligibility. Repeat rummaging adds no reward.
The bounded actual route covers that heap and its feedback branches. Other audited operands have exact data
controls, without a claim of every authored map route. Unknown, modified and already-patched files remain as
supplied. The flags are captured when resources open. No original script or message text is redistributed.
The correction takes effect only while `gameplay.fix_mm8_event_skills` is on. MM8-Rel.exe's compare routine
`0x4483D3` fails every check of selectors `0x61..0x66`, so with S30 off a Perception heap could never pass. With the
skill fix off the heaps keep the native Repair check and its two messages.

`gameplay.fix_mm8_secret_perception` follows the same rule. Its outdoor secret stash Perception checks, and the out03
stash that marks itself found, take effect only while `gameplay.fix_mm8_event_skills` is on. With the skill fix off
the stashes stay as shipped and check Repair.

Default-on `gameplay.fix_mm8_monster_palettes` is our answer to GrayFace D18, not his palettes. Tiers A, B and C of
20 monster families turn green, blue and purple, and Wimpy Dragons and Dragons form one six-step ladder. When
resources open, each family whose original palettes match their recorded hashes gets its palettes computed from them
with fixed HSV rules. A variant's palette id is its sprite number, as in GrayFace's `dsft.bin`. 31 ids are new, and
503, 513 and 515 replace shipped palettes that no frame uses. 1230 frames of 34 variants move to their own id. Water
Elementals A and B swap palettes, and 15 palettes are recoloured in place. Wimpy Plane Guardians share the Plane
Guardian palettes and change with them. A modified palette, or a frame of any variant pointed at another palette
than MM8's, leaves its family as supplied. No palette is shipped.

MM8's `CheckItemsCount` retains its native first-ID comparison for equipment. Default-on
`gameplay.fix_mm8_check_items_count` counts a matching occupied equipment slot even when broken. Off retains the
native functional-item predicate. GrayFace's 1.1 hook at `0x449884` replaces the functional-item call with the slot's
physical index. The corresponding GOG sequence is `0x44AA06..0x44AA10`, followed by the first-ID comparison at
`0x44AA1E..0x44AA26`. The patch does not turn that equality into a range comparison.

The patch's other count repair skips zero and negative inventory-matrix cells before dereferencing them. This
port already walks typed positive backpack anchors, so holes and continuation cells produce no duplicate item.
The bounded mod-event fixture uses original clickable geometry with declared physical items and an explicitly
supplied count script. Querying counts conserves held, equipped, backpack and inactive retained owners. It adds
no save field or item-removal policy and does not establish naturally authored campaign requirements.

MM8's existing daily update uses an absolute 3 AM crossing, including a month boundary and a remaining
Wait until Dawn completed with Escape. It advances the occupied party's unrested-day state, spends its daily
ration when required and resets Divine Intervention and Armageddon daily counters. Inactive retained bodies do
not participate. The dedicated acceptance fixture supplies late-night date, party and exhausted-counter
prerequisites. It checks ordinary wait input and fresh file continuation without adding a new runtime fix or
save field. Natural elapsed campaign play and every starvation or spell-limit branch remain separate.

## Fixes from the GrayFace patch

GrayFace Patch 2.5.7 for MM8 and its source are kept under `local-game-data/public-references/` with their
provenance, like the MM6 and MM7 patches. The [MM8 GrayFace patch reference](mm8-grayface-patch-reference.md) catalogs
every fix by class and status against our engine, with GOG 1.0 hook addresses and what the patched data changes. The
owner decided that MM8 fixes default on. Each is ported as behavior behind a `gameplay.fix_*` flag, never by patching
the executable.

MM8 Armageddon selects Dark damage for both its monster and occupied-party impact calls with default-on
`gameplay.fix_mm8_armageddon_damage`. Its off mode retains native Magic damage. The patch changes both element
arguments; it does not add a Dark resistance case to the native character damage routine. Party damage in either
mode can therefore coincide and still uses the native Luck checks. Retained inactive characters are not targets.

Default-on `gameplay.fix_mm8_light_bolt_undead` doubles Light Bolt's rolled damage against undead before resistance,
matching the patch's exact spell-and-monster-kind predicate. Other spells and non-undead targets retain their
ordinary damage. Its off mode retains native Light Bolt damage. Both options leave MM7 behavior unchanged.

MM8 also honors the existing default-on `gameplay.fix_sunrise_light`. It records the outdoor light-cache minute at
night so the update at 5:00 AM cannot reuse an earlier daytime vector for its first minute. Off mode retains that
native cache behavior. These are source contracts with focused input controls; execution and rendered acceptance
remain recorded separately in the title status.

MM8 clubs request the mace swing sound under default-on `gameplay.fix_mm8_club_sound`; off retains the native
silent club branch. This changes the request, not an assertion about audible playback or the club's recovery.

Default-on `gameplay.fix_mm8_break_and_steal_sound` plays star2 (155) when a monster breaks or steals a party item.
MM8-Rel.exe dispatches the break kinds to `0x48F072` and Steal to `0x48F08F`. Both successful branches reach the
sound operand at `0x48F0E8`. Turning the flag off restores the metal clash (47).

Default-on `gameplay.fix_mm8_volume_preview_sounds` uses MM8's Controls preview cues for music (150), effects (151)
and voice (5782). The music and voice sliders skip their preview at zero volume.

MM6, MM7 and MM8 use the walking-wood cue when the party walks on a visible outdoor model floor under default-on
`gameplay.fix_outdoor_model_walk_sound`. Running uses the running-wood cue. Turning the fix off selects the
running-wood cue for both gaits on those floors. Terrain and indoor floors have their own cue selection.

Default-on `gameplay.fix_mm8_lloyd_departure_save` gives a cross-map Lloyd recall's departure save its pre-charge
spell points and zero character recovery. The live character's charged mana and recovery are restored before
map-leave callbacks. Native payment, turn-action and map-leave order stay unchanged. Off retains the native paid
snapshot; same-map recall, beacon installation and cancellation do not acquire another autosave.

Default-on `gameplay.fix_mm8_telepathy_loot` applies the patch's two linked inspection rules: cache gold without an
early random-treasure draw, then clear the inspected flag after that gold is extracted at corpse looting. Random
treasure is generated at the ordinary corpse transaction. Carried item IDs and the two stolen-item slots retain
separate physical ownership. Off retains the native early treasure that inspection exposes but corpse looting
skips. Item acquisition still passes through the ordinary party transfer and artifact-collection hooks. MM7 applies
the same GrayFace rule under `gameplay.fix_persistent_artifact_loot`. MM6 has no Telepathy or stealing. Runtime
acceptance for these source contracts belongs to the title status.

MM8's default-on `gameplay.fix_mm8_temporary_resistance` adds the unsigned saved temporary resistance word once
to each of its seven proven combat getters: Fire, Air, Water, Earth, Spirit, Mind and Body. The native racial
65000 immunity exits before this addition. Off retains the native ignored bonus bank. This enables no Light,
Dark, Magic or Physical party-damage resistance case and changes no stored-word EVT arithmetic.

Default-on `gameplay.fix_mm8_defeat_leave_event` runs leave events only for a cross-map defeat, after the native
week, revival and destination placement and before destination publication. Valid callback changes refresh the
source map's RAM delta with its original pre-week visit time; they do not add a durable autosave or move the
refill clock forward by a week. The original pre-week park and Arena exemption remain. Replacement sessions or
callback transitions own their own continuation. Off and same-map defeat retain their native no-leave behavior.

MM8 honors the existing default-on `gameplay.fix_inactive_party_events` for an uninterrupted event run. With no
selected member, it picks one occupied body on entry, before the first command, that can act, ignoring recovery,
and keeps that choice for the run; if none can act it uses the first occupied position. Off retains a new random occupied choice per command.
Inactive retained bodies do not join the selection. This is not a claim about yielded dialogue or event re-entry.
All three corrections leave MM7 behavior unchanged; runtime acceptance is recorded separately in title status.

The random member selector, raw target 6, draws once among occupied positions in MM8-Rel.exe, including members
who cannot act. The random branches for comparison at `0x445516` and damage at `0x445CFB` divide the draw by the occupied count
and use the remainder to index the occupied roster IDs. No shipped MM8 or MM7 script uses an explicit random operand, while
31 MM6 records do. Default-on `gameplay.fix_mm8_random_event_targets` gives a random pick to the first occupied
party member if they can act. That is the position protected from dismissal and normally occupied by the
protagonist in roster record 0. It remains the leader position when another portrait is selected or a restored
roster has a different character first. If the leader cannot act, the interpreter draws from other members who can
act, or from every occupied position when nobody can act. The option covers explicit selectors and the per-command
random fallback with `gameplay.fix_inactive_party_events` off. Disabling it restores the draw across the occupied party. See
[the pick](../src/Engine/Evt/EvtInterpreter.cpp) and
[the recipients](../test/Bin/GameTest/GameTests_MM8EventRecipients.cpp).

Default-on `gameplay.fix_mm8_weapon_skill_recovery` keeps the existing effective-rank recovery reduction for
Expert-or-better Sword, Axe and Bow. Disabling it restores the native stored-rank reduction for that term only;
item contributions to damage and the separate Armsmaster, speed, armor and Swift terms do not change. The original
MM8 recovery path computes an effective rank, then replaces it with the stored low-six-bit rank. GrayFace keeps
the effective result. The default was already correct; the independent native comparison is newly explicit.

Default-on `gameplay.fix_mm8_rest_encounter_input` drops already queued current-frame input only after a real rest
encounter is accepted, before scheduling its one exit. It preserves food, elapsed encounter time, spawned actors
and the one awakened occupied body. Refused encounters and later-frame input are outside this cleanup. Off keeps
the native queued-input behavior. Neither correction changes MM6 or MM7.

Port-produced MM8 saves already rebase their native session clock to paused real time. Loading ends an old active
turn queue and restores real-time mode; it does not restore an in-progress turn scheduler. Acceptance from actual
turn-based movement through ordinary files and subsequent spell input has bounded acceptance. Capturing an active
turn scheduler remains deliberately refused.

Default-on `gameplay.fix_mm8_stolen_item_recovery` suppresses false theft feedback only when both native monster
slots are full, after the ordinary item-candidate and saving-throw RNG. It reports the first native stolen slot
when no ordinary item has already been reported. Transferring stolen items to the held cursor does not itself
qualify a corpse for another random-loot opportunity. Ordinary gold, carried-item and random-treasure ownership
and the native random-loot removal policy remain independent. Off retains the original feedback and fallback
behavior. Actual AI theft, earned corpse/cursor recovery and fresh-file continuation pass with an explicitly
declared STEAL program on an original native actor body. The original monster table has no STEAL program, so these
controls do not establish a naturally occurring thief encounter.

Default-on `gameplay.fix_mm8_broken_item_tint` keeps broken unidentified items red in an MM8 house inventory.
The native-off comparison gives unidentified green priority only in that house context. Unidentified unbroken
items in the native house remain green, including physical record zero. Other titles, non-house highlighting,
aura animation and item state are independent. The default broken-red priority was already correct; this exposes
the original comparison. Pixel and whole-frame acceptance use actual repair-service input and native icon pixels.

The existing default-on `gameplay.fix_unimplemented_monster_spells` rejects native monster Implosion and Mass
Distortion selections, allowing another native action. Disabling it retains the wasted casting turn with no spell
effect. These spells are not newly implemented. Actual original-row AI fallback and native-off lost-turn controls
have bounded acceptance, separate from a complete monster-spell catalogue.

## Native event cannon

Native event spell 136 has a dedicated cannon producer. The first outdoor map supplies actual clickable cannon
faces and an independent periodic firing path. A click also launches a separate Fireball muzzle effect. Runtime
face input resolves the authored model/local-face pair through the port's flattened outdoor face mapping.

The producer selects the first object descriptor with identity 560. Its selected descriptor supplies gravity,
speed and lifetime. Direct Actor contact passes through without direct damage or an explosion. Other eligible
impact calls seek object 561, stop velocity, reset age and enqueue deferred area damage with radius 512. The
selected original table has no 561 descriptor, so the visible object is removed before that damage request runs.
Shared water and lifetime removal paths remain distinct from an eligible impact.

Damage before resistance is one die per level, with sides 4, 6, 8 or 10 for Novice through Grandmaster and no
additive bonus. Level zero consumes no dice draws. The EVT decoder already adds one to the raw mastery byte.
The cannon owner clamps an out-of-range decoded mastery to Novice without adding one again. Launch and impact
registration do not consume gameplay RNG. Target selection and resistance remain separate damage consumers.

The original event damage-type and sound accesses extend beyond the declared spell rows. On the selected GOG
image/data they observe Fire damage, cast sound 3 and impact sound 4. `CannonCompatibilityPolicy::SelectedGog`
owns those values explicitly. It does not reproduce adjacent-memory reads, infer a bow damage type, create a
spell-text row or claim an intended cannon correction from GrayFace. A changed neighboring table is not a
supported way to configure this policy.

The packet uses the non-owning script caster sentinel Sprite 1000 and an empty target PID. That caster does not
index the live sprite pool. An exactly zero target-position vector selects the current party eye position.
The native `_ftol` helper truncates toward zero to an integer. Its angle callers retain the low 32 bits and the
packet distance field retains the low byte. The port makes those conversions and wrapping explicit after bounded
validation, including the signed32-to-float coordinate endpoints. This does not claim identical x87 intermediate
square-root precision.

[MM8CannonRules](../src/Engine/MM8/MM8CannonRules.h) owns the pure packet, compatibility and dice contracts.
[MM8Cannon](../src/Engine/Spells/MM8Cannon.h) supplies the guarded runtime producer and impact path. Source controls
separate actual face input and ballistic flight from controlled target placement and forced impact. The
[cannon checkpoint](mm8-status.md#native-event-cannonballs) records executed runtime, rendered and fresh-process
controls. Their fixtures do not establish a full campaign or original-save import.

## Native party defeat

The GOG 1.0 defeat continuation is at `0x4629E2–0x462D53`. It uses one-based quest bit 93, not MM7's
Emerald Island quest. The clear branch returns to `out01.odm` at `(3766, 7649, 545)` with yaw 1248. The set branch
returns to `out02.odm` at `(8315, -15562, 277)` with yaw zero. Pitch and velocity clear and fall-start height uses
the destination Z. The first occupied character becomes selected, independently of its retained roster identity.

Native defeat increments the death counter, clears days without rest, advances time directly by seven days and
sets carried gold to zero. It does not spend food or bank gold. Only occupied characters receive native award 43,
clear their conditions and 27 personal buffs, and refill HP/SP using the normal maximum queries after those clears.
The occupied native loop at `0x462B5E–0x462B93` clears conditions and personal buffs, then calls the normal HP/SP
maximum queries. It leaves native temporary attribute, level and armor words intact. Rest instead clears those
temporary bonuses before refill. Inactive bodies, membership order, inventory, experience, recruitment receipts
and recovery remain separate owners.
The defeat block does not write the last-regeneration timestamp. Normal subsequent updates still operate on it.

The native `losegame` movie runs before map parking and penalties. The zero-flag save call parks the old map before
the week passes. It skips external named autosave/quicksave copying and refuses the actual Arena map `d42.blv`.
Current actors lose aggressor state before parking. Temporary sprites are removed after parking, then particles
and overlays clear, the 20 party buffs clear and turn-based mode ends. Surviving/disabled actors reset their
position and HP after respawn, while dead actors remain dead. Native faction classification applies rather than
MM7's alignment maps and peasant numbers. MM7 hireling/NPC cleanup does not belong to this path.

The preliminary `0x44AC4A` reset clears native party flag `0x800` and writes signed index `-1` at party offset
`0x9E8`. The sole producer call belongs to SpecialJump's native EVT handler, which creates sprite type 570.
Movement copies the party position from that sprite while the flag is active. This is unrelated to a held item or
spell-target selection. The runtime retains the signed index, including arbitrary inactive bits, with a fresh reset
value of zero and a post-defeat value of `-1`. Partial projection/capture still refuses active carrying unless a
copied current-map carrier context validates the exact index, live sprite 570 and matching object descriptor.
Complete packets pair active carrying with required producer capability bit 2; older readers reject that bit.
Parked-map indexes never replace current-map source identity, and map transitions release the source-map carrier.
Raw codecs remain lossless.

The [SpecialJump owner](../src/Engine/MM8/MM8SpecialJump.cpp) uses ordinary sprite gravity/collision and follows
the carrier after party movement. Collision, water, removal, independent scripted displacement and native flight
controls release the flag/index. The opcode retains native unsigned angle words and its unusual speed assembly:
the three upper bytes are added, shifted by eight, then combined with the low byte. It does not read signed32 speed.
The owned script census found seven instructions in three outdoor scripts. Six simple functions lack base face or
decoration links in the inspected maps; that does not prove they are unused by other scripts. The seventh belongs
to an authored timed progression path. Tests distinguish that real scheduler route from a synthetic face binding
used solely to prove ordinary Space dispatch. Runtime/profile acceptance remains a separate verification result.

The title-specific [death wrapper](../src/Engine/MM8/MM8PartyDeath.cpp),
[continuation owner](../src/Engine/Snapshots/MM8PartyContinuation.cpp) and
[combat-driven controls](../test/Bin/GameTest/GameTests_MM8PartyDeath.cpp) keep these contracts separate from MM7.
The native condition handler writes dead expression 98 and eradicated expression 99 with zero elapsed/duration.
These expressions use dedicated HUD images rather than portrait animation heads. The
[presentation context](../src/Engine/Snapshots/MM8CharacterResources.cpp) binds them explicitly, allowing native saves
at the last-lethal-frame boundary without admitting unknown expressions or relaxing field bounds.
The [ordinary-profile controls](../test/Bin/GameTest/GameTests_MM8PartyDeathProfile.cpp) distinguish post-revival
continuation from that earlier combat boundary. Current verification results belong in [MM8 status](mm8-status.md).
Full campaign and long-lived save acceptance remain separate gates.

## Native save policy

The save routine `0x45E3D2` and its callers are listed under the executable above. The Arena check is its only early
return. When the current map is `d42.blv` it returns at `0x45E447` before writing the world, parking the map or
copying an autosave or quick save, and it says nothing. It reads neither the turn-based flag at `0xB21728` nor the
hostile-monster scan.

The quick save key is F11 (`0x4633F4`). The window procedure posts message 154 only when the screen type at
`0x4F57D0` is 0, the game screen, and text entry doesn't hold the keyboard (`0x4633A6`). Any other screen ignores the
key without a message, among them the game menu (screen 1, `0x4CBD7E`), the rest screen (screen 5, `0x41F438`) and the
Select Target cursor of a pending spell (screen 20, `0x4D0D6A`). The message 154 handler at `0x42FDD3` plays the error
sound in the Arena and shows nothing. Elsewhere it shows "Saving Game", saves and shows "Game Saved!". Turn-based mode
keeps the game screen, so the original quick saves in turn-based mode.

The game menu's Save button (message 126, `0x4CBEB4`) opens the Save window without any check. The Save action
(message 83, `0x42FD82`) calls the slot writer at `0x45F014`, which in the Arena plays the error sound and shows
"No saving in the Arena" (`0x45F173`) and otherwise shows "Game Saved!".

The hostile-monster scan at `0x42E9D7` has one caller, the rest handler (`0x4322EA`). Rest refuses in turn-based mode
(`0x432343`) and, when the scan finds a hostile monster, with "There are hostile enemies near!" (`0x432362`).

This port refuses more than the original, by project decision. Turn-based mode, a pending or targeted spell,
enchanting, a rest in progress, queued turn actions and pending interface messages refuse with a status line, and the
Save menu refuses in the Arena and in turn-based mode before it opens. Our quick save key is F5. In the Arena it shows
"No saving in the Arena" with the error sound. Leaving the Arena writes no autosave and shows nothing, as in the
original.

## The Seer

The Seer in Ravenshore answers topic 705 from `MM8-Rel.exe` at `0x4B2AC7`. The handler walks a table of quest bits
and items in order. The first entry whose quest bit is set and whose item no active member carries and the cursor
doesn't hold goes to the cursor with the reply that it was found. Otherwise the reply says there is nothing to
find. Every entry is a quest item that no shop buys. Ravenshore's first-arrival script, `out02.evt` event 1, clears
quest bits 212 and 213. Bit 212 marks the Dagger Wound delivery of item 617. The native list includes the delivery,
which is already resolved on the normal route to Ravenshore. The default recovery policy excludes it.

By the owner's decision the Seer also returns an artifact or relic once no copy of it is anywhere the game tracks.
That covers the active and retained characters, the cursor, Storage, shop stock, and the ground items, chests and
monsters of the loaded map and of every parked map. Only an artifact the party held, or one a loot roll made, counts.
The artifacts a new game reserves stay out until the party holds them. One the party sold never comes back, so
selling and asking again can't make gold. The held and sold history lives in version 4 of `ec8fork.bin`. A native
MM8 save has no such history and loads with none.

Six side quest items are missing from her table: the False Report (602), Puzzle Box (613), Vial of Grave Earth (614),
Drum of Victory (615), Anointed Herb Potion (616) and Bone of Doom (637). Each has an "I lost it" bit in `quests.txt`
(282, 249, 248, 246, 245 and 247) that its hand-in clears. Of the six, the only MM8 script that sets one is Arion
Hunter's gift of the False Report, so a lost False Report is gone for good and the others come back only when their
map refills. Default-on `gameplay.fix_mm8_lost_side_quest_items` sets each bit when the party first holds the item.
The Seer then returns the item once no copy of it is anywhere the game tracks, the same places as for artifacts,
while the quest that wants it is open (quest bits 117, 162, 164, 160, 109 and 166). A hand-in closes the quest, so a
turned-in item never comes back. Her remaining native items come first, then these, then artifacts. Turning the fix
off restores the native quest item list. See [the recovery](../src/Engine/MM8/MM8Seer.cpp) and
[the tests](../test/Bin/GameTest/GameTests_MM8Round52QuestItems.cpp).

## Open data questions

- Field meanings in the MM8 actor, sector and map-note records beyond framing and the content checks above.
- Remaining unsupported MM8 actor buff meanings and complete map-note presentation/import acceptance.
- Complete imported-native campaign continuation. Source native record/profile projection is implemented; see [MM8 status](mm8-status.md).
- Complete terrain-bank and native tile-projection catalogues beyond bounded world captures.
- Complete interface bindings, positions and frame states beyond accepted screen/input fixtures.
- Complete racial-ability and periodic-effect catalogues beyond the accepted Regeneration and equipment sources.
- Which of the 1.1 code-only fixes beyond Psychic Shock change rules.
- Remaining original recruit equipment/appearance combinations, including authored gear outside current skill eligibility.

## Cursor transparency

MM8's arrow and crosshair use title-owned palette-index masks rather than the MM7 mask table. Their clear indices
are distinct from the crosshair's black foreground outline. The resource provider clears the background without
erasing that outline. This applies to the native arrow and the rendered targeting cursor.

MM8 item-info inspection uses `fix_incapacitated_skill_identify` (default on) to prevent a selected character who
cannot act from identifying or repairing items with personal skills. Explicit off preserves the native behavior.
MM7 is unchanged. Inventory has an earlier native incapacitated-owner refusal that remains active with the flag
off. Direct shop info boxes retain the native-off personal-skill comparison. Paid shop services retain their own
admission and prices. The source rule follows GrayFace 2.5.7 `FixDeadIdentifyItemProc` and its
MM8 1.1 hook at `0x41CEF0`. Bounded fifth-owner inventory and shop input controls pass while preserving those
independent earlier admission paths.

## Guarded original quest-script repairs

`MM8QuestDataFixes` recognizes exact original script hashes. Three independent default-on policies repair Heart
of Air/Fire departure rewards, selected guard-hostility reload callbacks and the relocated Dragon Hunting topic.
Unknown, modified, foreign and already-patched scripts remain unchanged. Shared edits to the original d16 departure
callback compose atomically.

Heart pickup retains the physical item and once-only quest/XP ownership across ordinary exits and Town Portal.
The guard subset covers d07 reload1/leave6, d16 reload5/leave10, d17 reload5/leave8, d19 leave6 and d22 reload5.
The guard-only policy preserves D19 reload1/recruit203 and d22 leave6/7/451. The intertwined elapsed-month and recruit-policy
changes remain outside this subset. Actual d07 aggression/reentry and fresh-file tests do not establish every map.
The Dragon Hunting repair binds topic116 to the eligible relocated NPC. Its original message is informational,
with no invented quest progress.

Default-on `gameplay.fix_mm8_cauri_rescue` repairs selected original rescue and Dark Elf promotion records.
The exact original and corrected program profiles have separate finite bindings. Required-provider preflight
retains full signature checks. NPC house publication belongs to the sealed promotion transaction. Built-in
Dragoon and enhanced Minotaur bindings select the admitted profile from the current global program.

Default-on `gameplay.fix_mm8_dyson_recruitment` adds the native quest prerequisite to the selected d19 offer.
The corrected entry checks either quest-start alternative and both later quest gates. Original offer, greeting
and party-capacity steps remain intact. The original d19 guard repair and this offer repair compose before publication. The Cauri global repair likewise composes with the independent
trash-heap operand repair from one recognized original input. Neither accepts arbitrary modified scripts.

The nine trade cargo topics, global events 250 to 266 in steps of two, each set two quest bits when bought. Counting
n from item 643, bit 250+n marks cargo n bought and bit 259+n withdraws its offer until a sale clears it. The bit
names in `quests.txt` say the same. Event 262 sells item 649 but sets bits 253 and 262, the bits of item 646 from
event 256, so nothing in any MM8 script ever sets bits 256 and 265. The GrayFace patch leaves it as is. Default-on
`gameplay.fix_mm8_silver_dust_cargo` changes those two writes to 256 and 265 in the recognized original `global.evt`
and composes with the Cauri, trash-heap and Blackmail repairs. Journey then withdraws the Silver Dust of the Sea offer
after one sale, as the other cargo sellers do. See [the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8QuestDataFixes_ut.cpp) and
[the purchase](../test/Bin/GameTest/GameTests_MM8QuestRepairs.cpp).

Each of those nine topics clears a cargo quest bit at step 7, before step 8 compares the party's gold with the price,
so a party one gold short still loses that bit. In events 252 to 260 the cleared bit is the one whose CanShow step
offers the topic again after a purchase withdrew it. Quest bits 250 to 267
are read and written only by global events 250 to 267 in the 62 MM8 scripts. The patched `global.evt` in
[the GrayFace patch reference](mm8-grayface-patch-reference.md) changes none of these events. Default-on
`gameplay.fix_mm8_cargo_refusal` reorders steps 7 to 9 of each topic in the recognized original `global.evt` so the
price check comes first and the clear runs only on a purchase, still before the purchase's own quest bit writes.
Successful purchases in events 250, 262, 264 and 266 clear their CanShow reopen bits 252, 258, 256 and 257,
respectively. With both cargo fixes enabled, all nine offers withdraw after purchase. See
[the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp) and
[the purchase and refusal tests](../test/Bin/GameTest/GameTests_MM8RewardWitnesses.cpp).

The Abandoned Temple's map-leave event, d05 event 10, finds the Prophecies of the Snake, item 652: unless quest bit 136
is already set, it compares the item and on a match sets bit 136 and clears the journal bit 135. Its compare runs for
the active member alone, so a book in any other pack leaves the quest open until the party walks out again with the
right member selected. Global event 19, where the book is handed in, checks the whole party first. Bit 136 is read and
written only by these two events in the 62 MM8 scripts, and the GrayFace patch does not ship `d05.evt`. Default-on
`gameplay.fix_mm8_temple_prophecies` inserts a whole-party `ForPartyMember` before the compare in the recognized
original `d05.evt`. See [the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp) and
[the walk out](../test/Bin/GameTest/GameTests_MM8DungeonTravel.cpp).

Quest bit 69, which `quests.txt` names the Ancient Troll Homeland found, gates the troll promotion topic, global event
36. The home's map-leave event, d43 event 10, sets it once Thunder Lizards A to C are all dead, counting hidden ones
as dead. It then adds and clears quest bit 225 and shows map status text 30. The search stays in
the journal under bit 68 until the promotion topic is chosen. That topic grants the class change, experience and
award 21 to Trolls, and experience and award 22 to other members. Murmurwoods' original door into the home, out07
event 504, sets bit 69 before its dialog, so d43 event 10 finds the bit set and exits. The other writer, out07 event 131,
has no face or decoration bound to it in `out07.odm`. The GrayFace patch's `out07.evt` leaves event 504 alone. By
owner decision the home must be cleared: default-on `gameplay.fix_mm8_troll_home_clearing` replaces the door's write
with a jump to its `MoveToMap` in the recognized original `out07.evt` and composes with the Cauri repair. No other
script's `MoveToMap` leads into the home. The first walk out through d43 event 501 after the last lizard dies sets
the bit. See
[the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp) and
[the walk out](../test/Bin/GameTest/GameTests_MM8DungeonTravel.cpp).

Global event 243 is the topic of the Wyvern Horn buyer in Ravage Roaming. Its title and text promise 1500 gold for a horn, but
the script pays 500 for each Wyvern Horn, item 640, it takes, and it can be asked again for every horn the party brings.
It is the only one of the 62 MM8 scripts that reads or takes item 640. By owner decision the buyer pays what it
promises: default-on `gameplay.fix_mm8_wyvern_horn_price` changes the gold of step 5 from 500 to 1500 in the
recognized original `global.evt` and composes with the other `global.evt` repairs. See
[the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp) and
[the sale](../test/Bin/GameTest/GameTests_MM8Round52Collectibles.cpp).

## Native body and class equipment admission

Original MM8 wear admission at `0x49326F` checks appearance separately from class. Native Minotaur faces reject
helmets and boots. Native Dragon faces reject equipment through boots and wands, retaining jewelry. The eight
class-restricted artifacts then use their original class masks. A learned skill does not bypass either gate.
Actual cursor/paperdoll controls preserve item ownership on refusal and acceptance. The complete native equipment
branch families compose with all item template classifications and the exceptional artifact masks. Actual input
covers original class-ceiling skill endpoints, native-valid hand occupancy, Sword/Dagger/Spear mastery thresholds,
both Spear replacement settings and all six ring slots. Impossible class prerequisites receive explicit
non-playable dispositions. The shared MM7 suit ID is not an equippable native MM8 template.
ITEM-07 closes this finite legality domain. Complete bonus/effect, original authored gear and natural acquisition
retain their separate acceptance.

Default-on `gameplay.fix_mm8_native_paperdoll` uses the selected MM8 executable's artifact-specific fit for belt
537. Jewelry uses the six native ring positions and the native centering for the amulet and gauntlets. A spear
uses both hands when the off hand is free. A fixed two-handed weapon uses the two-handed pose and suppresses any
legacy conflicting offhand layer without changing the inventory. Minotaur armor 515 retains its adjusted fit,
which places more of the armor over the torso on both supplied Minotaur bodies.
Character records share a 640×480 render and input canvas at every window size and restore the previous renderer
dimensions on exit. The record canvas also applies to Inn inspection and the shop inventory record.

## Item metadata and functional recovery

Ordinary equipment keeps its type-dependent fields and opaque backing through actual identification, repair and
re-equipping. Native class ceilings can require different wearer, identifier and repairer roles. Unidentified
working gear keeps its functional bonus. Broken gear and empty Wands have distinct functional exclusions, and
repair clears breakage without creating charges or refilling stored HP/SP. Zero-difficulty item types have
unlearned inspection controls.

The public [MMExtension Item schema](https://grayface.github.io/mm/ext/ref/#structs.Item) lists item metadata
separately from Player condition fields such as Cursed, checked December 20, 2026. It does not name a separate
cursed-item field. Unknown item bits remain opaque, without claiming that every unknown bit is unused. Harmful
Amulet sources use native character conditions. Actual Remove Curse clears the character condition without
rewriting fixed Relic penalties or opaque item bits. Actual repair restores adverse Relic attributes on re-equipping,
and physical removal restores unbuffed stats. Special definitions, ordinary specialist recovery and temporary
weapon expiry compose under ITEM-08. Natural acquisition and full numeric effect catalogues stay separate.

The original elapsed-recovery lookup (`0x48FDDD..0x48FE4A`), called by Recover at `0x48FB86`, scans functional
equipment for Special17 only. Native relic533 shares the MM7 Elven Chainmail number but supplies no implicit
recovery effect. The MM7 numeric shortcut therefore does not apply to MM8. Special17 has zero native generation
weight, so an injected Special17 item is a consumer fixture rather than evidence of natural acquisition.

The authored temple no-floor sprite retains the original automatic-removal behavior. Native physics first checks
its stored sector (`0x47171A..0x471733`), recovers a sector and retries the floor (`0x471735..0x471791`), then calls
removal at `0x47203D`. The removal consumer at `0x42EE3B` clears the object descriptor. Original candidate floor
geometry has no containing polygon at that source, without an edge tie. Normal entrance reaches the removal.
This disposition does not mark the item definition globally unused or create a replacement reward.

## Native vitality state and derived values

Current native HP/SP are signed32 stored resources. Their maxima are queried from the reconstructed native class,
stats, skills and items. Saving does not make a separate maximum authoritative, and ordinary load does not refill
partial resources. Physical gear removal changes the maximum immediately while current resources retain their
stored values. The native-state guard refuses nonneutral sibling-only legacy vital/attack cache fields rather
than dropping them during a native capture. See [character projection](../src/Engine/Snapshots/MM8CharacterSnapshot.cpp)
and [supported party state](../src/Engine/Snapshots/MM8FreshPartyCapture.cpp).


## Optional correction source identity

MM8 event and monster corrections recognize complete original providers before producing an in-memory derivative.
The selected custom provider remains authoritative when its full identity is unknown. The spell parser applies
Acid Burst's optional correction and inherited targeting/description corrections only to the recognized original
MM8 spell table. Parsing native spell numbers into engine identities remains necessary for every admitted table.
The pure parser keeps Acid Burst's original damage type unless its caller enables that correction.
MM6 and MM7 retain their own existing parser and correction paths.

The trilogy Arcomage ring overlay checks every reserved slot before installing any ring. A slot that contains a
non-placeholder item blocks installation, even when the item uses the championship ring's icon. This rule applies
to the fork's championship rewards in all three titles. [Ring installation](../src/Engine/Mods/ArcomageArtifacts.cpp)

MM8 NPC record and type queries share the owned native-table admission boundary. A missing, foreign-sized or
count-mismatched table refuses before lookup. Malformed links and unowned generated links have distinct refusals;
the sibling scratch NPC bank is not borrowed as an MM8 source. A safe type query requires an admitted record,
rather than treating a broad numeric range as proof that such a record exists.

## Quick-spell school admission

The configured quick key prices its stored spell using that spell's own school mastery, independently of the
remembered book page. The original missing-decrement defect affects the nine regular native school boundaries.
The current semantic mapping covers all ninety-nine regular spells. An actual native-eleven Incinerate fixture
contrasts Fire Grandmaster with Air Novice under two complete modified numeric providers and four SP endpoints.
It observes admission, fallback attack, projectile flight and receiving damage. The provider costs are declared
prerequisites, not evidence that original fees vary by mastery. The full numeric owner restores after the case.
An earlier chosen-buff native-fee draft is retained privately and is not regular evidence or a claimed absence
of the original defect. No production quick-key change is needed for this disposition.

## Stat screen colors

The shared stat-color helper follows the trilogy GrayFace correction: a zero base uses a divisor of minus one,
while nonzero bases keep signed ratio behavior. Negative actual values with a zero base therefore draw Yellow.
Equal values remain White and higher actual values remain Green. The widened numerator preserves the original
bounded stat results while avoiding signed multiplication overflow. Actual equipment, Disease and Stats-tab
input supply the zero-base and signed-value observations.

## Acid weapon enchantment

MM8 Acid weapon enchantment 15 deals twelve points. The default-on `gameplay.fix_mm8_acid_enchantment`
uses Body damage, following GrayFace FixOfAcid. Disabling it restores the original Water channel. Venom and
other enchantments keep their independent damage types, amounts and source-activation rules.

## Inherited side-system ledger

The shared engine carries side systems from MM6 and MM7. This ledger lists each one found by reading the title
gates in `src/` and the MM6/MM7 house, NPC and event data, and says whether MM8 data reaches it. Present means MM8
data reaches a native MM8 version. Absent means no MM8 data reaches it, and no MM8 code path or interface shows it.
Partial means MM8 data reaches it but the native behavior is not complete.

Data scanned in place: MM8 `2devents.txt`, `npcdata.txt`, `npctext.txt`, `items.txt`, the text-table list of
`EnglishT.lod`, all 62 event files including `global.evt`, `d09.blv` event faces and the NPC topic dispatch of
`MM8-Rel.exe`. MM7 `2devents.txt`, `npcdata.txt`, `items.txt` and all 77 event files. MM6 `2devents.txt` house
labels and the text-table list. MM6 event scripts were not decoded, so MM6-only rows rest on the MM6 engine modules
and on the MM8 side of the comparison.

Houses and services:

| System | Origin | MM8 data | Status | Engine and controls |
| --- | --- | --- | --- | --- |
| Jail and prison terms | MM7 | No `Jail` house label, no house uses the MM7 jail animation, no script reads prison terms | Absent | The `enterHouse` jail diversion skips MM8. Houses 173, 180 and 182 use MM8's three throne-room movies. `MM8HouseFine.OriginalMovie20HouseKeepsItsNativeDestinationAndRetainedFineWithoutMM7PrisonDiversion`, `MM8Jail.FinedPartyMeetsTheDungeonLordsAndKeepsItsFine` |
| Fines | MM7 | No event variable for fines exists in any title. Peasant kills and theft are the engine producers | Absent | `ApplyFineForKillingPeasant` returns for MM8. The Town Hall shows a fine only when one is nonzero. `MM8ActorAI.KillingAPeasantCostsNoFine` |
| Theft and shop bans | MM6, MM7 | No MM8 character reaches Stealing | Absent | `MM8StolenRecovery.OriginalStealingCeilingsAndNativeVisibleRowsKeepPlayerTheftUnavailableWithoutForgedSkills` |
| Town Hall bounty hunt | MM7 | Topic 579 | Present, native rules | `mm8::bountyRules()`. `MM8Bounties.*`, `MM8NativeHunt.*` |
| Arena | MM7 | Topic 704 on the arena NPC. MM7's arena topic number falls in MM8's teacher range | Present, native rules | `mm8ArenaMainDialogue()`. `MM8Arena.*` |
| Arcomage | MM7 | Tavern venues | Present | [Three Rings](arcomage-three-rings.md). `MM8Arcomage.*` |
| Circus | MM6 | No `Circus` label, no script uses circus prizes | Absent | MM6 house routing only |
| General Store, Thieves Guild, Mercenary Guild, City Council | MM6 | No such labels | Absent | MM6 house routing only. Unknown MM8 labels parse as the generic house |
| Seer | MM6 `The Seer`, MM7 `The Seer`, `Seer Good` and `Seer Evil` | One `Seer` house with one resident. Its topic 705 runs MM8's own lost-item recovery in `MM8-Rel.exe` at `0x4B2AC7` | Present, native rules and an owner extension | `mm8::seerRules()` decodes the topic, both replies and the quest-bit and item table. The Seer also returns six lost side quest items and a lost artifact or relic, see [the Seer](#the-seer). The MM6 seer module is MM6-only. `MM8Seer.*`, `MM8SeerProfile.*` |
| Oracle lost-item recovery | MM7, MM6 has its own `The Oracle` house | The `d09` council door gives a council leader topic 139, the MM7 Oracle's number. The `MM8-Rel.exe` dispatch at `0x4BCDEB` has no case for it and runs global event 139 | Absent | The Oracle branch in `NPCTopics.cpp` is MM7-only. `MM8InheritedAbsence.CouncilTopicNumberedLikeTheMM7OracleShowsItsOwnMessage` |
| Throne room, Lord and Judge, Master Thief, Harmondale castle rooms | MM7 | No such labels. Houses 600 and 601 end the game through MM8's own end screen | Absent | MM8's house script opens `GUIWindow_MM8GameOver` before the shared throne-room path |
| Harmondale repair, banners and golem, Colony Zod and other MM7 map script fixes | MM7 | MM7 content | Absent | The `isOriginal*` repairs in `EvtInterpreter.cpp` are MM7-only and match MM7 event signatures. `MM8Saves.NativeMapRowsDoNotInheritLegacyMapSpecificFixes`, `MM8DungeonTravel.AuthoredD20ExitDoesNotUseMm7HeightWorkaround` |
| Guild membership | MM6, MM7 | MM8 guilds and teachers sell without membership | Absent | `MM8GuildJourney.RemainingNativeProviderGateShelvesPurchasesAndRefillWithoutMembership`, `MM8MagicGuilds.*`, `MM8MasteryTeachers.*` |
| Temple donations | MM6, MM7 | All temples | Present, native rules | Hour of Power on counted weekdays. `MM8BankTemple.DonationsCastHourOfPowerOnTheWeekdaysTurnCountedPerVisit` |
| Training | MM6, MM7 | Training halls | Present, native rules | `MM8NativeClassDomains.TrainingQuotesAndPaymentsUseNativeMerchantReputationAndMinimumFee` |
| Tavern rooms and venue shifts | MM7 | All inns | Present, native room clock | `MM8Taverns.EveryAuthoredInnUsesNativeRoomClockWithoutMM7VenueShifts`, `MM8Taverns.EveryAuthoredInnRefusesARoomOneGoldShortAndRentsItForTheExactQuote` |
| Tavern food | MM6, MM7 | All inns | Present, native quote | `MM8Taverns.FoodRefillAtEveryAuthoredInnUsesNativeGlamourQuoteAndRefusesFullPacksOrInsufficientGold`, `MM8Taverns.FoodBoughtAtATavernPaysForTheNextOutdoorRest`, `MM8Taverns.PacksFilledAtATavernLastFiveRestsAndEmptyPacksRefuseTheSixth` |
| Tavern drinks | MM6 | `global.txt` keeps the drink strings 398 and 565, but `MM8-Rel.exe` reads neither. Its tavern menu at `0x4B919E` lists the room, food, skills and Arcomage only | Absent | The MM6 drink is MM6-only. `MM8Taverns.EveryAuthoredInnRefusesARoomOneGoldShortAndRentsItForTheExactQuote` pins the four options |

NPCs and the party:

| System | Origin | MM8 data | Status | Engine and controls |
| --- | --- | --- | --- | --- |
| Hirelings and NPC professions | MM6, MM7 | No `npcprof.txt`, `npcnames.txt` or `npcdist.txt`. Every `npcdata.txt` row has profession 0 | Absent | `getNPCType()` is quest-only for MM8, `CheckHiredNPCSpeciality()` and `FlatHirelings::Prepare()` return early, the HUD has no hireling panel. `MM8BorderTravel.NativeTimeClampsWithoutMm7HirelingBranches`, `MM8Rest.MM7DragonFollowerFlagCannotIncreaseNativeRestFood`, `MM8Recruitment.DeclinedRegistrationIsNotALegacyFollowerWhenGroundGoldIsPickedUp` |
| Street NPC generation, beg, threaten and bribe | MM6, MM7 | No street NPC tables. MM8 street NPCs are `npcdata.txt` rows | Absent | Street generation refuses MM8. `MM8NpcTopicContext.NativeStreetVisibilityMatchesTheUnscopedNativeControl` |
| Street NPC map news and profession topic of the day | MM6 | No `proftext.txt`. MM8 `npcnews.txt` rows are reached through `npcgroup.txt` | Absent | Group news is present. `MM8OpusGroupNews.*` |
| Password questions | MM6 | No `passwords.txt` | Present, native questions | MM8 questions come from its own event scripts. `MM8Questions.*`, `MM8NativeQuestions.*` |
| Party fame | MM6, MM7 | No event variable reads fame in any title | Present | Quick Reference shows `Party::fame()`. The NPC records' fame column takes no part. Native formula parity is open |
| Reputation | MM6, MM7 | No MM8 script reads or writes location reputation. MM7 scripts write it 53 times | Present, native rules | Quick Reference, merchant prices, training and temple donations read location reputation. MM7 hireling bonuses never apply. `MM8BankTemple.RefusedDonationKeepsPurseReputationBuffAndClock` |
| Light and Dark alignment | MM7 | No MM8 movie is one of the two arbiter movies, the only script producers | Absent | Party alignment stays neutral. `isPartyGood()` and `isPartyEvil()` read MM7 quest bits. MM7 artifact alignment rules sit behind MM8's own equip rules |
| Awards | MM6, MM7 | Native award counters | Present | `MM8CharacterTabs.AwardsUseNativeCountersAndReachTheLastRowThroughTheVisibleScrollTrack` |
| Promotion quests | MM7 | Native promotions | Present, native rules | `MM8NativePromotions.*`, `MM8LichPromotions.*` |

Calendar, world and items:

| System | Origin | MM8 data | Status | Engine and controls |
| --- | --- | --- | --- | --- |
| Shrines of the month, season and day-of-year checks | MM6, MM7 | No MM8 script uses month, day-of-year or season checks. MM7 has 130 season checks. MM8 uses day-of-week 63 times | Absent | |
| Calendar book | MM7 | The calendar key opens the history book | Absent | `MM8Hud.cpp`. `MM8BooksAndNotes.BookKeysAndTheMapButtonOpenTheirBooks` |
| Wells, fountains, pedestals and obelisks | MM6, MM7 | MM8's own scripts | Present | `MM8EnvironmentEvents.*` and the [private BOOK-09 source inventory](../tools/mm8_side_interaction_ledger.py) |
| Emerald Island start | MM7 | MM8 starts in `out01.odm` | Present, native start | `MM8Headless.CreationWalksAndOpensHouse` |
| Wetsuit | MM7 | No MM8 item is a wetsuit | Absent | `WetsuitOn()` returns for MM8 |
| MM7 item use ids, lich jar and horseshoe | MM7 | MM8 item ids | Present, native ids | `MM8ItemUse.MM7UseIdsNoLongerConsumeMM8QuestItems`, `MM8ItemUse.HorseshoeGivesTheClickedMemberTwoSkillPoints`, `MM8LichPromotions.*` |

The BOOK-09 inventory links original script events to faces, decorations and NPC topic slots, including scripted topic assignments.
It writes to the owner-only directory in `ENROTH_MM8_LEDGER_DIR`. Each reachable interaction still needs an input witness.

`gameplay.fix_mm8_scriptless_face_feedback` defaults on. Clicking a reachable face in MM8 with the click flag and a
nonzero event absent from the local event program shows the native status line at `global.txt` ID 521.

Event script surface:

| System | Origin | MM8 data | Status | Engine and controls |
| --- | --- | --- | --- | --- |
| Alert status, bounty count, prison terms, arena wins, NPC-in-party, hired speciality, item equipped, circus prizes | MM7 | No MM8 script uses any of them. MM7 scripts use five | Absent | The decoders stay for MM7 |
| Skill check opcode | MM7 | No MM8 script uses it. MM7 uses it 3 times | Absent | |
| MM6 opcodes and variable dialect | MM6 | MM8 has its own event format | Absent | `src/Engine/MM6` decoders run only for MM6 |
| MM6 and MM7 quest lines | MM6, MM7 | Script content only, no engine code names them | Not an engine system | |

Trace replay is tooling, not a side system.

## Outdoor liquid floor

`gameplay.fix_mm8_outdoor_liquid_floor` defaults on. MM8 party floor queries lower water or burning terrain by
60 units, or raise it by 20 under an occupied member's Levitate. The adjustment applies to flat terrain too and
precedes outdoor model-floor selection. Water Walk suppresses only the frame-start non-burning water adjustment.
Post-move collision probes keep the liquid adjustment. Grounding and the 32-unit step classification use the
frame-start floor. The drowning threshold still uses raw terrain, as the native liquid check requests. Arrival
floor checks use the post-move context. Raw terrain, actors, objects, MM6 and MM7 keep their own floors.
Disabling the option preserves the previous unadjusted port floor.

## MM8 presentation identity

These gameplay fixes default on for MM8. Outdoor terrain still uses the selected native tile bank.

| Option | Effect |
| --- | --- |
| `gameplay.fix_mm8_decoration_season` | Outdoor decorations keep their selected native sprite frames throughout the year. |
| `gameplay.fix_mm8_decoration_lights` | Outdoor decorations use their native sprite frame's glow radius. |
| `gameplay.fix_mm8_bow_projectile` | Equipping the native artifact mace alongside a bow keeps the bow's arrow art. |
| `gameplay.fix_mm8_monster_portrait_offset` | The inspection popup uses the signed per-family offsets at MM8-Rel.exe `0x4f5a70`, selected by the draw routine at `0x41e113`. |

## Native exploration lighting

MM8's indoor party light uses a baseline of 800 units, multiplied by Torch Light power (MM8-Rel.exe at `0x43D0D5`).
The port's `graphics.torchlight_distance` defaults to 800 and sets the baseline before multiplication.
Daylight outdoors suppresses the party light. Scripted indoor light switches operate on
all lights in the selected group, using the native 20-byte light record's group and disabled bit.
Returning to the Abandoned Temple restores the room's base lights. Its arrival script also resets the counters
for an unfinished brazier puzzle and keeps the completed puzzle's doors open.

The outdoor map uncovers the seven-cell disc and glimpses the ten-cell disc through a half-open coordinate sweep.
The extreme west and north cells at distance ten are glimpsed. The corresponding east and south cells are not.
The normal map updates and a focused edge regression preserve this native asymmetry.

## Native spellbook status line

Entering a spell in the MM8 spellbook names it on the status line (MM8-Rel.exe `0x4D3229`). Each right press replaces
the name with "Select", or "Cast" for the selected spell (`0x432747`). The line stays until the mouse leaves the spell
(`0x4D330D`), and a left click that selects the spell leaves it as it was.

## Native outdoor sky

MM8-Rel.exe picks an outdoor map's sky on every load (`0x47FD2E`). Dagger Wound Island shows sunsetclouds until quest
bit 228 records the endgame movie, then plansky3. Shadowspire shows stormclds, the Plane of Fire sunsetclouds and
Ironsand Desert plansky3. The other outdoor maps from Ravenshore to the Tutorial start with plansky3. On a later day they
reroll, one draw in five from eight cloudy skies and otherwise plansky3 or plansky1. A return on the same day keeps
the stored sky, as GrayFace's E18 fix does.

## Native dawn for the roster

Every dawn heals each roster character outside the party who isn't dead, stoned or eradicated (MM8-Rel.exe
`0x4942AB`). The buffs a rest ends and temporary bonuses clear, recovery ends, and the unconscious, drunk, asleep, afraid and weak
conditions lift. Health and spell points refill, then divide by 4, 3 or 2 under severe, medium or weak poison or
disease. Insanity leaves no spell points. More than three days without rest rolls death at 5 percent a day for each
party member. Only a member who survives that roll rolls madness at 10 percent a day (`0x4941C1`).

## Native terrain footsteps

Outdoor footsteps follow the terrain tile under the party (MM8-Rel.exe `0x48001D`). Local tiles below 90 play dirt.
Tilesets 0 and 8 play grass, 1 and 6 badlands, 2 desert, 3 cooled lava, 5 water, 7 swamp, 10 to 17 and 22 to 27
road, and the rest ground. Shadowspire and the Plane of Fire select a tile table that plays water on tilesets 2 and 3.
Ironsand Desert and the Plane of Water select one that plays water on tileset 3. Running plays the matching run
sound. MM8-Rel.exe samples shore tile pixels for water or swamp only when it renders in software, and the port
renders like its hardware path.

## Source

- [Outdoor decoration rendering and monster portrait placement](../test/Bin/GameTest/GameTests_MM8Data12.cpp)
- [Native exploration edge and lighting capture](../test/Bin/GameTest/GameTests_MM8CodexFloor.cpp)
- [Party light radius and brazier switches](../test/Bin/GameTest/GameTests_MM8Exploration.cpp)
- [Inherited side-system absence](../test/Bin/GameTest/GameTests_MM8InheritedAbsence.cpp)
- [Skill, actor cadence and retained projectile owners](../test/Bin/GameTest/GameTests_MM8SkillCorpseOwner.cpp),
  [incoming monster impacts](../test/Bin/GameTest/GameTests_MM8MonsterImpacts.cpp)
- [Travel source and cancellation controls](../test/Bin/GameTest/GameTests_MM8TravelSpells.cpp),
  [portal snapshots](../test/Bin/GameTest/GameTests_MM8PortalSnapshot.cpp)
- [Stolen-item input](../test/Bin/GameTest/GameTests_MM8StolenRecovery.cpp),
  [fresh-file continuation](../test/Bin/GameTest/GameTests_MM8StolenRecoveryProfile.cpp)
- [Retained item-info owners](../test/Bin/GameTest/GameTests_MM8GrayFaceOwners.cpp),
  [turn movement continuation](../test/Bin/GameTest/GameTests_MM8TurnMovementProfile.cpp)
- [Native Cauri and Dyson input](../test/Bin/GameTest/GameTests_MM8FinalQuests.cpp),
  [quest file continuation](../test/Bin/GameTest/GameTests_MM8FinalQuestProfile.cpp)

- [Shop acceptance and feedback](../src/Engine/MM8/MM8ShopRules.h),
  [shop input and ordinary-file continuation](../test/Bin/GameTest/GameTests_MM8Shops.cpp),
  [service rule controls](../src/Engine/MM8/Tests/MM8ServiceRules_ut.cpp)

- [Merchant pricing](../src/Engine/PriceCalculator.cpp), [tavern input and native probes](../test/Bin/GameTest/GameTests_MM8Taverns.cpp)
- [LodSnapshots.h](../src/Library/Lod/LodSnapshots.h), [LodFormats.cpp](../src/Library/LodFormats/LodFormats.cpp)
- [ResourceManager.cpp](../src/Engine/Resources/ResourceManager.cpp), [AudioPlayer.cpp](../src/Media/Audio/AudioPlayer.cpp)
- [TableSerialization.cpp](../src/Engine/Snapshots/TableSerialization.cpp), [Engine.cpp](../src/Engine/Engine.cpp)
- [EntitySnapshots.h](../src/Engine/Snapshots/EntitySnapshots.h), [CompositeSnapshots.h](../src/Engine/Snapshots/CompositeSnapshots.h)
- [EvtInstruction.cpp](../src/Engine/Evt/EvtInstruction.cpp), [EvtInterpreter.cpp](../src/Engine/Evt/EvtInterpreter.cpp)
- [Cannon rules](../src/Engine/MM8/MM8CannonRules.h), [Cannon runtime](../src/Engine/Spells/MM8Cannon.cpp),
  [Cannon unit source](../src/Engine/MM8/Tests/MM8CannonRules_ut.cpp)
- [Native cannon input and damage controls](../test/Bin/GameTest/GameTests_MM8Cannons.cpp),
  [Fresh-process cannon profile controls](../test/Bin/GameTest/GameTests_MM8CannonProfile.cpp)
- [CharacterEnums.h](../src/Engine/Objects/CharacterEnums.h), [mm7_data.cpp](../src/Engine/mm7_data.cpp), [Party.h](../src/Engine/Party.h)
- [PeImage.h](../src/Library/Pe/PeImage.h), [MM8Executable.h](../src/Engine/MM8/MM8Executable.h), [MM8ClassRules.h](../src/Engine/MM8/MM8ClassRules.h)
- [MM8ChestRules.cpp](../src/Engine/MM8/MM8ChestRules.cpp), [MM8CreationItems.cpp](../src/Engine/MM8/MM8CreationItems.cpp)
- [MM8Portraits.cpp](../src/Engine/MM8/MM8Portraits.cpp), [MM8HouseMovies.cpp](../src/Engine/MM8/MM8HouseMovies.cpp)
- [MM6Executable.h](../src/Engine/MM6/MM6Executable.h), [Chest.cpp](../src/Engine/Objects/Chest.cpp)
- [GameTitle.h](../src/Engine/GameTitle.h), [HudFrameResources.h](../src/GUI/HudFrameResources.h)
- [MMExtension structures](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Scripts/Structs/00%20structs.lua),
  [MMExtension constants](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Scripts/Core/ConstAndBits.lua)
- [GrayFace MM8 Patch 2.5.7](https://github.com/GrayFace/Misc/releases/tag/MM8Patch-2.5.7)

See also: [Architecture](mm8-architecture.md), [Implementation plan](mm8-implementation-plan.md), [MM8 assets](mm8-assets.md), [MM6 port](mm6-port-architecture.md)
