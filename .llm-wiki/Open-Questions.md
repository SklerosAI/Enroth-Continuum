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
- **Remaining trainer/mastery intent.** Teacher text and uniform level-10 admission disagree; added stat gates would change native eligibility. Native admission and Archer/Warrior Mage Disarm caps are corroborated below; manual wording and authorial intent remain separate.
- **Zombie appearance — resolved.** Potion, event/Lua and defeat clears now restore original face, voice ID and loaded portrait. Seven failure-first cases plus existing controls pass; Divine Intervention still retains Zombie.
- **Original-content dispositions.** SetSprite's missing-name/null assignment matches the owner engine statically; the invalid-house script is dormant/unbound. No invented alias or house repair. See the [native/risk register](../project/MM7_NATIVE_RULE_DISPOSITIONS_2026-11-25.md).
- **Trainer admission — native corroboration resolved.** Reviewed owner-native dispatch matches Master level 7/prior Expert plus the respective Endurance/Intelligence 50 checks and GM level 10/prior Master without another Bodybuilding/Learning stat check. Item bonuses contribute to those base-stat getters. The earliest decompile omitted prior Master; no new eligibility repair is justified. Description/manual intent remains separate, without native execution or whole-function equivalence claims.
- **Archer/Warrior Mage Disarm caps — native corroboration resolved.** The complete earliest class/skill mastery table matches the owner's executable, and the actual trainer consumer reads that table for requested mastery. Both Novice caps match current `mm7_data.cpp`; manual wording/authorial intent remains a separate question. No native execution or broader rule equivalence is claimed.
- **Item omissions — resolved headlessly.** Assassins'/Barbarians' damage, Sheep Sleep protection, Elfbane melee elf-slaying and Lady's Escort wearer-only water-damage exemption are implemented and regression-tested. Native-executable parity is unknown. Lady's Escort does not grant underwater breathing or a party spell. See [MM7 Combat Audit Fixes](MM7-Combat-Audit-Fixes.md).
- **Upstream risk review.** Inventory #2068 remains unreproduced; #1560 distinguishes an earlier crash from localized malformed data; #2276 now has bounded actual-input/timer and hidden-render coverage, not an exact reporter reproduction. See the [dispositions](../project/MM7_NATIVE_RULE_DISPOSITIONS_2026-11-25.md).
- **Source-owned dependency cutover — component milestone resolved.** Installed `abc24bdafc65` is a fresh
  complete tracked-source archive using the unchanged validated nine-archive/23-notice unit. Exact final
  build/test/durability/owner/helper/render/install checks pass; there is no current overlay exception. A fresh
  current wrapper end-to-end run, ordinary shared CMake defaults and optional public distribution review remain
  separate. See the [milestone](../project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md).
- **Telekinesis event recipient — resolved intentionally.** Explicit MM7 caster context corrects the inherited
  active-member switch after picker recovery; seven failure-first regressions and final recipient/target/MM6
  controls pass. Recovery/admission and chest/disarm boundaries remain unchanged. This is an intended
  improvement, not native-parity restoration.
- **Main-hand spear replacement — resolved intentionally.** Destination-aware MM7 replacement permits a held
  sword/dagger to replace a low-mastery spear while preserving actual offhand restrictions and item
  conservation. Three failure-first regressions and controls pass; the native engine has the same old guard.
- **Monster preference count — accepted metadata.** The parsed/saved field remains preserved; bounded
  native/source consumer review supports current targeting and distinguishes the separate shot-multiplicity
  field. No new fanout is justified; whole-program alias proof and authorial intent are not claimed.
- **Map-render breadth and one fallback query.** All 76 frames are reviewed. Twenty-one warnings match original
  spawn coordinates, three match decoration-light coordinates/renderer code, and the zero-placeholder hypothesis
  is rejected; one fractional probe-51 fallback-sector lookup remains unattributed. No repair is established.
  Probe 12's authored Archibald NPC Exit dialogue obscures the world; normal Escape/two ticks or goToGame can
  dismiss it through a small test-only capture hook, not yet implemented. Some starts are dark/close; no
  all-room/world or physical-input claim follows. See the [diagnostic
  disposition](../project/MM7_NATIVE_RULE_DISPOSITIONS_2026-11-25.md#capture-diagnostic-disposition).
- **Capture warnings — statically explained.** Empty optional sound data and a deliberate seasonal null-sprite sentinel account for the reviewed messages; no replacement asset or playability repair is justified. Exact emitting stacks and audible/native expectations are not claimed. See the [diagnostic disposition](../project/MM7_NATIVE_RULE_DISPOSITIONS_2026-11-25.md#capture-diagnostic-disposition).
- **In-game mod panel.** A read-only panel of the Atlas launch options is on the owner's backlog.
- **Capture tour follow-ups — reviewed.** The loot-status overlay and capture placement/opacity problems are fixed; seasons, the unique vampire name and the two hireling portrait omissions are explained by current data/options/policy. The earlier white-area description and missing-entrance capture limitation are superseded by [MM7 Capture Follow-ups](MM7-Capture-Followups.md). Original-executable parity and broader visible gameplay remain open.
- **Lloyd's Beacon scroll slots — resolved.** `fbca6c44e` uses the scroll's mastery for all five slots, with a None/Novice/Expert-reader regression. See [MM7 Capture Follow-ups](MM7-Capture-Followups.md).

## Cross-title questions

- **Agent play and observation.** Once a title passes its gameplay and save gates, what can a controller use to act, observe and recover without changing hidden state or another title's profile? Today's screenshot, input and trace hooks are test-only, not an external interface. See the [knowledge and control contract](Agent-Play-Knowledge-and-Control-Contract.md) and the [roadmap](Agent-Play-and-Observation-Roadmap.md).
- **MM8.** No MM8 engine adapter exists. The Atlas detects staged MM8 data and offers no Play action.
- **Doc layouts.** `claude/mm6` keeps its docs in `docs/`, `codex/mm7` in `.llm-wiki/`, `project/` and `agent_comms/`. They are reconciled when the branches next meet on `master`.

See also: [Agent Handoff](Agent-Handoff.md), [Campaign Status](Campaign-Status.md), [Source and Privacy Boundary](Source-and-Privacy-Boundary.md).
