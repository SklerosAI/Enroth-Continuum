---
type: synthesis
up: "[[Campaign-Status]]"
related: ["[[Agent-Handoff]]", "[[MM7-Combat-Audit-Fixes]]", "[[MM7-Offscreen-Frame-Capture]]"]
tags: [mm7, audit, headless, acceptance]
---

# MM7 Final Audit

The owner started the full MM7 audit on November 24, concurrently with Claude's MM6 completion work.

The [active round register](../project/MM7_FINAL_AUDIT_2026-11-24.md) records scopes,
verification and gaps. It supersedes the earlier deferred audit start while retaining
the [full checklist](../project/MM7_AUDIT_CHECKLIST.md) as the acceptance contract.
The owner requires fully headless work and periodic hidden graphic captures, and
is unavailable for permissions. Visible input, heard media and a graphical campaign
through an ending remain separate acceptance work.

Initial accounting found one continuing checkout per title. Two temporary MM7 lanes
now cover bounded actor and cast-admission repairs, each limited to three major
thrusts before integration and retirement. Only the main MM7 build directory is
used. The machine-wide build throttle remains two slots with three jobs each;
MM7's full test sweep explicitly uses two workers while Claude is active. The
sequential checkpoint gate retains its fresh-process guarantee.

Private baseline identities and evidence stay under ignored
`local-game-data/mm7/audit-2026-11-24/`. First-outdoor, input-driven combat and shop
frames were captured and inspected through the hidden OpenGL diagnostic. World,
HUD, combat status and the house movie background rendered; no visible game was
launched. The installed app, owner saves and MM6 checkout were untouched.

Use direct title-locked capture invocations. The owner-local shared capture helpers
can select another lane's binary and prune images across title folders; the audit
uses its own MM7-only private capture directory and requires test success.

See also: [Agent Handoff](Agent-Handoff.md), [Current Delivery Order](Current-Delivery-Order.md),
[MM7 Offscreen Frame Capture](MM7-Offscreen-Frame-Capture.md),
[Source and Privacy Boundary](Source-and-Privacy-Boundary.md).

## First repair round

Runtime source `ceb7eb0cb` passed 23 focused GameTests (18 new audit cases and five
existing scroll cases) and four MM6 controls in fresh processes. Six demonstrated
repairs cover retaliation IDs, indoor summon elevation, Hour of Power armor,
rejected scroll/wand admission and canceled targeting left queued. Regressions
failed before repair and passed afterward; controls preserve accepted casts,
source counts and title boundaries. Changed C++ lint passed.

Both temporary MM7 branches were merged and retired. The final merge changed no
runtime or test source from the verified revision. One checkout was archived;
the protected primary chat checkout is reused for a separate Atlas native-controls
round and will remain neutral afterward. MM7 continues on `codex/mm7` in the main
checkout. Broader rule findings, the consolidated full suite, both campaign chains
and durable-save sweep remain pending; no complete-audit claim follows.

Seven hidden frames now cover outdoor, combat, interior, house, loot-modal and
chest scenes. All seven were inspected, including the repaired-source combat/chest
pair. The installed app and owner saves remain
unchanged. See the [round register](../project/MM7_FINAL_AUDIT_2026-11-24.md).

The owner-requested [Atlas native controls](Atlas-Native-Controls.md) are implemented, compiled and headlessly tested; visible/native acceptance and app cutover remain open.
