---
type: synthesis
up: "[[Campaign-Status]]"
derived_from: ["[[Campaign-Status]]", "[[Release-Milestones]]", "[[MM7-Combat-Audit-Fixes]]"]
tags: [mm7, status, gate]
---

# MM7 Playthrough Go/No-Go

Whether every MM7 game system is ready for an owner's end-to-end playthrough, from New Game to an ending, and what
still stands in the way. The MM6 counterpart is `docs/mm6-playthrough-go-no-go.md` on `claude/mm6`.

## Verdict

**Current installed runtime: automated playthrough gate GO; full audit OPEN.**
Release source `c78514742` is installed with native Atlas controls. Its full
788-case default run passed 768 with twenty expected skips; the enabled complement
passed 52 with one off-only skip, covering all twenty. All 1,170 unit cases passed
across complementary runs; 28 save pairs and Light/Dark/war-dark chains pass.
Four fresh MM6 controls pass. Seven Zombie-appearance regressions fail before
repair and pass afterward; the combined follow-up selection passes 29/29.

Later test-only Temple walking/jump coverage passes 4/4 with controls and 2/2
hidden OpenGL. Thirteen private frames are inspected. Installed signatures,
arm64/system linkage, build records, foreign-title rejection and a production
helper smoke pass; inherited MM6, profiles and recordings are unchanged. No
visible launcher/game was opened. These results supersede the staged-only verdict.
See [MM7 Final Audit](MM7-Final-Audit.md). Actual Mac controls, heard media,
graphical long play and the separately tracked source-owned dependency cutover
remain open. The installed helper currently uses cached media libraries.

The older installed assessment below is historical; the systems table uses the
current source where updated and preserves the visible evidence date explicitly.

**Previous installed baseline: GO.** Reassessed on `codex/mm7` at `e87904f06`, 2026-11-23, after the [capture follow-ups](MM7-Capture-Followups.md).

All four conditions hold for that runtime source:
1. The full default MM7 headless run passed 731 cases with 20 expected opt-in skips. A complementary enabled-mod
   selection passed 23 cases with one expected off-only skip, exercising all 20 cases skipped by default. Unit tests
   passed 1,125 cases with 45 expected private-MM6-fixture skips.
2. The Light and Dark C0-C7 chains passed from new temporary profiles, each chapter in a fresh headless process.
3. The installed Atlas carries a verified Release arm64 MM7 helper from clean source `e87904f06`, with deep strict
   signatures and matching installed/staged files. Its MM6 helper was inherited byte-identically.
4. The maintenance changes add no player-reachable throw or assert. Beacon scroll slots and loot-modal status overlap
   have regressions that failed before repair and passed afterward. Eight hidden captures passed, including the
   affected room, formerly missing entrances, popup, house/shop and original-scenery diagnostic.

This supersedes the earlier assessment at `617b94d23`. Ordinary visible play through an ending and the broader
original-behavior audit remain separate acceptance work.

The verdict drops back to **NO-GO** when a runtime change lands without the suite and both chains rerun, or when a
player-reachable crash is found. The known defects below don't block a playthrough.

## Systems

| System | State | Evidence or gap |
| --- | --- | --- |
| Launch, New Game, party creation | GO | Installed helper `c78514742` passes headless launch. Historical owner session S1, 2026-11-10. Dragoon creation crash fixed in `264d8d800`. |
| Save, load, quick save | GO | Atomic native writer (`mm7::writeAtomicSaveSlot` in `SaveLoad.cpp`), load preflight, `MM7SaveFailure.*`, 28 checkpoint pairs in `tools/run_mm7_pretag_checkpoints.py` |
| Main quest, Light and Dark | GO headless | `MM7CampaignChain.DISABLED_Chapter0`-`7` and the Dark chain, both endings. Passed again on runtime `c78514742`. |
| Promotions | GO headless | All 27 promotion endpoints, see [MM7 Quest Behavior Catalog](MM7-Quest-Behavior-Catalog.md) |
| Maps | GO headless | All 76 maps load and run, see [Campaign Status](Campaign-Status.md) |
| Combat and monsters | GO | [MM7 Combat Audit Fixes](MM7-Combat-Audit-Fixes.md), [MM7 Gameplay Harness](MM7-Gameplay-Harness.md). Known non-blocking defects below. |
| Houses, shops, guilds, NPCs | GO | Upstream coverage plus the fork's quest and vendor tests |
| Fortune's Turn, chest reroll, All Artifacts, vendor refresh, Dragoon | GO headless | Covered by the default and complementary enabled-mod runs on runtime `c78514742` |
| Visible play on the installed app | Partial | Owner session S1 on 2026-11-10. The graphical audit rows (interface, media, mods, long sessions) are open. |

## Remaining rule/reference questions

Remaining comparisons from the earlier audit, reassessed November 24:

- Successfully admitted wand casts spend a charge before resolution; admitted consumption is corroborated by owner-native static code and eight acceptance scenarios. Queue-rejection loss is fixed.
- Monster Haste and Day of Protection retain owner-native reviewed consumers; intended additional effects remain uncertain.
- Two grandmaster teacher requirements differ from their text (`NPCTopics.cpp`). The Archer and Warrior Mage Disarm
  Trap caps are unresolved against MM7.exe.

Hour of Power, retaliation, indoor summons, rejected/canceled consumables,
composite-enchantment damage, three artifact effects, sunrise and collision
pressure plates are repaired with regressions. This supersedes the earlier
open-defect list; see [MM7 Combat Audit Fixes](MM7-Combat-Audit-Fixes.md).

## Unknown risk

- Upstream issues #2068 (sporadic inventory click crash), #1560 (Haunted Mansion entry) and #2276 (Temple of the Moon)
  are open upstream and have no fork test or fix.
- With modified or GrayFace-patched event data, `Processor.cpp`'s painting fix and the `ItemTable.cpp` treasure level
  assert can be reached. Shipped MM7 data doesn't reach either.

See also: [Campaign Status](Campaign-Status.md), [Release Milestones](Release-Milestones.md), [MM7 Combat Audit Fixes](MM7-Combat-Audit-Fixes.md), [Open Questions](Open-Questions.md)
