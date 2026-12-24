# MM8 assets

The owner's local MM8 installation readiness and the boundary between file verification and runtime acceptance.

## Verified local readiness

The 2026-11-27 audit finds no missing vanilla game files relative to the owned GOG installer. The installer passes
`innoextract --test`. A fresh extraction matches the existing Atlas data installation, including every file with a
listed installer checksum. The temporary extraction is removed after comparison, leaving one extracted installation.

The canonical installation is `~/Library/Application Support/Enroth Continuum/Game Data/MM8`. Redundant installer
packages are removed. The extracted game data, original executable and private audit evidence remain preserved.
Future tools read the canonical installation directly rather than making another complete copy.

| Asset group | Evidence | Remaining boundary |
| --- | --- | --- |
| Game data, maps, tables and graphics | All six LOD archive indexes open with the existing `LodTool`. | MM8-specific records, graphics and rules still need consumer validation. |
| Sound and voices | Sound entries are present in the localized LOD. No separate `Sounds` folder is shipped. | Decoding and audible runtime behavior remain unverified. |
| Movies | Both VID archive indexes open. | Playback, trigger selection and audible output remain unverified. |
| Music | All installed music tracks have readable MP3 metadata and positive duration. | Full decoding, track selection and heard playback remain unverified. |
| Executable references | Installer checksums match. GOG 1.0 game image and static table locations are identified. | Runtime rule consumers and native behavior remain unverified. |

These checks establish that the owned installation is available for development. They do not establish that every
payload decodes, that game-specific formats are implemented, or that a vanilla MM8 campaign runs.

## Planning inspection beyond file presence

Read-only inspection also verifies structural decompression of recognized map/image/sprite entries and of the
language-archive payloads. Existing `LodTool` converts representative bitmap, icon and sprite records to PNG in memory.
Representative decoded WAVs have readable audio metadata. No extra installed data copy or extracted art is retained.

The language archives expose a real source-format gap: directory names occupy 64 bytes, while the current
`LodFileEntry_MM8` reads only 16. Apparent duplicate sound names are truncation collisions, not missing or damaged
source assets. Full-width names are unique in the checked installation. Language payloads have a 96-byte header
rather than the existing 48-byte form. The [architecture plan](mm8-architecture.md) specifies the required repair.
Archive enumeration alone does not prove those names and payloads are usable by the runtime.

## Rechecking and private evidence

The owner-local evidence lives under `local-game-data/mm8/asset-audit-2026-11-27/`, with a summary in
`local-game-data/private-wiki/mm8/STATUS.md`. Detailed filenames, checksums and archive-entry lists stay there,
outside public Git. Recheck after the installed files change. Repeating the installer comparison requires an
independently available owned installer.
Additional format/source evidence lives under `local-game-data/mm8/plan-research-2026-11-27/`.

Atlas's MM8 readiness indicator checks only a few sentinel files. It does not compare the installation to the
installer or validate archive payloads. The [runtime status](mm8-status.md) records the separate implementation gate.

## Owner-local app icon

The staged MM8 helper carries the tracked artwork icon in `launcher/Icons/MM8.icns` by default. Atlas assembly can
instead read the original dragon-head icon directly from the owner's `MM8-Rel.exe`. The native 64-pixel
image and transparency mask are converted without resizing and packaged only into the staged MM8 helper before
signing. The GOG shortcut's cover artwork is a different image. See [launcher packaging](../launcher/README.md).

## Source

- [LodReader.cpp](../src/Library/Lod/LodReader.cpp), [LodSnapshots.h](../src/Library/Lod/LodSnapshots.h)
- [VidReader.cpp](../src/Library/Vid/VidReader.cpp)
- [LodTool.cpp](../src/Bin/LodTool/LodTool.cpp)
- [AtlasApp.swift](../launcher/AtlasApp.swift), data detection
- [mm8_native_icon.py](../launcher/mm8_native_icon.py), [assemble.py](../launcher/assemble.py), owner-local icon packaging
- [Local game-data vault](../local-game-data/README.md), installer and evidence storage policy

See also: [MM8 status](mm8-status.md), [Source and privacy](source-and-privacy.md), [Build and dev setup](build-and-dev-setup.md)
