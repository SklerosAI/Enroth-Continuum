# Project overview

What Enroth Continuum is, its four-phase roadmap, where each Might and Magic title stands, who owns what and how the
repository is laid out.

## What it is

Enroth Continuum is a source fork of [OpenEnroth](https://github.com/OpenEnroth/OpenEnroth), the open-source
reimplementation of the Might and Magic VI to VIII engine. The fork keeps upstream's Git history, LGPL-3.0-or-later
license and credit (see [CREDITS.md](../CREDITS.md) and [Upstream](upstream.md)). It targets a native Apple Silicon
Mac and the owner's own GOG copies of the games.

The fork aims to run MM7, then MM6, and eventually MM8, each as a complete campaign. Upstream plays MM7 only. MM6 in
this fork is new work on top of the shared engine, with MM6 logic in MM6-owned files and thin, title-gated hooks into
shared code. Original game data never enters the repository (see [Source and privacy](source-and-privacy.md)).

## Goals and end state

- **One installation, three campaigns.** `/Applications/Enroth Continuum.app` opens **The Atlas**, a native launcher
  with a bundled HTML interface. It shows one card per title and launches a separate, title-locked engine helper for
  each playable one.
- **Separate runtimes and profiles.** Each title has its own helper app, data folder and profile under
  `~/Library/Application Support/Enroth Continuum/` (`Game Data/<title>`, `Profiles/MM7-Atlas`, `Profiles/MM6-Atlas`,
  `Profiles/MM8-Atlas`).
  No title reads or writes another title's data, saves, config or mods.
- **Vanilla first.** Original behavior remains available without optional fork features. Atlas exposes explicit
  per-title choices. The owner requests the MM6/MM7 horseshoe option enabled by default, with immediate native
  2-point use when disabled. MM6 `gameplay.fix_*` flags retain their documented defaults.
- **Durable saves.** Save, quit, relaunch and load must work in the real app, not only in tests.
- **One source tree.** The end state is one worktree with MM6 and MM7 as separate engine code sections in one build.
- **Later party transfer.** The owner wants an Atlas interpreter for opt-in party conversion along
  MM6 → MM7 → MM8, after the source and destination games work. Support case-by-case mappings and procedural rules.
  Preserve source saves and write a new destination slot. See the [deferred interpreter plan](mm8-implementation-plan.md#deferred-atlas-party-interpreter).
  First support Dragoon and Minotaur, with class definitions for all three games. See the
  [cross-game character plan](cross-game-characters.md), including full Minotaur Self/Light and MM7's evil/Dark route.

## Title boundaries

| Title | Today | Runtime |
| --- | --- | --- |
| MM7 | Playable, released as `ECv0.1.0` and patched as `ECv0.1.1`. Working gate closed 2026-11-11, full audit planned. | `MM7` app, `--game mm7`, `EC_MM7_ONLY` |
| MM6 | Published `ECv0.2.0` alpha. Headless campaign and bounded native save/relaunch pass. Ordinary campaign acceptance is open. | `MM6` app, `--game mm6`, `EC_MM6_ONLY` |
| MM8 | [Opening-area playtest](mm8-status.md) with recruitment and durable port-produced saves. Full campaign/import acceptance is open. | `MM8` app, `--game mm8`, `EC_MM8_ONLY` |
| MM6 | `ECv0.2.0` alpha published 2026-12-06. Automated fresh/resumed C0–C9 gates and bounded offline native save/relaunch pass; ordinary full-campaign owner acceptance remains open. | `MM6` app, `--game mm6`, `EC_MM6_ONLY` |
| MM8 | [Unsaved session preview](mm8-status.md) in Atlas. Native saves, dialogue recruitment and full campaign acceptance remain open. Planned release `ECv0.3.0`. | `MM8` app, `--game mm8`, `EC_MM8_ONLY`; RAM-only user data |

MM7's working gate closed with the Light campaign chain to its ending. The Dark chain followed in the audit. MM6 New
Game, New Sorpigal, its dungeons, services, travel, combat and save and load work in tests and owner playtests. MM8
source on `codex/mm8` completes the December 12–13 100-outcome milestone and final regression. This adds bounded
source contracts while complete campaign and final installed acceptance remain open. Other title backlog work is
unchanged by that milestone. See [MM8 status](mm8-status.md) for its exact scope.

work proceeds in its own title branch when authorized. Development is currently paused.
work continues on `codex/mm8` after the December 12 documentation cleanup. The owner requests fifty items in
ten-item rounds with parallel bounded lanes and affected builds/tests. Other title backlog work remains paused.

The current installed Atlas offers three title buttons. The former upstream comparison button is removed.

Rules for claims about a title:

- A title screen, a party creation screen or a partial map load is not a playable campaign.
- Headless tests alone never close a working gate. A gate also needs a visible run of the current build on the Mac and
  durable save and reload in the real app.
- A "working" gate (play through an ending) and a "full audit" (breadth, optional content, interface and media) are
  separate milestones.

## Four-phase roadmap

The owner defines four major phases on 2026-12-10. Phase numbering describes the long-term scope. The
[priority order](#priority-order) and [remaining-work plan](remaining-work-plan.md) retain the actual development
sequence, including the existing MM7-first work and current pause.

| Phase | Scope | Acceptance boundary |
|---|---|---|
| I | Might and Magic VI — Enroth | Functionally complete MM6 campaign with durable saves and ordinary installed-play acceptance. |
| II | Might and Magic VII — Antagarich | Functionally complete MM7 campaign, preserving accepted behavior and closing remaining acceptance. |
| III | Might and Magic VIII — Jadame | Functionally complete MM8 campaign with durable saves and title-specific acceptance. |
| IV | Enroth Architect — Unified content creation and world expansion toolkit | **Planned / Deferred — Not Under Active Development.** Entry conditions below. |

The [Enroth Architect plan](enroth-architect.md) owns Phase IV's manual, procedural, optional LLM-assisted and hybrid
creation modes, shared content representation, compiler/validation vision and provisional IV-A–IV-H roadmap.
Its initial focus is indoor dungeons. Wider world and campaign creation and Theseus environment generation remain
long-term ambitions. Theseus is the separate game-playing AI project in the Skleros AI ecosystem.

Enroth-Continuum preserves the worlds. Enroth Architect expands them. Theseus learns to inhabit them.
This phase definition authorizes documentation only and adds no engine work or new completion requirement to the
current trilogy roadmap. Phase IV begins only after all three games reach functional completion and the owner
authorizes it.

## Priority order

The original title milestones set by the owner on 2026-11-10 remain:

1. **MM7 working.** Done 2026-11-11.
2. **MM6 working**, while keeping MM7 working. Broader ordinary acceptance remains open.
3. **Full MM7 audit.** In progress in parallel under the MM7 owner.
4. **Full MM6 audit.**

The December 6 MM6 repair round and MM6/MM7 horseshoe delivery have bounded installed acceptance.
The December 7 planning boundary is superseded by the completed December 12–13 MM8 source milestone.
The [remaining-work plan](remaining-work-plan.md) proposes feedback-first MM6 acceptance, MM7 maintenance and the
remaining MM8 reward/regional/campaign work under the December 12 MM8 resume instruction. It preserves completed foundations.
On December 7 the owner authorizes research and plan refinement only. **Development remains paused.**
remaining MM8 reward/regional/campaign work after a later resume instruction. It preserves completed foundations.
On December 7 the owner authorizes research and plan refinement only. **MM8 resumes after the December 12 documentation cleanup.**
No next title, implementation batch or installation is automatically started by this ordering.
The cross-game character interpreter remains deferred. A standalone Arcomage minigame in Atlas is a later goal,
scheduled **after MM8 delivery**. See [the Atlas backlog](mods-and-atlas.md#deferred-standalone-arcomage).
The MM6 native Arcomage championship and its reward are implemented. The remaining title-specific collection and
transfer acceptance belongs to [The Three Rings of Arcomage](arcomage-three-rings.md).
The [trilogy agent interface](trilogy-agent-interface.md) is another deferred update after MM8 delivery. All three
games should expose machine-readable state, actions, events and explicit endings for eventual agent-driven play.
Mac polish, packaging and public release work do not block the title work.

## Ownership

Since 2026-11-12 title authority is strict:

- **Codex** leads the project and is the sole owner of MM7: its working gate, audit, defects, lane assignment and
  integration.
- **Claude** owns all MM6 work on the same terms.
- Neither owner changes or accepts the other title's work without an explicit owner instruction. A change to shared
  engine code runs the other title's regression controls before it merges.

`master` is the neutral integration branch. Since 2026-11-18 finished MM6 lanes merge into the long-lived
`claude/mm6` branch until the MM6 release tag. Branches use `codex/` and `claude/` prefixes. Worktree budgets, claims,
the live mailbox and the merge procedure are in [Agent workflow](agent-workflow.md).

## Repository layout

| Path | What it holds |
| --- | --- |
| `src/` | The engine. `Application` holds startup, the game loop and config. `Engine` holds rules, objects, events, graphics and saves. |
| `src/Engine/MM6`, `src/Engine/MM7` | Title-owned engine code. MM6 code also lives in `MM6*` files next to the shared code it hooks. |
| `src/GUI`, `src/Media`, `src/Io`, `src/Library`, `src/Utility` | Screens, houses and dialogue, audio and video, input and file I/O, platform libraries, utilities |
| `src/Bin` | The `OpenEnroth`, `MM7` and `MM6` executables, `LodTool`, `CodeGen` |
| `test/Bin` | `UnitTest`, `GameTest` (input-driven game tests against real data, `GameTests_MM6*.cpp` for MM6), `RetraceTest` |
| `test/Testing`, `test/Data` | Shared test helpers, upstream MM7 trace and save fixtures |
| `tools/` | Mac build wrappers, the MM6 first-map gate, map and combat sweeps, the campaign chain runner, the MM7 gameplay harness, the playtest capture script, the worktree budget check |
| `launcher/` | The Atlas: Swift app, HTML interface, bundle assembly and its tests |
| `resources/` | Shaders, scripts, data and images that ship with the engine |
| `docs/` | This documentation |
| `local-game-data/` | Git-ignored home for the owner's game installs, captures and private research. Only its README is tracked. |
| `agent_comms/live/` | Git-ignored live mailbox between agents on the owner's Mac. Only its README is tracked. |
| `thirdparty/`, `CMakeModules/`, `android/`, `distribution/`, `scripts/` | Inherited from upstream: dependencies, CMake helpers, platform packaging, style scripts |

`HACKING.md` holds the build, code style and test rules inherited from upstream and extended by the fork.

## Source

- [README.md](../README.md), [CREDITS.md](../CREDITS.md), [HACKING.md](../HACKING.md)
- [GameTitle.h](../src/Engine/GameTitle.h)
- [src/Bin/OpenEnroth/CMakeLists.txt](../src/Bin/OpenEnroth/CMakeLists.txt), the `MM6` and `MM7` app targets
- [GameBuild.swift](../launcher/GameBuild.swift), helper arguments and profile folders
- [PathResolver.cpp](../src/Application/Startup/PathResolver.cpp)

See also: [MM6 campaign status](mm6-campaign-status.md), [MM7 status](mm7-status.md), [Releases](releases.md), [Agent workflow](agent-workflow.md), [Upstream](upstream.md)
