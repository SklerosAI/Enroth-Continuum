---
type: analysis
up: "[[Agent-Handoff]]"
derived_from: ["[[Campaign-Status]]", "[[Runtime-Isolation]]", "[[MM7-Combat-Audit-Fixes]]"]
tags: [mm7, mm8, gaps, handoff]
---

# Open Questions

Open MM7 and cross-title questions. MM6 open questions live in `docs/open-questions.md` on `claude/mm6`.

## MM7 open questions — 2026-11-23

- **Full audit acceptance.** The owner started the [headless audit](MM7-Final-Audit.md) on November 24 alongside MM6 completion. Visible/audible checks and native-parity disputes remain open.
- **Strange Temple exit.** Event 501 carries an out-of-bounds Harmondale X, so the engine loads the map but skips the placement. A private native trace of the settled position decides between clamping, travel handling or no change. `MM7StrangeTemple` pins today's bounded landing.
- **5:00 AM sunlight.** MM7 keeps the `UpdateSunlightVectors` minute check that MM6 fixed behind `fix_sunrise_light` on `claude/mm6`. `src/Engine/Graphics/Outdoor.cpp`.
- **Wall pressure plates.** Original MM7 fires a pressure plate the party runs into. Upstream's fix for #2244 dropped wall plates along with the lift retrigger, and MM7 keeps upstream's behaviour.
- **Scroll targeting exits — resolved headlessly.** Queue rejection retains scrolls, Escape frees canceled casts, and attack/pass/steal behavior has direct regression coverage; see [MM7 Scroll Cancellation](MM7-Scroll-Cancel.md).
- **2026-11-07 audit defects still open.** Successfully admitted wand failure timing, Monster Haste and Day of Protection effects, the Assassins' and Barbarians' enchantments, artifacts 530, 531 and 536 (Sleep, elf-slaying and water walking), two grandmaster teacher requirements and the Disarm Trap caps. The November 24 round repaired Hour of Power, retaliation, indoor summoning and rejected consumables. See [MM7 Combat Audit Fixes](MM7-Combat-Audit-Fixes.md).
- **Upstream issues without a fork fix.** #2068, #1560 and #2276, among others listed in the audit results.
- **In-game mod panel.** A read-only panel of the Atlas launch options is on the owner's backlog.
- **Capture tour follow-ups — reviewed.** The loot-status overlay and capture placement/opacity problems are fixed; seasons, the unique vampire name and the two hireling portrait omissions are explained by current data/options/policy. The earlier white-area description and missing-entrance capture limitation are superseded by [MM7 Capture Follow-ups](MM7-Capture-Followups.md). Original-executable parity and broader visible gameplay remain open.
- **Lloyd's Beacon scroll slots — resolved.** `fbca6c44e` uses the scroll's mastery for all five slots, with a None/Novice/Expert-reader regression. See [MM7 Capture Follow-ups](MM7-Capture-Followups.md).

## Cross-title questions

- **Agent play and observation.** Once a title passes its gameplay and save gates, what can a controller use to act, observe and recover without changing hidden state or another title's profile? Today's screenshot, input and trace hooks are test-only, not an external interface. See the [knowledge and control contract](Agent-Play-Knowledge-and-Control-Contract.md) and the [roadmap](Agent-Play-and-Observation-Roadmap.md).
- **MM8.** No MM8 engine adapter exists. The Atlas detects staged MM8 data and offers no Play action.
- **Doc layouts.** `claude/mm6` keeps its docs in `docs/`, `codex/mm7` in `.llm-wiki/`, `project/` and `agent_comms/`. They are reconciled when the branches next meet on `master`.

See also: [Agent Handoff](Agent-Handoff.md), [Campaign Status](Campaign-Status.md), [Source and Privacy Boundary](Source-and-Privacy-Boundary.md).
