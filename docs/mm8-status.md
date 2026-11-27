# MM8 status

MM8's runtime boundary, verified local data readiness and the first vanilla acceptance gate.

## Current state

As of 2026-11-27, the owner's MM8 installation is extracted and verified. The local files are sufficient to begin
runtime discovery and asset-loader work. See [asset readiness](mm8-assets.md) for the checks and their limits.

MM8 is not playable in this fork. Foundation source now declares `GameTitle::MM8`, with explicit path/profile/config
metadata and CLI/test selection. `GameStarter` refuses the unavailable runtime before profile or data initialization,
so it cannot enter the MM7 fallback path. The build supplies no MM8 app target and installed Atlas has no MM8 helper.
Its MM8 card detects data only. The reserved `mm8-isolated-runtime` ref is not the implementation branch.

`resolveMm8Paths` supports the exclusive `OPENENROTH_MM8_PATH` override and prefers Atlas's canonical
`Enroth Continuum/Game Data/MM8` folder on macOS. Its independent default profile is `Profiles/MM8`. Required-file
validation uses the MM8 language/graphics/map/movie archives and `MM8-Rel.exe`, not MM7's events/SND files.
These are startup boundaries, not an implemented save format or playable session.

The LOD library preserves full MM8 language-entry names. Its archive-aware header conversion and `LodTool` can
decode language payloads, including the locally checked text, image and audio entries. Runtime resource/audio
providers do not yet use these archives, so this establishes a format foundation only.

## First runtime gate

The [implementation plan](mm8-implementation-plan.md), [architecture](mm8-architecture.md) and
[data/rules research](mm8-data-and-rules.md) describe the full vanilla scope and dependency order. They are
design documents. The owner authorizes MM8 implementation on 2026-11-27, including the
[requested mods and custom-character connections](mm8-mods-and-custom-characters.md). No MM8 runtime is implemented yet.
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

## Required mod delivery

The requested mod suite includes Dragoon, enhanced Minotaur Body/Mind/Spirit/Light progression to GM at Lord,
easy custom Inn recruit registration, Fortune's Turn and the existing mod ports. They remain opt-in for play and
depend on verified vanilla mechanisms and durable saves. See the [mod specification](mm8-mods-and-custom-characters.md).

## Source

- [GameTitle.h](../src/Engine/GameTitle.h)
- [OpenEnroth build targets](../src/Bin/OpenEnroth/CMakeLists.txt)
- [PathResolver.cpp](../src/Application/Startup/PathResolver.cpp)
- [Language entry conversion](../src/Library/LodFormats/LodFormats.cpp), [LodTool](../src/Bin/LodTool/LodTool.cpp)
- [AtlasApp.swift](../launcher/AtlasApp.swift), [GameBuild.swift](../launcher/GameBuild.swift)
- [Asset readiness](mm8-assets.md), checked locally on 2026-11-27

See also: [MM8 assets](mm8-assets.md), [Project overview](project-overview.md), [Open questions](open-questions.md), [Testing](testing.md)
