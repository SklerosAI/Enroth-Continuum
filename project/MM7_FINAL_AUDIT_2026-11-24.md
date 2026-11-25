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
| Spell/item/character/monster rules | Prior A2 catalog reused; current open findings triaged against source | Proven implementation inconsistencies repaired first; native parity disputes remain explicit |
| Default and enabled mods | Baseline suite running with two workers | Consolidated candidate sweep and complementary opt-in coverage |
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
its runtime execution is pending the central build. Original-content
missing media and native Strange Temple/SetSprite comparisons also stay open;
no compatibility repair follows from inventory equality alone.
