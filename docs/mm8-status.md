# MM8 status

MM8's runtime boundary, verified local data readiness and the first vanilla acceptance gate.

## Current state

As of 2026-11-27, the owner's MM8 installation is extracted and verified. The local files are sufficient to begin
runtime discovery and asset-loader work. See [asset readiness](mm8-assets.md) for the checks and their limits.

MM8 is not playable in this fork. `GameTitle` contains only MM6 and MM7, the build supplies no MM8 executable target,
and the installed Atlas has no MM8 helper. Its MM8 card detects data only. The reserved `mm8-isolated-runtime` ref
has no checkout and is not an implemented runtime.

`resolveMm8Paths` supports `OPENENROTH_MM8_PATH`, but its macOS fallback is the older `OpenEnroth` support folder.
Atlas detects the separate `Enroth Continuum/Game Data/MM8` folder. Set an explicit data path for future tools until
the MM8 runtime owns a consistent startup path. Data-path support is not a profile or save contract.

## First runtime gate

The [implementation plan](mm8-implementation-plan.md), [architecture](mm8-architecture.md) and
[data/rules research](mm8-data-and-rules.md) describe the full vanilla scope and dependency order. They are
planning documents. No new runtime implementation is authorized or implied by this research.
Codex and Claude complete their planning cross-review on 2026-11-27. Language archive layouts, candidate map/table/
event changes and the GOG rule-table locations are inspected. Native save continuation and gameplay remain unverified.

The next implementation milestone is a vanilla MM8 foundation:

1. Add a title-locked helper with separate MM8 data, configuration, mods, profiles and save routing.
2. Verify MM8 archive consumers and original-executable rules without assuming MM6 or MM7 layouts and semantics.
3. Support vanilla character creation, party recruitment, map entry, movement, combat and ordinary services.
4. Verify save, quit, fresh-process relaunch and load, then visible Mac play and media behavior.
5. Run MM6 and MM7 regression controls after shared-core changes.

A parser, Atlas data indicator, title screen or partial map load does not close this gate. No MM8 graphical session,
save durability or campaign completion is established by the asset audit.

## Optional class work

Optional Dragoon and Minotaur Cleric features remain design intent. They depend on the vanilla runtime and verified
class, recruitment, promotion and save contracts. Custom portrait frames and the
Aegis emblem are future assets with an unverified runtime contract, not missing vanilla installation files.

## Source

- [GameTitle.h](../src/Engine/GameTitle.h)
- [OpenEnroth build targets](../src/Bin/OpenEnroth/CMakeLists.txt)
- [PathResolver.cpp](../src/Application/Startup/PathResolver.cpp)
- [AtlasApp.swift](../launcher/AtlasApp.swift), [GameBuild.swift](../launcher/GameBuild.swift)
- [Asset readiness](mm8-assets.md), checked locally on 2026-11-27

See also: [MM8 assets](mm8-assets.md), [Project overview](project-overview.md), [Open questions](open-questions.md), [Testing](testing.md)
