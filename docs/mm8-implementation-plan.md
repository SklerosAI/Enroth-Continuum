# MM8 implementation plan

A source-linked roadmap from the verified local MM8 installation to a complete, isolated and save-durable MM8 campaign.

## Scope and reading map

The foundation authorization dates to 2026-11-27. The December 12–13 100-outcome source milestone is complete on
[MM8 status](mm8-status.md). Use the [remaining-work plan](remaining-work-plan.md#mm8-remaining-order) for remaining
slices and acceptance boundaries. The foundation design below is not a request to repeat accepted work.
The historical implementation authorization dates to 2026-11-27. The owner now authorizes research and planning
only on 2026-12-07. Development remains paused. Use the [remaining-work plan](remaining-work-plan.md#mm8-remaining-order)
The foundation authorization dates to 2026-11-27. The December 12 owner instruction resumes MM8 after
documentation cleanup, in ten-item rounds with affected builds/tests. Use the [remaining-work plan](remaining-work-plan.md#mm8-remaining-order)
The foundation authorization dates to 2026-11-27. The current documentation pass prepares a later MM8 restart.
It starts no implementation or gameplay tests. Use the [remaining-work plan](remaining-work-plan.md#mm8-remaining-order)
for the current proposed slices and acceptance boundaries. The foundation design below is not a request to repeat it.
The historical inspected baseline is `4d1e9c714`. Codex reviews shared/MM7 integration, party, saves, UI and delivery.
Claude reviews MM6 lessons and MM8 data/rules. The local mailbox coordinates document ownership and cross-review.

Read the [architecture](mm8-architecture.md) for proposed shared services, [data and rules](mm8-data-and-rules.md)
for wire-format and executable evidence, and [asset readiness](mm8-assets.md) for the installation checks.
[MM8 status](mm8-status.md) remains the authority for what actually runs.
Use the [validation plan](mm8-validation-plan.md) for the current remaining-work order and evidence-depth triage.
The milestones below retain the implementation design and do not require repeating completed foundations.

The target is the complete original MM8 campaign on the owner's Apple Silicon Mac: creation, recruitment,
exploration, combat, progression, all original content and branches, interface/media, ending and durable local saves.
Preserve OpenEnroth attribution and MM6/MM7 behavior. Keep all proprietary files and detailed evidence private.
The owner also requires [MM8 mods and custom-character support](mm8-mods-and-custom-characters.md): easy Inn recruit
registration, enhanced Minotaur Self and chosen Light/Dark progression with Cleric SP growth, Fortune's Turn,
Dragoon and the other existing mods. The continuing source has a Light/Dark creation selector whose current
acceptance is recorded on the status page.
Dragoon and the other existing mods. Check the continuing MM8 status for the current Light/Dark creation selector
implementation and acceptance.
These are opt-in for play and required delivery after their vanilla foundations work. Vanilla completion remains
a separate verdict. Cross-title party transfer is a deferred follow-on described below. A public release remains optional.

## What the research establishes

This table records the November 27 discovery checkpoint. Its missing-reader, roster and launcher findings are
historical. Current source, the installed delivery and the title status supersede those implementation gaps.

| Finding | Evidence level | Consequence |
| --- | --- | --- |
| The canonical owned installation matches the installer. | Local file comparison and installer integrity check | No additional full installation or asset download is needed to start. |
| Existing LOD/VID readers can enumerate MM8 archives. | Existing-tool parse | Reuse archive libraries, with runtime open policy checked separately. |
| Recognized compressed map/image/sprite payloads pass decompression checks. | Local structural inspection | Reuse primitives after checking field semantics. |
| Representative bitmap, icon and sprite entries decode with `LodTool`. | In-memory PNG conversion | Reuse the renderer. Full rendering remains unverified. |
| Language names are 64 bytes. The current reader truncates them to 16. | Local data and primary format reference | Repair the directory layout and preserve strict lookup. |
| Language payload headers are 96 bytes, not the existing 48-byte form. | All language entries checked in memory | Add archive-aware decoding over existing compression primitives. |
| Four-member assumptions extend beyond `Party`. | Current source | Migrate selection, combat, targeting, events, UI and saves through one party contract. |
| MM8 native IDs collide with MM7 class/skill/spell assumptions. | Source and pinned public reference | Append new semantic values and translate native numbers at boundaries, never cast them. |
| The owned GOG 1.0 image differs from the public reference's 1.1 relink. Its tables are located separately. | Local PE/table comparison | Use recognized 1.0 input and per-table addresses. |
| Atlas has no MM8 build/profile launch model. | Current source | Detection and assembly placeholders are not a runnable helper. |

Local research reports live under `local-game-data/mm8/plan-research-2026-11-27/`. The private wiki links them.
They contain exact manifests and checksums, which must not be copied into these pages or the live mailbox.
None of this evidence establishes an MM8 runtime session, native save compatibility or a campaign result.

## Implementation strategy

Retain the shared engine and its tested primitives. Centralize title selection, resource roles, party access,
catalog queries, presentation layout and save transactions where a third title exposes an existing split.
Add MM8-specific codecs and rules at those boundaries. The [architecture plan](mm8-architecture.md) defines each seam.

Use a narrow vertical slice to expose integration errors early, then expand to complete systems. The first slice is
an ordinary input-created character, a real map, one ordinary recruit transaction, a basic fight and a fresh-process
save/load. It is a development gate only. It does not reduce the final campaign scope.

Avoid a third parallel engine, wholesale MM6 copying, a universal rules language, a data conversion pipeline that
duplicates the installed game, and a broad rewrite of working MM6/MM7 behavior. Retain title-owned wrappers when
sharing a helper would hide different semantics. Sharing code is valuable only when the shared contract is true.

## Decisions to freeze before implementation

The owner specifies that MM8 GrayFace gameplay fixes default on. Keep individual fix controls and the verified
vanilla comparison route. The owner-requested custom mods remain opt-in and lower priority than the runtime foundation.

| Decision | Recommended default | Evidence needed before freezing |
| --- | --- | --- |
| Asset location | Read the existing Atlas MM8 Game Data directory in place. | Confirm explicit-path startup and title validator use the same root. |
| Runtime | Dedicated title-locked MM8 helper over the common libraries. | Review CLI, test filtering, startup paths and bundle identity together. |
| Profiles | Separate MM8 developer and Atlas profiles, with explicit user-path support. | Refusal tests for foreign slots/config and mixed-title environment variables. |
| Character state | Stable roster ownership plus ordered occupied active slots. | Verify native recruitment, protagonist, dismissal and inn semantics. |
| IDs | Existing semantic enums, title-specific native maps and valid-ID sets. | Collision audit, unchanged MM6/MM7 encoding and lossless codec maps. |
| Persistence | One native-MM8 snapshot/LOD codec for read and write. | Complete owners, exact native layouts and private continuation evidence. |
| Fork-only state | Versioned extra save entries if proven compatible. EC8 only as a justified fallback. | Native tolerance, extension-loss policy and complete fork resume. |
| Presentation | Shared widgets/rendering with title layout and art/body metadata. | Original resource/anchor/state contract and whole-frame references. |
| Rule sources | Owned text/binary data and validated original-executable reads. | Variant recognition, table bounds and consumer-level native evidence. |
| Fix policy | MM8 GrayFace fixes default on, with individual controls and a vanilla comparison route. | MM8-specific fix catalog and behavior controls. |

Native-save compatibility is part of the full implementation track, not evidence supplied by the current asset audit.
If native compatibility is intentionally deferred, record that limitation explicitly in the release verdict.
Do not silently label a narrower save-capable prototype a full MM8 implementation.

## Dependency-ordered work

Each gate ends in a source-linked result, focused checks and an updated title status. Later gates do not erase
unresolved earlier prerequisites. The cost model in [data and rules](mm8-data-and-rules.md) separates reuse,
parameterization and new behavior. No line-count or time estimate substitutes for closing a contract.

| Gate | Work and dependencies | Exit evidence |
| --- | --- | --- |
| P0: discovery | Data, executable variants, native IDs, roster and wire layouts | Reviewed evidence and explicit unresolved contracts |
| P1: title/resources | Explicit startup, profiles, validators, archive roles and audio source | Existing titles unchanged. MM8 metadata/archive opening |
| P2: catalogs/world | P0–P1, tables, maps/deltas, frames and events | Required references resolve or block explicitly |
| P3: roster/rules | Stable identities, occupied slots and class/skill/spell mapping | Existing titles unchanged. Empty/full-party and identity tests |
| P4: vertical slice | P1–P3, creation, initial world, recruit, fight and services | Ordinary input-driven first-map session, without injected outcomes |
| P5: durable session | P3–P4, declared owners, staging and atomic transaction | Manual/quick/auto saves and fresh loads. Failure preserves old slots |
| P6: vanilla systems | P2–P5, complete classes, abilities, services, travel and events | Full system matrix through ordinary actions and save/reload |
| P7: campaign/compatibility | P6, native codec and all quest branches/endings | Fresh/resumed chains and private native-save continuation evidence |
| P8: audit/install | P7, UI/media, owner Mac play and frozen common build | Installed input/audio/saves and MM6/MM7 isolation |
| P9: requested mods | P3/P5 extension hooks, verified vanilla providers and P8 baseline | Full mod checklist, custom Inn registration and Minotaur progression |

P0–P2 can overlap in research, not by making up missing contracts. P3's shared refactors proceed in small proven
steps. P5 begins with the ownership design before P4 lands, so the slice never grows a disposable save format.
The first graphical gate can precede broad content completion, but acceptance stays explicitly bounded.
P3/P5 include extension connections from the start. Mod adapters can follow each verified vanilla provider, but P9
closes only with the full [requested feature suite](mm8-mods-and-custom-characters.md), its combinations, installed
controls and durable saves. A vanilla-only MM8 release does not satisfy the expanded implementation scope.

## P0: finish source discovery once

Record discoveries in the existing `local-game-data/private-wiki/mm8/STATUS.md`, with inputs, source revision, method
and evidence level, and retain reports in the dated research folder. No new registry infrastructure is needed.
Distinguish presence, framing, decoded fields, semantics, runtime and campaign evidence. Reuse reports whose inputs
are unchanged and re-run only affected checks when a source changes.

The completed inspections and remaining operations are concrete:

1. Reuse the completed executable discovery: GOG's `MM8.exe` is a launcher stub, and `MM8-Rel.exe` is the readable
   1.0 game. Public references target a 1.1 relink with nonuniform table offsets. The private address mapping and
   [data/rules page](mm8-data-and-rules.md) supply located tables and cross-reference evidence. Implement recognition
   and bounded readers against those findings. Do not restart the search or accept an address merely because it is file-backed.
2. Repair the planned language-archive contract: 64-byte directory names and 96-byte payload headers. Test long names,
   common prefixes, strict collision handling, decompression and reader/writer round trips before using MM8 resources.
3. Compare every required binary-table and map record with current snapshots, including fields the engine reads and
   trailing data. Record shared layout, changed layout or unresolved status separately from semantic compatibility.
4. Build a private reference graph joining map metadata, base/delta maps, scripts/strings, houses, NPCs, items,
   monsters, frames, sounds and textures. Distinguish unused shipped records from player-reachable content.
5. Decode the MM8 event dialect and census used opcodes/variables/selectors. Connect each required operation to a
   planned handler and each quest route to the data it needs. Unknown reachable behavior blocks the affected gate.
6. Establish creation/recruitment/protagonist identity, class families/promotions, mastery/learning, equipment/body
   rules, all ability categories, stat/condition/regeneration rules and death/respawn behavior.
7. Obtain private native save fixtures only through a legitimate native session or existing owner files. None were
   created by this research. Never manufacture a native compatibility result from synthetic round trips alone.

The planning pass already establishes the language directory/payload layout and candidate framing for every owned
MM8 base/delta map, with MM7 controls. The table and event layout dispositions are recorded in [data and rules](mm8-data-and-rules.md).
Implementation reuses those results and adds production-reader, cross-reference and behavioral tests. It does not
repeat the whole discovery pass merely because another coding session starts.

## Historical first implementation changes

This is the historical foundation sequence. These foundations are implemented on the continuing MM8 branch.
Use the remaining-work and validation plans for new work after authorization:

1. **Language LOD boundary.** Start in `Library/Lod/LodSnapshots`, reader/writer tests and `Library/LodFormats`.
   Add full-width native names, archive-aware payload decoding and synthetic common-prefix/long-name/size/bounds
   tests. Verify unchanged older archive round trips and local strict opening/decoding of language entries.
   Do not add `GameTitle::MM8` to a live gameplay path merely to exercise this library change.
2. **Recognized rules and catalogs.** Extract the existing PE mapper, keep MM6 recognition intact, and add the
   established GOG 1.0 table mapping behind MM8-owned loaders. Resolve table bounds and native-to-engine ID maps
   before their first shared consumer. Test original variants, wrong images and both directions of ID conversion.
3. **Party view before recruitment.** Preserve `pCharacters` iteration/indexing while introducing stable ownership.
   Fix contiguity, deep-copy/move and fixed-wire assumptions in the same small refactor. Prove MM6/MM7 equivalence
   before an MM8 recruit can enter a live session. Then integrate the explicit startup/resource/layout seams.

Each change has one owner and one baseline. Stop at a failing invariant and resolve it before combining the next
change. The overall P0–P8 order remains authoritative when a prerequisite crosses these file groups.

### Historical C4 and C5 foundation milestones

C1 establishes language archives, C2 executable rules and C3 map/binary records. C4 and C5 extend those foundations
without admitting incomplete gameplay. Codex integrates the lanes and owns resource/audio providers. Claude owns
the event dialect and text-table parsers, coordinated through the local mailbox.

- **C4: event dialect.** Parse MM8 instruction widths, five-member selectors, extra opcodes and variable IDs through
  production readers. Sweep the owned scripts and reject malformed framing and unknown semantics explicitly.
  Roster-dependent execution and unresolved map/decoration backing remain gated until their owners exist.
- **C5: text tables.** Load MM8 table rows and title bounds without MM7-only table assumptions. Parse roster and
  character-name definitions, preserving the distinction between template IDs and live roster slots. Cover blank
  rows, malformed or missing required records and the owned table set through the same APIs runtime consumers use.

At integration, run all units with owned data and references, the full MM6/MM7 game suites and their current
campaign/durability gates. Neither parser milestone proves the later input-driven first-map boot gate or native saves.

### Historical M8-BOOT acceptance

The owner sets the headless first-map session as the immediate goal after these prerequisites. Run `--game mm8`
against the owned MM8 data, create the starting party through ordinary creation-screen input, enter the first
outdoor map, walk/turn and open/close a house dialogue. Verify actual party/map and position/orientation changes,
dialogue entry/exit, absence of crashes/refusals, and exclusive MM8 data provenance. Keep full MM6/MM7 suites green.
Do not substitute an injected party, MM7 data, a parser-only test or a title-screen check. This boot gate precedes
full campaign, native-save and mod acceptance. The [status page](mm8-status.md) owns the current verdict.

An owned native reference session may need a Windows environment. It is a future evidence option, not a dependency
already installed or permission to add a VM, modify the game, or launch it during this planning task.

## Full-system coverage matrix

Each row owns both behavior and persistence. A service is not complete merely because its window opens.

| System | Required implementation | Acceptance that prevents a shallow pass |
| --- | --- | --- |
| Creation and roster | Selectable classes, stats/skills, face/voice/body, starting kit, protagonist, offers, inn, hire/dismiss/reorder | Ordinary creation and persistent recruit identity |
| Character progression | Base/growth formulas, skills/masteries, trainers, promotions, awards, XP and learning | Every vanilla family, cost and eligibility rule |
| Species | Dragon, Troll, Minotaur, Dark Elf, Vampire, Necromancer/Lich and human behavior | Gear, body, basic attacks, conditions, regeneration and abilities |
| Items/inventory | Native records, generation, artifacts, bonuses, charges, cursor, chests, equipment, repair, ID, theft and potions | Real acquisition, use and trade with raw fields preserved |
| Combat | Melee/ranged, recovery, turns, targeting/preference, damage/resistance, conditions, summons and death | Every occupied slot, variable party size and queued actions |
| Spells/abilities | Ordinary schools plus Dark Elf, Vampire and Dragon pages, learning, costs, targets, buffs, cures and travel | Mastery, refusal and cancellation |
| Maps/movement | Indoors/outdoors, collision, terrain/sky/weather, doors, lifts, water/flight, traps and interaction | Every reachable map and connection, hazards and moving state |
| NPCs/houses | Topics, recruitment, shops, guilds, trainers, temples, banks, taverns, transport and special services | UI transactions, denial, time/economy/stock effects |
| Events/quests | Used opcodes/variables, timers, answers, party queries, quest items, factions, promotions and endings | Main, side, class and mutually exclusive routes |
| World persistence | Map deltas, actor/NPC links, doors/faces/decorations, chests, items, visits, respawn and timers | Park/return and fresh load restore intended state |
| Books/travel | Journal, editable map notes, maps, spellbooks, transport, borders and portals/beacons | Ordinary progression, editing and cross-map persistence |
| Saves | Native codec, complete owners, extension policy, foreign/malformed refusal and recovery | Fresh-process continuation and interrupted writes |
| UI/input | Menus, five slots, character pages, inventory, inn, shops, targeting, tooltips and messages | Whole frame, hit areas, keyboard/focus/window/scaling |
| Sound/movies | Voices, ambience, music, combat/UI samples, room and campaign movies | Lookup, decoding, triggers, pause/skip/return and heard playback |
| Side systems | Arcomage and every reachable special interaction in the data graph | Complete interaction/rewards, refusal/repeat behavior and save/load |
| Platform/isolation | Helper, Atlas, separate profiles/config/logs/mods, title lock and app replacement | Installed launch/reload, wrong-title refusal and title succession |

Cross-system tests retain details that a row summary cannot express: rehire the same character after travel and
fresh load, inspect inactive inventory, save with held items and live projectiles, cancel spells without spending
resources, and interrupt writes without modifying the original slot. Cover all five occupied positions and empty
slots. No unsupported reachable event may silently skip, and native import leaves original files unchanged.
The roster-view refactor also preserves detached `Party` copy/move behavior. Mutating a staged travel/save copy must
not change the live party, and publication must not retain pointers into the discarded staged owner.

MM8-specific rows include the reference-reported 50-record roster/five-slot mapping, two-tier promotion families,
Regeneration as a learned skill, Dragon equipment restrictions, all twelve spellbook categories and bounty-hunting
state/commands. Verify each against [the data/rules contract](mm8-data-and-rules.md), not MM7 family arithmetic.

The private graph supplies named content rows and exact coverage. Public docs state aggregate outcomes only.
Campaign completion and full audit are separate verdicts. One ending closes neither alternate branches nor the
full-system matrix.

## Source change map

| Area | Start here | Intended change boundary |
| --- | --- | --- |
| Process/bootstrap | `OpenEnrothOptions`, `GameStarter`, `PathResolver`, `GameTitle` | Explicit title support and shared startup descriptor |
| Data and tables | `ResourceManager`, `TableSerialization`, `Engine::SecondaryInitialization`, table loaders | Archive roles and MM8 decoders into validated catalogs |
| Party identity | `Party`, `Pid`, `NPC`, `TurnEngine`, character consumers | Stable roster, occupied-member view and checked conversions |
| Rules | `Character`, `Actor`, `ItemTable`, `mm7_data`, `MM6Executable` | Shared queries and PE mapper, title-owned recognition/rules |
| Spells | `SpellEnums`, `SpellEnumFunctions`, `CastSpellInfo`, `UISpellbook` | Native-to-semantic catalog and ordinary action transaction |
| World/events | Snapshot codecs, `Indoor`, `Outdoor`, `EvtInstruction`, `EvtInterpreter`, `Processor` | Explicit MM8 decoding, dialect and world-state policy |
| Saves | `SaveLoad`, MM6 session/staging, MM7 validation/atomic writer, `UISaveLoad` | Title save service and minimal shared disk primitive |
| Presentation | `GUIWindow`, `UIGame`, `UICharacter`, HUD resources, `UIPartyCreation` | Shared layout/input contract plus MM8-only recruitment views |
| Media | `AudioPlayer`, `SoundList`, `MediaPlayer` | Source provider, native ID mapping and title trigger metadata |
| Delivery/tests | `GameBuild`, `assemble.py`, build tools, game-test options/main, trace components | Real MM8 metadata, title filtering and save-aware test routes |

MM8-owned source belongs under `src/Engine/MM8` or next to its subsystem under an `MM8` name. Shared abstractions
belong beside the existing common mechanism. New state has one owner and one persistence mapping. Do not create
many one-use wrappers for individual table rows or event IDs.

## Testing and evidence cadence

### Before a shared extraction

Record the exact candidate revision, enabled mod/fix configuration and relevant MM6/MM7 baseline checks. Use
focused existing controls for the affected behavior. Retain the current source-owned dependency configuration.
Documentation-only changes need link/format checks. Implementation changes run the focused and milestone checks below.

### Per implementation gate

Use synthetic unit cases for wire bounds, dialect mapping, rule boundaries, occupied-member iteration and detached
save staging. Use owned data locally for production-reader/catalog checks, with explicit skip reasons when absent.
CI's no-data skip is not a local proof. New real-game data or saves never become tracked test fixtures.

Use ordinary UI actions in integration tests for creation, recruitment, casting, item use, transactions, travel and
save/load. Direct state setup can support an isolated unit case, but cannot supply a missing campaign prerequisite.
Consolidate catalog sweeps in a settled session and report the exact row that fails. Keep independent tests for
rejection, state isolation, regressions and fresh-process durability.

Run [the MM7 shared-core controls](testing.md) and all behavior-specific MM7/MM6 cases after each shared change.
At transaction milestones run the full affected title suites and the current MM6/MM7 campaign/durability gates.
Do not rerun full chains after each documentation or tiny local change. A failed gate gets a focused reproducer
before the next broad run.

### Test infrastructure for MM8

`GameTestOptions` and `GameTestMain` recognize MM8 explicitly, with positive MM8-only filter admission and
RAM-only defaults for regular tests. The internal foundation flag requires headless mode and an explicit MM8 data
path. The bundled title-locked MM8 helper separately supports explicit native profiles and ordinary Atlas launches.
General upstream MM8 admission stays closed. Preserve these distinct entry and profile boundaries as coverage expands.
Use `MM8`-prefixed suites and exclude both `MM6*` and `MM8*` from unfiltered MM7 runs. Test explicit filters too,
including mixed-title filters and every offscreen/disposable-profile option.
The trace player creates a `!!!save.mm7` entry and uses the current save/controller path. Keep MM8 trace playback
refused until title-tagged snapshots and state accessors exist. Use source-driven input tests meanwhile.

The disposable MM8 profile gate needs a title marker, explicit canonical data path, bounded slot policy and writer/
reader subprocess pairs. Pair counts and skip accounting come from one registry, not copied command lists.
Compare semantic state at the same settled admission boundary, then continue real actions. Do not infer RNG
equivalence from tests that advance different menus or different numbers of world frames.

### Save failure matrix

Exercise malformed/truncated/foreign containers, unknown versions, duplicate sections/IDs, invalid roster mappings,
missing referenced maps/items, stale NPC links, invalid RNG state, invalid beacons and unsupported pending actions.
Exercise write failures before/after temp write, fsync, readback, backup replacement and primary replacement.
Verify old slots and the running session after refusal, and truthful unconfirmed-write messages after an uncertain commit.

### Graphical and installed acceptance

Hidden OpenGL captures verify full-frame composition and are private. Inspect related controls and all five slots.
Headless results prove logic only. Owner-visible Mac acceptance separately covers focus, physical keyboard/mouse,
window/fullscreen/Retina behavior, audible media and ordinary long play with installed save/reload.
The initial library and rule-foundation work runs without visible game launches.

Freeze the candidate's source and per-helper identities. `GameBuild` has a real MM8 launch/profile model and the
assembler verifies the native MM8 helper. Its `mm7` identity-table probe is a wrong-title rejection check, not MM8
runtime selection. Preserve unchanged accepted sibling helpers. Use helper-only staging when the launcher/resources
are unchanged and the current staging tool is available, or the full assembler for launcher changes. The installed
MM8 helper is `821b393ee`. Prior native acceptance does not establish complete campaign or every display/media case.
After verified replacement, remove superseded installed/staged apps under the repository's replacement policy.
That policy never authorizes save/profile deletion.

## Parallel implementation without duplicate work

Research can run across separate owned documents and private reports while the main code remains unchanged.
Implementation is authorized and follows [agent workflow](agent-workflow.md).

Start with one integration owner for shared interfaces. Reasonable later lanes are wire/data decoders, roster/rules,
world/events, presentation/media and saves/tests, but activate only lanes whose interface dependencies are settled.
Do not give separate workers simultaneous ownership of `Game.cpp`, `Character.cpp`, `SaveLoad.cpp` or `UIGame.cpp`.
Integrate the seam first, then parallelize consumers. Each lane names its baseline, owned files and exit checks.

Use the single canonical installation through explicit paths. Reuse build dependencies and worktree slots, retain
at least 10 GB free and run heavy tests at a controlled concurrency. Retire temporary worktrees only after preserving
their changes/private files and integrating or judging equivalent their commits. Never create or merge a separate
experimental engine merely to make the branch layout look tidy.

## Deferred Atlas party interpreter

The owner wants Atlas to support party conversion along **MM6 → MM7 → MM8**, after the campaigns and durable saves
work. Provide hooks through stable character identity, title catalogs and detached save staging, without delaying
the current MM8 foundation. The eventual interpreter supports both case-by-case character/party mappings and
procedural conversion rules with explicit overrides.

The initial cohort is the **Dragoon and Minotaur**, with both class families planned for all three titles.
The Minotaur has full Body/Mind/Spirit plus Light, or Dark on MM7's evil route. The
[cross-game character plan](cross-game-characters.md) owns these deferred class definitions, per-title mastery
boundaries and the manual/procedural transfer sequence. No cross-game class or transfer code is requested now.

Use a versioned title-neutral transfer model and separate source readers, mapping policies and destination writers.
Map classes/promotions, skills/masteries, stats, experience, equipment and appearance according to the destination's
legal rules. Preview losses, substitutions and unsupported mod dependencies before writing a new destination slot.
Preserve the source save and party. Do not copy quest bits, native IDs, event state or file bytes between titles.
Custom recruits and classes expose identity and conversion metadata through the same registration contracts.

This is a low-priority future Atlas feature, not an additional condition for the present P0–P9 MM8 implementation.
Its mapping/balance policies can be agreed per party and later generalized procedurally.

## Remaining research blockers and failure boundaries

Current unresolved questions belong to the selected route and evidence class, rather than the original foundation
schedule. The continuing MM8 validation plan and open questions retain the detailed native references.

- **Rule and source contracts.** Preserve the accepted held-travel, Hour of Power and map-note contracts.
  Extend remaining source/route/import domains. GF-S24 settles ordinary calendar setup rounding.
  Existing timer/date owners are not missing implementation.
- **Rule and source contracts.** Settle the named held travel-spell, Hour of Power and S24 setup-rounding boundaries
  before changing their production rules. Existing timer/date owners are not missing implementation.
- **Membership and pending actions.** Preserve retained identities through inactive state, reorder, dismiss/rehire,
  registered forms and delayed transactions. Keep inactive-zero compatibility policy separate from native intent.
- **Authored content.** Extend actual dungeon, parked-map, promotion and campaign routes. Disputed indoor item
  placement needs a reachable/native witness or a disposition before claiming that route complete.
- **Wire completeness.** Existing native codecs and ordinary port-produced save continuation do not establish all
  supported pending states or original-save compatibility. Add only missing ownership and admission predicates.
- **Original saves.** Keep lawful original-save continuation and its supported-state corpus as a separate claim.
  Missing fixtures do not block unrelated fresh port campaigns.
- **Event and service consumers.** Close remaining guild, deadline, map-note and provider/RNG branches by actual
  input and continuation. Registered callbacks or direct reward fixtures prove narrower contracts.
- **UI/media.** Preserve the completed opening UI repairs. Verify changed distinct surfaces in full context,
  hit areas and cancellation as well as appearance. Heard media and ordinary long play stay separate.

An unresolved item blocks the slice that consumes it. Do not substitute MM7 behavior, silently discard state or
invent a new compatibility flag merely to get a test to pass. The roadmap retains the remaining scope after the source milestone.
invent a new compatibility flag merely to get a test to pass. The current planning revision starts none of this work.

## Completion criteria

A planning checkpoint identifies source owners, independent contracts, unresolved predicates, dependencies and
exit evidence for the next slice. Planning completion is not runtime completion and authorizes no execution.
The actual implementation is complete only when P0–P9 evidence covers the full-system matrix, including campaign,
compatibility, installed saves, owner-visible behavior and the requested mod suite. Planning and implementation
completion are distinct claims.

## Source

- [Architecture plan](mm8-architecture.md), [Data and rules](mm8-data-and-rules.md), [Assets](mm8-assets.md)
- [GameTitle.h](../src/Engine/GameTitle.h), [OpenEnrothOptions.cpp](../src/Bin/OpenEnroth/OpenEnrothOptions.cpp)
- [GameStarter.cpp](../src/Application/Startup/GameStarter.cpp), [PathResolver.cpp](../src/Application/Startup/PathResolver.cpp)
- [ResourceManager.cpp](../src/Engine/Resources/ResourceManager.cpp), [TableSerialization.cpp](../src/Engine/Snapshots/TableSerialization.cpp)
- [LOD reader tests](../src/Library/Lod/Tests/LodReader_ut.cpp), [LOD writer tests](../src/Library/Lod/Tests/LodWriter_ut.cpp)
- [Party.h](../src/Engine/Party.h), [TurnEngine.cpp](../src/Engine/TurnEngine/TurnEngine.cpp), [Pid.h](../src/Engine/Pid.h)
- [Character.cpp](../src/Engine/Objects/Character.cpp), [CharacterEnumFunctions.h](../src/Engine/Objects/CharacterEnumFunctions.h)
- [SpellEnums.h](../src/Engine/Spells/SpellEnums.h), [CastSpellInfo.cpp](../src/Engine/Spells/CastSpellInfo.cpp)
- [EvtInterpreter.cpp](../src/Engine/Evt/EvtInterpreter.cpp), [SaveLoad.cpp](../src/Engine/SaveLoad.cpp)
- [MM6 save format](mm6-save-format.md), [MM6 port architecture](mm6-port-architecture.md)
- [Testing](testing.md), [GameTestOptions.cpp](../test/Bin/GameTest/GameTestOptions.cpp), [GameTestMain.cpp](../test/Bin/GameTest/GameTestMain.cpp)
- [EngineTracePlayer.cpp](../src/Engine/Components/Trace/EngineTracePlayer.cpp)
- [GameBuild.swift](../launcher/GameBuild.swift), [assemble.py](../launcher/assemble.py)
- [Source and privacy](source-and-privacy.md), [Agent workflow](agent-workflow.md)

See also: [Architecture](mm8-architecture.md), [Data and rules](mm8-data-and-rules.md), [MM8 status](mm8-status.md), [Open questions](open-questions.md)
