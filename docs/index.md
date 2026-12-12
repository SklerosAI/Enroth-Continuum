# Docs index

Every page in `docs/` with a one-line summary, by category. Read this before searching.

## Start here

- [README](README.md): home, reading order, and where the old note trees went.
- [Schema](SCHEMA.md): how pages are written and kept current. Source and tests outrank these pages.
- [Log](log.md): dated milestones, one line each.
- [Project overview](project-overview.md): what Enroth Continuum is, its four-phase roadmap, title boundaries for MM6, MM7 and MM8,
  priorities and ownership.
- [Remaining trilogy work](remaining-work-plan.md): research-informed title slices, early playtests, acceptance
  criteria and current execution boundaries.
- [Remaining trilogy work](remaining-work-plan.md): research-informed MM6/MM7/MM8 priorities, playable slices,
  acceptance criteria, early playtests, MM6/MM7 iPad apps after sprite integration and the explicit development pause.

## Status

- [MM6 campaign status](mm6-campaign-status.md): what an MM6 player can do today, how it is verified, chain and
  GrayFace progress, latest lane results and the reference-edit artwork state.
- [MM7 status](mm7-status.md): MM7 working gate, endings, durability and the current verified app replacement.
- [MM7 playthrough go/no-go](mm7-playthrough-go-no-go.md): recorded automated GO and remaining ordinary acceptance.
- [MM7 audit](mm7-audit.md): reviewed behavior, native dispositions, hidden references and the finite headless boundary.
- [Minotaur Cleric](minotaur-cleric.md): shared Atlas option, MM6 Cleric-with-Axe and MM7 Minotaur martial/Cleric magic rules.
- [The Three Rings of Arcomage](arcomage-three-rings.md): native trilogy championship rewards, temporary equipment effects and persistence boundaries.
- [MM7 Dragoon](mm7-dragoon.md): optional class progression, promotion adapter and toggle-safe save handling.
- [MM6 HD rendering](mm6-hd-rendering.md): renderer integration, optional generated artwork and private verification boundaries.
- [MM6 local image tools](mm6-local-image-tools.md): SSD GPU renderers, the reference-conditioned edit method, the
  trilogy CRC render pass, per-game review boards and memory policy.
- [MM6 playthrough go/no-go](mm6-playthrough-go-no-go.md): whether MM6 is ready for an end-to-end playthrough, the
  player-reachable crashes it tracks, the system rows and the conditions that flip the verdict.
- [Open questions](open-questions.md): open questions and known bugs across MM6, MM7 and MM8.
- [Releases](releases.md): release tags, their provenance, how a release is built and checked.

## Engine

- [Engine architecture and runtime map](engine-architecture.md): binaries, startup, game loop, title selection,
  asset loading, rendering, saves and events, and where each lives in `src/`.
- [Renderer settings](renderer-settings.md): shared MM6/MM7/MM8 compact sprites, world texture compression, mipmaps
  and anisotropy, their fallbacks, the legacy opt-out profile and scaled replacement packs.

## MM6 port

- [MM6 port architecture](mm6-port-architecture.md): where MM6 code lives, title gating, the `gameplay.fix_*` flag
  convention, `ForTest` seams and a tour of `src/Engine/MM6`.
- [MM6 rules from MM6.exe](mm6-executable-rules.md): `mm6::Executable`, the accepted executable, and the rule tables
  decoded from it.
- [MM6 characters, items and spells](mm6-characters-items-spells.md): classes, creation, skills, conditions, items,
  potions, spells, buffs and awards.
- [MM6 events](mm6-events.md): event script format, opcodes that differ from MM7, variables and triggers.
- [MM6 combat and monsters](mm6-combat-and-monsters.md): monster records, attacks, spells, hostility, party combat,
  turn-based mode and party death.
- [MM6 houses and services](mm6-houses-and-services.md): house routing, shops, guilds, temples, training, taverns,
  banks, transport, hirelings, street NPCs and resting.
- [MM6 travel and maps](mm6-travel-and-maps.md): map formats, terrain, sky, borders, transport, parked maps, timers,
  doors, decorations and chests.
- [MM6 media and UI](mm6-media-and-ui.md): main menu, movies, HUD, minimap, portraits, voice and cursors.
- [MM6 save format](mm6-save-format.md): the `.ec6` container, v7 NPC/RNG owners, legacy compatibility, save and load paths,
  autosaves and atomic writes.
- [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md): GrayFace Patch 2.5.7 fixes cross-referenced against
  our runtime, the fix-them-all decision and the data-fix inventory.

## MM8

- [MM8 status](mm8-status.md): opening playtest delivery, persistent-profile checks and remaining installed/campaign gates.
- [MM8 status](mm8-status.md): the installed opening-area playtest, continuing source branch, durable saves and remaining acceptance.
- [MM8 assets](mm8-assets.md): verified local installer and installation, archive/media checks and their limits.
- [MM8 implementation plan](mm8-implementation-plan.md): full campaign scope, dependency gates, system coverage,
  regression cadence, native-save compatibility and installed acceptance.
- [MM8 validation plan](mm8-validation-plan.md): evidence-depth triage and dependency-ordered bundles that share
  campaign, persistence and final acceptance work.
- [MM8 full implementation to-do](mm8-full-implementation-todo.md): exhaustive implementation and acceptance checklist
  for campaign systems, durable saves, mods, custom characters, GrayFace entries and Mac delivery.
- [MM8 checklist evidence](mm8-checklist-evidence.md): accepted fixed-requirement dispositions and their bounded proof modes.
- [MM8 architecture](mm8-architecture.md): minimal shared-engine seams, active roster view, native ID translation,
  resource roles, native-first saves and title-specific behavior.
- [MM8 data and rules](mm8-data-and-rules.md): source/data research on binary layouts, tables, events, executable
  rules and the MM6 port lessons that shape the implementation.
- [MM8 mods and custom characters](mm8-mods-and-custom-characters.md): required mod ports, data-driven Inn recruits,
  Dragoon and enhanced Minotaur Self with a chosen Light/Dark path.
- [Custom character artwork guide](custom-character-art-guide.md): Dragoon mechanics versus appearance, illustrated
  portrait/body/equipment delivery examples and current MM8 renderer/registration limits.
- [MM8 custom class pack guide](mm8-custom-class-pack-guide.md): verified complete class/recruit/promotion files,
  selected-profile installation, stable identities, Inn admission and compatibility using native appearances.
- [MM8 GrayFace patch reference](mm8-grayface-patch-reference.md): every GrayFace Patch 2.5.7 fix for MM8 by class
  and status against our engine, 1.0 hook addresses and the patched scripts, tables and maps against GOG.

## Tooling

- [Enroth Architect](enroth-architect.md): Phase IV content creation vision, four shared creation modes, compiler,
  validation, architectural constraints and Theseus integration. Planned and deferred until trilogy functional completion.

- [Gameplay diagnostics](gameplay-diagnostics.md): passive rolling engine journals for the three bundled games.

- [Trilogy agent interface](trilogy-agent-interface.md): planned machine-readable state, actions, events and endings
  across MM6, MM7 and MM8 for eventual agent play.
- [The Three Rings of Arcomage](arcomage-three-rings.md): native trilogy championship rings, acquisition chests,
  learned-skill bonuses, equipped mastery overrides, matching art and unique portable identities.
- [Cross-game Dragoon and Minotaur plan](cross-game-characters.md): deferred class support in all three titles and
  the first manual/procedural Atlas character-transfer cohort, including Minotaur Self/Light and MM7's Dark branch.

- [Testing](testing.md): unit and game tests, consolidated spell batches, tapes, hidden captures and the gate runners.
- [Build and dev setup on macOS](build-and-dev-setup.md): toolchain, targets, style checks, the offline MM7 build and
  local game data.
- [Gameplay diagnostics](gameplay-diagnostics.md): passive rolling input, engine output and process history for all three helpers.
- [Mods and the Atlas launcher](mods-and-atlas.md): Atlas, session mods, Fortune rerolls, artifact/storage features
  and deferred Arcomage goals after MM8: standalone play, the MM6 inn challenge and additional ArcoMage HD AI opponents.

## Process

- [Agent workflow](agent-workflow.md): Codex and Claude ownership, lanes and worktrees, integration branches, the live
  mailbox, minimal pre-playtest checkout state, and where results are recorded.
- [Upstream relationship](upstream.md): the OpenEnroth upstream, attribution and how upstream changes come in.
- [Source and privacy](source-and-privacy.md): what never goes in git, `local-game-data/`, and how tools find
  private data.

See also: [README](README.md), [Schema](SCHEMA.md), [Agent workflow](agent-workflow.md)
