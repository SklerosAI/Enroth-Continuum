---
type: synthesis
up: "[[Agent-Handoff]]"
derived_from: ["[[Campaign-Status]]", "[[Runtime-Isolation]]", "[[MM7-Combat-Audit-Fixes]]"]
tags: [mm7, mm8, gaps, handoff]
---

# Open Questions

Open MM7 and cross-title questions. MM6 open questions live in `docs/open-questions.md` on `claude/mm6`.

## MM7 open questions — 2026-11-25

- **Full audit acceptance.** The owner started the [headless audit](MM7-Final-Audit.md) on November 24 alongside MM6 completion. Visible/audible checks and native-parity disputes remain open.
- **Strange Temple exit.** Event 501 carries an out-of-bounds Harmondale X, so the engine loads the map but skips the placement. A private native trace of the settled position decides between clamping, travel handling or no change. `MM7StrangeTemple` pins today's bounded landing.
- **5:00 AM sunlight — resolved headlessly.** MM7 now caches the minute at night too; Rest-dialog sunrise and daylight/night controls pass.
- **Wall pressure plates — resolved headlessly.** Non-floor collision events are restored with a shipped-wall movement/transition test, ceiling/floor classification and existing lift controls.
- **Scroll targeting exits — resolved headlessly.** Queue rejection retains scrolls, Escape frees canceled casts, and attack/pass/steal behavior has direct regression coverage; see [MM7 Scroll Cancellation](MM7-Scroll-Cancel.md).
- **Admitted wands — resolved contract.** Owner-native static ordering and eight acceptance scenarios support one charge per admitted attack, including no-target or immunity; no refund rule is justified. This differs from repaired queue-rejection loss.
- **Monster-buff disposition.** Owner-native reviewed melee/turn recovery and resistance match the existing Slow/Hour of Power consumers. Preserve inherited behavior; authorial intent and unreviewed dynamic interactions remain uncertain.
- **Remaining trainer/mastery comparisons.** Teacher text and uniform level-10 admission disagree; added stat gates would change inherited eligibility. Archer/Warrior Mage Disarm caps remain a named reference dispute.
- **Zombie appearance — resolved.** Potion, event/Lua and defeat clears now restore original face, voice ID and loaded portrait. Seven failure-first cases plus existing controls pass; Divine Intervention still retains Zombie.
- **Original-content dispositions.** SetSprite's missing-name/null assignment matches the owner engine statically; the invalid-house script is dormant/unbound. No invented alias or house repair. See the [native/risk register](../project/MM7_NATIVE_RULE_DISPOSITIONS_2026-11-25.md).
- **Trainer disposition.** Earliest `03842a0b1:GUI/GUIWindow.cpp` already uses GM level 10 (2879–2883), checks Endurance 50 for Master Bodybuilding (3039–3046) and Intelligence 50 for Master Learning (3093–3100), and has no corresponding GM stat recheck. Current `NPCTopics.cpp` preserves those thresholds and additionally requires prior Master; equipment can later lower the qualifying stats. The reviewed cached patch sources contain no corresponding correction, which is limited absence of evidence. This is an inherited description/admission discrepancy, not a demonstrated new fork defect. Lowering the level or adding GM stat rechecks awaits stronger native evidence; complete function equivalence is not claimed.
- **Item omissions — resolved headlessly.** Assassins'/Barbarians' damage, Sheep Sleep protection, Elfbane melee elf-slaying and Lady's Escort wearer-only water-damage exemption are implemented and regression-tested. Native-executable parity is unknown. Lady's Escort does not grant underwater breathing or a party spell. See [MM7 Combat Audit Fixes](MM7-Combat-Audit-Fixes.md).
- **Upstream risk review.** Inventory #2068 remains unreproduced; #1560 distinguishes an earlier crash from localized malformed data; #2276 now has bounded actual-input/timer and hidden-render coverage, not an exact reporter reproduction. See the [dispositions](../project/MM7_NATIVE_RULE_DISPOSITIONS_2026-11-25.md).
- **Source-owned dependency cutover.** Required eventual finish line remains open; the installed `c78514742` uses cached media libraries. The [source-autonomy packet](MM7-Self-Contained-Source.md) distinguishes this from optional public distribution review.
- **In-game mod panel.** A read-only panel of the Atlas launch options is on the owner's backlog.
- **Capture tour follow-ups — reviewed.** The loot-status overlay and capture placement/opacity problems are fixed; seasons, the unique vampire name and the two hireling portrait omissions are explained by current data/options/policy. The earlier white-area description and missing-entrance capture limitation are superseded by [MM7 Capture Follow-ups](MM7-Capture-Followups.md). Original-executable parity and broader visible gameplay remain open.
- **Lloyd's Beacon scroll slots — resolved.** `fbca6c44e` uses the scroll's mastery for all five slots, with a None/Novice/Expert-reader regression. See [MM7 Capture Follow-ups](MM7-Capture-Followups.md).

## Cross-title questions

- **Agent play and observation.** Once a title passes its gameplay and save gates, what can a controller use to act, observe and recover without changing hidden state or another title's profile? Today's screenshot, input and trace hooks are test-only, not an external interface. See the [knowledge and control contract](Agent-Play-Knowledge-and-Control-Contract.md) and the [roadmap](Agent-Play-and-Observation-Roadmap.md).
- **MM8.** No MM8 engine adapter exists. The Atlas detects staged MM8 data and offers no Play action.
- **Doc layouts.** `claude/mm6` keeps its docs in `docs/`, `codex/mm7` in `.llm-wiki/`, `project/` and `agent_comms/`. They are reconciled when the branches next meet on `master`.

See also: [Agent Handoff](Agent-Handoff.md), [Campaign Status](Campaign-Status.md), [Source and Privacy Boundary](Source-and-Privacy-Boundary.md).
