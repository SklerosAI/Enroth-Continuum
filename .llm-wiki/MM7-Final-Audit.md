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

Initial accounting found one continuing checkout per title. Bounded actor,
cast-admission, item, environment, launcher and trace lanes are now consolidated;
each had at most three major thrusts before integration and retirement. MM7 has
one continuing branch/worktree, `codex/mm7` in the main checkout. One protected
chat checkout is clean on neutral `master`; all other temporary Codex checkouts
are archived and temporary refs retired. Claude's MM6 lanes were untouched.
The machine-wide build throttle remains two slots with three jobs each;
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
the protected primary chat checkout was reused for bounded follow-ups and is now
neutral. The final results below supersede this first-round pending-gate state.

Nine hidden frames now cover outdoor, combat, interior, house, loot-modal and
chest scenes. All nine were inspected, including the repaired-source combat/chest
pair and final outdoor/shop stock. The installed app and owner saves remain
unchanged. See the [round register](../project/MM7_FINAL_AUDIT_2026-11-24.md).

The owner-requested [Atlas native controls](Atlas-Native-Controls.md) are implemented, compiled and headlessly tested; visible/native acceptance and app cutover remain open.

## Final headless result

At `7e794715f`, the runtime and launcher trees equal `d4ae53e41`. Thirteen repairs
cover the six first-round findings plus missing composite-enchantment damage,
three artifact effects, stale sunrise lighting and wall/ceiling pressure plates.
All 36 focused cases and four fresh-process MM6 controls passed. Item repairs
implement described effects; they do not claim native-executable parity.

The final default sweep passed 759 with 20 expected opt-in skips. The complementary
five-option run passed 43 with one expected off-only skip and exercised all twenty
default-skipped cases. All 1,170 unit cases passed across default (1,125 pass,
45 private-fixture skips) and complementary (45 pass) runs. Full style checks pass.

All 28 save/load pairs and three fresh C0-C7 chains (Light, Dark, war-dark) passed:
80 fresh processes, zero failures/skips, required save-byte stability and 31 new
profiles cleaned after validation. The two retaliation-sensitive traces were
causally aligned with only numeric RNG checkpoints changed; original input,
timing, state assertions and paired save fixtures remain unchanged.

One private Release Atlas/MM7 candidate passes deep strict signatures, arm64 and
system linkage, title locks, inherited-MM6 identity and four bounded production
replay smoke checks. Final fingerprints confirm installed app, profiles and
recordings unchanged. No install, push or tag operation occurred.

**Headless gate: PASS. Full audit: open.** Ordinary Mac input and window commands,
heard media, graphical long play and cutover remain unverified. Native Strange
Temple/SetSprite behavior, monster-buff effects, trainer/mastery disputes and
original-content anomalies retain named evidence gaps. See the
[round register](../project/MM7_FINAL_AUDIT_2026-11-24.md) and
[open questions](Open-Questions.md); do not interpret parse counts as complete
per-ID semantic validation.
