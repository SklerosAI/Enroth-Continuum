# Open questions

Open questions and known bugs across MM6 and MM7, grouped by title and area.

Each item names a source file or test where one exists. Remove an item when its fix or answer lands, and say where.
The open GrayFace MM6 backlog is tracked in [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md) and
summarised in [MM6 campaign status](mm6-campaign-status.md), so it is not repeated here.

## MM6: high priority

- **Rebuilt installed candidate.** B1 to B9 are closed in source with input coverage, but the installed MM6 helper
  predates their fixes. Complete the combined checks, remaining player spells and campaign chain before the final
  candidate build. See [playthrough go/no-go](mm6-playthrough-go-no-go.md).

## MM6: campaign and gates

- **Consolidated spell casting.** Review casting suites for shared-session sweeps without losing focused regressions.
  The single-session learning gate is implemented as `MM6ItemUse.AllSpellbooksAreLearnedInOneSession`. The remaining
  Dark casts should group compatible projectile and support cases. See [testing](testing.md#consolidated-coverage).

- **Owner sessions.** The working gate needs visible owner play beyond New Sorpigal: travel, a later dungeon, chain
  checkpoints and the ending.
- **Spellbook state between tests.** `MM6GrayFaceShared.BuffDurationShowsMinutesNextToDays` leaves the global
  `spellbookSelectedSpell` at Protection from Fire. Run with only those two tests,
  `MM6Spellbook.SpellPictureSelectsThenCasts` then fails. The full `MM6*` run passes.
- **King's Library panel.** The library's right panel draws red and grey stripes in the C8 capture. Not yet checked
  against MM6's art.

## MM6: rules and combat

- **Guild learn speech.** MM6.exe's shop click handler 0x4A4CA0 has a learn-skill branch (0x4A4D09, dialogue states
  36 to 66) that plays speech 78 on success, and status 403 with sound 27 for a skill already known. The port's
  `MM6Guild` learn plays nothing and `MM6SkillGuild` plays its house learn sound. Which guilds reach 0x4A4D09 isn't
  traced.
- **Stuck on the edge line.** A party that lands from a fall exactly on oute3's west edge line while holding forward
  stays there, bobbing between z 155 and 158.75 with the airborne flag set, so the border trip is never offered. Seen
  for 300 frames with a healthy party. Not traced or checked against MM6.exe.
- **Any-item roll.** Chests and `GiveItem` kind 0 keep MM6.exe's off-by-one, which favours item 1. The GrayFace patch
  leaves that roll alone. Owner decision 2026-11-22: fix it, with no flag. Not done. It changes chest contents on every
  map, so tests that pin chest rolls will move. `pickChestBaseItemId` in `MM6ChestBaseItemPicker.h`.
- **MM7 monster types on MM6 paths.** `supertypeForMonsterId` makes MM6's Genies and Plate Knights undead and its
  Ghosts, Liches and Skeletons not. It decides Turn Undead, Destroy Undead, Control Undead, Mass Fear, Enslave and bow
  slaying, which MM6 refuses or throws on today. Melee slaying uses `mm6::weaponSlays`. Each needs MM6's own families before it is admitted.
  `CastSpellInfo.cpp`, `SpriteObject.cpp`, `Vis.cpp`, `Character.cpp`.
- **Monster popup.** The right-click popup offsets the monster picture by MM7 type (`monster_popup_y_offsets`) and
  never plays the attack animation for MM7's peasant types, MM6 IDs 115 onwards. MM6.exe's popup was not traced.
  `UIPopup.cpp`.
- **Retracting lava bridges.** The Supreme Temple of Baa's four lava bridges are doors 12 to 15. A monster on one when
  it retracts falls into the lava. GrayFace's C24 limit wouldn't stop that either.

## MM6: houses, shops and NPCs

- **Street NPC news carry-over.** A street NPC slot keeps its news topic across map loads within one game, as in
  vanilla. GrayFace has no fix. Owner decision 2026-11-22: refresh it on map load. Not done.
## MM6: media and UI

- **House view background.** Hidden captures of the Oracle's conversation and of the Circus tents on Dragonsand draw
  the left view area plain white. Not checked in visible play, so it may be offscreen-only, since hidden runs play no
  house video, or a missing house picture.
- **Space at the New Sorpigal well.** Space picks the well's wall face, so a drink needs a click. Not checked against
  MM6.exe.
- **Menus.** The title music starts at the top of its track where MM6 starts 18.5 s in. The Escape menu has no pressed
  art. MM6 saves have no thumbnail. The voice volume feedback plays OpenEnroth's sound. Credits are not traced.
## MM7

- **Strange Temple exit.** Event 501 carries an out-of-bounds Harmondale X, so OpenEnroth loads the map but skips the
  placement. Static evidence says the original executable copies the value and lets its first outdoor update handle
  it. A private native trace of the settled position decides between clamping, travel handling or no change.
  `MM7StrangeTemple` pins both the out-of-bounds source coordinate and today's in-bounds landing.
- **Ordinary movement and combat.** Chains still use approach teleports. The audit wants representative regions walked
  and fought through input. Movement before the Colony Zod entrance still needs a stable route.
  `tools/run_mm7_gameplay_harness.py`.
- **Graphical Mac play.** The audit's interface, media, mods and long-session rows need visible play on the Mac. See
  [MM7 status](mm7-status.md) for the rows. The chest reroll button and the Fortune's Turn popup, checkbox, bounty, ore
  smith and enchant flows were checked headlessly and in hidden captures, not by clicking in the installed app.
- **Full audit.** The archive, map, spell, item and monster audit has not started. Its plan names the week of
  2026-11-23, the delivery order puts it after the MM6 working gate. Owner's call. See
  [MM7 status](mm7-status.md#full-audit-plan).
- **In-game mod panel.** A read-only panel of the Atlas launch options and the Fortune's Turn checkbox is on the
  owner's backlog, not implemented.
- **Scroll targeting exits.** Cancel returns the scroll. Attacking, passing the turn, stealing, a full spell queue and
  turn-based wait still use it up. `src/Engine/Objects/Character.cpp`, `GameTests_MM7Scrolls.cpp`.
- **5:00 AM sunlight.** MM7 has the same `UpdateSunlightVectors` minute check MM6 fixed behind `fix_sunrise_light`.
  MM7 owner's call. `src/Engine/Graphics/Outdoor.cpp`.
- **Wall pressure plates.** Original MM7 fires a pressure plate the party runs into. Upstream's fix for #2244 dropped
  wall plates along with the lift retrigger. MM7 keeps upstream's behaviour. `BLV_ProcessPartyActions` in `Indoor.cpp`.
- **2026-11-07 audit items still open on 2026-11-23.** A wand charge is spent before the outcome. Monster Haste and
  Day of Protection are never read. The Hour of Power hit check reads the Shield buff's power. The `_SelectTarget`
  index never advances. The Assassins' and Barbarians' enchantments add no elemental damage. Artifacts 530, 531 and
  536 lack their Sleep, elf-slaying and drowning effects. Two grandmaster teacher requirements differ from their text,
  and the Archer and Warrior Mage Disarm Trap caps are unresolved against MM7.exe.
- **Upstream issues still present at the audit.** #2867, #2502, #1463, #2770, #2763, #2786, #2071, #920 and #2003,
  #1530, #682, #586, #1917, #1918, #843, #2268, #2232. Mac: #1201 (HiDPI), #2171 (window size after fullscreen) and
  #1591 (signing).
- **All Artifacts and Storage.** The owner's own transaction with the opt-in mod is still to be run.
- **Shoals pixels.** The dense green fog is authored. An exact comparison with the original executable is optional.

## Platform and release

- **Screen Recording permission.** Atlas is ad-hoc signed, so macOS may ask for Screen Recording again after each
  install before rolling video works.
- **Lint.** `check_tidy` needs clang-tidy 22, which is not installed on the owner's Mac.
- **Build page.** `build-and-dev-setup.md` is linked from the index, the README and most process pages, but the page
  was never written.

## Source

- [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp), [MM6Shop.cpp](../src/GUI/UI/Houses/MM6Shop.cpp)
- [MM6ConsumableRules.h](../src/Engine/MM6/MM6ConsumableRules.h)
- [Actor.cpp](../src/Engine/Objects/Actor.cpp), [Character.cpp](../src/Engine/Objects/Character.cpp)
- [GUIWindow.cpp](../src/GUI/GUIWindow.cpp)
- [MM6CampaignChain.cpp](../test/Bin/GameTest/MM6CampaignChain.cpp)
- [GameTests_MM7Scrolls.cpp](../test/Bin/GameTest/GameTests_MM7Scrolls.cpp)
- [run_mm7_gameplay_harness.py](../tools/run_mm7_gameplay_harness.py)

See also: [MM6 campaign status](mm6-campaign-status.md), [MM7 status](mm7-status.md), [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md), [Releases](releases.md)
