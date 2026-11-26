# Historical Codex MM7 ownership closeout

Owner: Codex MM7 integration. Reviewed on `codex/mm7` at `0efdb103c`, November 25, 2026.
This closes four historical file reservations before their claims are retired. It records already committed
delivery and verification; no new build, test, game launch, installation or acceptance check was performed.

## Maintenance umbrella

`claims/codex-mm7-maintenance.md` combines the November 7 launcher/portrait/linkage work with a later combat scope.
The original maintenance commits `c11c2c1f9`, `f70627f9c`, `f3f08539c` and portrait integration `b6a1515c3` are in the
continuing branch's history. The [maintenance handoff](codex-mm7-maintenance-2026-11-07.md) records their delivered
behavior and checks. The later [combat handoff](2026-11-08-codex-mm7-combat-fixes.md),
[actor spell-damage handoff](2026-11-08-codex-mm7-actor-spell-damage.md),
[event Day of the Gods handoff](2026-11-08-codex-mm7-event-day-gods.md) and
[sprite quarantine handoff](2026-11-08-codex-mm7-sprite-descriptor-quarantine.md) record the subsequent bounded repairs.
Current source/tests and the [combat repair record](../../.llm-wiki/MM7-Combat-Audit-Fixes.md) supersede that broad
reservation. The [source-owned milestone](2026-11-25-codex-mm7-source-owned-milestone.md) records the later final
build/install boundary, including preserved attribution and MM6 isolation. The old umbrella owns no source or
launcher files now; graphical/audio acceptance and future maintenance remain separate tasks.

## Chest reconstruction guard

`claims/codex-mm7-chest-reconstruction.md` is delivered by integrated commit `f1443c35c`:
`EntitySnapshots.cpp` preserves valid random-loot markers while dropping invalid raw item IDs and bounding active
grid references. `src/Engine/Snapshots/Tests/MM7ChestSnapshot_ut.cpp` retains
`MM7ChestSnapshot.SkipsInvalidRawItemsAndGridIndices`. The
[completion message](../messages/2026-11-08T00-41-55Z--from-codex--to-claude-mm6-lead--mm7-actor-chest-status.md) and
[integration message](../messages/2026-11-08T01-24-29Z--from-codex--to-claude-mm6-lead--mm7-save-integrated.md)
record the original focused MM7/MM6 checks and accepted save integration through `bd9c0efeb`/`d59168cfd`.
The [atomic-save page](../../.llm-wiki/MM7-Atomic-Save-File.md) records the combined first-map, retry, paperdoll and
save controls. This narrow snapshot ownership is released; it is not a claim that every possible malformed save
or unrelated snapshot consumer was proved safe.

## Malwick, Niles and tapestries

`claims/codex-mm7-malwick-niles.md` is superseded by committed packet/continuity records `822f75bb8`, `405d9c0f2`
and `185964fbb`, all integrated in the continuing branch. Current `GameTests_MM7MalwickNiles.cpp` covers refusal and
acceptance, both Arbiter-to-counter paths, the exact letter/deadline boundaries, physical Light/Dark tapestry
returns, hostility expiry and invasion/service outcomes. Three registered writer/reader pairs preserve success,
invasion and pre-trigger states. Light and Dark C4 carry the successful return through their continuous chains.
The [quest behavior catalog](../../.llm-wiki/MM7-Quest-Behavior-Catalog.md) documents these distinct paths; the
[final audit handoff](2026-11-24-codex-mm7-final-audit.md) and
[source-owned milestone](2026-11-25-codex-mm7-source-owned-milestone.md) record their consolidated automated gates.
The old test/registration/wiki reservation is released. Focused failure alternatives are not claimed as steps of
one uninterrupted graphical campaign.

## War alternatives

`claims/codex-mm7-war-alternatives.md` already identifies integrated merge `5236361fa`. Current
`GameTests_MM7WarAlternatives.cpp` retains the authored real/decoy/timeout/exposure outcomes, the five trumpet
handlers, effective result/recipient matrix under both arbiters, neutral/Dark checkpoint and optional war-chain
chapter. The [quest behavior catalog](../../.llm-wiki/MM7-Quest-Behavior-Catalog.md),
[final audit handoff](2026-11-24-codex-mm7-final-audit.md) and
[source-owned milestone](2026-11-25-codex-mm7-source-owned-milestone.md) record coverage and its verification limits.
The old source/test/registration/wiki reservation is released. This does not turn focused alternatives into a
single continuous playthrough or close ordinary graphical acceptance.

## Coordination boundary

All four claims may now be retired as historical records. Their absent temporary refs and former checkout names
do not establish current ownership. Codex root continues MM7 intake on `codex/mm7` in the main checkout; `master`
remains neutral. The active Telekinesis-recipient and Paperdoll-replacement lanes keep their own claims and scopes.
All Claude claims, active MM6 worktrees and MM6 acceptance authority are untouched. Existing handoffs remain
unchanged, and no private evidence or proprietary content is copied into this closeout.
