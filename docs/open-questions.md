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
- **Retracting lava bridges.** The Supreme Temple of Baa's four lava bridges are doors 12 to 15. A monster on one when
  it retracts falls into the lava. GrayFace's C24 limit wouldn't stop that either.

## MM6: houses, shops and NPCs

- **Street NPC news carry-over.** A street NPC slot keeps its news topic across map loads within one game, as in
  vanilla. GrayFace has no fix. Owner decision 2026-11-22: refresh it on map load. Not done.
## MM6: media and UI

- **Save thumbnails.** MM6 saves have no load-menu thumbnail. Title music offset, pressed menu art, native credits
  and voice feedback are implemented. Thumbnail metadata is the remaining media item.
- **Native keyboard selection.** The well's visible-water selection is fixed. The broader shared NPC and door policy
  differs from MM6.exe's first-sample-per-PID central-strip collector and depth/PID ordering at 0x45B8A0. No specific
  wrong NPC interaction is established. Audit that ordering separately before claiming full native input fidelity.

## MM7

- **Ordinary Mac acceptance.** The finite November 24–25 headless audit and recorded source-owned component/install
  gates pass. Current physical keyboard/mouse/focus/window/fullscreen and display behavior, heard media, visible mod
  enable/disable/relaunch, owner recording with permission, and long graphical play with installed save/reload and
  title succession remain open. See [MM7 audit](mm7-audit.md) and [playthrough verdict](mm7-playthrough-go-no-go.md).
- **Candidate provenance.** The recorded installed `abc24bdafc65` helper predates the later Dragoon revisions and
  shared rest-overlay lifetime repair. The consolidated candidate needs its final combined gates and replacement.
  Dated artifact test counts do not describe later source. See [MM7 status](mm7-status.md).
- **Strange Temple exit.** Static owner-native review corroborates raw-coordinate handoff. The first settled native
  outdoor position remains unobserved. Keep the bounded current landing until that reference exists.
- **Native intent limits.** Reviewed trainer gates and Archer/Warrior Mage Disarm caps have native table/consumer
  support. Reviewed monster recovery/resistance and preference-count consumers support the preserved behavior.
  Description intent, unreviewed dynamic interactions and whole-program equivalence remain separate questions.
  These dispositions do not justify new eligibility rules, buff multipliers or target fanout.
- **Unmatched historical reports.** Inventory report #2068 is not exactly reproduced. Haunted Mansion's prior crash
  and malformed/localized texture data have distinct scopes. Temple of the Moon walking, jump and natural trap cases
  pass, while the reporter's exact location remains unknown. Old issue identifiers alone are not confirmed defects.
- **In-game mod panel.** A read-only panel of Atlas launch options remains an unimplemented owner backlog item.
- **Owner mod and class play.** An actual owner All Artifacts/Storage transaction and a graphical Dragoon campaign
  remain unestablished. Headless and hidden coverage retain their recorded scope.

Sunlight, wall-pressure-plate, scroll-exit, Zombie appearance and item-effect repairs are described in
[MM7 audit](mm7-audit.md). Source-owned personal Mac component acceptance is
complete. A fresh wrapper invocation and optional public-distribution review are separate activities, not new
mandatory headless acceptance gates.

## Platform and release

- **Screen Recording permission.** Atlas is ad-hoc signed, so macOS may ask for Screen Recording again after each
  install before rolling video works.
- **Lint.** `check_tidy` needs clang-tidy 22, which is not installed on the owner's Mac.

## Source

- [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp), [MM6Shop.cpp](../src/GUI/UI/Houses/MM6Shop.cpp)
- [MM6ConsumableRules.h](../src/Engine/MM6/MM6ConsumableRules.h)
- [Actor.cpp](../src/Engine/Objects/Actor.cpp), [Character.cpp](../src/Engine/Objects/Character.cpp)
- [GUIWindow.cpp](../src/GUI/GUIWindow.cpp)
- [MM6CampaignChain.cpp](../test/Bin/GameTest/MM6CampaignChain.cpp)
- [GameTests_MM7Scrolls.cpp](../test/Bin/GameTest/GameTests_MM7Scrolls.cpp)
- [run_mm7_gameplay_harness.py](../tools/run_mm7_gameplay_harness.py)

See also: [MM6 campaign status](mm6-campaign-status.md), [MM7 status](mm7-status.md), [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md), [Releases](releases.md)
