# MM7 final audit — November 24, 2026

The owner authorized preparation and execution of the MM7 audit on November 24,
alongside Claude's separate MM6 work. This supersedes the deferred start in the
[earlier plan](MM7_FULL_AUDIT_NEXT_WEEK_PLAN.md). The owner subsequently required
fully headless operation with periodic graphic captures and is unavailable for
permissions. No installed-app cutover or visible session is part of this round.

## Acceptance and limits

The [audit checklist](MM7_AUDIT_CHECKLIST.md) remains the acceptance contract.
Inventory, decoding, semantic checks, headless behavior, hidden rendering and
visible/audible acceptance are recorded separately. Headless completion cannot
close the checklist's ordinary Mac input, heard audio, or graphical campaign
playthrough rows. Unsupported original-executable comparisons stay open.

Private reports, hashes, catalogs, captures and save probes remain in ignored
`local-game-data/mm7/audit-2026-11-24/`. Public reports contain conclusions and
source/test references only. Existing owner saves and installed helpers remain
untouched. App replacement, if later requested, follows the current replacement
policy; the older checklist's suggestion to retain superseded bundles is obsolete.

## Round plan

| Lane | Maximum three thrusts | Integration |
| --- | --- | --- |
| Core `codex/mm7` | Audit accounting; independent repair integration; consolidated verification and reporting | Continuing branch and main checkout |
| Temporary rules lane | Actor retaliation index; elevated indoor summon floor; monster-buff evidence review | Tests and repairs verified centrally, then merge and retire |
| Temporary combat lane | Hour of Power armor; rejected scroll admission; rejected wand admission | Tests and repairs verified centrally, then merge and retire |
| Read-only content lane | Archive delta verification; map/EVT/resource reconciliation; campaign graph comparison | Private evidence and public-safe summary |

Use one MM7 build directory and the machine-wide `enroth-build` throttle (two
build slots total, three jobs each). Full GameTests use an explicit two workers
while Claude is active; checkpoint pairs remain sequential. Keep at least 10 GB
free disk. No lane gets a fourth major thrust before consolidation. Round end
retains one MM7 branch/worktree and leaves all Claude checkouts under Claude's
control.

## Evidence register

| Scope | Current evidence | Remaining boundary |
| --- | --- | --- |
| Kickoff identity | Clean MM7 source and release revision, installed helper/build-record identities, data/profile roots recorded privately | Visible launch/reload deferred by headless instruction |
| Archive delta | All 29 source-data files stable and unchanged; reused prior 18,243 entry records | No new container bytes; unchanged loader bounds/case/duplicate behavior reviewed |
| Maps, EVT, resources and campaign graph | 76 bases and 76 deltas decode exactly; 77 scripts/16,699 records/46 opcode families; no framing/jump/map/movie-target errors; 186 apparent topic gaps resolve to built-ins; prior 15-gate/27-promotion graph reproduced; nine monster-ID checks have passing execution/discrimination coverage | Native placement/sprite parity, invalid house and original media anomalies remain open |
| Spell/item/character/monster rules | Thirteen demonstrated omissions/inconsistencies repaired; 36 focused cases and four fresh-process MM6 controls pass | Monster-buff semantics, admitted-cast failure timing and trainer/mastery evidence disputes remain explicit |
| Default and enabled mods | 759 passed, 20 expected skips; complementary all-five-options run 43 passed, one expected off-only skip; all 20 default-skipped tests pass enabled | Visible mod enable/disable and relaunch acceptance |
| Units | 1,125 passed, 45 private-MM6-fixture skips; all 45 pass in complementary private-fixture runs | All 1,170 cases exercised successfully; no unit failures |
| Save durability and campaign | All 28 pairs pass (56 fresh writer/reader processes); Light, Dark and war-dark C0-C7 pass (24 more processes); no failures or skips | Graphical long play remains open |
| Release candidate | One signed arm64 Atlas/MM7 stage, inherited MM6 byte-identical, title-lock/linkage/signature checks and four production-helper smoke replays pass | Staged only; installed baseline unchanged; replay smoke skips expected-state/RNG comparisons |
| Progress graphics | Nine periodic hidden outdoor, input-driven combat, interior, shop, loot-modal and chest captures inspected; coherent world/HUD/house background | Hidden frames do not verify ordinary Mac input or heard media |
| Mac input, audio and long graphical play | Historical owner evidence only | Requires later visible/audible acceptance |

See also: [current work](../agent_comms/CURRENT_WORK.md),
[MM7 playthrough verdict](../.llm-wiki/MM7-Playthrough-Go-No-Go.md),
[source and privacy boundary](../.llm-wiki/Source-and-Privacy-Boundary.md).

## Content recount and source review

The current private executable reports correct two historical public counts: 46
EVT opcode families, and 35 table descriptors (34 text plus one unused binary
chest descriptor), alongside ten binary-table decodes. These supersede the old
47-opcode/36-text-table summary. All fresh decoded outputs equal the prior
private records. Sixty changed loader/map/EVT/graphics/media paths were enumerated;
the private ledger distinguishes inspected consumer changes from full-file
semantics that were not re-proven. All 23 new missing resource literals belong
to MM6 source paths. No new MM7 resource gap was found.

Static framing does not prove the monster-ID operand normalization introduced
by upstream `38b1987e9`. Nine shipped records use that policy. Follow-through
confirmed their normalized IDs match the authored families and one-based runtime
representation. Existing Griffin and Stone City quest tests execute all nine,
including survivor refusal and all-clear rewards. `MM7EventAudit` adds explicit
per-subtype and neighboring-ID discrimination plus the authored no-match rule;
its runtime execution passed in the 23-case focused set. Original-content
missing media and native Strange Temple/SetSprite comparisons also stay open;
no compatibility repair follows from inventory equality alone.

## First repair round — verified and consolidated

The runtime source at `ceb7eb0cb` passed all 23 focused GameTests (18 new audit
cases and five existing scroll regressions), with no failures or skips. Four
MM6 controls passed in separate processes: startup/chest guard, first-map monster
spells, archer projectiles and Goblin King item breaking. All changed C++ files
passed lint. Both temporary MM7 branches are merged into `codex/mm7`; their refs
are retired. The merge introduced no source/test difference from the verified
runtime revision.

| Finding | Repair and regression boundary |
| --- | --- |
| Retaliation targets actor zero instead of the actual attacker | Compare the current candidate ID; nonzero/zero attacker, same-group and inactive controls |
| Indoor summons use horizontal radius as floor-query elevation | Query/check summoner Z; a real indoor destination fails before repair and succeeds after, with ordinary/invalid-sector controls |
| Hour of Power armor reads Shield power | Use its own power and retain the maximum with Stoneskin; seeded hit comparisons ignore unrelated Shield power |
| Rejected scrolls are lost | Restore the source on wait/movement/full-queue rejection, including real deferred messages and item-target use |
| Rejected wand casts spend charges | Charge/destruction follows successful queue admission; accepted casts still spend one charge |
| Escape leaves canceled targeting queued | Release the canceled MM7 queue entry; retain two-step inventory Escape and already-chosen-target resolution |

Nine pre-fix regression cases exposed retaliation, armor, consumable admission
and cancellation defects. A strengthened indoor fixture independently exposed
the summon-floor defect. Initial
fixture compilation and invalid indoor placement errors were corrected before
acceptance. No MM7 save-blocking claim follows from the queue cleanup: the pending-
cast save guard is MM6-only.

One managed checkout was archived. Codex protects this chat's primary checkout
from archival; it is reused for the owner's separate Atlas native-controls round
and will become neutral after consolidation. MM7 continues only on `codex/mm7`
in the main checkout. This preserves the one-continuing-MM7-worktree rule without
removing the protected chat checkout.

The owner also requested lower-priority native Atlas Quit, fullscreen, minimize
and related Mac controls. That separate bounded round is merged, preserving title
routing, helpers and recording. It passed optimized compilation, pure lifecycle,
profile/title isolation and page checks. Native menus, standard shortcuts, Dock
reopen and protected Quit/Close behavior are in the staged candidate. Visible
acceptance and installation remain separate.

## Second repair round and final headless gate

Three further bounded lanes were merged and retired: intended item effects,
environment behavior, and causally justified trace alignment. Together with the
first round they deliver thirteen MM7 repairs. The runtime `src/` and `launcher/`
trees at final gate revision `7e794715f` equal `d4ae53e41`; subsequent fixture and
documentation changes do not require another engine build.

| Finding | Repair and regression boundary |
| --- | --- |
| Composite enchantments omit described damage | Assassins' adds Body damage; Barbarians' adds Water damage. Existing Disarm/AC, expiry and MM6 behavior remain covered. |
| Cloak of the Sheep omits Sleep protection | Functional equipped cloak blocks blockable hostile Sleep; forced Sleep and broken/backpack controls remain unchanged. |
| Elfbane omits elf-slaying | Uses the existing melee elf-slaying damage path; matched-seed elf, unrelated-target and broken-weapon controls pass. |
| Lady's Escort omits its water protection | Protects its wearer from water damage through the existing equipment path; does not activate a party spell, alter movement or grant underwater breathing. |
| 5 AM can reuse a stale sunlight minute | Cache the current minute at night too; real Rest-dialog sunrise, night and daylight controls pass. |
| Non-floor pressure plates lost collision dispatch | MM7 wall/ceiling contacts dispatch without floor/lift retrigger. Forward movement into an authored wall reaches its transition; ceiling/floor classification and three existing lift controls pass. |

The item changes implement described effects. Native-executable parity is unknown
and is not claimed. Historical decompiled and patch evidence supports the
environment repairs. No speculative monster Haste/Day of Protection multiplier
or trainer/mastery rule was invented. See the committed
[item](../agent_comms/handoffs/2026-11-24-codex-mm7-item-effects.md) and
[environment](../agent_comms/handoffs/2026-11-24-codex-mm7-environment-audit.md)
handoffs for source/test boundaries and failure-before/pass-after evidence.

The first broad sweep exposed two trace RNG mismatches and an exhausted Pit Cube
fight bound. A controlled reversal of only the retaliation index made both old
traces pass; restoring the repair reproduced both mismatches. Two independent
retraces were byte-identical and changed only 642 and 30 numeric RNG checkpoints.
Inputs, timing, state checks, paired saves and original independent assertions
were preserved. The Pit fixture retains its authored enemy abilities and party
stats; only its 400-action bound rose to 1,200 after the restored Hour of Power
armor prolonged the fight. These adaptations are test-only and have direct
causal evidence, recorded in the
[trace handoff](../agent_comms/handoffs/2026-11-24-codex-mm7-trace-alignment.md).

The clean final default run passed **759/779**, with exactly **20 expected opt-in
skips**, and zero failures. The complementary five-option run passed **43/44**,
with the one off-only artifact control skipped; all twenty default-skipped cases
passed enabled. The unit run passed **1,125/1,170** with 45 expected private-MM6
fixture skips; complementary existing-fixture runs passed **45/45**, exercising
all 1,170 unit cases. Full `check_style` and changed-file lint passed.

All **28 checkpoint pairs**, fresh **Light**, **Dark** and **war-dark** chains
passed at `7e794715f`: 80 sequential fresh game processes, no failures or skips,
unchanged saved bytes where required, and all 31 newly marked profiles removed
after validation. No release tag was created, moved or implied by these audit
invocations. Four fresh-process MM6 controls passed on the combined repairs.

Two copied owner slots also pass normal-menu primary and corrupt-primary/valid-
backup admission, four successful fresh-process probes. A custom-class slot is
correctly refused with Dragoon disabled and passes when that option alone is
enabled. This is existing admission safety, not a compatibility defect. The
complete owner MM7-Atlas profile tree stayed fingerprint-identical; all five
temporary probe profiles were cleaned. These use the same-source GameTest
harness; the production helper has no probe CLI, so no Release-helper owner-save
admission claim follows.

## Consolidation, candidate and remaining acceptance

MM7 has one continuing branch and checkout: `codex/mm7` in the main repository.
All temporary MM7 refs were merged and retired; all removable temporary managed
checkouts were archived. The protected chat checkout is clean on neutral
`master`, with no continuing MM7 work. Claude's active MM6 lanes were left alone.
The shared throttle and two-worker full suite were respected; free disk remained
above the 10 GB floor (about 42 GiB at final verification).

Exactly one private Release candidate contains the repaired MM7 helper and native
Atlas controls. Deep strict signatures, arm64/system-only linkage, foreign-title
rejection and byte-identical inherited MM6 files passed. Its build records
distinguish the Release input from the final signed executable and match both
artifacts. Four isolated production-helper replays passed as smoke checks;
replay mode deliberately omits expected-state/RNG comparisons. Detailed behavior
claims come from the strict GameTests. Installed Atlas, owner profiles, saves,
recordings and game-data files remain unchanged. No app cutover or push occurred.

**The headless audit gate passes; full audit acceptance remains open.** Outstanding
work is ordinary Mac input/focus/window commands, audible media, graphical long
play through an ending and an installed-app cutover, plus the named native-parity
and semantic questions. Inventory/parse equality and hidden frames do not close
those rows. Resume from this register and the explicit open questions rather
than rerunning every completed gate without a runtime change.

The trainer discrepancy was explicitly dispositioned against earliest decompiled
`03842a0b1:GUI/GUIWindow.cpp`: GM level 10 and the absence of GM Bodybuilding/
Learning stat rechecks are inherited, while Master admission checks the respective
50-point stats. Current code also demands prior Master. Equipment can later
lower those stats. The reviewed cached patch material supplies no demonstrated
replacement rule. Changing thresholds or adding rechecks is therefore deferred
as a semantic choice, not hidden as a completed native-parity check.
