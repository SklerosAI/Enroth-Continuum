# Enroth Architect

Phase IV's deferred vision for a unified MM6–MM8 content creation and world expansion toolkit.

## Status and entry boundary

**Planned / Deferred — Not Under Active Development.** The owner introduces this phase on 2026-12-10.
Development begins only after MM6, MM7 and MM8 reach functional completion and the owner authorizes Phase IV.
The [master roadmap](project-overview.md#four-phase-roadmap) defines the phases. The
[remaining-work plan](remaining-work-plan.md) continues to own current trilogy priorities and acceptance boundaries.
This plan starts no implementation, dependency installation, application scaffolding, UI, generator, engine
refactoring or separate repository. It does not resume paused development or add prerequisites to current title work.

Functional completion must use each title's campaign, durable save/relaunch and ordinary installed-play acceptance,
not a parser, title screen, partial map load or headless test alone. Title status pages own completion evidence.
There is no Phase IV delivery date, finalized schema, selected technology stack or committed showcase specification.

## Purpose

Let creators build original content for all three games without extensive manual 3D modeling, low-level engine
programming or direct editing of legacy binary formats. Creators focus on layout, atmosphere, encounters and gameplay.
The initial scope is indoor dungeons. A unified toolkit for the wider MM6–MM8 ecosystem is the long-term ambition.

- Enroth-Continuum preserves the worlds.
- Enroth Architect expands them.
- Theseus learns to inhabit them.

Theseus is a separate game-playing AI project in the broader Skleros AI ecosystem. Architect remains useful to human
creators without Theseus, and Theseus need not depend on Architect to play existing games.

## Four interoperable creation modes

All modes operate on the same editable content representation. Switching modes must preserve authored work.

| Mode | Intended workflow |
|---|---|
| Manual | Draw and edit a primarily 2D floor plan, place content and preview it in 3D. |
| Procedural | Generate reproducible playable dungeons from a seed and explicit parameters without an LLM or API. |
| LLM-assisted | Ask an interchangeable local or remote provider for structured content proposals and edits. |
| Hybrid | Combine the other modes, preserve selected elements and lock completed work against regeneration. |

Manual editing should support click-and-drag rooms and corridors, irregular geometry, elevations, ceiling heights,
stairs and multiple floors. Place ordinary, locked and secret doors, passages and teleporters. Place monsters,
bosses, chests, traps, NPCs and interactive objects. Define quest triggers and events, select existing textures and
architectural themes, and configure lighting and decoration. Saving retains the editable design alongside any
compiled output, so a creator can reopen and modify it.

Procedural parameters should include target game, size, architectural theme, difficulty and intended party level,
branching complexity, floors, monster families and encounter density, treasure quality and distribution, secret rooms,
bosses, quest objectives, puzzles and progression requirements. Reproducibility includes generator/compiler versions,
parameters, seeds and asset dependencies. A seed alone does not identify an output across changing tools or catalogs.

LLM assistance should propose concepts, themes, room layouts and connectivity, architecture, decoration, monster
populations and custom statistics, encounter progression, items and artifacts, quests, NPC dialogue, puzzles, secrets,
environmental storytelling, lore connections and campaign arcs. For example, a creator could request a late-game
Minotaur temple beneath Blackshire with about 25 rooms, three monster families, an abandoned ceremonial forge,
two secret chambers and an artifact guarded by an ancient priest, using MM6's visual language and consistent lore.
This is an illustrative prompt, not approved content or an assertion about existing lore.

LLMs produce structured, editable proposals rather than binary maps or arbitrary executable scripts. All proposals
pass through deterministic compilation and validation. Local structured catalogs of assets, locations, monsters,
items, quests and lore may help ground proposals, subject to the privacy boundary below. Provider choice remains
interchangeable, including potentially local models. The core editor, generator and compiler work without an LLM.

Hybrid workflows include populating a hand-drawn plan with an LLM, manually redesigning a procedural boss chamber,
generating a dungeon for an LLM-written quest, and connecting several authored rooms procedurally. Creators may
combine selected pieces from multiple concepts or request a consistent expansion of an existing dungeon.
Locked rooms, encounters and other completed elements survive subsequent generation passes. Existing-map import
fidelity and the extent of editable reconstruction remain future design questions.

## Shared content representation and compilation

The central proposal is a unified, versioned, machine-readable intermediate representation, shared by every mode.
JSON and YAML are candidates for source definitions. Neither a format nor a field schema is selected here.

```text
Manual editor / Procedural generator / LLM generator
                         |
              Shared content representation
                         |
              Geometry and content compiler
                         |
              Asset and decoration pass
                         |
                     Validation
                         |
             Game-compatible content package
```

The representation should cover spatial geometry and connectivity, rooms and architectural metadata, asset
references, monster definitions and placements, treasure and item definitions, quests and event logic, NPCs and
dialogue, lighting and decoration, target-game capabilities, generation provenance and random seeds.
Any initially generated design remains manually editable. Compiled geometry is an output, not the only surviving
source of the creator's work. Versioning should eventually cover source migration and reproducible compilation.

Compilation should turn 2D plans into walls, floors, ceilings and collision geometry, generate portals and room
connections, place doors and interactive objects, assign textures and lighting, and place decorations, monsters and
treasure. It should check navigation and accessibility and serialize content for an explicit target game.
Architectural presets derived locally from existing dungeons should let a creator inherit a location's style without
choosing every texture. Asset choice and decoration must remain reproducible and editable.

Game compatibility means explicit title-specific compilation and validation. A shared representation does not imply
that a single binary package, asset reference, event or monster definition works unchanged in all three games.
Whether exports target Enroth-Continuum alone, original executables, or both is unresolved. Do not promise native
engine compatibility before examining format limits, runtime behavior and tooling.

When implementation begins, investigate GrayFace's MMEditor and MMExtension as potential sources of mature
infrastructure. Assess licensing, platform/runtime requirements, maintained interfaces and format coverage then.
This plan neither selects them as dependencies nor claims compatibility or installs them.

## Custom monsters and assets

A reusable monster asset compiler should eventually accept source artwork or animated models and produce compatible
assets and animation definitions. Candidate inputs include modified existing statistics, recolored or modified
sprites, appropriately licensed or personally owned imported assets, and original animated 3D models.
Automated model rendering should produce directional sprites and animation sequences, with tiers and variants.
Definitions should support custom attacks, resistances, spells and behaviors through validated supported mechanisms.
LLMs may assist concept design, naming and statistical balance without becoming a required build dependency.

Keep original custom sources and packages separate from proprietary game assets wherever possible. Reuse assets
from the creator's legitimately installed games locally. Ownership for personal use does not establish redistribution
rights. Modified proprietary sprites and packages containing them remain subject to the
[existing source and privacy policy](source-and-privacy.md). Original or licensed assets need explicit provenance.

Structured catalogs, lore extracts, detailed inventories, private mods, saves and local logs remain local and outside
public Git and cloud services under that policy. Optional remote LLM integration must respect this boundary.
It must not automatically upload local catalogs or original game content. A local catalog is not permission to send
it to a provider. Public documentation holds format descriptions and high-level findings, not extracted inventories.

## Validation and evidence

Deterministic validation is a required proposed boundary for every mode, including manual and LLM-authored content.
Checks should eventually cover:

- Geometry, portals, room connectivity, collision and navigation, including vertical and multi-floor access.
- Reachable entrances, exits and mandatory objectives, and feasible lock-and-key, puzzle and quest progression.
- Asset references, valid monster/item definitions, event references and quest completion conditions.
- Target-game capabilities, format limits and supported semantics, with explicit refusals for unsupported content.
- Encounter difficulty, treasure distribution and reproducibility from the recorded source and dependencies.

Difficulty and narrative quality need assessment beyond structural validity. A successful compile cannot prove that
a dungeon is fun, balanced or lore-consistent. Headless validation should be available where practical, followed by
target-specific gameplay and save/return checks when implementation reaches those boundaries.
Treat LLM output as a proposal requiring review and validation. Deterministic compilation does not make an LLM's
initial proposal deterministic. Retain the accepted proposal so later builds need no repeated provider call.
Theseus may eventually add higher-level playtesting, but it is not a prerequisite for basic validation or human use.

## Theseus integration

Architect could provide headless, programmatic environment generation for Theseus. Keep generation/validation APIs
separate from the planned [trilogy gameplay interface](trilogy-agent-interface.md), which owns observations, actions,
events and explicit outcomes. Neither contract is implemented by this plan.

Potential uses include unseen randomized dungeons, curriculum learning with increasing difficulty, and evaluation of
generalization rather than memorization. Tasks could measure spatial reasoning, exploration and mapping, resource
management under uncertainty, combat and party composition optimization, quest planning and hierarchical delegation
between specialized models. Automated playtesting could look for progression failures in generated content.
Record environment provenance and separate training and evaluation environments when designing future benchmarks.
Generation success, structural validation and an agent's completed playthrough are distinct evidence.

## Longer-term scope and demonstration content

After indoor dungeons, possible extensions include outdoor maps and terrain, towns and settlements, custom monsters,
weapons, armor and artifacts, shops and merchants, trainers and hirelings, NPCs and dialogue, quests, regional
expansions and entirely original campaigns. These are ambitions, not initial-release requirements.

An illustrative showcase is three original dungeons, one each for MM6, MM7 and MM8. Each could have 15–25 rooms,
several monster families including at least one original family, a unique boss and artifact, one or two quests,
secret chambers and environmental storytelling. Mix existing local assets with original content. Possible narrative
links include artifacts, historical references or a recurring ancient civilization across the three games.
Dungeon size, content, story and cross-game links remain uncommitted design targets.

## Provisional Phase IV roadmap

The order is tentative and may change when active development is authorized. No row is current implementation work.

| Stage | Proposed scope |
|---|---|
| IV-A | Shared content representation and content compiler. |
| IV-B | Manual dungeon editor. |
| IV-C | Deterministic procedural dungeon generation. |
| IV-D | Optional LLM-assisted generation and editing. |
| IV-E | Custom monster and asset compilation. |
| IV-F | Cross-game content compatibility and demonstration dungeons. |
| IV-G | Theseus environment generation and automated playtesting. |
| IV-H | Advanced world, quest and campaign creation. |

## Principles during current development

Apply these only when convenient within already authorized work. They do not justify substantial refactoring,
generic frameworks, relaxed native bounds or changes to current gameplay/save contracts for a deferred tool.

- Keep content separate from engine logic and preserve original/custom asset separation.
- Avoid unnecessary new hardcoded limits on maps, monsters, items and quests. Preserve required legacy limits.
- Prefer stable content identities and explicit title mappings, and external content packages where practical.
- Retain reusable cross-game mechanisms with title-owned semantics and explicit capabilities.
- Preserve headless operation and deterministic behavior where appropriate.
- Avoid assuming future content must originate in original archives. Keep LLM support optional and provider-independent.

## Existing constraints and future decisions

These are source-backed constraints on the inspected `codex/mm7` checkout at `3d73e9d5e`, not defects to fix in this task.
Title branches can be ahead of this checkout. Existing architecture pages contain dated planning baselines, so the
current title source and tests must be rechecked before any Phase IV design is finalized.

**Bounded identities and catalogs.** [MapEnums.h](../src/Engine/MapEnums.h) contains native map identities.
[ItemTable.h](../src/Engine/Tables/ItemTable.h) and [Monsters.h](../src/Engine/Objects/Monsters.h) use enum-bounded
tables, while [Party.h](../src/Engine/Party.h) holds bounded quest and artifact state. Arbitrary new definitions
cannot be assumed to fit by assigning another integer. Future work must decide stable package identities, title
mappings, supported capacities and persisted ownership without widening legacy wire formats accidentally.
The [MM8 architecture plan](mm8-architecture.md#native-ids-and-semantic-catalogs) already separates native and semantic IDs.

**Archive loading and package mounting.** [FileSystemStarter.cpp](../src/Application/Startup/FileSystemStarter.cpp)
merges game-directory and embedded resources. [ResourceManager.cpp](../src/Engine/Resources/ResourceManager.cpp)
uses archive readers and [LOD.cpp](../src/Engine/Resources/LOD.cpp) opens the maps archive.
These are useful foundations, not a general content-package contract. Future work must decide dependency resolution,
precedence, collisions, capability checks and activation without rewriting an owner's original archives.

**Runtime maps are not editable design sources.** [Indoor.cpp](../src/Engine/Graphics/Indoor.cpp) and
[CompositeSnapshots.cpp](../src/Engine/Snapshots/CompositeSnapshots.cpp) consume legacy geometry and snapshots.
Reading and rendering a map does not provide a floor-plan model or geometry compiler. Irregular rooms, portals,
stairs, collision and multi-floor navigation need compiler feasibility work before choosing an editor schema.

**Event dialects and custom behavior.** [EvtProgram.cpp](../src/Engine/Evt/EvtProgram.cpp) parses binary records
through title-aware [EvtInstruction.cpp](../src/Engine/Evt/EvtInstruction.cpp).
The [MM6 event](mm6-events.md) and [MM8 architecture](mm8-architecture.md#world-and-event-adaptation) pages describe
title differences. Future quest logic needs a bounded declarative contract, supported operations and validated
target lowering. Existing Lua or event support is not permission to execute arbitrary LLM-produced code.

**Save and package continuity.** [SaveLoad.cpp](../src/Engine/SaveLoad.cpp),
[EntitySnapshots.h](../src/Engine/Snapshots/EntitySnapshots.h) and
[MM6SessionSave.h](../src/Engine/MM6/MM6SessionSave.h) own title-specific save paths and layouts.
The inspected checkout still refuses MM8 preview saving, while later title work is tracked separately.
Generated maps, quest state, custom monsters/items and parked-map deltas will need explicit persistent owners.
Package versions, removal, missing dependencies and migration/refusal behavior must be decided before ordinary
saves can depend on them. Architect must preserve existing profiles and saves and keep title runtimes separate.

**Determinism and agent interfaces.** [EngineDeterministicComponent.cpp](../src/Engine/Components/Deterministic/EngineDeterministicComponent.cpp)
controls test timing and RNG. This is a foundation, not evidence of deterministic content generation, portable
replay or a public headless generation API. The [agent interface](trilogy-agent-interface.md) is also a plan.
Future work must define tool/version/seed dependencies and distinguish structural checks from agent play acceptance.

## Source

- Owner's 2026-12-10 Phase IV request, preserved here as planning scope rather than implementation evidence.
- [Project overview](project-overview.md), [remaining-work plan](remaining-work-plan.md),
  [engine architecture](engine-architecture.md), [MM8 architecture](mm8-architecture.md).
- [Source and privacy](source-and-privacy.md), [MM6 save format](mm6-save-format.md),
  [trilogy agent interface](trilogy-agent-interface.md).
- The source files linked under [existing constraints](#existing-constraints-and-future-decisions).

See also: [Project overview](project-overview.md), [Remaining work](remaining-work-plan.md), [Engine architecture](engine-architecture.md), [Trilogy agent interface](trilogy-agent-interface.md)
