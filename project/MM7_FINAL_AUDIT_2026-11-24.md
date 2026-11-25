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
| Maps, EVT, resources and campaign graph | 76 bases and 76 deltas decode exactly; 77 scripts/16,699 records/46 opcode families; no framing/jump/map/movie-target errors; 186 apparent topic gaps resolve to built-ins; prior 15-gate/27-promotion graph reproduced | Nine monster-ID checks are consistent and exercised by existing quest routes; explicit subtype/neighbor regression added, execution pending; native placement/sprite parity, invalid house and original media anomalies remain open |
| Spell/item/character/monster rules | Six proven implementation inconsistencies repaired; 23 focused cases pass and four separate-process MM6 controls pass | Remaining effect/environment findings under evidence review; native parity disputes remain explicit |
| Default and enabled mods | Broad pre-fix baseline stopped after 23 cases to conserve resources; no pass claimed | One consolidated final candidate sweep and complementary opt-in coverage |
| Save durability and campaign | Existing 28 checkpoint pairs and both C0-C7 chains available | Rerun consolidated candidate after admission/combat changes |
| Progress graphics | Hidden first-outdoor, input-driven combat and shop captures generated and inspected; coherent world/HUD/status/house background | Repeat after meaningful integrations |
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
and related Mac controls. That is a separate bounded round, preserving title
routing, helpers and recording. No visible launch or installation is authorized
by this report; the work remains headless.
