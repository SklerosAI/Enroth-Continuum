# MM8 GrayFace patch reference

The GrayFace MM8 Patch 2.5.7 as a catalog for the MM8 port: every bug fix its readme lists for MM8, what kind of fix
it is, whether our engine already has it, and what the patched data changes against the GOG originals. The MM6 page,
[MM6 GrayFace patch reference](mm6-grayface-patch-reference.md), is the model and holds the shared history.

## Pinned copies

Nothing from the patch is redistributed through this repository. The copies live under the git-ignored
`local-game-data/public-references/`, each with a `PROVENANCE.txt`.

- **Release.** `GrayFace-MM8Patch-2.5.7-official/`, the official installer of GitHub release `MM8Patch-2.5.7`,
  2022-03-04, unpacked with innoextract without running it. `extracted/app/` holds the readme, `MM8patch.dll`, the
  1.1 `mm8.exe` and the data archives. The installer script maps them to tasks: `Data/` is the "LOD archives with
  fixes" task, `01 mon pal.bitmaps.lod` and `01 roc.sprites.lod` are the optional "Improved Monsters" task,
  `00 patch.icons.lod` is the optional "one interface fix" task and `01 water.bitmaps.lwd` is better water.
- **Source.** `GrayFace-Misc-MM8Patch-2.5.7/`, tag `MM8Patch-2.5.7` of [GrayFace/Misc](https://github.com/GrayFace/Misc),
  commit `c790a96329b2fd06e369641d76405ef0821b5219`. The hook tables are `MMPatches/MM8Patch/Hooks.pas` `HooksList`
  (line 3106), `MMPatches/MMCommon/MMHooks.pas` `HooksCommon` (line 4018, the `m8*` term) and its MM8 `Hooks` array
  (line 4420). Option defaults are in `MMPatches/MMCommon/MMCommon.pas` from line 971. Each hook row is a 1.1 address
  and a one-line comment naming the fix.
- **Readme.** `extracted/app/MM8Patch ReadMe.TXT`, identical to the copy in the source tag. Its sections are
  "MM6 - MM8", "MM7, MM8", "MM8", "Fixes in maps", an older MM8 list ("Other Changes") and Mok's patch.

The owner's GOG install is unpatched. It runs `MM8-Rel.exe` 1.0 and the official data.

## Decision and porting convention

The owner decided on 2026-11-27 that GrayFace fixes default on for MM8, as they do for MM6. A fix is ported as
behavior, never by patching the executable:

- A fix that changes game logic is a `gameplay.fix_*` entry in [GameConfig.h](../src/Application/GameConfig.h) that
  defaults to `true`, following the rules in [MM6 port architecture](mm6-port-architecture.md#grayface-fix-flags). A
  flag read only for MM8 says "MM8 only" in its description. A flag that today says "MM6 only" and is widened to MM8
  names both titles.
- A shared-code fix that would change MM7 is gated to the titles that want it. MM7 behavior changes only by its own
  decision.
- A port bug, where MM8-Rel.exe already behaves correctly, gets no flag.
- A data or script fix follows MM6's `mm6::patchedDataFile` pattern in
  [MM6DataFixes.h](../src/Engine/MM6/MM6DataFixes.h): the correction applies only to the exact recognized GOG file and
  leaves patched or modded files alone, behind a flag like `fix_data_files`.
- Every fix lands with a test that reproduces the player-visible symptom.

Run [the policy audit](../tools/mm8_gf_flag_audit.py) with `python3 tools/mm8_gf_flag_audit.py` from the checkout.
It checks declared defaults, config keys, title gates, native-off test references and patch-feature dependencies.
The [decision file](../tools/mm8_gf_flag_allowlist.json) records owner exceptions, reviewed indirect gates and shared
MM7 changes that require source review. A static test reference still needs a passing runtime result.

M17 uses the patch's `WaterWalkDamage` default2, the Water damage type. The native drowning path instead uses
Fire. MM8's default-on `gameplay.fix_mm8_water_damage` selects Water resistance for each occupied character.
Its off mode retains native Fire resistance. Existing protection, damage quantity and water/lava deadlines keep
their separate contracts. The hook and default are pinned in `MMHooks.pas:3600` and `MMCommon.pas:217`.

S17's common hook increments the typed-choice remainder only after a positive-total draw. MM8 uses the existing
default-on `gameplay.fix_item_generation` control and exposes an explicit off-mode comparison. Zero-total pools
bypass that hook. ANY-item and standard-enchantment choices remain raw in both settings, while special choice
remains one-based. The original generation limit excludes the last loaded special definition under both settings.
The hook does not change that limit. These contracts are separate from full item-generation acceptance.

O30 follows the GrayFace order by owner decision. With default-on `gameplay.fix_travel_autosave`,
[Transport.cpp](../src/GUI/UI/Houses/Transport.cpp) holds a cross-map MM8 fare until the departure autosave is
written, then takes it with the trip's days. Disabled, the fare leaves at the click as in vanilla, so the autosave
holds the paid party. Same-map trips write no autosave and pay at the click.

## Executable addresses

The patch hooks the 1.1 `mm8.exe` it installs. The GOG image is `MM8-Rel.exe` 1.0, a different link with no constant
offset, see [MM8 data and rules](mm8-data-and-rules.md#the-executable). Some functions were also compiled
differently: around the New Day compare 1.1 addresses the stack through `esp` where 1.0 uses an `ebp` frame.

A 1.0 address was located by taking the 1.1 bytes around the hook, masking `call`, `jmp` and `jcc` displacements and
any dword that looks like an image address, and searching 1.0's `.text` for a single match. 320 of the 518 distinct
hook addresses in the three tables match uniquely. Five of those break the smooth drift between the builds and are
treated as wrong. The rest fail, some because the compiled code differs. Hook sites the port needs, with their match:

| Item | Hook | 1.1 | 1.0 |
| --- | --- | --- | --- |
| E1 | clubs generated as sword 0 | `0x454F51` | `0x456380` |
| E3 | Lloyd's Beacon image names | `0x45D46E`, `0x45D439`, `0x45C93A` | `0x45E919`, `0x45E8E4`, `0x45DDE4` |
| E4 | vampire Mind immunity, 10 bytes removed | `0x48CDF6` | `0x48E9B7` |
| E7 | hiring in turn-based mode | `0x48C0A4` | `0x48DC4D` |
| E14, E21 | monster spells that waste the turn | `0x4254BA` | `0x425DB4` |
| E18 | sky bitmap reset on load | `0x47E27A` | `0x47FD74` |
| E19 | Flute sound | `0x466990` | `0x467EDC` |
| E20 | quick spell set to -1 | `0x431F0E`, `0x43217D` | `0x432972`, `0x432BD8` |
| E22 | Unicorn King and the obelisks | `0x479B04`, `0x424E55` | `0x47B5D5`, `0x4256CE` |
| H2 | `CheckItemsCount` compare | `0x44985F` | `0x44A9E1` |
| O9 | post-collision Feather Fall check | `0x473F27` | `0x475CCB`, matched by the original landing calculation |
| O17 | artifact roll bounds | `0x437932`, `0x43794E`, `0x437AF8` | `0x438473`, `0x43843B`, `0x43848D`, checked by dispatch and divisors |
| O18 | Elderaxe school before its roll | `0x437948` | `0x438434`, checked through the native504 dispatch branch |
| O19 | Herald's Boots swiftness | `0x48D992` | `0x48F597` |
| M14 | Acid Burst damage kind | `0x45119B` | `0x45252B` |
| M23 | Armageddon damage kind | `0x401B9B` | `0x401BC2` |
| H6 | club swing sound | `0x42DB91` | `0x42E626` |
| H10 | `FireAr` and `Rock` missiles | `0x452670` | `0x453A03` |
| S5 | area damage on paralyzed monsters | `0x436CB3` | `0x437779` |
| S15 | New Day at month start, the `jbe` | `0x49236F` | `0x49410F`, found by hand |
| S17 | typed random item roll | `0x4540CF` | `0x4554CD` |

E5 was subsequently located by control flow at GOG `0x405EE0`: the native area loop pushes its retained ID, where
the MM8 1.1 patch at `0x40546F` passes the loop slot.

Not located: H1 (`0x446BBA`), M17 (`0x49270A`), M24 (`0x430BC3`), H5 (`0x437150`).

## How to read the tables

Class says what kind of fix it is:

- **engine**: game logic, combat, spells, AI, timers, items.
- **interface**: what the player sees or clicks, rendering included.
- **data**: a table or text parse, or a patched data file.
- **script**: an event script, or how the engine runs one.
- **crash**: a crash, hang or out-of-bounds read.
- **feature**: not a vanilla bug. A new option or behavior the patch adds.

Ours says where our engine stands today and what MM8 needs:

- **shared**: shared code already behaves as the fix. MM8 inherits it when it runs.
- **gated**: the fix exists behind a title check for MM6 or MM7. MM8 needs the check widened.
- **open**: shared code keeps the vanilla behavior. The fix goes into shared code, gated to MM8 unless MM7 decides too.
- **mm8**: MM8-only content or code that doesn't exist yet. The fix lands with it.
- **differs**: our engine does something that is neither vanilla nor the patch.
- **port**: a data or script fix to carry over.
- **n/a**: the original's renderers and platform layer, DirectDraw, Direct3D 7, software rendering, Smack, MSS, the
  registry, its error log or its own file loaders, which our engine replaces.
- **unchecked**: no accepted MM8 disposition is recorded. A source read alone is not executed behavioral evidence.
- **bounded accepted**: the named MM8 source contract passes its affected controls. This does not certify the full
  native catalogue, natural acquisition, campaign or installed delivery.

## Shared by MM6 to MM8

| Id | Bug | Class | Ours | Evidence |
| --- | --- | --- | --- | --- |
| S1 | Ground items of one map appeared on another after walking across (`FixItemDuplicates`) | engine | bounded accepted | A dagger dropped on out02 stays there across the east border and back, never on the neighbour map |
| S2 | Artifacts rolled in never-opened chests stayed on the found list after a respawn | engine | mm8 | `fix_unopened_chest_artifacts` now covers MM8. A chest marks the artifacts it rolls, opening it clears the mark, and a refill takes the marked ones off the found list |
| S3 | Changing an item's picture corrupted the inventory | engine | fixed | Inventory::take clears the cells saved in the item's record at placement, not its current picture's size, for characters and chests |
| S4 | Monster Poison Spray, Shrapmetal and second spell did wrong damage, Shrapmetal flew straight | engine | bounded accepted | See R9 acceptance note below. |
| S5 | Area damage skipped paralyzed monsters | engine | replacement | actual Fireball/Inferno contacts on paralyzed targets, with immune/outside controls |
| S6 | Element hints stayed up after the mouse left (`HintStayTime`) | interface | bounded accepted | A chest item name leaves the status bar on the first frame the mouse moves off |
| S7 | A stronger but shorter buff was refused while a weaker longer one ran | engine | bounded accepted | MM6/MM8 personal and party stronger-shorter controls pass. |
| S8 | Item spells misbehaved on the first inventory item | engine | replacement | first physical record, all four item spells through actual book/scroll pixel targeting |
| S9 | Recovering a stolen item from a thief's corpse wasn't reported | interface | bounded accepted | [Evidence](mm8-checklist-evidence.md#gf-s9) |
| S10 | A monster hit switched the active character although Endurance removed the hit recovery | engine | bounded accepted | Actual non-front MM8 melee/arrow zero-recovery selection passes. |
| S11 | Quick Spell checked spell points with another school's mastery | engine | verified | Own-school mapping; native-eleven configured-key endpoints and finite regular-spell boundary review. |
| S12 | The game failed when started from another folder | crash | n/a | No patch needed. Every file goes through the data path picked at startup, see [PathResolver.cpp](../src/Application/Startup/PathResolver.cpp). `MM8Options.*` parse from an empty unrelated current folder |
| S13 | Unconscious characters identified and repaired items in shops (`FixDeadPlayerIdentifyItem`) | engine | bounded accepted | MM6/MM8 shop guard. Native inventory refusal remains independent. |
| S14 | Crash on a facet without vertices | crash | shared | The 1.1 hook at `0x421F9C` makes the face routine the indoor renderer calls return zero for an empty face. `BspRenderer::AddFace` skips a face under three vertices. `MM8CodexGeometry.TurnAndLookPastShippedVertexlessFacets` turns past d19's empty faces |
| S15 | Month-start New Day effects after dawn wait and Escape | engine | bounded accepted | Existing absolute3AM day transaction passes input and fresh continuation. |
| S16 | Full outdoor brightness for a minute at 5:00 AM | interface | bounded accepted | MM8 fixed 5:00 versus native 5:01 after actual waiting passes. |
| S17 | Random item generation favored the first candidate | engine | shared | `fix_item_generation`, MM6/MM8 default on. Typed positive-total choice only for MM8. |
| S18 | Buff duration shown as "1 day" when a day and minutes were left | interface | bounded accepted | Actual MM8 duration popup pairs pass with native-off comparisons. |
| S19 | Item spell duration and ranged "N/A" strings weren't localizable | interface | n/a | The item duration and ranged "N/A" strings are English literals in our item popup and ranged damage text, equal to the patch's English defaults |
| S20 | Water Walk drained mana every 5 minutes instead of 20 | engine | shared | `fix_water_walk_mana_drain`, actual book/water six-clock-journey controls |
| S21 | Sprite animation first frame too long, last too short (`FixSFT`) | interface | bounded accepted | An out01 animated decoration shows each frame for its whole half-open window, `Sprites.cpp` |
| S22 | Inactive characters couldn't use chests | engine | corrected | Chest portrait recovery refusal removed under default-on port option; frozen actual selection and ownership checks. |
| S23 | TFT texture animation first frame too long, last too short | interface | fixed | TextureFrameTable::animationFrame moves on once the elapsed time reaches the frame length, the patch's boundary, and animated faces draw through it |
| S24 | Revisits reset refill timers and MM8 calendars differed (`FixTimers`) | engine | mm8 | Whole-second calendar first alarms and converted rearm, exact unit vectors and one ordinary game loop |
| S25 | Monsters jumped off bridges into lava (`MonsterJumpDownLimit`) | engine | mm8 | `fix_mm8_monster_jump_down`. Indoors a monster that doesn't fly never moves onto a floor more than 500 below its own. Vanilla stopped only walking monsters at a ledge, so a knocked-back one fell |
| S26 | Movement rounding, jump height (`FixMovement`) | engine | n/a | Party, actor and sprite object movement integrates in floats with no fixed-point truncation, and the jump impulse is jump strength times 96 |
| S27 | Dragons and some spells couldn't target rats | engine | bounded accepted | See R9 acceptance note below. |
| S28 | Crash on sprites with a tiny scale | crash | replacement | The 1.1 hook at `0x4AB02A` guards the fixed-point sprite rasterizer, which our float billboards replace. Picking skips the per-pixel test under 5 pixels. `MM8CodexGeometry.TinyActorBillboardSurvivesHoverAndWalking` |
| S29 | Town Portal cost a turn when its dialog was cancelled | engine | bounded accepted | Real-time/settled-turn cancel, commit and fresh files pass. |
| S30 | Event commands couldn't operate on some skills | script | gated | `fix_mm8_event_skills` routes selectors 0x61 to 0x66 to the stored skills. Shipped scripts only compare Perception, and an out01 stash yields to it |
| S31 | Crash on exit | crash | n/a | No patch needed. The 1.1 hook at `0x4AA19B` skips a second `CloseHandle` when both of the original's handles were the same one. Our source closes no Win32 handles, SDL owns the window |

## Shared by MM7 and MM8

| Id | Bug | Class | Ours | Evidence |
| --- | --- | --- | --- | --- |
| M1 | "Nothing here" shown after a simple message dialog such as a guard's | interface | bounded accepted | Closing a street actor's group news never shows "Nothing here" |
| M2 | Indoors, enemy monsters' bodies stopped each other's shots (`FixMonstersBlockingShots`, patch default off) | engine | mm8 | `fix_mm8_monsters_blocking_shots`, off by default and switched on the Atlas mods page, lets a monster's indoor shot pass its allies |
| M3 | Direct3D 7 couldn't run big resolutions | crash | n/a | The [renderer factory](../src/Engine/Graphics/Renderer/RendererFactory.cpp) supplies OpenGL, OpenGL ES and the headless Null renderer. |
| M4 | Windows 10 compatibility | crash | n/a | The port uses [SDL windows and contexts](../src/Library/Platform/Sdl/SdlWindow.cpp). GrayFace removes two bytes in the original MM8 1.1 executable at `0x49AFCD`. |
| M5 | A script switching a static texture to an animated one crashed the next load | crash | shared | [Map deltas](../src/Engine/Snapshots/CompositeSnapshots.cpp) preserve the base map's animation kind. A [temple round trip](../test/Bin/GameTest/GameTests_MM8CodexTextureReload.cpp) exercises a mod script with native textures. |
| M6 | Monsters shot from beyond the active radius showed as green minimap dots | interface | mm8 | `fix_mm8_far_monsters_appear_green`, an out04 troll shot from 7168 away turns hostile, native-off control |
| M7 | The Display Inventory screen did nothing with unconscious characters | interface | mm8 | `fix_mm8_dead_display_inventory`, an unconscious member's dagger picks up in a shop, error sound when off |
| M8 | Assassins' and Barbarians' enchantments added no damage | engine | bounded accepted | Actual MM8 hits, independent Disarm/AC and native-off controls pass. |
| M9 | Grand mastery written "GM" in `monsters.txt` wasn't read | data | replacement | paired-column G/GM parser and actual Haste tier/rank controls |
| M10 | `monsters.txt` Ice Bolt read as Ice Blast | data | replacement | exact paired names and actual source-slot flight/impact controls |
| M11 | `monsters.txt` Energy damage read as Earth | data | replacement | paired-column parser and actual Energy/Earth resistance contacts |
| M12 | `gamma.pcx` written whenever the menu opened | interface | n/a | No patch needed. Nothing writes `gamma.pcx`, the gamma preview stays in memory |
| M13 | Souldrinker hit monsters beyond the party's range | engine | mm8 | `fix_mm8_souldrinker_range`, ranged attack depth as GrayFace's 5120, actual book casts, native-off control |
| M14 | Acid Burst did Physical damage | engine | bounded accepted | Default-on MM8 literal `none` uses Water, native-off uses Physical. Actual book impact and parser controls pass. |
| M15 | A sword or dagger couldn't be equipped beside a spear below Master | engine | bounded accepted | Actual MM8 replacement, offhand and native-off controls pass. |
| M16 | Arcomage hung or crashed | crash | replacement | [Arcomage](../src/Arcomage/Arcomage.cpp) renders quads and manages turns in C++. [Match controls](../test/Bin/GameTest/GameTests_MM8Arcomage.cpp) cover played wins and losses, resignation during animation and reopening. |
| M17 | Walking on water dealt Fire damage | engine | verified | MM8 default Water versus native Fire. Five-slot and Levitate controls pass. |
| M18 | Bow skill bonus from items was dropped from damage at Grandmaster | engine | bounded accepted | Native MM8 Bow IDs, GM stats and actual arrow impact pass. |
| M19 | A monster's spell at another monster used the wrong spell for damage | engine | bounded accepted | Both actual MM8 monster spell slots use their own damage school against another monster. |
| M20 | Berserk melee monsters hit the party from afar after their target died | engine | bounded accepted | Actual dead-target fallback refuses remote hits. Close control passes. |
| M21 | Failed alchemy broke Hardened items | engine | bounded accepted | [Evidence](mm8-checklist-evidence.md#gf-m21) |
| M22 | "of Acid" did Water damage instead of Body | engine | shared | `fix_mm8_acid_enchantment`, actual 48-contact Body/Water and inactive-source controls |
| M23 | Armageddon was unresistable, the patch makes it Dark | engine | bounded accepted | MM8 default Dark versus native Magic, occupied party and actor controls pass. |
| M24 | `OnMapLeave` didn't run for stable and boat trips | script | bounded accepted | Actual boat/stable callback order, ownership and fresh files pass. |
| M25 | Summoning crashed at the monster limit | crash | shared | `AllocateActor` refuses past `max_actors` unless a removed slot is free, and the summon then makes nothing and keeps its quota. `MM8GrayFaceCombat.MonsterSummoningOnAFullMapSummonsNothing`, and `MM7ActorAudit.NecromancerOnAFullMapSummonsNothing` with a shipped MM7 summoner |
| M26 | `monsters.txt` Body attack type read as Physical | data | replacement | paired-column parser and actual Body/Physical resistance contacts |
| M27 | Decorations with an ID counted as interactive | interface | bounded accepted | Actual MM8 keyboard targeting retains wells and barrels, skips ID-only fixtures. |
| M28 | Grandmaster Axe didn't halve armor class | engine | bounded accepted | One-game actual Axe proc, next-hit armor class and natural expiry matrix passes. |
| M29 | Monster Disease 2 and 3 did nothing, Disease 1 worked as 3, Poison 2 and 3 swapped | engine | bounded accepted | Actual severity contacts pass; current source matches retained proof. |
| M30 | Hardware 3D sprite bottoms didn't take clicks off center | interface | mm8 | `fix_mm8_pick_ray` casts the mouse ray through the exact pixel. A d07 barrel's bottom off the view's center now takes the hover and the click |
| M31 | Cosmetic icon fixes | data | mm8 | `fix_mm8_score_background` makes 15 pale `scoreBG` pixels transparent in the recognized original icon. The `topbar` shadow needs no change in our HUD |
| M32 | `IsWater` with `AnimateTFT` changed the texture in Direct3D | interface | n/a | No patch needed. There is no Direct3D, animated fluid faces use the frame table like any face |
| M33 | Rare crash on a facet without a vertex | crash | shared | The 1.1 hook at `0x421FA9` sits in the same face routine as S14's, a few instructions later. Same guard and test as S14 |
| M34 | Dark contour around sprites and shores in Direct3D | interface | n/a | No patch needed. There is no Direct3D renderer, only OpenGL and the test null renderer |
| M35 | Broken unidentified items used the wrong repair-shop tint | interface | bounded accepted | Actual repair UI distinguishes corrected red from native green without item mutation. |
| M36 | Telepathy or a theft left a corpse without its random items | engine | bounded accepted | Actual Telepathy, earned corpse loot and late artifact conservation pass. |
| M37 | Light gray blinking in full screen | interface | n/a | No patch needed. The 1.1 hook at `0x461953` keeps the native window procedure from erasing the background in full screen. SDL owns the window and OpenGL clears each frame to black |
| M38 | Loading a save in the turn-based movement phase blocked spells | engine | bounded accepted | See R9 acceptance note below. |
| M39 | Monsters summoned by monsters got the wrong ally | engine | bounded accepted | A summoned minion takes its hostile or party-side summoner's ally and strikes its foe, never the summoner |
| M40 | Asynchronous mouse broke mouse look | interface | n/a | No patch needed. Mouse input comes through SDL, there is no asynchronous DirectInput mouse |
| M41 | `items.txt` special items ignored standard English "of ..." names in localized data | data | bounded accepted | English `items.txt` names its five special items as `spcitems.txt` does, and a Pirate Keep chest's Mace of the Sun shows Elemental Slaying in its popup. Localized tables still match only each other, as vanilla did |
| M42 | Shops couldn't repair or sell some artifacts | engine | shared | MM8-only `fix_mm8_artifact_shop_services`, default on. `MM8ShopRules.h`, native/corrected input controls |
| M43 | Lava hurt a party in the air | engine | bounded accepted | Authored d38 lava burns a standing party, a jump defers the burn to touchdown |
| M44 | Memory leak in mipmap generation | crash | n/a | No patch needed. The 1.1 hook at `0x4A2D8A` releases a DirectDraw surface. OpenGL builds mipmaps in place with `glGenerateMipmap`, and leaving a map deletes its texture arrays |

## MM8 only

| Id | Bug | Class | Ours | Evidence |
| --- | --- | --- | --- | --- |
| E1 | Ogre corpses held a basic sword instead of a club (`FixClubsGeneration`) | engine | mm8 | `fix_mm8_clubs_generation`, actual Ogre corpse clicks at every tier, native-off controls |
| E2 | The intro couldn't be skipped on the first launch | interface | n/a | No patch needed. Any click or key skips a video in `VideoState.cpp`, with no first-launch state |
| E3 | Lloyd's Beacon images weren't saved for roster indexes above 10 | engine | bounded accepted | Three-process beacon image, save, rehire, recall and reload journey passes |
| E4 | Vampires weren't immune to Mind | engine | mm8 | `fix_mm8_vampire_mind_immunity`, native-family 48-row input controls |
| E5 | Monster Spirit Lash, Inferno and Prismatic Light hit the first member repeatedly and members outside the party | engine | bounded accepted | See R9 acceptance note below. |
| E6 | `voltylX` bitmap had a black border | data | mm8 | `fix_mm8_voltyl_border` gives each black edge pixel of the recognized original bitmap the colour one step inward, so it tiles without seams |
| E7 | A character hired in turn-based mode went to the Adventurers' Inn | engine | mm8 | `fix_mm8_turn_based_hiring`, actual turn-mode Inn, event and street hires, native-off controls |
| E8 | Buildings weren't drawn at the sides of the view | interface | n/a | No patch needed. Culling planes come from the same field of view and viewport as the projection |
| E9 | Indoor field of view wasn't widened with the wider view | interface | mm8 | `fix_mm8_indoor_fov` sets the indoor focal length from the 3D view's shape with GrayFace's formula, 76.2 degrees across the classic view |
| E10 | R, R, Esc to rest glitched when monsters attacked in sleep | engine | bounded accepted | See R9 acceptance note below. |
| E11 | Enter pressed in the main menu reached the new game | interface | bounded accepted | Actual main-menu Return stays in the menu and the new game starts outside turn-based mode |
| E12 | Save screenshots shrunk horizontally | interface | mm8 | `fix_mm8_save_screenshots` center-crops the view to the 260x160 preview's proportions. Unit pixels verify it, a rendered world needs hidden GL |
| E13 | Bumpy water shore in software rendering | interface | n/a | No patch needed. There is no software renderer, only OpenGL and the test null renderer |
| E14 | Monster Mass Distortion and Implosion wasted the turn | engine | bounded accepted | Existing substitution passes. Native-off completes its lost turn. No new spell implementation. |
| E15 | Leftmost 8 pixels of the paper doll ignored clicks | interface | mm8 | A ring dropped on the doll's leftmost pixels is worn, a click left of the doll keeps it |
| E16 | Monsters, items and effects outdoors weren't visible at the sides of the view | interface | unchecked | The outdoor camera and billboard renderer use the same projection. The three-family wide-view test exercises both sides. |
| E17 | Party not centered on the minimap | interface | unchecked | Default-on `fix_mm8_minimap_centering` applies the six-pixel draw correction and aligns the fixed hint origin. |
| E18 | Sky bitmap reset on every load, sky names limited to 12 bytes (`FixSkyBitmap`) | engine | mm8 | A restored outdoor session keeps its saved sky02 over the plansky3 a fresh visit picks. The save keeps the native 12-byte sky name |
| E19 | The Flute made the Heal sound | interface | mm8 | `fix_mm8_flute_sound` default-on. Unit and actual item-use input verify both settings at `1eaa3229b` |
| E20 | Quick Spell set to -1 from the spellbook crashed the character screen (`FixQuickSpell`) | crash | bounded accepted | The quick spell key in the open book keeps the quick spell |
| E21 | Monster Paralyze did nothing and wasted the turn | engine | shared | `fix_unimplemented_monster_spells`, off loses the turn without Dispel. `Actor.cpp:275`, `MM8MonsterSpells` |
| E22 | Unicorn King appeared before all obelisks were visited, and respawned (`FixObelisks`) | engine | mm8 | Murmurwoods marks its Unicorn King and shows him only at midsummer. `fix_mm8_obelisks` also waits for every obelisk and keeps him gone once his corpse was looted, `MM8UnicornKing.cpp` |

## Older MM8 list and Mok's patch

| Id | Bug | Class | Ours | Evidence |
| --- | --- | --- | --- | --- |
| O1 | Smacker animation glitches and crashes in houses | crash | n/a | FFmpeg decodes the original Smacker movie. The renderer draws its RGBA frames through the shared house-movie path. |
| O2 | Events ran incorrectly with every member inactive | engine | bounded accepted | MM8 entry picks one implicit recipient. Native-off redraws per command. |
| O3 | Inactive members could attack (`FixInactivePlayersActing`) | engine | bounded accepted | Recovering portrait inspection and ready-owner attack dispatch pass. |
| O4 | Save and load slot not preserved | interface | unchecked | Default-on `fix_mm8_remember_save_slots` restores each menu's selected file to a visible row. |
| O5 | Windows XP needed a compatibility mode | crash | n/a | The fork starts its own native helper and reads MM8 assets through `PathResolver`. `MM8Headless.CreationWalksAndOpensHouse` covers the replacement startup. |
| O6 | Inactive members could read scrolls (`FixInfiniteScrolls`) | engine | mm8 | `fix_mm8_inactive_scroll_readers`, recovering and non-turn readers refused, native-off control |
| O7 | Item bonuses to weapon skills were ignored in recovery time | engine | bounded accepted | See R9 acceptance note below. |
| O8 | Protection from Magic didn't stop Poison | engine | bounded accepted | Paid charges, original poison attacks and native-off equipment order pass. |
| O9 | "of Feather Falling" and the Archangel Wings didn't work | engine | bounded accepted | Native landing/speech and corrected outdoor collision controls pass. |
| O10 | An off-hand dagger tripled damage at Expert | engine | shared | Master gate; actual offhand Expert refusal and higher-mastery contacts pass |
| O11 | Dagger triple damage was a flat 10% (`ProgressiveDaggerTrippleDamage`) | engine | shared | Skill-percent rank-ten/thirty actual contact endpoints pass |
| O12 | Haste failed with dead and weak members at once | engine | bounded accepted | [Evidence](mm8-checklist-evidence.md#gf-o12) |
| O13 | Buggy autosave and quicksave name localization | interface | mm8 | Save filenames are locale-independent. Default-on `gameplay.fix_mm8_localized_quicksave_name` binds the quicksave label to MM8 string 748. The Load menu reads the current labels for the generated slots. |
| O14 | Temporary resistance bonuses didn't work | engine | bounded accepted | Unsigned stored bonuses reach native stats and actual Fire damage. |
| O15 | Crash in the Temple of the Sun, an out-of-bounds member in the party-hits-monster routine | crash | replacement | `MM8-Rel.exe` 0x493BED–0x493C97 passes the Immolation owner to 0x4378EC. The fork resolves external Immolation before damage dispatch. The Murmurwoods pedestal and Temple of the Sun input regression awaits a run. |
| O16 | Mok's delay before videos replaced | interface | n/a | The FFmpeg movie starts after decode setup. `MM8Media.LairLeverMovieReturnsToTheGameWithTimeAndMusicRunning` covers a real script click, playback and later dismissal. |
| O17 | Artifact bonus damage ranges one short (4 to 9 instead of 4 to 10) | engine | bounded accepted | Native and corrected MM8 artifact damage bounds pass typed and actual-hit controls. |
| O18 | Elderaxe dealt Fire instead of Water | engine | bounded accepted | Actual native504 hits use Water by default and native Fire when disabled. |
| O19 | Herald's Boots swiftness didn't work | engine | bounded accepted | Actual native518 equip/attack shares the nonstacking Swift bucket. |
| O20 | Items that didn't fit a chest never appeared (`FixChests`, patch default off) | engine | mm8 | `fix_chest_overflow` puts items an MM8 chest's grid can't hold on later pages, reached with a Page button above Fortune's Turn Reroll |
| O21 | DirectDraw error reports | interface | n/a | SDL creates the window and logs its own failures. The renderer factory selects OpenGL, OpenGL ES or the test null renderer. |
| O22 | Melee on big monsters in Direct3D shot instead | interface | n/a | The shared attack measures reach to the actor's collision radius. The MM8 Juggernaut control checks a swing inside that reach and a bow shot outside it. |
| O23 | Credits scrolled too fast | interface | shared | Default-on `gameplay.fix_credits_scroll_rate` scrolls MM7 and MM8 credits at 15 pixels per second. Turning it off restores a quarter pixel per rendered frame. |
| O24 | Party creation animation ran too fast | interface | replacement | MM8 draws a static creation room, portrait and selection ring. The name caret uses elapsed milliseconds. |
| O25 | Uncompressed sounds didn't load | data | replacement | actual stored/compressed MM8 localized-provider byte reads and malformed/source-switch controls |
| O26 | "Invalid ID reached!" log spam | interface | replacement | Space dispatches only a selected object. The MM8 input regression covers empty Space and a valid chest. |
| O27 | Plane of Air ran slowly with "Too many stationary lights!" | interface | shared | Default-on `fix_stationary_light_spam` keeps the 400-light limit and suppresses warnings for overflow in all three titles. |
| O28 | A couple of index-out-of-bounds errors | crash | covered by owner decision | B74 covers the history row bound, texture wrap and facet closing edge. |
| O29 | Death in the arena crashed | crash | bounded accepted | [Evidence](mm8-checklist-evidence.md#gf-o29) |
| O30 | Autosave was written after the transport fare was paid | engine | mm8 | `fix_travel_autosave`, the out01 boat autosave keeps the 200 gold held before the fare, the fare leaves with the departure, native-off control |
| O31 | Waiting in the Rest dialog recovered characters twice as fast | engine | mm8 | A Rest wait shortens recovery by the time waited with the run toggle on or off, `Engine.cpp` |
| O32 | Town Portal and Lloyd's Beacon dialogs took spellbook clicks in mouse look | interface | replacement | Each dialog requires a fresh press. The MM8 input regressions hold the spellbook confirmation through opening and release it over a live control. |
| O33 | A "negative/0" crash in the stats screen | crash | corrected | Shared zero divisor uses native minus one; actual negative stat draws Yellow; frozen red/green and shared-title checks. |
| O34 | Lloyd's Beacon autosaved after taking spell points and recovery | engine | bounded accepted | Lloyd prepayment departure snapshots and native-off fresh files pass. |
| O35 | Town Portal autosaved after setting recovery | engine | bounded accepted | Independent portal snapshot policy and dialog cross-product/fresh files pass. |
| O36 | A Prismatic Light beam that didn't disappear | interface | replacement | The renderer starts with a zero duration and draws the beam only while its animation time remains. |
| O37 | Movement rounding made walking imprecise and jumps low | engine | n/a | Party walking, strafing and jumps run through our float movement, which has no fixed-point step to round, see S26 |
| O38 | Save failures on some systems | crash | n/a | GrayFace attributes the failure to external system software. The macOS save path uses validated atomic writes and reports I/O errors. |
| O39 | `games.lod` needed a special sort order | data | n/a | name lookup, `LodReader.cpp:116` |
| K1 | Hour of Power's Haste part didn't work (Mok) | engine | bounded accepted | Actual Hour of Power Haste recovery, refusal, expiry weakness and weak recast through real attacks pass. |
| K2 | Psychic Shock used one-sided damage dice (Mok) | data | corrected | Optional original-bank d12 projection; frozen forty-eight actual impacts, native/off and provider controls pass. |
| K3 | Rare crash after an Arcomage duel (Mok) | crash | replacement | Mok fixed an early Miles buffer release. The OpenAL audio cache and playback pool retain sound data across duel exit. |
| K4 | Buggy free disk space check removed (Mok) | crash | n/a | The save writer uses actual I/O and durable replacement, with no `GetDiskFreeSpaceA` precheck. |

K2's `fix_mm8_psychic_shock` option takes effect when numeric spell rules load. It changes Psychic Shock's die
sides in the complete recognized original numeric bank, giving twelve plus one twelve-sided die per Mind skill
point. The pure decoder defaults to the original one-sided dice. Modified numeric banks and later rule overrides
retain their values. A custom `spells.txt` owns its type, flags and wording independently and does not suppress a
correction to an original numeric bank. Forty-eight ordinary learned-book impacts pass with original/custom text,
native-off and later numeric providers; enabled units verify complete-bank recognition and unknown-bank refusal.
The frozen actual startup input first reproduced one-sided damage. Numeric resource rules are not serialized,
and the finite restore-call review establishes that loading a save does not reinstall a different projection.

## Hook-only fixes

Hook rows whose fix has no readme line, or a line too general to tell.

| Id | Bug | Class | Ours | Evidence |
| --- | --- | --- | --- | --- |
| H1 | A Heroism pedestal cast Haste (`FixHeroismPedestal`, one constant 8 to 9) | engine | mm8 | Actual click on the authored out07 pedestal writes Grandmaster Heroism and never Haste. |
| H2 | `CheckItemsCount` compared the wrong value | script | bounded accepted | See R9 acceptance note below. |
| H3 | Artifact skill bonus accumulation | engine | bounded accepted | Native517/ordinary maxima and independent artifact delta pass. Full catalogue remains open. |
| H4 | Unsafe comparisons in the party-hits-monster routine | engine | bounded accepted | Retained roster49 fixture keeps impact equipment after airborne dismissal and slot compaction. |
| H5 | Light Bolt didn't double damage on undead | engine | bounded accepted | Actual MM8 undead double damage, resistance and Sunray controls pass. |
| H6 | Clubs swung without a sound | interface | bounded accepted | Actual club sound requests and native-off/other-hand controls pass. |
| H7 | Clubs had no recovery | engine | shared | 100-tick base; actual club input enters nonzero recovery with club-as-mace disabled |
| H8 | `OnMapLeave` didn't run on party death | script | bounded accepted | Cross-map defeat retains callback changes with pre-week visit time. |
| H9 | Monsters couldn't cast Fire Spike, Deadly Swarm and Flying Fist | engine | bounded accepted | Three supplied spell slots pass AI, flight, impact and reviewed native frames. |
| H10 | `monsters.txt` missiles `FireAr` and `Rock` weren't read, the patch maps `Rock` to Earth | data | bounded accepted | Existing aliases reach attack-two AI, flight and impact. |
| H11 | Empty theft feedback and duplicate corpse recovery | engine | bounded accepted | Declared STEAL program reaches real AI and fresh-file loot. No original table caller exists. |
| H12 | Monsters attacked corpses | engine | bounded accepted | Actor-target real-time decision pause passes. Party cadence stays separate. |
| H13 | Out-of-bounds reads in the `history.txt` and `spells.txt` parsers, `rnditems.txt` freed early | crash | n/a | our parsers |
| H14 | A crash in the Adventurers' Inn | crash | mm8 | |

O28 covers the following hooks under owner decision B74.

- The [history parser](../src/Engine/Tables/HistoryTable.cpp#L25-L28) rejects out-of-range row IDs before either write.
  The [history bound test](../src/Engine/Tables/Tests/MM8CodexParserSafety_ut.cpp#L18-L28) checks malformed IDs and the
  final valid row.
- [Outdoor](../src/Engine/Graphics/Renderer/OpenGLRenderer.cpp#L2500-L2501) and
  [indoor](../src/Engine/Graphics/Renderer/OpenGLRenderer.cpp#L2979-L2980) world textures repeat on both axes.
  [Billboard picking](../src/Engine/Graphics/Vis.cpp#L304-L312) checks both pixel coordinates before indexing.
- The [pick ray](../src/Engine/Graphics/Vis.cpp#L508-L516) checks the facet's
  [last-to-first edge](../src/Engine/Graphics/Indoor.cpp#L765-L773). MM8 indoor map admission validates the consumed
  vertex links, with an [owned-map control](../src/Engine/Snapshots/Tests/MM8IndoorGeometry_ut.cpp#L199-L214).

For the other H13 sites, the spell and random-item parsers borrow bounded views during initialization and retain
owned results.

### Accepted MM8 correction boundaries

O2's default-on `gameplay.fix_inactive_party_events` picks one occupied member who can act at uninterrupted event
entry, before the first command. Recovery alone does not remove a candidate. With no candidate, it falls back to
the first occupied body. The selection is reused for Compare and both rewards without selecting a HUD member.
Native-off mode retains a separate random recipient for each command. Declared noncontiguous roster, incapacity
and pressure-face fixtures establish these policies, including the fifth occupied position and untouched inactive
owners. They do not establish a naturally authored campaign reward. See
[the interpreter](../src/Engine/Evt/EvtInterpreter.cpp) and
[actual event input](../test/Bin/GameTest/GameTests_MM8GrayFaceOwners.cpp).

O8's default-on `gameplay.fix_mm8_protection_from_magic_poison` stops poison after consuming a Protection from
Magic charge. Native-off mode still consumes the charge, then checks equipped protection before allowing poison.
Actual paid spellbook casts, original enemy special attacks, all poison severities, charge exhaustion, worn/broken/
backpack gear and unprotected onset have bounded source acceptance. Acquisition, legal skill and durable target
setup are declared fixtures. See [condition input](../test/Bin/GameTest/GameTests_MM8ConditionEquipment.cpp) and
[the native condition consumer](../src/Engine/Conditions.cpp).

O14's default-on `gameplay.fix_mm8_temporary_resistance` adds the unsigned stored bonus once to the seven native
combat resistance getters. Racial immunity returns first. Event-written words, stats display, actual Fire damage
and native-off comparison have bounded acceptance. Unused Light/Dark/Magic words retain their raw owners without
new damage consumers. See [resistance input](../test/Bin/GameTest/GameTests_MM8GrayFaceOwners.cpp),
[the getters](../src/Engine/Objects/Character.cpp) and
[fresh-file words and real-rest cleanup](../test/Bin/GameTest/GameTests_MM8EventOwnerProfile.cpp).

H8's default-on `gameplay.fix_mm8_defeat_leave_event` runs the source map's leave callback after revival and
placement on cross-map defeat. Its changes are parked with the original pre-week visit timestamp. Same-map defeat
does not leave, and a nested valid transition owns its destination. The declared callback fixtures establish that
boundary and ordinary-file continuation, without proving every authored death route. See
[party death](../src/Engine/MM8/MM8PartyDeath.cpp),
[actual defeat controls](../test/Bin/GameTest/GameTests_MM8GrayFaceOwners.cpp) and
[fresh-file continuation](../test/Bin/GameTest/GameTests_MM8DefeatLeaveProfile.cpp).

H10's alias implementation already exists in [Monsters.cpp](../src/Engine/Objects/Monsters.cpp) behind the default-on
`gameplay.fix_monster_missiles`. `FireAr` selects the flaming-arrow projectile and `Rock` the Earth projectile.
Native-off mode leaves those aliases unrecognized. Canonical `ARROWF` and `EARTH` still work in either mode, and the
visual projectile does not replace the row's damage school. The accepted
[parsed-row control](../test/Bin/GameTest/GameTests_MM8MissileAliases.cpp) extends evidence through actual attack-two
windup, moving sprites and contact. Attack selection, stationary placement and durable targets are declared
fixtures. This is acceptance of the existing parser aliases, not a new missile implementation or a claim about
naturally encountered combat and the full projectile catalogue.

## Data and script fixes

The "LOD archives with fixes" task ships `00 patch.T.lod` (16 entries, `MMVIII` layout like `EnglishT.lod`),
`00 patch.games.lod` (6 map files) and `00 patch.bitmaps.lod` (36 bitmaps). Each entry was inflated and compared
with the GOG original: the decoded `EnglishT.lod` tables under
`local-game-data/mm8/plan-research-2026-11-27/tables-decoded/` and the inflated maps under `.../maps/mm8/`. Scripts
were compared record by record per event, maps by section with the MM8 map layout. Every patched entry differs from
the original. No patched MM8 script uses the patch's opcode 69, `RefundChestArtifacts`.

| Id | Readme fix | Files | Change |
| --- | --- | --- | --- |
| D1 | d38: an artifact rolled in an inaccessible chest | `d38.dlv` | chest 2's six random-item slots drop from levels 6 and 7 to level 5. Ours, mm8: `fix_mm8_lost_chest_artifact` |
| D2 | d19, d22: clerics and necromancers never calmed down after two months | `d19.evt`, `d22.evt` | d19 event 1 and d22 events 5 to 7 and 451, see D11. Ours, mm8: `fix_mm8_guard_calm_down` |
| D3 | out07, global: rescuing Cauri without talking to her broke the promotion | `global.evt`, `out07.evt` | global 23 and 733 test a quest bit, not two awards, global 25 and out07 132 move NPC 55 |
| D4 | d16: Quixote's "Dragon Hunting" topic was never set | `d16.evt` | event 10 gains a `SetNPCTopic` |
| D5 | Juggernauts too fat for doorways | `dmonlist.bin` | the three Juggernaut records' radius 175 to 166 |
| D6 | d19: Dyson Leland could be hired before any quest needs him | `d19.evt` | event 203 checks two quest bits first |
| D7 | d27: the 100000 experience for the Heart of Air could be skipped by Town Portal | `d27.evt` | map-leave event 6 gains the reward the Plane of Air's map-leave gives, same quest-bit guard |
| D8 | d29: the same for the Heart of Fire | `d29.evt` | the same change |
| D9 | out03: wrong facing entering the Ogre Raiding Fort | `out03.evt` | event 502 `MoveToMap` yaw 520 to 1024, applied by `fix_mm8_entrance_facing` |
| D10 | out01: wrong facing entering the Uplifted Library | `out01.evt` | event 503 `MoveToMap` yaw 552 to 0, applied by `fix_mm8_entrance_facing` |
| D11 | d07, d16, d17, d19, d22: angry guards calmed after save and reload | the five `.evt` | map-reload events gain early exits, map-leave events reset map variable 9 when calm. Ours, mm8: `fix_mm8_guard_hostility_reload` |
| D12 | d07: wererats hostile after the Blackmail letter | `global.evt` | event 32 clears the quest bit d07's map reload reads |
| D13 | Trash heaps checked Repair instead of Perception and gave the wrong message | `global.evt` | events 281 to 284 and 598 test Perception, two status texts become one |
| D14 | out01 to out06: secrets in trees, flowers and rocks checked Repair | five `outNN.evt` | 11 events test Perception, out03 event 496 also sets its own quest bit, not 495's |
| D15 | out02: the pirate invasion came at once, the Vault of Time vanished | `out02.evt` | event 4 jump waits for the two-month counter, event 100 keeps the vault open with a map variable. Ours, mm8: `fix_mm8_ravenshore_events` |
| D16 | eleme, d32: duplicate chest | `eleme.blv`, `d32.blv`, `d32.dlv` | chest faces point at their own chest's event, two d32 chests' item lists change. Ours, mm8: `fix_mm8_duplicate_chests` |
| D17 | d46: the chest's front didn't react to the mouse | `d46.blv`, `d46.dlv` | three front faces get the chest's event and the event flag, one face record added. Ours, mm8: `fix_mm8_chest_front_click` |
| D18 | Monster variants looked alike, thunderbirds and plane guardians drawn wrong | `dsft.bin`, palettes | see below. Ours, mm8: `fix_mm8_monster_palettes` derives our own green, blue and purple tiers from the recognized original palettes at load and points 1230 frames of 34 variants at palette ids of their own |
| D19 | `voltylX` black border | `00 patch.bitmaps.lod` | `voltylX` replaced |
| D20 | Cosmetic icons | `00 patch.icons.lod`, optional | `scoreBG` and `topbar` replaced |

D18 in detail. `dsft.bin` changes the palette of 1115 sprite frames, moving 31 monster variants from a shared
palette to their own, and the scale of four frames of two sprites from 64 to 2 and 1. Six entries of the name lookup
index are ordered differently with the same names. `00 patch.bitmaps.lod` adds the 28 palettes those frames name and
replaces three, plus water, lava and oil animation frames. The optional "Improved Monsters" task ships its own
versions of those 31 palettes and replaces 13 more, and redraws the 125 frames of sprite group `m552` in
`01 roc.sprites.lod`.

D5 has bounded source acceptance behind default-on `gameplay.fix_mm8_juggernaut_radius`. Exact original-file hash
and structural checks change only the three audited radii from 175 to 166. Modified data remains as supplied. An
original Druid Circle portal admits the corrected radius and blocks the native one under declared actor placement
and hostility. Fresh ordinary-file restore preserves the serialized actor radius verbatim even under the opposite
startup option. Ordinary map re-entry runs actor preparation and derives the radius from the currently selected
description table. These are separate boundaries, with no new save owner. See
[the correction](../src/Engine/MM8/MM8DataFixes.cpp),
[doorway input](../test/Bin/GameTest/GameTests_MM8MissileData.cpp) and
[file continuation](../test/Bin/GameTest/GameTests_MM8MissileDataProfile.cpp).

D13 has bounded source acceptance behind default-on `gameplay.fix_mm8_trash_perception`. It changes only the
audited skill and failure-message operands in the exact recognized original `global.evt`. It does not substitute
the official patch's entire global script. The actual heap route checks Perception by default and Repair when
disabled. The skill determines disease and feedback, while either policy grants one native reward and enters its
spent repeat state. Repeat rummaging and ordinary-file continuation preserve that once-only result. Other audited
operands retain data controls without a claim that every authored route is played. See
[the correction](../src/Engine/MM8/MM8DataFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8DataFixes_ut.cpp),
[heap input](../test/Bin/GameTest/GameTests_MM8MissileData.cpp) and
[file continuation](../test/Bin/GameTest/GameTests_MM8MissileDataProfile.cpp).

D14 has bounded source acceptance behind default-on `gameplay.fix_mm8_secret_perception`. It changes only the
skill selector of the 11 audited stash checks in the exact recognized original out01, out02, out03, out04 and out06
scripts, and the quest bit that out03's event 496 stash sets. Modified scripts remain as supplied. An out01 stash
yields to Perception and refuses Repair by default, and the reverse when disabled. The out03 stash marks itself
found and refuses a second loot, where the native script marked its neighbour. Only those two stashes are played.
D14 and D13 take effect only while `gameplay.fix_mm8_event_skills` is on, because the native compare fails every
Perception check.
See [the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8QuestDataFixes_ut.cpp) and
[stash input](../test/Bin/GameTest/GameTests_MM8QuestRepairs.cpp).

D12 has bounded source acceptance behind default-on `gameplay.fix_mm8_blackmail_wererats`. It changes only the
last step of event 32 in the exact recognized original `global.evt`, which now clears quest bit 231 before it exits.
A party that once left Smuggler's Cove with its guards hostile hands the Blackmail letter to Arion Hunter, and the
guards are calm on the next visit. Disabled, they stay hostile. See
[the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8QuestDataFixes_ut.cpp) and
[the hand-in](../test/Bin/GameTest/GameTests_MM8QuestRepairs.cpp).

D1, D16 and D17 are ported behind default-on `gameplay.fix_mm8_lost_chest_artifact`,
`gameplay.fix_mm8_duplicate_chests` and `gameplay.fix_mm8_chest_front_click`. When `games.lod` opens, each exact
recognized original map file is rewritten to the official patch's bytes, which data controls compare by hash.
Modified and already patched maps remain as supplied. The face record D17 adds is a face extra, so the face count
and every map delta keep their shape. The MM8 session archive copy gets the same corrections, so a restored current
map reads the map the game played. A visited map keeps its saved delta until it respawns, so a Pirate Keep chest
stays empty and a d38 chest keeps its rolled artifact until then, while the face events change at once. See
[the correction](../src/Engine/MM8/MM8MapFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8MapFixes_ut.cpp) and
[chest input](../test/Bin/GameTest/GameTests_MM8GFMapFixes.cpp).

D11 has bounded source acceptance behind default-on `gameplay.fix_mm8_guard_hostility_reload`, now on all five maps.
The d19 map reload jumps past its calm toggles when the grudge bit is clear, as the d07, d16, d17 and d22 reloads
already did. Guards angered in the Necromancers' Guild stay hostile after the session is captured and restored in
memory, and calm down when disabled. A save file written through the save screen is not played, because the MM8
session preview refuses to save. See [the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8QuestDataFixes_ut.cpp) and
[the reload](../test/Bin/GameTest/GameTests_MM8QuestRepairs.cpp).

D2 has bounded source acceptance behind default-on `gameplay.fix_mm8_guard_calm_down`. The d22 map leave and timer
start counter 8 the first time the party leaves with the Nightshade Brazier, and the d19 map reload clears map
variable 9 when the two months are up, so the next map leave does not restart the grudge. The d22 map leave also
loses its unreachable counter write, as in GrayFace's file. With D11 and D6 on too, d19 and d22 equal GrayFace's
files byte for byte. The Temple of the Sun clerics are hostile on the next visit and calm two months later, and stay
hostile when disabled. The Necromancers' Guild calm-down has data controls only. See
[the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8QuestDataFixes_ut.cpp) and
[the temple](../test/Bin/GameTest/GameTests_MM8QuestRepairs.cpp).

D15 has bounded source acceptance behind default-on `gameplay.fix_mm8_ravenshore_events`. Event 4 keeps the pirates
hidden until counter 1 is two months old, and event 100 records the opened Vault of Time in map variable 1 instead
of hiding its faces, so it opens again without the key. With D14 on too, out02 equals GrayFace's file byte for byte.
The pirates appear on the first return to Ravenshore after two months, and at once when disabled. The vault opens
twice and stays visible, and vanishes after one opening when disabled. The Pirate Outpost's quest bit and counter
are a declared fixture. See [the correction](../src/Engine/MM8/MM8QuestDataFixes.cpp),
[data controls](../src/Engine/MM8/Tests/MM8QuestDataFixes_ut.cpp) and
[Ravenshore](../test/Bin/GameTest/GameTests_MM8QuestRepairs.cpp).

Script fixes D2, D11 and D12 clear their state in `OnMapLeave`, so they rely on map leave running on every exit,
M24 and H8.

## Patch features

Gameplay-relevant `[+]` items, a vanilla behavior the patch changes on purpose.

| Id | Feature | Ours | Evidence |
| --- | --- | --- | --- |
| P1 | Condition priorities show the worst condition (`FixConditionPriorities`) | shared | `alternative_condition_priorities`, `Conditions.cpp:140` |
| P2 | Stats screen shows the condition that sets the stats | bounded accepted | MM8 first native stat condition controls arithmetic and displayed label independently of portrait priority. |
| P3 | Inactive members selectable, the attack key picks an active one | bounded accepted | Recovering portrait inspection and ready-owner attack dispatch pass. |
| P4 | House animation stays open on a topic click (`FixHouseAnimationRestart`) | always active in MM8 | [Promotion topic test](../test/Bin/GameTest/GameTests_MM8Round52Media.cpp) |
| P5 | Empty wands break instead of vanishing (`KeepEmptyWands`) | shared | With `destroy_discharged_wands` off an empty MM6 or MM8 wand breaks on the next attack |
| P6 | A Black Potion with no effect isn't used up | shared | A repeated Pure Might potion stays in the hand, `fix_wasted_black_potion` |
| P7 | Harden, Recharge and similar potions aren't used up on improper items | bounded accepted | [Evidence](mm8-checklist-evidence.md#gf-p7) |
| P8 | Harden Item works on artifacts (`HardenArtifacts`) | bounded accepted | [Evidence](mm8-checklist-evidence.md#gf-p8) |
| P9 | Resting on shipyards | MM8 fix | Default-on `fix_mm8_rest_on_water` admits safe water support and keeps the airborne, drowning, burning, hostile and turn-based refusals. |
| P10 | Identify Monster shows resistance numbers | bounded accepted | Actual held MM8 monster info shows permitted numeric/word resistance rows through the existing setting. |
| P11 | Recovery time in the Attack and Shoot descriptions, numeric reputation | shared | Attack and Shoot already show recovery. Default-on `fix_numeric_reputation` adds the signed number in all three titles. |
| P12 | Steep mountains climbable as at release (`ClimbBetter`) | MM7/MM8 fix | Default-on `fix_steep_slope_climbing` reduces the downhill push on steep outdoor terrain, from eight times gravity to twice gravity. |
| P13 | Chest filling by value, compacting and vertical stacking | shared | Default-on `fix_chest_packing` tries value order and compact rows in MM7 and MM8. Default-on `fix_chest_vertical_placement` uses column order for MM8 auto-deposits. |
| P14 | Horseman and boatman leave when their speech ends | shared | `fix_travel_speech_delay`, [transport input coverage](../test/Bin/GameTest/GameTests_MM8Transport.cpp) |
| P15 | Door action 3 switches a moving door | bounded accepted | MM8 default-on action3 reverses real moving door geometry continuously. Native-off comparator passes. |
| P16 | Event opcode 69 `RefundChestArtifacts` | gated | MM6 only. [Title framing test](../src/Engine/Evt/Tests/MM6EventFraming_ut.cpp) |
| P17 | Attack spell, shooter mode, right-click hints and green items, keyboard dialogs, Esc by right click | not ported by owner decision | B75. See the input disposition below. |

P14 waits for the MM8 proprietor's farewell up to 2 seconds by stable or 3 seconds by boat. Missing audio or a disabled
fix uses the original 1.5 second stable wait or 2.5 second boat wait.

P16 stays gated to MM6. The installed MM8 event archive and GrayFace's MM8 script overlay contain no opcode 69.

P17's Attack Spell and Shooter Mode are **not ported by owner decision**. None of MM6, MM7 or MM8 implements either
feature, and the port keeps native controls. The [MM8 input tests](../test/Bin/GameTest/GameTests_MM8InputSurfaces.cpp)
exercise the supported keyboard dialogs and [right-click options](engine-architecture.md#right-click-options).

Presentation and platform options, quick saves, double speed, MP3 music, mouse look, window and renderer settings,
custom LODs, `DataFiles` and `ExeMods`, map onto the engine as the [MM6 QoL table](mm6-grayface-patch-reference.md#qol-and-platform-options)
describes. They aren't repeated here.

## Counts

The tables hold 172 bug fixes, the S, M, E, O, K and H rows and D1 to D18, and 17 patch features. D19 and D20 are
the files of E6 and M31 and aren't counted twice.

This is the reference catalogue size, not an implementation or acceptance percentage. Current requirement
checkboxes live in the [MM8 checklist](mm8-full-implementation-todo.md), and accepted progress lives on the
[MM8 status page](mm8-status.md). A bounded accepted row retains the scope and limits named beside it.

## Left out

- **The patch's own bugs.** The readme marks 31 `[-]` items in the sections that apply to MM8 as GrayFace's own bugs.
  They fix earlier patch versions, not the game, and have no vanilla counterpart.
- **`UI.txt` items.** The flexible interface layout is a patch feature. Its two `[-]` lines fix that layout.
- **MM7-only lines.** The Tatalia crash in "MM6 - MM8" 2.2 names MM7.

### R9 acceptance

- **S4** Native spell2 fan/impact controls pass with independent native operands and unmitigated prerequisites.
- **S27** Dragon137 and native-rat/tall-target input pass with an explicit supported-height discriminator.
- **M38** A settled file loads from an actual movement queue, retires that queue and permits paid casting. Live turn-based saving stays refused.
- **E5** Real spell2 area impacts reach each occupied retained body once and leave inactive bodies unchanged.
- **E10** Accepted encounters clear stale queued rest input. Native-off extra-hour input and refused-rest conservation pass.
- **O7** Actual artifact Bow shots use effective rank by default and stored rank in the explicit native-off recovery comparator.
- **H2** Actual native-face input verifies broken equipment counts, first-ID range semantics and unchanged raw physical owners.

D4, D7 and D8 have actual native dialogue/pickup/departure and fresh-file acceptance. D11 edits all five maps, and
its game tests play the Cove route and the Necromancers' Guild reload.
See [native quest controls](../test/Bin/GameTest/GameTests_MM8QuestRepairs.cpp) and
[quest continuation](../test/Bin/GameTest/GameTests_MM8QuestRepairsProfile.cpp).

### R10 acceptance

H3 retains a bounded native517/ordinary-skill maximum and independent artifact-delta contract, not a complete artifact
catalogue. H4 uses typed retained roster49 ownership with an explicitly supplied legal native Dark Elf archer
appearance through airborne dismissal and occupied-slot compaction. The original Dragon bow refusal is retained.
This does not establish the original recruit's authored career or port an unsafe literal index50. H12's decision
pause is actor-target, real-time only. The party-target control retains its own cadence. See [native skill, cadence and owner controls](../test/Bin/GameTest/GameTests_MM8SkillCorpseOwner.cpp).

E14 accepts the existing unsupported-monster-spell substitution and native-off completed lost turn. It adds no new
monster spell implementation. H11 uses original body12 with an explicitly declared STEAL attack program. The
original MM8 monster table has no STEAL row. Actual AI theft, full-slot feedback, cursor/corpse recovery, RNG, raw
items and fresh-file continuation retain bounded acceptance without a natural original-caller claim. M35's actual
repair tint also has bounded source acceptance. S15 retains the existing absolute3AM day transaction through
month-start input and fresh files. It does not settle every S24 calendar precision question. See
[New Day input and continuation](../test/Bin/GameTest/GameTests_MM8NewDay.cpp).

D3 and D6 have bounded actual native input and fresh-file acceptance. D3 accepts only the selected exact rescue
bindings and canonical builtin or external Dark Elf base, promotion and honorary chains. Synthetic scope manifests
and a renamed Alpha factory have fresh-process admission evidence. This does not certify arbitrary class packs or
migrate an already rescued/unpromoted legacy world. D6 retains
native quest eligibility, confirmation, decline, full-party refusal and once-only retained recruitment. The complete
five-map guard and independent elapsed-month domain remains open. See
[native Cauri and Dyson input](../test/Bin/GameTest/GameTests_MM8FinalQuests.cpp) and
[fresh-file continuation](../test/Bin/GameTest/GameTests_MM8FinalQuestProfile.cpp).

## Area and inventory consumers

S5 uses the existing damage predicate that admits paralyzed actors separately from their ability to act.
Actual area contacts retain immune and outside controls. S8 uses typed physical inventory ownership, so record
zero is a valid target for all four item spells. Ordinary book and scroll catalogues retain actual pixel targeting
and committed mutations. These are unconditional replacement dispositions with exact retained source labels.


## Monster parser replacement dispositions

M9, M10, M11 and M26 use the unconditional engine table reader. Paired source-column controls compose
with actual Haste tier/rank, distinct Ice projectile and Energy/Earth/Body/Physical enemy-contact matrices.
These dispositions do not emulate the legacy GrayFace INI off modes. Synthetic parsed programs, placement,
selection and resistance prerequisites remain explicit. They do not claim every natural monster encounter.


## Native-family Mind immunity disposition

The default-on E4 correction negates native Vampire and Nosferatu Mind damage. Its off mode retains the
original resistance rolls. The actual native-event matrix preserves Lich, Knight and unrelated channel controls.
The port keeps registered-form high-resistance policy and arbitrary imported resistance words independent.
It resolves the named native-family defect without claiming every incidental effect of removing GrayFace's
ten-byte native class gate. See [rules](mm8-data-and-rules.md) and [accepted evidence](mm8-checklist-evidence.md).


## Source

- [GameConfig.h](../src/Application/GameConfig.h), the `gameplay.fix_*` flags
- [MM6DataFixes.h](../src/Engine/MM6/MM6DataFixes.h), the recognized-file data fix pattern
- [MM8DataFixes.cpp](../src/Engine/MM8/MM8DataFixes.cpp), exact-original Juggernaut and trash-heap corrections
- [Monsters.cpp](../src/Engine/Objects/Monsters.cpp), `monsters.txt` parsing
- [Actor.cpp](../src/Engine/Objects/Actor.cpp), monster spells and the paralyze substitution
- [Item.cpp](../src/Engine/Objects/Item.cpp), enchantment damage
- [Spells.cpp](../src/Engine/Spells/Spells.cpp), `spells.txt` schools and Armageddon
- [Transport.cpp](../src/GUI/UI/Houses/Transport.cpp), stable and boat departure
- [EvtInterpreter.cpp](../src/Engine/Evt/EvtInterpreter.cpp), MM8 opcodes
- [MM8Executable.h](../src/Engine/MM8/MM8Executable.h), the accepted 1.0 image
- [GrayFace MM8 Patch 2.5.7](https://github.com/GrayFace/Misc/releases/tag/MM8Patch-2.5.7)

See also: [MM6 GrayFace reference](mm6-grayface-patch-reference.md), [Data and rules](mm8-data-and-rules.md), [Implementation plan](mm8-implementation-plan.md), [MM6 port](mm6-port-architecture.md)
