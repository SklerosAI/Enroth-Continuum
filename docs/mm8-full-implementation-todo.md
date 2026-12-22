# MM8 full implementation to-do

The complete implementation and acceptance checklist for the original MM8 campaign, durable local saves, required
mods, future custom characters and Apple Silicon delivery.

## Scope and checkpoint

Dated checkpoint paragraphs below are historical. Current installed scope belongs to [MM8 status](mm8-status.md).
The 2026-12-07 planning revision authorizes no execution. The December 12 owner-directed development rounds
supersede that pause and close only requirements with their named evidence, without changing fixed IDs.

Historical accounting checkpoint: December 4, 2026. Current scope and remaining gates live on the MM8 status page. This checklist records the complete delivery
scope and keeps source progress separate from final campaign and installed acceptance.

The source integrates native Arcomage progress, the session/profile/menu bridge, trainer/Arena services, full-word
currency and configured-recruit admission on `codex/mm8`. The class-ownership checkpoint at `269a0de93` records copied
catalogs, strict authoring, live form-driven factories/rules/UI, exact promotions and complete class-state persistence.
Separate processes verify class promotion, inactive bodies, changed defaults and incompatible-provider refusal.

The combined checkpoint at `f1398f30c` verifies empty fixed event targets, real native promotion input with 1–5
members, and NPC provenance through ordinary and owned paused/resumed dialogue. The `9b218de00` checkpoint adds
native InputString questions, selected NPC definition ownership and separate-process riddle save continuation.
The `3532d0c60` checkpoint adds the native event cannonball, actual sprite rendering and fresh-process in-flight saves.
The `d9f0975ae` checkpoint connects copied scoped promotion bindings and whole-route preflight/publication to actual
native quest input, feedback and visible custom-form sheets. `4ca9842b6` adds the authored quest's separate-process
save/follow-up/reload journey and required-provider refusals. The `723449ccc` checkpoint verifies ordinary class-pack
startup, Inn admission/services and fresh-process quest continuation; `181450d15` closes its regular MM8 test round.
The native Lich correction at `5d85ff67a` adds exact Set/Add semantics, actual original initial/follow-up input,
callback/continuation guards and fresh-process native-field durability.
The Cleric pack checkpoint at `9428789f7` adds a second sealed custom promotion family and native item-removal
priority. Its fresh-process journey and the corrected custom-title display pass. The earlier regular MM8 checkpoint
is `f36ab1a61`.
The Troll pack checkpoint at `cfc4f182c` adds a third sealed family with distinct initial/follow-up residents and
ordinary-file continuation. A single-frame room playback repair and hidden recruit-offer capture pass at
`861a9b907`. The Minotaur checkpoint at `7e0547ea6` adds ordered dual-item rewards, terminal cleanup and completion
publication. Periodic unit/MM8 coverage, a hidden sheet and ordinary-file fresh-process continuation pass with the
reference-gate distinction recorded on the status page. The Vampire checkpoint adds four distinct item-presence
outcomes, shared active/visibility ownership and ordinary-file continuation at `2ef5cb3a9`. The
[status page](mm8-status.md#relocated-knight-promotion-packs) owns current executed checks and acceptance boundaries.
The Dragon checkpoint adds all three native resident sites, six explicit bindings, certificate/story continuation
and ordinary-file persistence of both relocated states. The selected NPC-news owner admits future authored news
without harvesting current group values.
The Dark Elf checkpoint at `53e84ae3a` adds the original rescued street reward, two completion flags, a distinct
house follow-up and ordinary-file save/relaunch continuation.
The Lich checkpoint at `fab32f32f` completes the remaining native promotion family adapter with exact jar branches,
native transformation fencing and ordinary-file fresh-process durability. The Knight checkpoint at `c46a77d98`
adds all relocated scenes and the independent substitute's follow-up, with seven explicit bindings, ordinary-file
continuation and preserved authority for existing original-pair packs. CUSTOM-40's binding gate is complete.
Explicit registered starting forms now pass creation and ordinary-file continuation, closing CUSTOM-42 with native appearances.

Required recruit content now has a distinct compatibility refusal, so a missing provider cannot silently select an
older native-only backup. Periodic unit/MM8 checks and fresh-process recruit-admission controls cover the completed
checkpoint. Current source and completed receipts outrank older planning statements. The installed preview remains
unchanged.

The December 3 provider checkpoint at `2390b1e78` verifies spent-decoration restoration, native books and spell
sources, travel books and representative actor rules. It passes 4,085 regular/configured test executions and fifteen
fresh-process phases. BOOK-02/03 close; broader travel/combat rows below remain open.

Keep six verdicts separate: vanilla system coverage, port-produced save durability, original native-save
compatibility, campaign completion, installed Mac acceptance, and requested mods/custom-character delivery. A parser,
title screen, partial map, selected spell test or successful save pair closes only its named boundary.

This checklist follows the source-linked system and acceptance approach in the MM6 playthrough gate and MM7 audit.
Detailed content inventories, exact private fixtures and native-data reports remain local. Public completion
accounting identifies requirements and aggregate coverage without reproducing proprietary tables, maps, scripts or
guide text.

Read alongside [MM8 status](mm8-status.md), the [implementation plan](mm8-implementation-plan.md),
[architecture](mm8-architecture.md), [mods/custom-character requirements](mm8-mods-and-custom-characters.md), [MM6
gate](mm6-playthrough-go-no-go.md) and [MM7 audit](mm7-audit.md).

## Bounded foundations already present

- [x] **BASE-01** Title-owned executable/table readers, archive roles and native ID translation have production code
  and focused controls.
- [x] **BASE-02** Creation, first-map input, basic movement, combat, services, recruitment and native Inn transactions
  have bounded headless coverage.
- [x] **BASE-03** Native retained ownership covers fifty characters and an ordered active party of up to five members.
- [x] **BASE-04** Native character, inventory, Party, NPC, overlay, map, beacon, clock and RNG owners compose a
  guarded session path.
- [x] **BASE-05** Direct saved-world reconstruction restores RNG before callbacks and quarantines a failed
  publication.
- [x] **BASE-06** Atomic .mm8 file transactions and read-only backup selection have failure controls.
- [x] **BASE-07** The staged explicit-profile bridge connects real manual-save, quicksave, autosave and load entry
  points.
- [x] **BASE-08** Three real-profile processes exercise writing, fresh loading/resaving, and another fresh load of the
  retained result.
- [x] **BASE-09** Native save/load artwork, ten visible rows and native Arena identification are wired in the staged
  source.
- [x] **BASE-10** Bounty-board storage/death receipts, arena state/wins and Armageddon stored fields have explicit
  owners.
- [x] **BASE-11** Mapped native unsigned resistance words and MM8 EVT arithmetic/getters have source and focused
  tests.
- [x] **BASE-12** Recruit metadata, instance/definition/version identities and fork claims/traits have stable,
  versioned foundations.
- [x] **BASE-13** The resource bundle owns copied bindings and an optional custom fork context without borrowing
  caller lifetime.
- [x] **BASE-14** A pure date-runtime manager has focused units. Its existence does not enable live date scheduling or
  native-import continuation.
- [x] **BASE-15** Owner-local extraction of the original executable dragon icon exists in build tooling. The final
  rebuilt helper still needs verification.

The resumed working-tree unit and regular MM8 baseline and three native-profile processes pass. Earlier checkpoint
runs also cover sibling titles, internal MM8 fresh-process controls, focused legacy checks, lint and clang-tidy.
These receipts are bounded evidence, with current results owned by the status/testing pages. Installed-candidate
verification and campaign acceptance remain open. Installed apps and owner profiles are unchanged.

## Immediate execution order

Use the [validation plan](mm8-validation-plan.md#priority-hierarchy) for the current dependency order.
The 2026-12-07 [shared plan](remaining-work-plan.md#mm8-remaining-order) refines playable slices and early feedback.
This research-only update starts no work and changes no requirement checkbox. Preserve all fixed IDs and criteria.
Preserve completed class/provider and persistence foundations rather than treating the older milestone order as a
request to rebuild them. Reconcile existing evidence, resolve high-impact owner/loot/source gaps, then take a short
supported input/save journey before expanding finite domains and complete campaign branches. Required mods attach
to their native owners. Original-save compatibility remains a separate branch before final installed acceptance.
This planning order does not close any requirement or authorize execution during a planning-only task.

## December 17 evidence reconciliation

The read-only reconciliation reviews every fixed requirement against current source, existing executed receipts or
an explicit content/process disposition. The [evidence record](mm8-checklist-evidence.md) owns the accepted narrow
contracts and limits. [Current accounting](mm8-status.md#completion-accounting) reports the census. No requirement
wording or denominator changes. No new game execution or installed replacement occurs during this audit.

The later December 17 native-owner and save-boundary checkpoint at `1029176dc` adds sixteen literal contracts.
It preserves all fixed requirement text and denominators. Focused shared controls, native-owner continuation,
save/refusal gates and headless trace-refusal probes pass. Final guarded cross-title regression, enabled MM8
complements, current fresh-process backstops and scoped static checks also pass. The evidence page separates these
narrow closures from final campaign and delivery gates.

The retained historical activation sentence in CUSTOM-30 is superseded by checked CUSTOM-39. CUSTOM-41's historical
selected-profile activation sentence is superseded by the current provider path, while complete appearance-provider
refusal acceptance remains open. These annotations do not change either fixed requirement or its acceptance scope.

## How to close an item

An unchecked item means full acceptance remains open. It can represent missing code, incomplete integration, missing
native evidence or an unverified existing implementation. Review the current source before rewriting anything. Checked
BASE items above describe completed foundations and do not check off the larger requirements below.

Each closure records the source revision, effective fix/mod settings, requirement, source owner, named test or finite
content disposition, artifact identity, evidence mode and remaining limits. Persisted behavior also needs
fresh-process continuation. Keep implementation reasoning in commit messages and current results in the status page.

A safe refusal protects the session but leaves required player-reachable behavior open. Proven unused behavior can
receive a documented disposition. Do not invent compatibility flags for port bugs or turn generic non-exhaustiveness
into an endless test queue. Coverage is exhaustive against the declared catalogs, reachable authored routes and
explicit contracts, rather than every theoretical combination of world states.

## Completion gates

| Gate | Full acceptance requirement | Current boundary |
| --- | --- | --- |
| G0 / P0–P2 | Recognized data, complete consumers and finite content/reference accounting | Reader/catalog foundations exist. Consumer and content closure remains open. |
| G1 / P3 | Correct vanilla creation, classes, retained identity and all recruitment paths | Bounded creation/roster/Inn controls exist. Full family and inactive inspection coverage remains open. |
| G2 / P4 | Ordinary creation, recruit, exploration, fight and service transaction | Headless vertical slices exist. Full graphical/playable verdict remains separate. |
| G3 / P5 | Complete supported save-state ownership and all durable entry points | Guarded port sessions and profile processes pass. General state coverage/native imports remain open. |
| G4 / P6 | Every required vanilla system and reachable event/service behaves correctly | Individual systems have varying bounded coverage. |
| G5 / P7 | Fresh and resumed campaign routes, all authored alternatives and original-save compatibility | Full campaign chains and native continuation are unproven. |
| G6 / P8 | Frozen signed build, Mac input/media/long play and title isolation | Bounded installed opening/save acceptance passes. Full declared scope remains open. |
| G7 / P9 | Required mods, additional custom characters, combinations and durable installed behavior | Identity and selected adapters exist. Full delivery remains open. |

## Checklist navigation

- [1. Finish the current integration transaction](#1-finish-the-current-integration-transaction)
- [2. Native contracts and complete resource accounting](#2-native-contracts-and-complete-resource-accounting)
- [3. Startup, profiles and title isolation](#3-startup-profiles-and-title-isolation)
- [4. Character creation, classes and progression](#4-character-creation-classes-and-progression)
- [5. Native roster, recruitment and the Inn](#5-native-roster-recruitment-and-the-inn)
- [6. Items, equipment, inventory and native loot](#6-items-equipment-inventory-and-native-loot)
- [7. Combat, monsters, conditions and defeat](#7-combat-monsters-conditions-and-defeat)
- [8. Spells, abilities and spell sources](#8-spells-abilities-and-spell-sources)
- [9. World geometry, movement, travel and parked state](#9-world-geometry-movement-travel-and-parked-state)
- [10. Events, variables, timers and continuation](#10-events-variables-timers-and-continuation)
- [11. NPCs, houses, commerce and special services](#11-npcs-houses-commerce-and-special-services)
- [12. Books, automap, journal and side activities](#12-books-automap-journal-and-side-activities)
- [13. Complete session ownership and save entry points](#13-complete-session-ownership-and-save-entry-points)
- [14. Compatibility, malformed inputs and recovery](#14-compatibility-malformed-inputs-and-recovery)
- [15. Interface, rendering and physical input](#15-interface-rendering-and-physical-input)
- [16. Audio, music, movies and presentation](#16-audio-music-movies-and-presentation)
- [17. Full campaign and authored content](#17-full-campaign-and-authored-content)
- [18. GrayFace policy and row-level closure](#18-grayface-policy-and-row-level-closure)
- [19. Additional custom characters and class registration](#19-additional-custom-characters-and-class-registration)
- [20. Enhanced Minotaur](#20-enhanced-minotaur)
- [21. Dragoon](#21-dragoon)
- [22. Fortune's Turn](#22-fortunes-turn)
- [23. All Artifacts, Storage and Three Rings](#23-all-artifacts-storage-and-three-rings)
- [24. Vendor refresh, portraits, armor and mod combinations](#24-vendor-refresh-portraits-armor-and-mod-combinations)
- [25. Atlas, builds, installation and diagnostics](#25-atlas-builds-installation-and-diagnostics)
- [26. Verification discipline and final acceptance](#26-verification-discipline-and-final-acceptance)
- [Execution constraints](#execution-constraints)
- [Deferred work](#separately-deferred-work)
- [GrayFace per-entry ledger](#grayface-per-entry-closure-ledger)

## 1. Finish the current integration transaction

- [x] **INT-01** Review all staged source/test changes and the independent pending documentation changes together.
- [x] **INT-02** Resolve any late source issues with focused controls before another broad run.
- [x] **INT-03** Bind completed results to the actual final source state, including late MM8-only profile/menu guards.
- [x] **INT-04** Repeat the three-process native-profile gate on the final build, without the internal load override.
- [x] **INT-05** Verify ordinary save/load, F5/F9, travel autosave, backup fallback and retained unknown-entry
  behavior remain green.
- [x] **INT-06** Complete any required fix-reverted negative control for the new production routing and preserve its
  bounded receipt.
- [x] **INT-07** Reconcile older status/plan statements that still say there is no MM8 codec or that all source
  sessions are RAM-only.
- [x] **INT-08** Commit the integration and owning documentation without including proprietary data, local logs or
  save fixtures.
- [ ] **INT-09** Rebuild the committed revision and confirm the helper embeds that exact revision.
- [ ] **INT-10** Reapply the original MM8 dragon icon to the final helper and verify icon metadata and strict
  signature.
- [x] **INT-11** Consolidate verified lane work into codex/mm8 and preserve uncommitted/private contents before
  retirement.
- [x] **INT-12** Archive the two temporary MM8 worktrees and retire only integrated or explicitly equivalent temporary
  refs.
- [x] **INT-13** Leave one continuing MM8 branch/worktree at round end while preserving MM6/MM7 worktrees and reserved
  refs.
- [x] **INT-14** Record the final bounded verdict and the still-open campaign, native-import, mod and installed gates.

Source and existing controls: [status](mm8-status.md), [agent workflow](agent-workflow.md), [testing](testing.md),
[session bridge](../src/Engine/MM8/MM8SessionPersistence.cpp).

## 2. Native contracts and complete resource accounting

- [ ] **DATA-01** Complete a finite private ledger of native catalogs, consumers and reachable content, with
  evidence-backed unused dispositions.
- [x] **DATA-02** Recognize supported original executable variants and reject launcher stubs, foreign titles and
  unsupported relinks clearly.
- [x] **DATA-03** Keep native-to-engine class, skill, spell, item, monster, house, map, NPC and frame identities
  explicit at boundaries.
- [ ] **DATA-04** Verify every consumed text/binary table field, count, signedness, flag, index and trailing-data
  policy.
- [x] **DATA-05** Document and test template IDs versus retained character IDs, including the fifty-record native
  boundary.
- [ ] **DATA-06** Complete all required language/archive consumers, long-name handling, payload headers and strict
  collision behavior.
- [ ] **DATA-07** Verify every required bitmap, texture, sprite, font, palette, sound and movie reference reaches the
  correct MM8 provider.
- [ ] **DATA-08** Distinguish source format compatibility, decoded field meaning and actual runtime behavior in each
  catalog disposition.
- [x] **DATA-09** Validate cross-references against independently selected definitions, never values observed in the
  incoming save or live state.
- [x] **DATA-10** Keep copied resource generations coherent across archive bytes, map metadata, inventory footprints,
  NPC domains and entity definitions.
- [x] **DATA-11** Define explicit resource/mod reload behavior and rebuild frozen contexts when definitions change.
- [ ] **DATA-12** Audit every remaining MM7 map, enum, table, localization and resource-name assumption reached by
  MM8.
- [ ] **DATA-13** Verify optional overlays/data corrections preserve recognized original input and leave unknown
  modified input intact.
- [ ] **DATA-14** Keep proprietary decoded inventories and per-record results out of Git, docs, issues and messages.

Source and existing controls: [data/rules](mm8-data-and-rules.md),
[resources](../src/Engine/Resources/ResourceManager.cpp),
[serialization](../src/Engine/Snapshots/TableSerialization.cpp), [owned
bundle](../src/Engine/MM8/MM8SessionResources.h).

## 3. Startup, profiles and title isolation

- [x] **BOOT-01** Verify the title-locked MM8 helper accepts only MM8 and uses the intended data provenance.
- [x] **BOOT-02** Verify explicit persistent-profile launch and no-profile RAM preview behave as documented.
- [ ] **BOOT-03** Complete the normal startup policy for the finished runtime without mislabeling a preview as a
  completed campaign.
- [x] **BOOT-04** Keep MM8 profiles, saves, configuration, logs, mods and recording settings separate from MM6/MM7.
- [x] **BOOT-05** Reject wrong or unsupported profile markers before configuration or log writes.
- [x] **BOOT-06** Reject profile/data-tree overlap and game-data directories before creating a marker or
  configuration.
- [x] **BOOT-07** Keep the user filesystem and atomic writer on the same canonical native profile root.
- [x] **BOOT-08** Reject unsafe root, saves, config, marker, log and slot endpoints without changing unrelated files.
- [x] **BOOT-09** Verify missing, unreadable, removed, changed and malformed profile endpoints produce a useful
  refusal.
- [x] **BOOT-10** Verify MM6/MM7 cannot adopt a marked MM8 profile and MM8 cannot adopt sibling-title profiles.
- [x] **BOOT-11** Exercise foreign environment variables, explicit paths, defaults, portable settings and path
  precedence.
- [x] **BOOT-12** Verify startup failure, normal shutdown and repeated title sessions clear title-owned process state
  correctly.
- [x] **BOOT-13** Preserve RAM-only defaults and exact-filter admission for broad tests and disposable-profile gates.
- [x] **BOOT-14** Keep unsupported MM8 trace playback refused until a real title-correct trace path exists.

Source and existing controls: [startup](../src/Application/Startup/GameStarter.cpp), [path
resolution](../src/Application/Startup/PathResolver.cpp), [options](../src/Bin/OpenEnroth/OpenEnrothOptions.cpp),
[profile owner](../src/Engine/MM8/MM8SessionProfile.cpp), `MM8Startup.*`.

## 4. Character creation, classes and progression

- [x] **CLASS-01** Verify all eight vanilla families and both native class forms against the selected native catalogs.
- [x] **CLASS-02** Exercise ordinary creation for every legal starting family, appearance, sex/voice and body choice.
- [x] **CLASS-03** Verify the native starting-point pool, stat bounds, exchange rules, refunds and completion
  eligibility. Independent native units and actual input cover all 49 legal stat cells, full-cost cap refusals,
  asymmetric affordability, Clear and seven exact-zero first-map allocations. Positive/negative pools and missing
  optional skills refuse completion. Two hidden point views pass. See [native point rules](mm8-data-and-rules.md).
- [x] **CLASS-04** Verify required/optional/unavailable starting skills and legal starting inventory/spells for every
  family. Independent skill/grant references, ordinary optional input and completed loadouts cover the seven legal
  starting families. The base authored Dragon Join/book witness preserves its items, skills and Fear. Higher
  authored Dragon equipment now has the native mandatory enchantment domains, with New Game controls and
  default-on fresh-process retention. Initial pages include racial schools. This closes the legal initial-owner
  boundary, not campaign recruitment or native-save import. See
  [initial owners](mm8-data-and-rules.md#characters-and-party) and [generation](mm8-data-and-rules.md#typed-item-generation).
- [x] **CLASS-05** Verify name editing, empty/invalid input, confirmation, cancellation and starting-character
  identity. Native prefill, literal blank/space admission, current-draft OK, scoped cancellation/reentry and
  stale-owner refusal pass input controls. Exact ASCII grammar, caret/deletion/overwrite, native scrolling,
  refocus and platform text ownership pass the shared checkpoint. Hidden views cover draft, blank, long-name
  and literal-`null` fields. See [creation name rules](mm8-data-and-rules.md).
- [x] **CLASS-06** Verify native base stats, level growth, HP/SP formulas, age, regeneration and permanent versus
  temporary bonuses.
- [x] **CLASS-07** Verify XP distribution, level thresholds, training time/cost, skill points, Learning and repeated
  training.
- [x] **CLASS-08** Verify every class/skill mastery ceiling and all trainer attribute, quest, cost and membership
  prerequisites.
- [x] **CLASS-09** Exercise every native promotion through its actual prerequisite and reward path, including authored
  followups, NPC relocations, 1–5-member parties, refusals and repeats.
- [x] **CLASS-10** Verify promotion changes the correct retained character without resetting inventory, spells, awards
  or identity.
- [x] **CLASS-11** Verify racial resistances, immunities, basic attacks, regeneration and ability eligibility for each
  species.
- [x] **CLASS-12** Verify Dragon, Troll, Minotaur, Dark Elf, Vampire, Necromancer/Lich and human-specific consumers
  independently.
- [x] **CLASS-13** Verify equipment/body restrictions and all valid gear combinations against native rules.
- [x] **CLASS-14** Verify current and maximum HP/SP, conditions, buffs and derived caches after rest, travel, death
  and load.
- [x] **CLASS-15** Exercise creation-to-training-to-promotion-to-fresh-reload for each native family.
- [x] **CLASS-16** Keep class metadata, eligibility queries, spellbooks, tooltips, UI and saved progression
  consistent.
- [x] **CLASS-17** Preserve native Set-to-Lich stored resistance, face/voice and appearance history without healing
  or resetting learning. Keep Add and custom promotion semantics separate, stop stale callback tails, and verify
  actual initial/follow-up input plus exact native fields after fresh-process reload.

Source and existing controls: [class rules](../src/Engine/MM8/MM8ClassRules.h), [creation
items](../src/Engine/MM8/MM8CreationItems.cpp), [characters](../src/Engine/Objects/Character.cpp), [creation
UI](../src/GUI/UI/MM8PartyCreation.cpp), `MM8Headless.*`, `MM8Skills.*`.

## 5. Native roster, recruitment and the Inn

- [x] **INN-01** Preserve every original native retained record, including inactive inventory, conditions, progression
  and receipts.
- [x] **INN-02** Verify every authored recruit offer, quest prerequisite, registration path and one-time availability
  rule.
- [x] **INN-03** Exercise offer inspection, acceptance, decline, Escape, duplicate, full-party and stale-confirmation
  paths.
- [x] **INN-04** Verify native protagonist and dismissal restrictions without applying MM7 hireling rules.
- [x] **INN-05** Exercise every active position and empty position with parties of one through five members.
- [x] **INN-06** Complete full inactive-character inspection across stats, skills, spells, inventory, biography,
  awards and conditions.
  Retained native and custom offers have a read-only copied record with all these views and stale-owner controls.
  A custom native-profile fixture checks inspection after fresh load with changed definitions, and ordinary custom
  dismissal/inspection/rehire retains the same body. Full native-family, registered-custom, imported-save and
  platform acceptance remain open. Item transfers remain separate work.
- [x] **INN-07** Verify native Inn offer pages, selection, scrolling, hire, dismiss and rehire behavior.
- [x] **INN-08** Verify fees, eligibility and ownership change once, with no charge or lost character on refusal.
- [x] **INN-09** Keep selection, recovery, turn queues and delayed casts valid when membership or order changes.
- [x] **INN-10** Keep actor/projectile/buff/beacon source identities valid after dismissal, rehire and reorder.
- [x] **INN-11** Test travel, rest, death and fresh reload with different occupied orders and recovering/inactive
  members.
- [x] **INN-12** Verify NPC dialogue recruits and Inn recruits use the same retained ownership and transaction rules.
- [x] **INN-13** Verify repeated house entry, map refill and quest repetition cannot clone or reset a recruit.

Source and existing controls: [catalog](../src/Engine/MM8/MM8RecruitCatalog.h), [roster
actions](../src/Engine/MM8/MM8RosterActions.h), [NPC topics](../src/GUI/UI/NPCTopics.cpp), `MM8Recruitment.*`,
`MM8Inn.*`, `MM8TurnBased.*`.

## 6. Items, equipment, inventory and native loot

- [x] **ITEM-01** Close the complete native item identity, template, generation and classification catalog.
- [x] **ITEM-02** Verify positive items, empty records, random markers and removed-object roles without aliasing them.
- [x] **ITEM-03** Preserve item unions, flags, charges, maximum charges, ownership, enchantments, expiry and opaque
  backing through mutations.
- [x] **ITEM-04** Verify ordinary grid footprints, physical slots, equipment links and retained empty-slot metadata.
- [x] **ITEM-05** Resolve runtime/import semantics for native records outside the ordinary allocator without silently
  discarding them.
- [x] **ITEM-06** Exercise cursor pickup/drop, ground and chest pickup, portrait transfer, equip/unequip and
  inactive-member transfer.
- [x] **ITEM-07** Verify two-handed/offhand rules, weapon families, armor, rings and species-specific equipment
  constraints.
- [x] **ITEM-08** Exercise broken/cursed/temporary/identified/unidentified items and recovery after repair or expiry.
- [x] **ITEM-09** Verify identification, repair, theft, sale, purchase, rewards and full-inventory/cursor conflict
  behavior.
- [x] **ITEM-10** Verify weapons, wands, scrolls, books, potions, reagents, bottles, food and quest-item use through
  actual UI.
- [x] **ITEM-11** Close potion mixing, hardening, recharging, enchantment and special consumable behavior.
- [x] **ITEM-12** Verify every weapon enchantment, artifact/relic bonus and temporary equipment effect at its actual
  consumer.
- [x] **ITEM-13** Verify native random pools, exclusions, gold, quantity, treasure level and RNG draw behavior.
  Typed selection has default-on GrayFace and explicit vanilla endpoint controls, including zero/empty pools.
  ANY/standard endpoints, the generated special-enchantment limit and three forced-mode producers have bounded
  factory/caller evidence. A default-on profile retains authored initial owners through an ordinary chest/save
  transaction. Native chest carry, quantity/capacity boundaries, all six gold endpoints and all 49 treasure-range
  pairs have independent bounded controls and affected ordinary-file continuation. Complete pools/exclusions,
  other producer quantities, marker-reordering policy and original CRT stream parity remain open. See
  [generation](mm8-data-and-rules.md#typed-item-generation).
- [x] **ITEM-14** Verify corpse generation, chest generation, event rewards and fixed rewards have distinct
  provenance.
- [x] **ITEM-15** Verify native generated-artifact flags separately from mod-owned collected uniqueness.
- [x] **ITEM-16** Exercise repeat looting, corpse removal, map return/refill and fresh reload without duplication or
  loss.
- [x] **ITEM-17** Verify item conservation across refused transactions and interrupted saves.
- [x] **ITEM-18** Investigate the authored indoor sprite that reaches no-floor item removal, establish native
  intent/reachability and close the resulting disposition.
- [x] **ITEM-19** Native chest selection, opening, closing, reopening, grids and placement pass mouse and keyboard
  input at `0ed811186`. All eight geometry rows match the original executable. First-fit/no-room controls, a hidden
  native-border pixel check and three-process ordinary-file chest continuation pass. Trap/Telekinesis, take-all and
  refill requirements remain separately open below.
- [x] **ITEM-20** Verify locked and trapped chests, Disarm Trap checks, trap damage, protection and Telekinesis
  against native rules, including failed attempts.
- [x] **ITEM-21** Verify taking individual items, gold and all available loot, occupied-cursor/full-inventory
  refusals and any supported deposits without duplication or loss.
- [x] **ITEM-22** Preserve chest contents, lock/trap/open state and consumed loot across dungeon exit/re-entry,
  travel, fresh reload and native refill rules.
  The natural temple-book journey passes consumed-chest retention through exit, fresh outside reload and re-entry.
  Native refill and other chest families remain open.
- [x] **ITEM-23** Verify bookshelf-produced books and other items use the correct native item pool, prerequisites,
  delivery route and full-inventory behavior independently of Fortune's Turn.

Source and existing controls: [items](../src/Engine/Objects/Item.cpp), [inventory
bridge](../src/Engine/Snapshots/MM8InventorySnapshot.h), [live item owners](../src/Engine/Snapshots/MM8LiveItems.cpp),
[sprite physics](../src/Engine/Objects/SpriteObject.cpp), `MM8ItemWire.*`, `MM8ItemLifecycle.*`, `MM8ItemProducers.*`,
`MM8PartyStores.*`.

## 7. Combat, monsters, conditions and defeat

- [x] **COMBAT-01** Verify melee, ranged, unarmed, Dragon attacks and all native damage categories against original
  consumers.
- [x] **COMBAT-02** Verify hit, armor, shields, blocking, resistance, luck, damage reduction and immunity behavior.
- [x] **COMBAT-03** Verify attack, shoot, pass, recovery, movement and interruption in real time and turn-based mode.
- [x] **COMBAT-04** Exercise all occupied positions, changing party sizes and incapacitated/recovering members.
- [x] **COMBAT-05** Audit native monster variants, hostility, target preferences, factions and actor-to-actor behavior
  through a finite catalog.
  Native factions, immobility and class/current-face preferences have representative controls, including a
  deterministic Dragon candidate-count oracle before combat. The finite variant catalog audit remains open.
- [x] **COMBAT-06** Verify retaliation, aggression, pursuit, fleeing, Fear, Berserk, Enslave and friendly/hostile
  transitions.
  Named actor, Fear and Berserk controls compose with five learned-Enslave cases at `aa55037c8`. Actual spellbook
  input verifies prior-effect replacement, immunity, allied combat, two enslaved aggressors and frame-driven expiry.
  The caster uses a declared native promoted-Cleric/GM fixture. Four positive controls fail when only buff publication
  is withheld, then pass after byte-exact restoration. Catalog, acquisition and save requirements remain separate.
- [x] **COMBAT-07** Verify monster primary/secondary attacks, spells, specials, summons, pets and target selection.
- [x] **COMBAT-08** Verify projectile lifetime, collisions, area damage, explosions and queued attacks around travel
  and reload.
- [x] **COMBAT-09** Verify every relevant condition, stacking/priority, immunity, duration, cure and temple
  interaction.
- [x] **COMBAT-10** Verify unconsciousness, death, eradication, revival and party-defeat decisions.
- [x] **COMBAT-11** Replace the legacy MM7 death/respawn route with MM8's native contract. Native destination,
  occupied-body revival and independent-owner controls pass, including both ordinary-file continuation routes.
- [x] **COMBAT-12** Implement and verify MM8 respawn HP/SP, destination, elapsed time, economy, quest and hire/recruit
  effects.
- [x] **COMBAT-13** Verify XP, awards, corpse ownership, loot receipts and repeated kills.
- [x] **COMBAT-14** Exercise victory/defeat with summons, active buffs, temporary equipment and dismissed spell
  sources.
- [x] **COMBAT-15** Verify save/load at every supported combat boundary and explicit native refusal for unsupported
  boundaries.

Native party-defeat controls now exercise actual lethal combat, island and Ravenshore revival, native week/gold/vital
penalties, inactive-owner preservation and fresh-process ordinary-save continuation. A separate last-lethal-frame F5
probe saves before defeat processing and reloads into one revival. Native dead/eradicated presentation values retain
their wire identities. This closes the legacy respawn-route replacement, while the broader condition, mixed-combat,
all-boundary and long-session requirements remain open.

Source and existing controls: [actors](../src/Engine/Objects/Actor.cpp),
[characters](../src/Engine/Objects/Character.cpp), [turn engine](../src/Engine/TurnEngine/TurnEngine.cpp), [world
sources](../src/Engine/MM8/MM8WorldSource.h), [game loop](../src/Application/Game.cpp), `MM8Resistance.*`,
`MM8TurnBased.*`.

## 8. Spells, abilities and spell sources

- [x] **MAGIC-01** Close every native spell/ability against its catalog entry, effect, cost, mastery and target
  contract.
- [x] **MAGIC-02** Verify Fire school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-03** Verify Air school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-04** Verify Water school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-05** Verify Earth school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-06** Verify Spirit school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-07** Verify Mind school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-08** Verify Body school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-09** Verify Light school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-10** Verify Dark school learning, casting, sources, lifecycle and persistence.
- [x] **MAGIC-11** Verify Dark Elf abilities and their distinct native school/skill mapping.
- [x] **MAGIC-12** Verify Vampire abilities and their distinct native school/skill mapping.
- [x] **MAGIC-13** Verify Dragon abilities, basic attacks, summons and flight rules.
- [x] **MAGIC-14** Verify books, learned-spell flags, quickspell selection, spellbook categories and empty/invalid
  selection.
- [x] **MAGIC-15** Exercise ordinary casts, scrolls, wands, racial abilities, event casts and monster casts
  separately.
- [x] **MAGIC-16** Verify all supported mastery ranks, costs, recovery, insufficient resources and class eligibility.
- [x] **MAGIC-17** Exercise actor, character, item, area, self and party targeting, including the fifth member and
  inactive source identities.
- [x] **MAGIC-18** Verify cancellation and queue rejection conserve scrolls, wand charges, mana, recovery and held
  items.
- [x] **MAGIC-19** Verify school buffs, personal buffs, actor buffs, overlays and potion-produced metadata across
  their full lifecycle.
- [x] **MAGIC-20** Verify stronger/weaker/shorter/longer/equal reapplication, expiry, dispel, rest, day reset and map
  transitions.
- [x] **MAGIC-21** Verify summons and pet limits, ownership, hostility and persistence after membership changes.
- [x] **MAGIC-22** Verify healing, cures, resurrection, instant-death effects, control spells and protected targets.
- [x] **MAGIC-23** Verify travel magic, beacons, environmental restrictions and native failure/refund behavior.
  Native Town Portal permissions/arrival and Lloyd Arena/Set/Recall inputs pass with six hidden views. Held Lloyd
  scroll mastery and complete restriction/refund coverage remain open.
- [x] **MAGIC-24** Native event cannonballs have owned launch, area impact, damage, sound and session semantics.
  The explicit selected-GOG policy replaces out-of-range lookups. Actual face input, rendering, controlled collision
  and three-process in-flight continuation pass. The player-bow damage path remains separate.
- [x] **MAGIC-25** Run an ordinary-source spell catalog sweep and retain independent refusal/cancellation regressions.

Source and existing controls: [spell dispatch](../src/Engine/Spells/CastSpellInfo.cpp), [MM8
spells](../src/Engine/Spells/MM8SpellCasts.h), [spell rules](../src/Engine/MM8/MM8SpellRules.h), [personal
buffs](../src/Engine/MM8/MM8PersonalBuffs.h), `MM8Spells*.*`, `MM8Spellbook.*`, `MM8PersonalBuffs.*`, `MM8Overlays.*`.

## 9. World geometry, movement, travel and parked state

- [ ] **WORLD-01** Complete a private finite sweep of every reachable indoor/outdoor map and its referenced resources.
- [ ] **WORLD-02** Verify base/delta reconstruction, sectors, BSP/face/vertex links, doors, decorations, models and
  chests.
- [ ] **WORLD-03** Verify native tile-table selection, terrain, textures, frames, palettes, sky and weather.
- [x] **WORLD-04** Verify arrival placement, facing, height, sector and fall-start state for each travel mechanism.
- [ ] **WORLD-05** Verify walking, turning, strafing, jumping, falling, collision, steep terrain and pressure plates.
- [x] **WORLD-06** Verify swimming/water walking, flight, levitation, lava, tar and other environmental hazards.
- [x] **WORLD-07** Verify moving doors, lifts, switches, timed movement, traps and secret interactions.
- [ ] **WORLD-08** Exercise both directions of every reachable connection and every distinct route type.
- [ ] **WORLD-09** Verify foot borders, dungeon transitions, boats, stables, portals, Town Portal and Lloyd's Beacon.
  All 28 declared native foot connections pass actual edge walking, pixel-position cancel/confirm input, native
  day/food accounting and arrival fields. First-marker height and cleared-origin fallback have focused controls.
  Placed dry edges and damage protection leave natural travel chains and other mechanisms open.
- [ ] **WORLD-10** Verify transport schedules, payment, elapsed time and return destinations.
  Actual door/dialogue input covers all 22 scheduled original route records, insufficient-gold refusal, exact
  payment, elapsed days and native arrival fields. The two unscheduled referenced records stay unavailable.
  Calendar, permission and placement fixtures leave walked acquisition, return chains and every house-choice
  instance open.
- [x] **WORLD-11** Verify visits, refill, respawn, reputation, encounter changes and world time across
  departure/return.
- [x] **WORLD-12** Preserve current and parked actors, sprites, doors, faces, decorations, chests, notes and
  variables.
- [x] **WORLD-13** Verify destroyed/removed entities and opaque native spell/source metadata retain stable physical
  references.
- [x] **WORLD-14** Verify restored worlds avoid unintended generation, respawn, compaction, sprite replacement or RNG
  reinitialization.
- [x] **WORLD-15** Verify travel failure preserves the departure state and cannot publish half a destination.
- [x] **WORLD-16** Verify RAM parking remains correct when disk autosave is disabled, refused or fails.
- [x] **WORLD-17** Verify fresh-process load on both indoor/outdoor maps and after substantial multi-map progression.
- [x] **WORLD-18** Exercise actual dungeon entrance and exit interactions, confirmation/cancel paths, locked or
  quest-gated entrances, and return to the correct outdoor location and facing.
  Visible unconditional vertical dialogs now pass original face input, pixel cancel/confirm, scripted destination
  fields and loaded XY/facing checks. A prepared drained-lair entrance and return follow the original reload
  script and still-image policy. Other conditional doors, changed-world states and walked acquisition remain open.
- [x] **WORLD-19** Exercise dungeon-to-dungeon passages, alternate entrances/exits and repeated entry/exit without
  resetting cleared rooms, rewards, doors or quest state outside native refill rules.
- [ ] **WORLD-20** Verify travel time, rest/recovery, buffs, pursuers and autosave ordering at indoor/outdoor
  boundaries, including a failed save or destination load.
- [ ] **WORLD-21** Verify indoor/outdoor exploration reveal, line of sight, lighting, secrets and automap continuity
  through dungeon return and fresh reload.
  The native temple falling room passes high-Perception ceiling marking and third-fall floor-hint checks, including
  reviewed hidden red/bright frames. Broader exploration, automap and cross-map continuity remain open.
- [x] **WORLD-22** Verify reachable object targeting, interaction distance, obstruction, hover labels and Use/click
  dispatch for doors, chests, bookshelves, switches and decorations.

Source and existing controls: [indoor](../src/Engine/Graphics/Indoor.cpp),
[outdoor](../src/Engine/Graphics/Outdoor.cpp), [placement](../src/Engine/PartyPlacement.cpp), [saved-world
restore](../src/Engine/MM8/MM8SessionRestore.cpp), `MM8Saves.*`, `MM8Presentation.*`, geometry/entity-reference units.

## 10. Events, variables, timers and continuation

- [ ] **EVT-01** Close a private census of reachable opcodes, variable IDs, selectors and event recipients.
- [ ] **EVT-02** Verify framing, operands, native ID conversion and original execution order.
- [x] **EVT-03** Verify implicit, explicit, random, active, party-wide and retained-character recipient semantics.
- [x] **EVT-04** Verify map/decor/transient variable banks, bounds, comparison, set/add/subtract and persistence.
- [ ] **EVT-05** Verify quest bits, awards, autonotes, item counts, money, skill/class changes and repeat/refusal
  semantics. Resolve class-subtraction behavior against its reachable native consumers independently.
- [x] **EVT-06** Verify question/answer, strings, NPC topics, map messages and delayed/reentrant event continuations.
- [x] **EVT-07** Resolve the skipped native cannon event with its dedicated identity. The selected script census has
  no remaining unmapped CastSpell numbers. Full spell-effect and campaign sweeps remain separate requirements.
- [x] **EVT-08** Implement SpecialJump's authored launch, carried movement, collision/release and complete save/load
  ownership. The native script census contains seven instructions across three scripts. Authored-timer, explicitly
  synthetic Space-face, collision/input-release and fresh-profile continuation controls pass; campaign acceptance remains open.
- [x] **EVT-09** Verify event item/recruit rewards under full party, full inventory, occupied cursor and repeated
  execution.
- [x] **EVT-10** Verify on-load, on-leave, reload, periodic and date-trigger registration, evaluation and dispatch
  order.
- [x] **EVT-11** Preserve complete timer/schedule owners across travel and fresh load, including disabled and dormant
  records.
- [x] **EVT-12** Complete live date-runtime integration if required by supported inputs and settle the native
  opcode-62 operand policy explicitly.
- [x] **EVT-13** Retain the verified absence disposition for unused original date opcodes without claiming the pure
  manager enables arbitrary custom scripts.
- [x] **EVT-14** Verify callback RNG ordering and do not reset away gameplay changes made by restored on-load events.
- [x] **EVT-15** Verify native light groups, map notes, encounter/summon state and every used special opcode.
- [ ] **EVT-16** Give every unreachable or unsupported operation an evidence-backed disposition instead of a silent
  skip.
- [x] **EVT-17** Give bookshelves an explicit native interaction census covering random rewards, fixed books,
  quest/lore-only shelves, empty shelves, prerequisites and once-only behavior.
- [ ] **EVT-18** Verify wells, fountains, barrels, shrines, altars, pedestals, containers and other authored clickable
  objects against the finite content ledger, including costs, limits, traps and refusal paths where present.
- [x] **EVT-19** Verify repeated clicks, canceled interactions, full inventory and interrupted dialogue cannot replay
  unrelated event effects or grant an already-consumed reward.
- [x] **EVT-20** Verify each interactive object's consumed/use-count state across exit/re-entry, native reset rules
  and fresh-process save/load.
- [x] **EVT-21** Verify empty fixed targets with 1–5 occupied members. Keep corrected no-target behavior distinct
  from roster-zero compatibility and execute party-owned state changes once without phantom character rewards.
  The compatibility option's inactive-zero mutation is a port extension beyond the original occupied Set/Add guard.
- [x] **EVT-22** Carry exact native NPC/topic, actual street/house surface, map and resource/session/conversation
  provenance through visibility and execution. Refuse stale or forged contexts before effects.
- [x] **EVT-23** Preserve NPC PressAnyKey and entry/exit confirmation continuations through owned single-use receipts.
  Cancellation, chained prompts, changed native state, replay and confirmation before placement/map effects pass
  focused controls. These owners do not persist open dialogue windows.
- [x] **EVT-24** Implement native MM8 InputString decoding, owned NPC prompt/current-map answers, ASCII matching,
  Enter/Escape branches, fifteen-character input and separate body/input layout. Actual input covers all three native
  questions, both answer alternatives, six completion orders, full-pack rewards and repeated hints. Hidden captures
  include the native room movie. Three fresh processes verify partial progress, completion and retained reward/history
  without serializing a transient dialogue. Late-map access, prerequisites and combat protection remain fixtures.

Source and existing controls: [interpreter](../src/Engine/Evt/EvtInterpreter.cpp),
[variables](../src/Engine/Evt/EvtVariables.cpp), [processor](../src/Engine/Evt/Processor.cpp), [date
runtime](../src/Engine/MM8/MM8DateRuntime.h), `MM8Events.*`, `MM8Autonotes.*`, `MM8Recruitment.*`.

## 11. NPCs, houses, commerce and special services

- [x] **SERVICE-01** Verify every reachable NPC, house type and topic against authored definitions and runtime
  identity rules.
- [ ] **SERVICE-02** Complete authored domains for quest-driven NPC moves, greetings, topic changes and group news
  without self-whitelisting live values.
- [x] **SERVICE-03** Resolve native NPC fields currently frozen as unowned and add owners where reachable behavior
  requires them.
- [x] **SERVICE-04** Resolve additional/generated NPC namespaces and reject only genuinely unsupported or foreign
  shapes.
- [x] **SERVICE-05** Verify dialogue entry, greetings, inspection, exit, house animation and re-entry behavior.
- [ ] **SERVICE-06** Exercise weapon, armor, magic and alchemy buy/sell/identify/repair/steal services.
  Representative weapon/armor/magic/alchemy buy and sell-back input, artifact identification/repair/sale, native
  cutoff and corrected-default controls pass. Wrong-shop, stolen-item, recipe-action and insufficient-payment
  refusals conserve items and gold. Port-produced ordinary-file continuation preserves repaired artifacts, one sale
  and natural quicksave state. Both stock-bank input and lower armor-row purchases also cover full-inventory refusal.
  Theft, transactions at every venue and complete service combinations remain open.
- [x] **SERVICE-07** Verify stock banks, physical slot groups, item generation, refill deadlines and RNG consumption
  for every service family.
  Every authored outdoor shop opens both native banks through door input. Strict refill equality/expiry, preserved
  physical tails, special/lower-row purchases and ordinary-file stock/deadline continuation pass. Exact generation
  and RNG parity across the complete service domain remain open.
- [x] **SERVICE-08** Exercise every guild's membership, books, skill purchases and eligible school inventories.
  Seven authored outdoor doors pass native school/shelf checks. One guild covers exact/insufficient book and skill
  payments plus three-process purchase, represented-pack, gold, 144-record stock and deadline continuation. Other
  guilds/shelves, indoor quest gates, quest-dependent refusals and expired-deadline continuation remain open.
- [x] **SERVICE-09** Exercise trainers at every supported mastery, including costs, attributes, promotion requirements
  and refusal. Nine native teacher-input controls now cover independent fees, rank/mastery, class/promotion and stat
  boundaries. Open offers now re-quote member switches and refuse stale identity/context before payment. The complete
  venue/configuration domain remains open.
- [x] **SERVICE-10** Verify temple cure/heal/revival/donation, bank deposit/withdrawal and tavern services.
  First-map temple input covers every represented condition, selected-member restoration, incapacitated selection,
  aged costs, insufficient/exact payment and stale healthy-member refusal. Four outdoor banks and all six outdoor
  temples also cover shared balances, each healing price and per-visit donation thresholds. MM8 bank/donation refusal
  cues match native. Wounds, onset and funds remain explicit fixtures in those controls. A separate ordinary-input
  regional journey now retains donation/reputation, bank deposit/withdrawal, paid rest and stock/deadline state through
  three fresh processes without gameplay-state injection. Indoor venues and complete service combinations remain open.
- [ ] **SERVICE-11** Verify resting, rooms, food/drink, transport, council, jail and authored special service
  behavior. Three paid starting-map tavern stays advance three days through input before the temple age checks.
  All eleven authored inn doors now charge their displayed quote, restore HP/SP and use the native room clock,
  without MM7's venue shifts. Native rest artwork, frame names, calendar text and an Exit pixel pass hidden/input
  checks. Ordinary rest covers insufficient/exact food, a single eight-hour meal, busy refusal, occupied personal-buff
  cleanup, terminal members and preserved inactive records for one/two/five members. Wait buttons preserve wounds,
  food and buffs; dawn uses the native minute clock. Late-map placement, protection, roster membership, buffs, wounds,
  funds, food and encounter suppression remain fixtures. Forced rest-encounter input now checks one awake member,
  unchanged food/wounds/buffs, the original warning cue, eligible map actors and blocked-placement fallback. Its actor
  states, odds, protection and geometry are fixtures. Exact placement/RNG parity, unforced encounter rates, complete
  racial-rest policy, food/drink, transport, council and jail acceptance remain open. Food pricing now preserves
  native terrain IDs across all three providers and ignores MM7 follower/castle modifiers. Actual terrain input
  refuses three food and consumes exactly four. All eleven paid rooms display zero food. Placement, actor removal,
  protection, food and registration metadata remain fixtures. All eleven inns now pass food-quote/payment,
  insufficient-gold and full/overfilled-pack input under Glamour. Merchant mastery multiplies learned ranks while
  effective bonuses add once, with registered rank caps preserved. Skills, buffs, reputation and balances remain
  fixtures. Transport input covers the scheduled original route records, native time/arrival and payment refusal,
  with a fresh-process paid-departure autosave check. Natural acquisition and complete service acceptance remain open.
- [x] **SERVICE-12** Finish the actual MM8 bounty UI and generate/inspect/kill/claim/expiry/repeat transactions.
  Source connects the authored NPC providers and independent town-hall boards. A controlled offer and softened
  original hostile actor now reach a native claim through attack input. Actual NPC dialogue checks cover exact
  deadline claims, expired receipts, next-month generation, inspection and repeated claims. Supplied town-hall
  commands have no direct base-map bindings. A further control recruits the native delivery-quest Cleric, equips
  granted gear and defeats an unchanged original actor with normal damage, then claims once for both members.
  Offer RNG and party/door placement remain fixtures. Wider campaign hunting and complete service acceptance
  remain open.
- [x] **SERVICE-13** Verify all five native bounty owners and death receipts survive travel/load and never alias
  legacy town-hall storage.
  Five-board fixtures pass an authored dungeon transition, travel-autosave load, manual reload/claim/resave and a
  separate retained read. Complete unsigned progress words, deadlines, receipts and reward totals remain owned.
  This covers port-produced sessions. Native-import and full campaign acceptance remain separate.
- [x] **SERVICE-14** Complete Arena entry, difficulty, fight, victory, reward, refusal and repeat behavior.
- [x] **SERVICE-15** Verify Arena saving/loading and reload cancellation follow native policy, including independent
  RAM parking.
- [x] **SERVICE-16** Verify prices, reputation, bans, opening hours, time passage and incapacitated-character rules.
  Level-training input now covers every original outdoor hall's quote, exact/insufficient payment, experience and
  native cap refusal. Two-member shared weeks, per-visit reset, level-ten points and preserved sub-minute clock pass
  focused source checks. Class combinations, wider pricing/service policy and fresh-process training continuation
  remain open.
- [x] **SERVICE-17** Exercise service changes after quest progression, map refill and fresh-process reload.

Source and existing controls: [houses](../src/GUI/UI/UIHouses.cpp), [NPC topics](../src/GUI/UI/NPCTopics.cpp), [house
services](../src/GUI/UI/Houses/), [native service owner](../src/Engine/Snapshots/MM8PartyServices.h), `MM8Houses.*`,
`MM8Guilds.*`, `MM8Services.*`, `MM8Arcomage.*`.

## 12. Books, automap, journal and side activities

- [x] **BOOK-01** Complete quest journal, awards, history, biography, calendar and autonote views through ordinary
  input.
- [x] **BOOK-02** Verify all native autonote categories and the title-owned range through the highest supported note.
- [x] **BOOK-03** Verify pagination, scrolling, selected categories and empty/completed/removed entries.
  Ordinary input covers quest/history and all six autonote categories, first/last paging, map zoom and compass,
  category retention after last-note removal, completed/empty quest reopen and an unused physical history slot.
  Seventeen hidden book/guild views support the bounded source checkpoint; broader BOOK-01/04 remain open.
- [ ] **BOOK-04** Complete global/local map drawing, exploration state, map notes and editing persistence.
- [x] **BOOK-05** Verify spellbook pages, racial schools, shortcuts, selection and invalid-school handling.
  All twelve pages, 111 defined positions and twenty-one unused racial cells have native-oracle controls. Actual
  C/S/TAB/Shift-click input covers page selection, quick installation and learned-cast refusal. Nine hidden views and
  the fresh shared checkpoint support this bounded row. TAB cycling and atomic unsupported-request refusal remain
  explicit port policies. Wider magic, fresh-profile, campaign and installed acceptance remain separate. See
  [spellbook acceptance](mm8-status.md#native-spellbook-pages-and-input).
- [x] **BOOK-06** Verify beacon previews, expiration, native map identity and all retained character/slot bindings.
  All 250 original retained character/slot owners pass independent native-map, PCX-name, raw-field and pixel checks,
  including three ordinary-file fresh processes. Actual learned Set/Recall, strict expiry, complete slot clearing,
  empty Recall and declared compaction pass with nine inspected hidden views. Larger port sessions explicitly declare
  their required capacity while native-compatible output retains its original limit. Natural acquisition, actual Inn
  dismissal/rehire, held scroll mastery and separate same-map autosave remain under their broader requirements.
- [ ] **BOOK-07** Complete every Arcomage venue, deck/rule difference, entry/win/loss/reward and repeat transaction.
- [x] **BOOK-08** Preserve venue results, win/loss totals, championship state, rewards and claim state across fresh
  load. Three ordinary-file processes verify partial/eligible results, actual NPC hand-in, an unclaimed chest,
  actual ring pickup and claimed reload. Native raw fields and the separate claim owner agree, the overwrite backup
  is exact, and the final verifier changes no retained save bytes. Result callbacks are declared fixtures, leaving
  actually played venue transactions and campaign acquisition under BOOK-07. See [Arcomage durability](mm8-status.md#arcomage-source-adapter).
- [ ] **BOOK-09** Verify every reachable collectible buyer, trade, fountain, well, shrine, skill challenge and other
  special interaction.
- [x] **BOOK-10** Record actual absence for inherited MM6/MM7-only side systems instead of inventing MM8 equivalents.

Source and existing controls: [books UI](../src/GUI/UI/UIBooks.cpp), [MM8 spellbook](../src/GUI/UI/MM8Spellbook.cpp),
[beacon owners](../src/Engine/Snapshots/MM8BeaconResources.h), [Arcomage rules](../src/Engine/MM8/MM8ArcomageRules.h),
`MM8Autonotes.*`, `MM8Spellbook.*`, `MM8Arcomage.*`.

## 13. Complete session ownership and save entry points

- [x] **SAVE-01** Audit every runtime owner against its native or declared versioned persistence owner.
- [x] **SAVE-02** Complete supported character progression, conditions, attributes, resistances, buffs, presentation,
  usage and beacons for all retained records.
- [x] **SAVE-03** Resolve every explicit omitted-field guard using a real owner or a proven unused/title-foreign
  disposition.
- [x] **SAVE-04** Preserve all inventory/item-store records, cursor, shops/guilds, refresh schedules and
  generated-artifact state.
- [x] **SAVE-05** Complete remaining NPC/group, overlay, timer, schedule, map-variable and map-note ownership.
- [x] **SAVE-06** Keep fresh-session provenance restricted to the true reset boundary.
- [x] **SAVE-07** Keep loaded-session capture tied to its complete original packet and never fall back to fresh
  capture.
- [x] **SAVE-08** Allocate the next receipt and success metadata before durable IO, then publish only after confirmed
  success.
- [x] **SAVE-09** Verify manual new-slot allocation reserves existing primary and backup names.
- [x] **SAVE-10** Verify named saves, rename/overwrite selection, quicksave rotation and F9 from all supported entry
  points.
- [x] **SAVE-11** Verify autosaves at new-game, every travel mechanism and any other native save boundary.
  Boat departure now saves the paid fare before travel healing. Ordinary-file write and fresh-process load retain
  departure gold, wounds and buffs without queuing another ride, and leave saved bytes unchanged on read.
  Foot departure also retains food, wounds and buffs while clearing horizontal motion. Fresh-process menu load
  reoffers the native border and cancel preserves resources, with unchanged primary/backup bytes on read.
  Other travel mechanisms and failed-save boundaries remain open.
- [x] **SAVE-12** Derive native policy for Arena, combat, turn mode, rest, targeted spells, queued actions and modal
  windows.
- [ ] **SAVE-13** Implement every legitimate supported save state instead of treating permanent protective refusals as
  completion.
- [x] **SAVE-14** Verify refusal leaves pending actions, resources, live state, slot selection and quicksave counters
  correct.
- [x] **SAVE-15** Preserve held items, active projectiles, inactive characters and all source references at supported
  boundaries.
- [x] **SAVE-16** Validate every current/parked map and resource before publication without mutating live owners.
- [x] **SAVE-17** Retire old windows and dependent references before replacing Party/NPC owners.
- [x] **SAVE-18** Restore clock and RNG at the documented paused boundary before callbacks, and publish
  selection/receipt only after completion.
- [x] **SAVE-19** Verify post-publication failure quarantines the world and returns safely to Main Menu.
- [x] **SAVE-20** Capture and persist the native save preview, load it into the menu, and verify native presentation
  through a fresh process. Source `a844a4f4a` passes real-save hidden rendering, image-free-save upgrade and bounded
  corrupt/oversized-picture compatibility. Current installed delivery remains separate.
- [ ] **SAVE-21** Verify save, quit, fresh relaunch, load, continue, save again and a further fresh reload over
  long-lived sessions.

Source and existing controls: [capture](../src/Engine/Snapshots/MM8FreshSessionCapture.h),
[backing](../src/Engine/Snapshots/MM8SessionBacking.h), [live bridge](../src/Engine/MM8/MM8SessionPersistence.h),
[file IO](../src/Engine/MM8/MM8SessionFile.h), [restore](../src/Engine/MM8/MM8SessionRestore.h), `MM8Saves.*`,
`MM8SessionPersistence.*`.

## 14. Compatibility, malformed inputs and recovery

- [ ] **COMPAT-01** Obtain legitimate owner-native save fixtures and an independent native/structural reference for
  compatibility claims.
- [ ] **COMPAT-02** Verify native import separately from port-produced save continuation and custom-definition import.
- [ ] **COMPAT-03** Complete all native character/Party/world owners needed by real imported progression.
- [x] **COMPAT-04** Preserve original backing, unknown entries, reserved metadata and opaque bytes whose semantics are
  not changed.
- [ ] **COMPAT-05** Define original-native RNG/clock import policy independently of the port's required continuation
  extension.
- [ ] **COMPAT-06** Define schema/version migration and old-neutral compatibility without silently discarding required
  state.
- [ ] **COMPAT-07** Audit extension-loss policy when one owner is missing, both producer/fork entries are missing, or
  native re-saving drops extras.
- [x] **COMPAT-08** Verify missing definitions, changed versions and disabled incompatible mods refuse before
  publication.
- [x] **COMPAT-09** Verify malformed/truncated/oversized files, duplicate owners/identities, invalid enums and invalid
  cross-references.
- [x] **COMPAT-10** Verify stale NPC, actor, projectile, roster, map, beacon and overlay references.
- [x] **COMPAT-11** Exercise before/partial-write, flush/sync, readback, backup replacement, primary replacement and
  uncertain-commit failures.
- [x] **COMPAT-12** Verify old primary/backup preservation and truthful status after every failure boundary.
- [x] **COMPAT-13** Verify valid backup selection is read-only and backup-only slots remain discoverable.
- [x] **COMPAT-14** Verify invalid-primary/invalid-backup, symlink, foreign-extension and foreign-profile cases cannot
  publish or overwrite data.
- [ ] **COMPAT-15** Verify recovery and explicit migration preserve the original save and create a reviewable
  destination.
- [ ] **COMPAT-16** Continue real actions and campaign progression after importing representative native saves.

Source and existing controls: [atomic writer](../src/Engine/AtomicSaveFile.h), [session
schema](../src/Engine/Snapshots/MM8SessionSchema.h), [fork owner](../src/Engine/Snapshots/MM8ForkState.h), [staged
session](../src/Engine/Snapshots/MM8StagedSession.h), `AtomicSave.*`, `MM8SessionSchema.*`, `MM8ForkState.*`.

## 15. Interface, rendering and physical input

- [ ] **UI-01** Complete native main/options/save/load/creation/Inn/shop/training/dialogue/rest/death/ending screens.
- [ ] **UI-02** Complete stats, skills, spells, inventory, paperdoll, awards, biography and inactive-character
  inspection.
  The active character's Stats, Skills, Inventory and Awards use native panel bounds with inspected hidden captures.
  Controls cover Stats hints, Skills row edges, Awards counters and both scroll-track ends. Retained Inn inspection
  adds read-only native tabs, biography and spellbook views with hidden captures. Full family/custom/imported-save
  coverage and platform-scale acceptance remain open.
- [ ] **UI-03** Audit remaining legacy resource requests, including observed inventory/paperdoll/dialogue lookup
  failures.
- [ ] **UI-04** Verify every native body, portrait, mood, equipment layer, weapon and accessory combination needed by
  vanilla classes.
  Native body/arm coverage now has all 30 face-table slots in eight rendered views and all 24 creation previews.
  The 28 supplied bodies pass. Two extra slots lack both portrait and body art and exercise fallback panels.
  Complete mood, per-item fitting, equipment combinations and platform scales remain open.
- [ ] **UI-05** Verify all five portraits, empty positions, HP/SP bars, selection, conditions and recovery indicators.
- [ ] **UI-06** Verify left/right click, keyboard selection, drag/drop, double click, tooltips and popups on each
  surface.
- [ ] **UI-07** Verify native rectangles, pressed/hover states, scrollbars, row counts, focus and text-entry limits.
  MM8 border and indoor-entry dialogs select native stacked localized controls. Border pixel input and inspected
  normal/hover frames pass. Other surfaces and complete pressed/focus behavior remain open.
  Dungeon dialogs now select original special descriptions and still images. Their small picture draws after
  the MM8 panel, with repeated native-pixel interior checks. Long-heading overlap and broader surfaces remain open.
- [x] **UI-08** Verify native save/load panels, slot headers, date/map text and any supported preview image.
- [x] **UI-09** Verify character keys, rebinding, hotkeys, text input, Escape/cancel and menu-to-world transitions.
- [ ] **UI-10** Verify full-frame composition, text legibility, clipping and overlapping controls in hidden captures.
- [ ] **UI-11** Verify native language/resource roles and test localization-sensitive widths and encoding.
- [ ] **UI-12** Verify windowed/fullscreen, resize, Retina scales, focus loss/return and mouse coordinate mapping.
  Creation's native 640×480 canvas now passes five hidden window modes, final-backbuffer comparison and direct
  window-coordinate input, including ignored borders. Fullscreen, Retina, higher internal render resolutions,
  other screens and physical focus/input remain open.
- [ ] **UI-13** Verify physical Mac keyboard/mouse input and platform commands on the installed build.
- [x] **UI-14** Verify UI reflects actual eligibility, effective mod capabilities and current saved state.

Source and existing controls: [GUI windows](../src/GUI/GUIWindow.cpp), [character UI](../src/GUI/UI/UICharacter.cpp),
[save/load UI](../src/GUI/UI/UISaveLoad.cpp), [MM8 HUD](../src/GUI/UI/MM8Hud.cpp), `MM8CharacterUI.*`,
`MM8Presentation.*`, `MM8OffscreenFrame.*`.

## 16. Audio, music, movies and presentation

- [ ] **MEDIA-01** Complete the native sound/music/movie catalog and every required trigger/provider mapping.
- [ ] **MEDIA-02** Verify UI, combat, spell, monster, portrait/voice and environmental audio events.
  Twelve typed interface cues and thirteen Arcomage cues pass native sample/routing checks while raw IDs and MM6/MM7
  meanings remain intact. Broader trigger/provider coverage and actual heard playback remain open.
- [ ] **MEDIA-03** Verify ambient and map music selection, loops, transitions and day/region changes where applicable.
  `MM8-Rel.exe` plays a map's mapstats Redbook Track on every map load (`0x4AC503`) and has no day, night or region
  switch. Door, border, house, rest and save-load arrivals have game tests, and the loop has a unit test. MM8's ambient
  sounds are map script timers that play a non-positional sound, and Murmurwoods' have game tests for their order and
  for a door trip. The four looping sound decorations in `ddeclist.bin` are placed on no shipped map, and none has
  the dawn or dusk flag. Heard playback remains open.
- [ ] **MEDIA-04** Verify house, introduction, quest, promotion and ending movie presentation.
- [ ] **MEDIA-05** Verify subtitle/text association and scene return after playback, skip, pause and cancellation.
- [ ] **MEDIA-06** Verify volume, mute, focus loss/return, device behavior and repeated playback.
- [x] **MEDIA-07** Verify missing/invalid optional media produces the intended fallback rather than blocking gameplay.
- [ ] **MEDIA-08** Perform actual heard playback and visible movie acceptance on the installed Mac build.

Source and existing controls: [audio](../src/Media/Audio/AudioPlayer.cpp), [media](../src/Media/MediaPlayer.cpp),
[resources](../src/Engine/Resources/ResourceManager.cpp), [presentation
tests](../test/Bin/GameTest/GameTests_MM8Presentation.cpp).

## 17. Full campaign and authored content

- [ ] **CAMPAIGN-01** Build one finite private coverage ledger covering every main, side, regional, promotion and
  special quest route.
- [ ] **CAMPAIGN-02** Record all authored mutually exclusive choices, alliances, refusals, failures and repeat/reward
  states.
- [ ] **CAMPAIGN-03** Determine actual ending/outcome coverage from the original content rather than importing MM6/MM7
  branch assumptions.
- [ ] **CAMPAIGN-04** Map every campaign prerequisite to its event/NPC/item/map/service dependency and test
  disposition.
- [ ] **CAMPAIGN-05** Implement every remaining reachable missing handler or unsafe fallback before calling the
  campaign playable.
- [ ] **CAMPAIGN-06** Verify every promotion path through real prerequisites and rewards for the appropriate native
  family.
- [ ] **CAMPAIGN-07** Verify unique quest items, recovery/loss policy, rewards, moved NPCs, doors, world changes and
  journal state.
- [ ] **CAMPAIGN-08** Verify optional bosses, secrets, collectible chains and late-game abilities required by original
  content.
- [x] **CAMPAIGN-09** Create an MM8 campaign checkpoint registry and runner with explicit start/resume/end criteria.
- [ ] **CAMPAIGN-10** Run a genuine fresh campaign to each required authored ending/outcome.
- [ ] **CAMPAIGN-11** Run resumed chains from early, middle and late checkpoints in separate processes.
- [ ] **CAMPAIGN-12** Save/quit/relaunch across major quest transitions, recruitment changes and alliance decisions.
- [x] **CAMPAIGN-13** Demonstrate ordinary creation, movement, combat, services, travel and quest actions within the
  campaign evidence.
- [x] **CAMPAIGN-14** Record fixture grants/teleports separately so they cannot stand in for unimplemented
  prerequisites.
- [ ] **CAMPAIGN-15** Verify finale, credits, exit and supported post-ending behavior.
- [ ] **CAMPAIGN-16** Repeat the appropriate campaign coverage for native imports and for required mod configurations.
- [x] **CAMPAIGN-17** Keep campaign completion, full system audit and owner graphical acceptance as separate verdicts.

Source and existing controls: [roadmap](mm8-implementation-plan.md), [events](../src/Engine/Evt/EvtInterpreter.cpp),
[NPC topics](../src/GUI/UI/NPCTopics.cpp), [game loop](../src/Application/Game.cpp), [testing](testing.md).

## 18. GrayFace policy and row-level closure

- [x] **GF-01** Re-evaluate every catalog row against current MM8 source and tests rather than copying historical
  status labels.
- [ ] **GF-02** Keep applicable gameplay fixes on by default with individual controls and a verified vanilla
  comparison route.
- [ ] **GF-03** Keep MM7 behavior unchanged unless its owner separately authorizes a shared change.
- [ ] **GF-04** Fix port bugs directly without inventing a compatibility flag.
- [ ] **GF-05** Apply data/script fixes only to recognized originals and preserve already modified input.
- [ ] **GF-06** Give each applicable fix a player-visible reproducer and source-linked disposition.
- [ ] **GF-07** Verify title gates, enabled/disabled behavior and relevant persistence or campaign effects.
- [ ] **GF-08** Separate original-game bugs, patch features, platform replacements and historical patch-only bugs.
- [ ] **GF-09** Settle default/optional behavior and dependencies for every patch feature.
- [ ] **GF-10** Close the full per-entry ledger below, including explicit non-applicability evidence where
  appropriate.

Source and existing controls: [pinned catalog and porting rules](mm8-grayface-patch-reference.md),
[configuration](../src/Application/GameConfig.h).

## 19. Additional custom characters and class registration

- [x] **CUSTOM-01** Provide an external local MM8 definition/asset directory and a documented minimal recruit example.
- [x] **CUSTOM-02** Validate a whole definition pack atomically before publishing any class or offer.
- [x] **CUSTOM-03** Keep stable namespaced instance IDs, definition IDs and positive definition versions separate.
- [ ] **CUSTOM-04** Validate names, descriptions, class references, level, attributes, skills, spells and legal
  starting equipment.
- [x] **CUSTOM-05** Register new classes through ordinary catalog/rule queries instead of per-recruit interpreter
  branches.
- [ ] **CUSTOM-06** Validate portrait/mood sequences, voice, body/paperdoll bindings and native fallback behavior.
- [ ] **CUSTOM-07** Validate availability predicates, quest conditions, fees, one-time offers and required
  capabilities.
- [x] **CUSTOM-08** Extend the existing title-owned retained roster beyond fifty native records without stealing any
  vanilla slot.
- [x] **CUSTOM-09** Preserve the active five-member limit and one common roster/inventory implementation.
- [x] **CUSTOM-10** Complete extended character bodies, inventory, progression, conditions, spells, buffs, resources
  and preview ownership in saves.
- [x] **CUSTOM-11** Retain inactive custom characters and their complete state during capture, travel and load.
- [x] **CUSTOM-12** Expose generic Inn offer, inspect, hire, dismiss and rehire paths for custom definitions.
- [x] **CUSTOM-13** Preserve cost-paid and one-time receipts across repeated offers, map refill and fresh load.
- [ ] **CUSTOM-14** Keep delayed casts, actor/projectile sources, buffs, selection, portrait caches and beacons
  identity-safe through reorder.
- [x] **CUSTOM-15** Keep manifest insertion/reordering from renumbering existing instances or changing saved
  identities.
- [x] **CUSTOM-16** Treat changed definition defaults as defaults for new recruits, without resetting existing
  progression.
- [x] **CUSTOM-17** Implement definition-version compatibility/migration and clear missing-pack refusal before
  publication. Required recruit-definition refusal now preserves the selected extended primary instead of silently
  loading an older native-only backup. Full migration and class/model-provider coverage remain open.
- [x] **CUSTOM-18** Preserve compatible disabled state inertly where supported and refuse incompatible feature removal
  without deletion.
- [x] **CUSTOM-19** Exercise at least two additional synthetic definitions through the actual Inn UI.
- [x] **CUSTOM-20** Cover empty/full parties, the fifth slot, repeated hire/decline, dismissal/rehire, inactive
  inventory and travel.
- [x] **CUSTOM-21** Verify fresh save/load/resave/further-fresh-load with custom characters and inserted definitions.
- [x] **CUSTOM-22** Verify malformed definitions, late validation failure, missing assets, duplicate IDs and
  interrupted writes preserve old state.
- [x] **CUSTOM-23** Keep native capture's extended-shape refusal until complete extended ownership is implemented.
- [x] **CUSTOM-24** Document adding an ordinary recruit without editing engine/event/UI/save code.
- [x] **CUSTOM-25** Admit newly registered instances into an existing campaign through an explicit atomic path,
  preserving old bodies, storage indexes and source backing. Validate new defaults against the current calendar
  and retain their fresh provenance without using factory fallback for missing saved bodies.
- [x] **CUSTOM-26** Provide an illustrated artwork guide using MM7 Dragoon as the class reference, covering portraits,
  expressions, Inn art, body/grip layers, equipment fits, conditional forms and optional voices/world sprites.

### Registered class and model implementation breakdown

These rows split the required class delivery into concrete steps. Completed detached foundations do not close
**CUSTOM-05**, complete custom saves or playable class/model registration.

- [x] **CUSTOM-27** Own an immutable copied class catalog with separate native identities, stable registered form
  IDs/versions and checked native storage shadows.
- [x] **CUSTOM-28** Represent growth, mana, mastery/rank ceilings, training factor, artifact eligibility, resistance
  getter/damage policies and primary attack mode explicitly. Keep appearance restrictions separate.
- [x] **CUSTOM-29** Validate exact native/registered promotion targets, duplicate edges and cycles, with explicit
  preserve-current-vitals policy.
- [x] **CUSTOM-30** Provide a strict detached `classes.json` parser with checked template materialization, independent
  shadow identity, bounded input/depth, duplicate-key refusal and complete graph validation. Runtime activation is open.
- [x] **CUSTOM-31** Provide a bounded class-binding codec covering every retained native/additional instance,
  including inactive bodies, with exact version/shadow checks and atomic decoding. See the session integration below.
- [x] **CUSTOM-32** Deep-copy selected native class/combat/cap/text inputs into session resource ownership and preserve
  that catalog through empty and populated recruit-loader paths.
- [x] **CUSTOM-33** Evaluate pure mastery transactions against resolved class caps and explicit promotion identities.
  Reject stale quoted identities and prevent the native API from accepting a custom form through its shadow.
- [x] **CUSTOM-34** Verify value-owned form identity through Character copy/move, Zero, native apply and active/inactive
  capture refusal. The full ABI rebuild, focused native controls and applicable MM7/MM6 controls pass.
- [x] **CUSTOM-35** Route live HP/SP, Bodybuilding/Meditation contributions, mastery, effective ranks, resistances,
  incoming damage, equipment/artifact eligibility and primary attacks through the selected form.
- [x] **CUSTOM-36** Route displayed class names/descriptions, skill offers, mastery guidance, level-training prices,
  popup caps and all duplicate UI lookups through the same resolved identity/rules.
- [x] **CUSTOM-37** Integrate optional recruit form references and copied form-driven factories, including native16
  parity, actual-year defaults, wounded overrides and strict missing/version/shadow refusal. Ordinary class-file
  admission now uses the checked pack path below.
- [x] **CUSTOM-38** Publish required class-state schema and owner together. Capture all retained identities, attach
  saved forms before rule-dependent staged validation and preserve native-only packet compatibility.
- [x] **CUSTOM-39** Activate the class-file loader and pack preflight through the ordinary selected-profile startup
  path only after complete live and durable ownership is verified.
- [x] **CUSTOM-40** Implement checked promotion transactions and explicit scoped quest/action bindings. Preserve
  current vitals and learned state, retire stale offers, and define native EVT Compare/Set/Add policy without shadow
  aliasing or native pair arithmetic for custom forms. Preflight the whole scoped route before its first effect,
  simulate repeated recipient/class comparisons in order and settle callback/publication semantics before activation.
  Copied binding admission, detached ordered staging, session ownership and live publication pass for Knight,
  Cleric, Troll, Minotaur, Vampire, Dragon, Dark Elf and Lich. Ordinary files admit complete families independently
  or together, including all 25 compiled sites. Each family preserves its native bootstrap, item and quest rules,
  recipient selectors and independent NPC columns. Lich combines checked native Set transformations with explicit
  registered edges. Knight relocation requires seven independent bindings and observes its separate substitute
  without rewriting that topic. Original-pair packs gain no relocation authority. Actual input, stale feedback,
  hidden captures and fresh-process ordinary-file continuation pass. Shared cleanup follows held, active and
  grid/equipment order. Unsupported class-writing functions refuse before effects when registered characters
  could participate. Ordinary acquisition and campaign acceptance remain separate CLASS/CAMPAIGN gates.
- [ ] **CUSTOM-41** Refuse missing/incompatible required class and appearance providers before publication or older
  backup substitution. Distinguish unsupported required content from malformed cross-owner data.
  Required class-file absence, missing form, version and shadow cases pass through ordinary startup and typed file
  refusal with a usable native backup. Copied current/previous appearance/model providers now pass whole-session
  staging and ordinary-file refusal with a native backup. Selected-profile appearance activation remains open.
- [x] **CUSTOM-42** Exercise ordinary creation/recruitment, sheets, learning, teachers, books/casting, equipment and
  level training with a registered form that allows something its shadow forbids and refuses something it permits.
  Ordinary-file Inn recruitment and all listed service/equipment paths pass. Explicit custom starting forms reach
  the first map through actual creation input. Separate writer, reader/promoter and retained-reader processes
  preserve the protagonist's chosen stats, learning, appearance and wounds after creation eligibility is removed.
- [x] **CUSTOM-43** Verify registered classes through separate writer, reader/resaver and retained-reader processes,
  including promotion, inactive bodies, insertion/reordering, changed recruit defaults and missing-provider refusal.
  Copied test providers establish this transaction gate, including the authored initial/follow-up quest journey and
  a newly occupied additional recipient after reload. Ordinary class files now establish the same progression,
  including actual Inn admission/hiring and natural quicksave rotation.
- [ ] **CUSTOM-44** Register arbitrary appearance/model providers independently of class identity. Validate required
  artwork, equipment fitting, fallbacks, saved provider versions and mixed class/body combinations.
  A detached copied catalog now validates explicit appearance/model dependencies, decoded assets, exact selected
  pose/equipment contracts and declared fallbacks. Native template requirements now come from the selected item
  table, body policy and the live recipe's semantic roles, including explicit permitted sublayer omissions.
  A strict detached appearance-file loader now materializes PNG assets with bounded streaming, complete selected
  contracts and explicit fallback/refusal. Required current/previous appearance/model identities now survive complete
  retained capture/staging and ordinary-file resave, with provider refusal before native-backup substitution.
  Detached model scenes now select native semantic poses and fits independently of the wire shadow, with physical
  item ownership, logical-canvas picking and refusal when the current item has no active layer. Selected-data
  controls cover all 30 native template contracts. Exact registered selections now draw projected body/equipment
  layers and HUD portraits, with shared drawn/picked pixels and stale-cache refusal. Copied providers exercise
  fifth-member equipment removal, detail thumbnails and exact portrait frames without changing native face IDs.
  Ordinary equipment changes now validate final body/detail projections on copied inventories before mutation.
  Selected model fits replace native-shadow body restrictions, while class artifact rules remain separate. Detail
  ring input uses projected targets and exact physical owners. Profile startup now loads appearance files against
  selected renderer contracts into the same owned class/recruit bundle. Creation selects registered art with
  independent explicit starting classes, staged fitting/previews and preserved native voice. Inn cards/previews
  use registered busts across dismissal and rehire. Save/read/direct-restore admission now validates both rendered
  views for every retained registered model, including inactive bodies, before publication or backup selection.
  Ordinary appearance files pass separate-process creation, manual save, reload, equipment input, quicksave and
  retained reload with a hidden loaded-inventory capture. Missing/changed providers and clipped arm/detail fits
  refuse without mutating saves. Existing-character model changes, custom-recruit model selection and complete
  per-item visual acceptance remain open. Creation now uses the native panel/control layout, with the independent
  class selector inside its field. Installed and owner visual acceptance remain separate.
- [x] **CUSTOM-45** Deliver a verified class-plus-recruit authoring example and complete installation/compatibility
  guide. Keep the existing illustrated artwork guide current with accepted asset contracts.
  The [ordinary class pack guide](mm8-custom-class-pack-guide.md) includes three complete files matching the verified
  gameplay fixture. It uses native appearances; arbitrary model registration remains open above.

Source and existing controls: [custom-character specification](mm8-mods-and-custom-characters.md),
[catalog](../src/Engine/MM8/MM8RecruitCatalog.h), [fork state](../src/Engine/Snapshots/MM8ForkState.h), [resource
inputs](../src/Engine/MM8/MM8SessionResources.h).

## 20. Enhanced Minotaur

- [x] **MINO-01** Use one active definition for creation, existing characters, native/custom recruits and inactive
  records.
- [x] **MINO-02** Implement Body, Mind and Spirit through Master at base and Grandmaster eligibility at Lord.
- [x] **MINO-03** Implement the specified chosen Light/Dark progression with the same ceilings and a clear creation
  selector.
- [x] **MINO-04** Make both supported appearances available to either chosen path.
- [x] **MINO-05** Let promotion unlock eligibility without granting free mastery, skill points, books or spells.
- [x] **MINO-06** Preserve the native promotion quest, conditions and rewards.
- [x] **MINO-07** Preserve GM Axe, Master Plate and Master Armsmaster targets.
- [x] **MINO-08** Allow body armor including plate/chain and prohibit helmets, boots and shields.
- [x] **MINO-09** Use verified Cleric/promoted-Cleric SP inputs, Personality and Meditation, retaining GM Meditation
  at Lord.
- [x] **MINO-10** Preserve HP growth while adding magic access.
- [x] **MINO-11** Make trainers, guilds, books, casting and screens use the same eligibility/progression definition.
- [x] **MINO-12** Test every school before/after promotion, each legal rank and pre-promotion GM refusal.
- [x] **MINO-13** Test existing saves, fresh/native/custom recruits, inactivity, travel and fresh reload.
- [x] **MINO-14** Restore vanilla eligibility when disabled and refuse incompatible enhanced saves without lowering
  mastery or erasing spells.
- [x] **MINO-15** Persist the selected path and required capabilities explicitly.

Source and existing controls: [required progression](mm8-mods-and-custom-characters.md#minotaur-and-minotaur-lord),
[class rules](../src/Engine/MM8/MM8ClassRules.h), [character consumers](../src/Engine/Objects/Character.cpp).

## 21. Dragoon

- [x] **DRAGOON-01** Define and audit MM8-specific base/promoted progression, growth, mastery and equipment rules.
- [x] **DRAGOON-02** Use the generic class/recruit registration contract and reserve no guessed native class or roster
  number.
- [x] **DRAGOON-03** Implement creation/starting-class policy and the intended Inn candidate/availability conditions.
- [x] **DRAGOON-04** Implement the audited native promotion adapter and its prerequisites, rewards and repeat
  refusals.
- [x] **DRAGOON-05** Keep MM8's two-tier model independent of MM7's class forms and native IDs.
- [x] **DRAGOON-06** Connect skill purchases, trainers, books, casting, tooltips and character screens to the class
  definition.
- [x] **DRAGOON-07** Persist class/definition identity, progression, equipment, resources and required capabilities.
- [x] **DRAGOON-08** Verify missing/disabled definitions refuse before publication and preserve the source save.
- [x] **DRAGOON-09** Exercise ordinary creation/recruitment, training, promotion, combat, travel and fresh-process
  continuation.

Source and existing controls: [MM8 mod requirements](mm8-mods-and-custom-characters.md), [class/recruit
contract](../src/Engine/MM8/MM8RecruitCatalog.h), [MM7 reference behavior](mm7-dragoon.md).

## 22. Fortune's Turn

- [x] **FORTUNE-01** Port unified chest and non-chest reroll behavior through verified MM8 providers.
- [x] **FORTUNE-02** Keep launch enablement, session dice checkbox and chest-only compatibility distinct.
- [x] **FORTUNE-03** Preserve random chest-slot provenance, fixed items, flags, traps and eligibility.
- [x] **FORTUNE-04** Implement monster gold/drop/item rerolls and once-only corpse/source retirement.
- [x] **FORTUNE-05** Implement clicked random-event item rerolls without replaying unrelated event effects.
- [x] **FORTUNE-06** Implement MM8 bounty rerolls using eligible pools and current completion/period state.
- [x] **FORTUNE-07** Implement actual MM8 reward trades/services or record evidence-backed absence for each inherited
  source family.
- [x] **FORTUNE-08** Implement successful eligible random weapon-enchantment rerolls with one original mana/recovery
  charge.
- [x] **FORTUNE-09** Provide ordinary item previews and correct Reroll/Take/cancel/exit behavior.
- [x] **FORTUNE-10** Prevent preview identification, artifact collection, duplicate payment and duplicate rewards.
- [x] **FORTUNE-11** Use native MM8 RNG, pools and generation semantics for accepted rolls.
- [x] **FORTUNE-12** Persist required chest provenance, consumed sources and pending-offer receipts explicitly.
- [x] **FORTUNE-13** Verify travel, refill, save/reload, disable/re-enable and source cancellation.
- [x] **FORTUNE-14** Verify combinations with All Artifacts and Storage.
- [x] **FORTUNE-15** Include eligible random bookshelf rewards explicitly, including random books, using each
  shelf's native MM8 item type, treasure level, exclusions and eligibility.
- [x] **FORTUNE-16** Route bookshelf offers through the shared preview/Reroll/Take flow and Chests & other loot
  control. Fixed books, quest items and lore-only interactions keep their native behavior.
- [x] **FORTUNE-17** Execute bookshelf prerequisites, costs, traps and unrelated event effects once. Preserve
  consumed-source and pending-offer state through repeated clicks, cancel/exit and refused item delivery.
- [x] **FORTUNE-18** Verify bookshelf rerolls, Take, full inventory, occupied cursor, dungeon exit/re-entry, refill,
  fresh reload and mod toggles without duplicate rewards or preview identification/collection.

Source and existing controls: [Fortune requirements](mm8-mods-and-custom-characters.md#fortunes-turn-coverage),
[monster loot UI](../src/GUI/UI/UIMonsterLoot.h), [existing mod mechanisms](mods-and-atlas.md).

## 23. All Artifacts, Storage and Three Rings

- [x] **REWARD-01** Port All Artifacts using the actual MM8 random pool and the intended lifted generation cap.
- [x] **REWARD-02** Separate native generated flags from mod collected uniqueness and preserve an honest generated
  ledger.
- [x] **REWARD-03** Implement collected-state initialization/versioning without inferring collection from previews or
  discarded rolls.
- [x] **REWARD-04** Verify reroll, purchase, reward, pickup, deposit/withdraw, loss and refill transitions cannot
  duplicate artifact ownership.
- [x] **REWARD-05** Verify disabling/re-enabling compatible ledgers preserves state and incompatible continuation
  refuses.
- [x] **REWARD-06** Choose a verified native storage owner or an explicit mod-owned stash, with independent durable
  ownership.
- [x] **REWARD-07** Prevent map refill/respawn from deleting stored items.
- [x] **REWARD-08** Implement ordinary deposit/withdraw, full inventory, held item and repeated-action refusal safely.
- [x] **REWARD-09** Preserve raw item state and artifact collection receipts through storage transfers.
- [x] **REWARD-10** Verify Storage and All Artifacts across fresh reload and combined Fortune's Turn transactions.
- [x] **REWARD-11** Complete MM8 native Arcomage championship reward access, full-chest retry and once-only claim
  behavior.
- [x] **REWARD-12** Verify championship results, totals, quest effects and the Warlord reward remain canonical.
- [x] **REWARD-13** Verify supported portable ring equipment effects, broken/removed state, stacking and temporary
  skill/mastery rules.
- [x] **REWARD-14** Keep legacy Architect training traits preserved without silently introducing new training
  permission.
- [x] **REWARD-15** Verify reward claims and trait ownership through ordinary profile saves, travel, refill and fresh
  reload.
- [x] **REWARD-16** Keep cross-title ring transfer outside this delivery verdict until the deferred transfer feature
  exists.

Source and existing controls: [mod ownership](mm8-mods-and-custom-characters.md), [Three
Rings](arcomage-three-rings.md), [artifact effects](../src/Engine/Mods/ArcomageArtifacts.cpp), [fork
owner](../src/Engine/Snapshots/MM8ForkState.h).

## 24. Vendor refresh, portraits, armor and mod combinations

- [x] **MOD-01** Port fresh stock once per eligible MM8 shop/guild visit using native generators and deadlines.
- [x] **MOD-02** Cover standard/special banks, every relevant school inventory and all physical groups.
- [x] **MOD-03** Prevent repeated tab changes from refreshing again and preserve closed/banned/eligibility refusals.
- [x] **MOD-04** Restore ordinary deadline behavior when refresh is disabled.
- [x] **MOD-05** Provide validated custom portrait/mood assets with safe native fallback.
- [x] **MOD-06** Bind custom presentation to retained identity across every active position, inactivity, reorder and
  reload.
- [x] **MOD-07** Provide validated armor AC overrides using MM8 item identities without modifying original archives.
- [x] **MOD-08** Keep native templates intact on invalid override input and report useful effective status.
- [ ] **MOD-09** Make every requested feature independently selectable with explicit dependencies.
- [ ] **MOD-10** Verify each mod alone and every combination sharing state or eligibility.
- [x] **MOD-11** Exercise Fortune's Turn + All Artifacts + Storage together through refill, travel and fresh reload.
- [ ] **MOD-12** Exercise enhanced Minotaurs/custom recruits/Dragoon with equipment, portrait and reward features
  together.
- [x] **MOD-13** Verify disable/re-enable, missing definitions, corrupt state, canceled previews, repeated Take and
  failed writes.
- [ ] **MOD-14** Verify vanilla-off controls preserve the original baseline and sibling-title behavior.
- [x] **MOD-15** Port the default-enabled horseshoe reward popup for 2–10 skill points, with body/portrait use,
  retained recipient identity, cancel preservation, once-only consumption, native 2-point disabled behavior and
  ordinary save/reload. Requested 2026-12-06. See the [horseshoe plan](mm8-mods-and-custom-characters.md#planned-horseshoe-skill-point-choice).

Source and existing controls: [full mod checklist](mm8-mods-and-custom-characters.md), [private mod
interfaces](../src/Engine/Mods/PrivateMods.h), [Atlas/mod behavior](mods-and-atlas.md).

## 25. Atlas, builds, installation and diagnostics

- [ ] **DELIVERY-01** Connect Atlas MM8 launch to the verified title-locked helper, data root and intended persistent
  profile.
- [ ] **DELIVERY-02** Keep MM8 settings, mod assets and environment variables independent from MM6/MM7.
- [ ] **DELIVERY-03** Show effective enabled capabilities and missing dependencies in the read-only session status
  surface.
- [ ] **DELIVERY-04** Verify actual helper metadata, version, architecture, linkage, credits/notices and native app
  icon.
- [ ] **DELIVERY-05** Build from one frozen source/dependency configuration with reproducible artifact identity.
- [x] **DELIVERY-06** Preserve OpenEnroth history, license, notices and attribution.
- [ ] **DELIVERY-07** Verify staged helper startup, title refusal and native-profile continuation before installation.
- [x] **DELIVERY-08** Take a fresh verified external snapshot of protected owner saves/settings before replacing an
  installed app.
- [x] **DELIVERY-09** Compare protected data before/after installation and bounded owner-copy load checks.
- [ ] **DELIVERY-10** Verify Atlas launches the installed MM8 helper and preserves sibling helper identity/behavior.
- [ ] **DELIVERY-11** Verify normal quit, crash reporting, collector exit metadata, diagnostics and bounded retention.
- [ ] **DELIVERY-12** Verify requested recording settings and permission-dependent behavior separately from logic
  tests.
- [ ] **DELIVERY-13** Measure long-session memory, CPU/frame pacing, file growth, resource cleanup and repeated title
  sessions.
- [ ] **DELIVERY-14** Verify ordinary installed save/quit/relaunch/load with hardware input and heard media.
- [x] **DELIVERY-15** Remove superseded installed/staged bundles only after replacement verification under the app
  policy.
- [x] **DELIVERY-16** Leave profiles and saves intact unless a separate repair/cleanup scope authorizes a change.
- [x] **DELIVERY-17** Keep public distribution optional and exclude proprietary assets, saves, private mods and
  diagnostics from any release.

Source and existing controls: [launcher](../launcher/GameBuild.swift), [assembly](../launcher/assemble.py),
[testing](testing.md), [privacy](source-and-privacy.md), [agent/app policy](../AGENTS.md).

## 26. Verification discipline and final acceptance

- [x] **VERIFY-01** Maintain one finite requirement-to-source/test/content-disposition matrix.
- [x] **VERIFY-02** Distinguish parser/unit, ordinary-input headless, hidden rendering, fresh-process, native
  compatibility and owner-visible evidence.
- [x] **VERIFY-03** Use focused checks for local changes and disconnected code, then broad suites/chains at
  transaction milestones.
- [x] **VERIFY-04** Run the MM7 shared-core controls and relevant MM6 controls after shared changes.
- [x] **VERIFY-05** Verify expected skips separately and run required enabled gates with their flags enabled.
- [x] **VERIFY-06** Use meaningful fix-reverted or independent negative controls for actual repaired behavior.
- [x] **VERIFY-07** Keep real data, saves, logs, images and detailed evidence private and source-linked through
  bounded summaries.
- [x] **VERIFY-08** Use deterministic comparisons at the same admission boundary without hiding RNG/state differences.
- [x] **VERIFY-09** Verify strict title filtering, exact disposable markers, safe slots and no owner-profile access in
  tests.
- [ ] **VERIFY-10** Complete fresh/resumed campaign checks and supported native-import continuation on the frozen
  candidate.
- [ ] **VERIFY-11** Complete required vanilla and mod combinations against that candidate.
- [ ] **VERIFY-12** Complete hidden full-frame review for all affected UI surfaces and related controls.
- [ ] **VERIFY-13** Complete owner-only visible Mac input, sound/movie and extended-play acceptance.
- [x] **VERIFY-14** Audit each explicit requirement and artifact against current evidence before a completion claim.
- [ ] **VERIFY-15** Confirm final source is committed, relevant checks passed and installed artifact identity matches
  the accepted candidate.
- [ ] **VERIFY-16** Close the goal only when the full original campaign, required mods/customs, durable saves and
  installed acceptance requirements are proved.

Source and existing controls: [test policy](testing.md), [implementation completion
criteria](mm8-implementation-plan.md#completion-criteria), [MM7 evidence model](mm7-audit.md), [MM6 gate
model](mm6-playthrough-go-no-go.md).

## Execution constraints

Use bounded lane ownership and the live local mailbox. Codex leads MM8 planning and assigns Claude and subagent
lanes. Worktree/cache/artifact counts are uncapped within the development image's capacity. Leave active MM6 work alone.
Use one guarded coordinator for regular checks, with at most two eligible GAME children globally and exclusive UNIT
execution. Serialize specialized profile/campaign/capture phases and keep builds/source edits outside checked jobs.
Resource admission, abort thresholds and free-space floors follow [testing](testing.md#required-regression-cadence).
Preserve staged changes, local-only commits and ignored private files before worktree retirement.

Development builds, auxiliary MM8 checkouts, captures, temporary profiles, logs and other non-product artifacts live
on the SSD development volume. Use the checked SSD launcher and external temporary/cache paths. Main title checkouts,
installed game data and live profiles/saves retain their authorized locations. Refuse a missing SSD instead of silently
writing development artifacts to the system disk.

Progress images have no independent count cap within the development image's capacity. Capture a fresh image after
each development update and reserve capacity before writing. Keep images and receipts physically on the SSD and
retain useful comparison evidence. During an ABI rebuild, finish the consistent candidate before running a capture.

Batch **3–4 implementation steps before routine test rounds**, including disconnected code and subagent work.
Then run focused checks. Full unit/title suites and chains run periodically at coherent transaction milestones.
Shared Character changes require rebuilt objects and the applicable MM7/MM6 controls. An actual failure or ABI/save
consistency issue may need an earlier focused check. See [testing](testing.md#targets) and
[the agent workflow](agent-workflow.md#implementation-and-test-cadence) for the owner-directed policy.

The mounted development image's size is the allocation limit for compiler caches, build trees, development tools,
auxiliary worktrees, captures, logs and temporary/private artifacts. The former fixed 128 GB ceiling is removed.
Preserve live saves and evidence, and reclaim reproducible cache/build output first when space is needed.
Reconcile temporary resources at round end after preserving their contents. Maintain at least 10 GiB free and
the launcher command reserve. There are no independent cache, worktree or artifact count limits.
See [storage policy](build-and-dev-setup.md#external-development-storage).

## Separately deferred work

The following rows preserve planned scope without making it a condition of the present P0–P9 campaign/mod verdict.
Implement them only under the applicable authorization and priority. They are distinct from native-save import and
generic local custom-character registration.

- [ ] **FUTURE-01** Design the adjustable creation-budget option with independent native/custom choice and a bounded
  nonnegative value including zero.
- [ ] **FUTURE-02** Preserve MM8's native fifteen-point baseline, native exchange rules and legal stat bounds.
- [ ] **FUTURE-03** Show the effective budget honestly and define reset/default behavior without changing existing or
  recruited characters.
- [ ] **FUTURE-04** Keep creation-budget planning separate from current enhancement/mastery rules.
- [ ] **FUTURE-05** Design the deferred Atlas MM6→MM7→MM8 character/party interpreter after campaigns and durable
  saves work.
- [ ] **FUTURE-06** Define title-neutral transfer records with independent source readers, mapping policies and
  destination writers.
- [ ] **FUTURE-07** Start with reviewed manual mappings for the Dragoon/Minotaur cohort, then add procedural profiles
  and explicit overrides.
- [ ] **FUTURE-08** Preview losses, substitutions, promotion/mastery limits, Light/Dark incompatibilities and missing
  mod dependencies.
- [ ] **FUTURE-09** Preserve source saves and create a new destination with conversion receipts.
- [ ] **FUTURE-10** Never copy quests, native IDs, event state or raw file bytes across titles.
- [ ] **FUTURE-11** Plan standalone Atlas Arcomage, the separate challenge and additional opponents in their own
  deferred scope.

## GrayFace per-entry closure ledger

This is the exhaustive identifier checklist for the existing pinned catalog. Descriptions, native anchors and
historical labels stay in the [canonical reference](mm8-grayface-patch-reference.md). Every entry below needs a
current MM8 disposition under GF-01 through GF-10. A historical shared/gated/mm8 label is not a completion receipt.
Record implementation plus tests, proven existing equivalence, or justified non-applicability. Fixes default on where
specified, with the vanilla comparison route preserved.

The closure set contains 172 unique fixes and seventeen features. D19 aliases E6, and D20 aliases M31. Keep those two
file-level aliases accounted for without counting them as additional fixes.

### Shared MM6–MM8 fixes

- [x] **GF-S1** Close [S1](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S2** Close [S2](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S3** Close [S3](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S4** Close [S4](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S5** Close [S5](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S6** Close [S6](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S7** Close [S7](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S8** Close [S8](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S9** Close [S9](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S10** Close [S10](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S11** Close [S11](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-S12** Close [S12](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S13** Close [S13](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-S14** Close [S14](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S15** Close [S15](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S16** Close [S16](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S17** Close [S17](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
  The typed positive-total correction defaults on through `fix_item_generation`. Explicit off-mode and zero-total
  hook-bypass controls preserve the native comparison route. ANY and enchantment choices are separate contracts.
- [x] **GF-S18** Close [S18](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S19** Close [S19](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S20** Close [S20](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S21** Close [S21](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S22** Close [S22](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S23** Close [S23](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S24** Close [S24](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S25** Close [S25](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S26** Close [S26](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S27** Close [S27](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-S28** Close [S28](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S29** Close [S29](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [x] **GF-S30** Close [S30](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-S31** Close [S31](mm8-grayface-patch-reference.md#shared-by-mm6-to-mm8) with a current MM8 disposition and evidence.

### Shared MM7/MM8 fixes

- [x] **GF-M1** Close [M1](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M2** Close [M2](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M3** Close [M3](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M4** Close [M4](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M5** Close [M5](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M6** Close [M6](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M7** Close [M7](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M8** Close [M8](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M9** Close [M9](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M10** Close [M10](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M11** Close [M11](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M12** Close [M12](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M13** Close [M13](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M14** Close [M14](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M15** Close [M15](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M16** Close [M16](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M17** Close [M17](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M18** Close [M18](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M19** Close [M19](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M20** Close [M20](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M21** Close [M21](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M22** Close [M22](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M23** Close [M23](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M24** Close [M24](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M25** Close [M25](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M26** Close [M26](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M27** Close [M27](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M28** Close [M28](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M29** Close [M29](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M30** Close [M30](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M31** Close [M31](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M32** Close [M32](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M33** Close [M33](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M34** Close [M34](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M35** Close [M35](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M36** Close [M36](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M37** Close [M37](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M38** Close [M38](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M39** Close [M39](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M40** Close [M40](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M41** Close [M41](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [x] **GF-M42** Special-artifact identification, repair and sale use the default-on MM8 correction, with native
  cutoff controls and zero-value sale refusal. See [native shop transactions](mm8-status.md#native-shop-transactions).
- [x] **GF-M43** Close [M43](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.
- [ ] **GF-M44** Close [M44](mm8-grayface-patch-reference.md#shared-by-mm7-and-mm8) with a current MM8 disposition and evidence.

### MM8-specific fixes

- [x] **GF-E1** Close [E1](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E2** Close [E2](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E3** Close [E3](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E4** Close [E4](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E5** Close [E5](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E6** Close [E6](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E7** Close [E7](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E8** Close [E8](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E9** Close [E9](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E10** Close [E10](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E11** Close [E11](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E12** Close [E12](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E13** Close [E13](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E14** Close [E14](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [ ] **GF-E15** Close [E15](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [ ] **GF-E16** Close [E16](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [ ] **GF-E17** Close [E17](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E18** Close [E18](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E19** Native Flute routing is default-on and independently switchable. Unit and actual item-use controls
  verify Flute when enabled and the original Heal sample when disabled at `1eaa3229b`. Heard playback remains separate.
- [ ] **GF-E20** Close [E20](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.
- [x] **GF-E21** Shared default-on unimplemented-spell filtering excludes MM8 Paralyze. Actual-caster controls cover
  corrected selection and native completed lost turns without Dispel. Turn-based variant acceptance remains under
  COMBAT-07. See [E21](mm8-grayface-patch-reference.md#mm8-only).
- [x] **GF-E22** Close [E22](mm8-grayface-patch-reference.md#mm8-only) with a current MM8 disposition and evidence.

### Older MM8 and Mok fixes

- [ ] **GF-O1** Close [O1](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O2** Close [O2](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O3** Close [O3](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O4** Close [O4](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O5** Close [O5](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O6** Close [O6](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O7** Close [O7](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O8** Close [O8](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O9** Close [O9](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O10** Close [O10](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O11** Close [O11](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O12** Close [O12](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O13** Close [O13](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O14** Close [O14](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O15** Close [O15](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O16** Close [O16](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O17** Close [O17](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O18** Close [O18](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O19** Close [O19](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O20** Close [O20](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O21** Close [O21](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O22** Close [O22](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O23** Close [O23](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O24** Close [O24](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O25** Close [O25](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O26** Close [O26](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O27** Close [O27](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O28** Close [O28](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O29** Close [O29](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O30** Close [O30](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O31** Close [O31](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O32** Close [O32](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O33** Close [O33](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O34** Close [O34](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O35** Close [O35](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O36** Close [O36](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O37** Close [O37](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-O38** Close [O38](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-O39** Close [O39](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.

### Mok crash fixes

- [x] **GF-K1** Close [K1](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [x] **GF-K2** Close [K2](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-K3** Close [K3](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.
- [ ] **GF-K4** Close [K4](mm8-grayface-patch-reference.md#older-mm8-list-and-moks-patch) with a current MM8 disposition and evidence.

### Hook-only fixes

- [x] **GF-H1** Close [H1](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H2** Close [H2](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H3** Close [H3](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H4** Close [H4](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H5** Close [H5](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H6** Close [H6](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H7** Close [H7](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H8** Close [H8](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H9** Close [H9](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H10** Close [H10](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H11** Close [H11](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [x] **GF-H12** Close [H12](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [ ] **GF-H13** Close [H13](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.
- [ ] **GF-H14** Close [H14](mm8-grayface-patch-reference.md#hook-only-fixes) with a current MM8 disposition and evidence.

### Data and script fixes

- [x] **GF-D1** Close [D1](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D2** Close [D2](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D3** Close [D3](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D4** Close [D4](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D5** Close [D5](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D6** Close [D6](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D7** Close [D7](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D8** Close [D8](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D9** Close [D9](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D10** Close [D10](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D11** Close [D11](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D12** Close [D12](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D13** Close [D13](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D14** Close [D14](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D15** Close [D15](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D16** Close [D16](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D17** Close [D17](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.
- [x] **GF-D18** Close [D18](mm8-grayface-patch-reference.md#data-and-script-fixes) with a current MM8 disposition and evidence.

### Patch features

- [ ] **GF-P1** Close [P1](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [x] **GF-P2** Close [P2](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [x] **GF-P3** Close [P3](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P4** Close [P4](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P5** Close [P5](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P6** Close [P6](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [x] **GF-P7** Close [P7](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [x] **GF-P8** Close [P8](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P9** Close [P9](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [x] **GF-P10** Close [P10](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P11** Close [P11](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P12** Close [P12](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P13** Close [P13](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P14** Close [P14](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [x] **GF-P15** Close [P15](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P16** Close [P16](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.
- [ ] **GF-P17** Close [P17](mm8-grayface-patch-reference.md#patch-features) with a current MM8 disposition and evidence.

Cross-check D19→E6 and D20→M31 in the data-file ledger. Separately dispose of the patch-only historical bugs, UI.txt
repairs and MM7-only lines listed under [Left out](mm8-grayface-patch-reference.md#left-out). Native buff storage does
not by itself close S7 stronger/shorter reapplication, and native chest persistence does not by itself close O20/P13
optional reflow behavior.

## Source

- [MM8 implementation plan](mm8-implementation-plan.md), [status](mm8-status.md), [architecture](mm8-architecture.md),
  [data and rules](mm8-data-and-rules.md)
- [Required mods/custom characters](mm8-mods-and-custom-characters.md), [GrayFace
  catalog](mm8-grayface-patch-reference.md), [open questions](open-questions.md)
- [Session/profile implementation](../src/Engine/MM8/MM8SessionPersistence.cpp), [profile
  admission](../src/Engine/MM8/MM8SessionProfile.cpp), [owned resources](../src/Engine/MM8/MM8SessionResources.h)
- [Native session controls](../test/Bin/GameTest/GameTests_MM8Saves.cpp), [ordinary profile
  controls](../test/Bin/GameTest/GameTests_MM8SessionPersistence.cpp)
- [Recruitment controls](../test/Bin/GameTest/GameTests_MM8Recruitment.cpp), [Inn
  controls](../test/Bin/GameTest/GameTests_MM8Inn.cpp), [UI
  controls](../test/Bin/GameTest/GameTests_MM8CharacterUI.cpp)
- [Testing](testing.md), [source/privacy](source-and-privacy.md), [agent workflow](agent-workflow.md), [project
  instructions](../AGENTS.md)

See also: [MM8 status](mm8-status.md), [Implementation plan](mm8-implementation-plan.md), [Mods and custom characters](mm8-mods-and-custom-characters.md), [Open questions](open-questions.md)
