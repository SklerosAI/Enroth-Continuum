# Build and dev setup on macOS

The local toolchain, configured development targets and source-owned Apple silicon MM7 build route.

## Toolchain and private data

Read [HACKING.md](../HACKING.md) before changing source. The project requires CMake 3.27 or newer, Python 3 and a
supported C++ compiler. The documented Apple minimum is Xcode 16.3 with Apple Clang 16. The Mac MM7 wrapper requires
native arm64 macOS and the installed Apple SDK, compiler, `lipo` and `otool` tools.

On the owner's Mac the configured tools live under `~/enroth-tools`. Source its environment when using that setup:

```sh
source "$HOME/enroth-tools/env.sh"
```

Keep compiler, linker and dependency-prefix settings from unrelated environments out of the build. The MM7 wrapper
selects the compiler and SDK through `xcrun`, clears inherited compiler/linker overrides and verifies the helper's
dynamic dependencies. Its accepted dynamic links are Apple system libraries and frameworks.

Original game installations, saves, private mods, captures and logs remain outside Git. The Atlas uses separate
`Game Data/<title>` and `Profiles/<title>-Atlas` folders under the Enroth Continuum support folder. Direct MM7 uses
that MM7 profile too. See [runtime paths](engine-architecture.md#data-paths-and-filesystems) and
[source and privacy](source-and-privacy.md). Build output never includes original game data.

## Runtime paths on macOS

`--data-path` selects an explicit data folder first. Without it, an environment override becomes the only candidate.
MM7 prefers `ENROTH_CONTINUUM_MM7_PATH`, then accepts `OPENENROTH_MM7_PATH`. MM6 uses `OPENENROTH_MM6_PATH`.
Without an override, MM7 checks its support-folder data root before the working directory. MM6 checks the working
directory before its support-folder data root. Each candidate must satisfy the title's own data validation.

| Entry | Data root under the support folder | Default profile under the support folder |
|---|---|---|
| Direct MM7 and Atlas MM7 | `Game Data/MM7` | `Profiles/MM7-Atlas` |
| Direct MM6 | `Game Data/MM6/app` | `Profiles/MM6` |
| Atlas MM6 | `Game Data/MM6/app` | `Profiles/MM6-Atlas` |
| Upstream helper through Atlas | The separately selected MM7 data folder | `Profiles/MM7-OpenEnroth` |

The support folder is `~/Library/Application Support/Enroth Continuum/`. An explicit `--user-path` replaces the
engine's default profile. Atlas passes its own explicit data and profile paths, so its configured folder takes
precedence. Profiles, title data and recordings remain separate.

MM7 uses `enroth-continuum-mm7.ini` and `logs/enroth-continuum-mm7.log`. It can read a selected profile's legacy
`openenroth.ini` when the new config is absent, and writes the new name without modifying the legacy file. MM6 uses
`openenroth.ini` and `logs/openenroth.log`. MM7 startup does not import saves from the data folder. Existing saves with
colliding names require an explicit transfer choice with both originals preserved.

## External development storage

On the owner's Mac, all active source checkouts, their shared Git database, development tools, build outputs and private evidence live on
`/Volumes/EnrothDev/Enroth-Continuum`. The APFS volume is a sparse image stored at
`/Volumes/TB/EnrothDevelopment.sparseimage`. Verify the mounted image and backing drive rather than assuming the backing filesystem format.
The installed Atlas bundle and live title profiles remain local. Larger runtime payloads use the SSD layout below.
The main title source checkouts and installed game data, profiles and save backups remain local.
On the owner's Mac, active title checkouts, their shared Git database, tools, builds and private evidence live on
Retained playtest recordings join the external capture artifacts, with their original paths preserved.

The owner-selected runtime payload lives under `runtime-support/Application Support/Enroth Continuum` on the SSD.
The original Application Support `Game Data`, `Mods` and `Recordings` paths are compatibility links. Installed
Atlas data and optional artwork selections retain their original logical paths. Play now needs the mounted SSD
as well as the local app. Live `Profiles`, preferences and assistant conversation histories remain internal.
Generated-art exports are retained on the SSD, with compatibility links where their original paths were in use.
The canonical installed `/Applications/Enroth Continuum.app` contains one MM6, MM7 and MM8 helper. Development
`.app` outputs on the SSD are build artifacts, not additional installed copies.

Compatibility symlinks preserve existing toolchain, build and private-evidence paths. Git worktrees are registered at their physical SSD paths under `checkouts/`, with `mm7`, `mm8`, `mm6` and
`mm6-hd-rendering` directories. The original checkout paths remain compatibility links for existing build caches and commands.
Local branches, ignored files and uncommitted changes are preserved. Nested submodule Git paths are repaired too.

After connecting TB, mount the image before opening a linked checkout. The mount command works without source access:
Compatibility links preserve the original toolchain, build and evidence paths. Active title worktrees are registered
at their physical SSD locations under `checkouts/`. Existing logical source paths remain compatibility links.

From the continuing MM8 checkout, mount the image and run development commands with external temporary storage:

```sh
hdiutil attach -nobrowse /Volumes/TB/EnrothDevelopment.sparseimage
```

From the SSD MM8 checkout or its original-path link, run development commands with external temporary storage:

```sh
python3 /Users/tburton2/Desktop/Repos/Enroth-Continuum/tools/dev-on-ssd.py -- python3 /path/to/private-runner.py
python3 /Users/tburton2/Desktop/Repos/Enroth-Continuum/tools/dev-on-ssd.py -- /bin/bash -c 'source "$HOME/enroth-tools/env.sh"; cmake --build build --target OpenEnroth_GameTest --parallel 2'
```

The wrapper sets `TMPDIR`, `TMP`, `TEMP`, `ENROTH_DEV_ROOT` and `ENROTH_ARTIFACT_ROOT` before launching the command.
Python bytecode and XDG caches also use the external artifact tree. The wrapper verifies the mounted volume belongs
to the expected image on TB before executing the command.
Create capture batches beneath `$ENROTH_ARTIFACT_ROOT`; capture-specific guards are documented in [testing](testing.md).
Private local runners belong there too. New disposable profile tests must inherit the same temporary root in both
Python and the game process; profile admission still requires the canonical temporary directory and its existing
ownership and marker checks. Do not recreate linked directories internally when the SSD is absent.

Tools, caches, builds, auxiliary worktrees and private artifacts share the mounted development image. The owner
removed the earlier 128 GB byte budget on 2026-12-11, so the image's own size is the only space limit. There is no
independent count cap on caches, worktrees, captures or other development artifacts. Use resources that accelerate development and reconcile
transient work at round end. Preserve uncommitted changes, private files and useful evidence before retiring work.
The launcher requires 10 GiB free in both the development image and backing SSD, plus a 4 GB reserve before
starting work. It does not resize the image. Compiler-cache allocations share that space. Prefer evicting
reproducible cache entries when space is needed. The [test cadence](testing.md#targets) batches 3–4 implementation
steps before routine test rounds.

Keep the drive connected during development. After a restart, mount the image before opening a checkout
or sourcing the linked toolchain environment. Then use the wrapper for development commands. Quit development processes before unmounting the image or ejecting TB.

## Shared compiler cache and allocation

All owner-local build entry points use `/Volumes/EnrothDev/Enroth-Continuum/cache/ccache`, with the common
`cache/ccache.conf` beside it. The checked SSD launcher and toolchain environment explicitly select that cache,
including standalone object builds whose compile database omits the CMake launcher. Older cache paths are aliases
to this store. Cache data stays local to the SSD and remote storage is disabled.

The compiler cache has no separate size ceiling. Compression and
direct mode are enabled. The launcher counts the larger of mounted filesystem usage and the backing image's
physical allocation, and reserves 4 GB before another command. Build guards check the allocation during work.
Deleted APFS files may leave the sparse image's physical allocation unchanged, so measure the backing image too
before reclaiming space.

```sh
python3 /Users/tburton2/Desktop/Repos/Enroth-Continuum/tools/dev-on-ssd.py --status
python3 /Users/tburton2/Desktop/Repos/Enroth-Continuum/tools/dev-on-ssd.py -- ccache --show-stats
```

Reuse configured build trees and the shared cache across implementation batches. Keep normal dependency tracking
for changed headers and source files. Cache probes measure compilation reuse separately from unit or game-test
execution. The [batch policy](testing.md#targets) remains 3–4 implementation steps before a
routine test round.

## External game data

Atlas can select an extracted game-data folder on an external drive through its existing title-specific folder
picker. Keep the app and title-separated profiles local when only the larger data files need external storage.
No symlink or change to the original archives is required. The selected drive must be mounted before launch.

An external app bundle is a separate placement choice. Bundled helpers resolve relative to the app, but relocation,
Dock links and future app replacement still need validation. Atlas has no ordinary external-profile selector.
Moving files does not change a helper's implemented title or save capabilities. The installed MM8 opening-area playtest and
the newer source runtime remain separate acceptance boundaries.

Keep the data drive connected throughout play. Archive files use memory-mapped backing, and Atlas has no game-data
unmount recovery contract. Local saves reduce exposure to interrupted writes but do not preserve unsaved progress
if archive reads fail. Quit the game before ejecting the drive. External profiles need their own validated placement
and mount-loss policy, not a symlink at the profile root.

Apple documents [APFS support for external SSD storage](https://support.apple.com/guide/disk-utility/file-system-formats-dsku19ed921c/mac)
and [external-storage access permissions](https://support.apple.com/en-sg/guide/mac-help/mchl6f613f75/mac), checked
2026-12-01. These establish storage and access requirements, not game performance or unexpected-disconnection safety.

## MM8 checkout and SSD preparation

The owner resumes MM8 on 2026-12-16 for the dungeon, return and progression journey. Execution stays headless
with hidden progress captures and durable SSD checkpoints. The required regression cadence applies.

The continuing MM8 source is registered at `/Volumes/EnrothDev/Enroth-Continuum/checkouts/mm8/Enroth-Continuum`
on `codex/mm8`. Its former `~/.codex/worktrees/mm8-recruitment/Enroth-Continuum` path remains a compatibility link.

For the owner's December 12 MM8 task, ten-item rounds override the normal 3–4-step routine cadence.
Run affected guarded checks after each ten, preserving failure investigation and required transaction gates.
The earlier December 12 MM8 implementation task used ten-item rounds. That task is paused during this
documentation pass. A restart instruction must select the next work and its applicable regression cadence.

The continuing MM8 source is registered at `~/.codex/worktrees/mm8-recruitment/Enroth-Continuum` on `codex/mm8`.
Its `build` link resolves to `/Volumes/EnrothDev/Enroth-Continuum/builds/mm8`. Keep that CMake tree associated with
its registered source checkout. Build products, compiler caches, captures and disposable profiles use the SSD.
The installed app and ordinary title profiles remain local. The current data and artwork roots need the mounted SSD.

Before a new implementation batch, reconcile relevant shared renderer, test-policy and tooling changes from the
continuing MM7 branch. Do not merge an entire sibling title or repeat completed MM8 foundations just to align docs.
The current MM8 SSD wrapper now uses the mounted image's size instead of the retired 128 GB ceiling.
Older experiment checkouts can retain that obsolete tool limit. Use the current MM8 or main-checkout wrapper,
retaining the intended working directory. The wrapper preserves the caller's working directory.

This documentation pass verifies the SSD setup without starting an implementation batch. On restart, read the
status and validation plan on `codex/mm8` before selecting contracts or affected checks. Installed app replacement
and owner-profile changes need their own authorized task.
The older MM8 and experiment copies of `tools/dev-on-ssd.py` still enforce the retired 128 GB ceiling.
Until that tool change is deliberately integrated, invoke the current main-checkout wrapper by its absolute path
while retaining the MM8 working directory. The wrapper preserves the caller's working directory.
The current MM8 and main-checkout SSD wrappers use the mounted image's size instead of the retired 128 GB ceiling.
Older experiment copies may retain that obsolete tool limit. Use a current wrapper while retaining the intended
working directory. The wrapper preserves the caller's working directory.

This documentation pass verifies the SSD setup without starting an implementation batch. On restart, read the
status and validation plan on `codex/mm8` before selecting contracts or affected checks. Installed app replacement
and owner-profile changes need their own authorized task.

## Configured development checkout

A configured `build/` belongs to its checkout. Reuse a suitable existing tree and its known configuration before
creating another. Ordinary shared CMake configuration retains inherited dependency choices. The source-owned MM7
route below explicitly selects local-only inputs.

Typical configured targets are:

```sh
cmake --build build --target MM7 --parallel 3
cmake --build build --target OpenEnroth_GameTest OpenEnroth_UnitTest --parallel 3
cmake --build build --target check_style --parallel 3
```

`MM6` builds the separate title-locked MM6 helper. Tests require `OE_BUILD_TESTS=ON`. Style and tidy targets require
their corresponding CMake options. `check_tidy` needs clang-tidy 22 and `run-clang-tidy` on the configured path.
Its absence is an explicit unchecked gate, not a successful tidy run. The owner's isolated
`~/enroth-tools/clang-tidy22` environment now supplies version 22.1.8. Validate the exact repository configuration,
then run its `bin/run-clang-tidy.py` against the intended compile database with `-j1` under the shared build slot.
The November 26 panel's nine changed C++ translation units pass this scoped check. This does not establish a
full-repository tidy pass or change the global toolchain.

The owner's `enroth-build <target> ...` helper enforces the shared build slots and two-job limit. Use the current
lane coordination policy from [agent workflow](agent-workflow.md). Keep at least 10 GB free disk space and check
load and swap before long runs. A source-owned wrapper invoked directly also needs coordinated build capacity.

The test binaries run from the checkout root. `--headless` uses the null platform and renderer. `--offscreen-gl`
creates hidden graphics output and has stricter destination guards. Neither mode establishes ordinary Mac input or
heard audio. [Testing](testing.md) owns the exact options, environment variables, gate runners and capture policy.

## Updating one game helper

MM6, MM7 and MM8 have separate CMake build targets. An engine-only update can use
[`launcher/refresh_helpers.py`](../launcher/refresh_helpers.py) to stage selected helper replacements in a copy of
the current signed Atlas without recompiling Swift or rebuilding the unselected games. Explicit title-matched
build records are required. The staging receipt verifies that Atlas resources and unselected helpers stay unchanged,
and that Atlas code outside its embedded signature is identical. Native title icons remain intact.

The outer bundle must still be re-signed and replaced atomically because macOS seals its nested helpers. The tool
never writes an installed app or a profile. Follow the normal save-protected installation and acceptance checks after
staging. Atlas UI or launch-policy changes still require the full assembler. See
[the helper-refresh command](../launcher/README.md#refresh-game-helpers-without-rebuilding-atlas).


## Source-owned MM7 build and stage

From the exact checkout or clean tracked-source export to be built:

```sh
python3 tools/build_mm7_macos.py /absolute/new/mm7-build \
  --cmake /absolute/path/to/cmake \
  --ninja /absolute/path/to/ninja \
  --jobs 3
```

CMake and Ninja options may be omitted when the intended executables are on `PATH`. The output root must be new,
absolute and separate from the source checkout, Applications and private game/profile storage. The wrapper refuses
an existing root. It creates dependency output, an engine build, logs and a staged
`Atlas/Enroth Continuum.app`. It never installs or copies game data or saves.

The route builds the tracked dependency recipe, then selects `EC_LOCAL_ONLY_CONFIGURE=ON`,
`EC_MM7_MAC_ICONV_ADAPTER=ON`, `OE_USE_PREBUILT_DEPENDENCIES=OFF` and the recipe's validated
`EC_LOCAL_DEPS_PREFIX`. It checks the actual link inputs, arm64 identity and system-only dynamic dependencies before
assembling Atlas. It bypasses the ordinary dependency-release archives and ztd.text input on this scoped Mac route.
Other configurations retain their own dependency paths.

The wrapper disables tests and style in its helper build. A test-capable component configuration must enable those
targets explicitly while retaining the validated local-only inputs. The November 25 audit separately built the
helper, both test targets and style with network denied and caches disabled, then verified the installed candidate.
It reused its complete validated dependency build. That component acceptance does not claim a fresh end-to-end
invocation of the current wrapper. [MM7 status](mm7-status.md) holds the dated artifact result.

The Mac encoding adapter covers the production UTF-8, Windows-1251 and ASCII calls. It does not claim parity for
every legacy or CJK encoding. Other configurations retain their existing encoding implementation.

## Atlas assembly and title preservation

`launcher/assemble.py` accepts explicit `--mm7-app`, `--mm6-app` and optional upstream helper inputs. With
`--reuse-from APP`, helpers and their build records are carried forward unless explicitly replaced. Rebuilding one
title is not an instruction to replace another helper. The MM7 wrapper stages its MM7 candidate. A combined
replacement must deliberately preserve or supply each other playable helper.

For a final MM8 candidate, configure from a clean checkout at the frozen commit before building the helper. Compare
the full revision on the helper's startup build-info line with `git rev-parse --verify HEAD` and the helper's build
record. Check the copy inside the staged Atlas and repeat the check after installation.

Owner-local MM8 assembly accepts `--mm8-icon-source /path/to/MM8-Rel.exe` or uses `OPENENROTH_MM8_PATH` when set.
It extracts the original executable icon into the staged MM8 helper before signing, without committing game artwork.
For final acceptance, confirm the staged helper's `CFBundleIconFile` names `MM8.icns` and that file's digest
matches the `icns_sha256` in Atlas's `MM8-ICON-SOURCE.json`. Verify the helper with `codesign --verify --strict`
and Atlas with `codesign --verify --deep --strict`.
The [asset page](mm8-assets.md#owner-local-app-icon) records its source and conversion boundary.

The assembler verifies helper identity and title locks, copies build records, builds the Swift launcher and signs
the staged bundle. Stage first, validate exact identities and the relevant runtime gates, then handle installation
as a separate operation. A source revision, published tag, staged helper and installed helper can have different
identities. A Git-free export may report an unknown startup revision, so retain the source/build provenance ledger.
A personal build does not require publishing or changing a tag.

## Remapping look and flight keys

MM6, MM7 and MM8 expose Look Up, Look Down, Fly Up and Fly Down through Escape → Controls → Key bindings → Page 2.
Click the key beside an action, then press its replacement. Return to Controls or leave the keybindings screen to
apply the changes. Conflicting bindings must be resolved before leaving. Default restores the original bindings.

| Action | Default key |
| --- | --- |
| Look Up | Page Down |
| Look Down | Delete |
| Fly Up | Page Up |
| Fly Down | Insert |

MM6 uses a text-drawn keybindings panel alongside its native Controls layout. MM7 and MM8 retain their existing
keybindings art. All three use the same configuration entries, saved in the selected title profile when the helper
exits normally. Rebinding does not enable flight or change its spell and map restrictions.

## Notices and attribution

OpenEnroth supplies the engine foundation, history and LGPL-3.0-or-later license. Preserve `LICENSE`, contributor
credit and [CREDITS.md](../CREDITS.md). The fork's upstream relationship is documented in [upstream](upstream.md).

The dependency recipe records its source identities, archive hashes, configuration and notice hashes in its build
report. The assembler's `--mm7-deps-build-root` input verifies those records and the complete source-notice set.
It rejects missing, changed, extra or symlinked notices. Atlas carries the project notices under
`Contents/Resources/Notices/` and media notices under `Contents/Resources/Notices/MM7-Media/`.

Original game assets are excluded. Public binary-distribution review is a separate optional activity. The accepted
personal Mac build milestone does not claim that review has been completed.

## Source

- [Atlas data selection](../launcher/AtlasApp.swift), [helper and profile paths](../launcher/GameBuild.swift)
- [Archive backing](../src/Utility/Memory/Blob.cpp), [atomic profile writes](../src/Engine/AtomicSaveFile.cpp)
- [Keybindings UI](../src/GUI/UI/UIGame.cpp), [menu application](../src/Application/GameMenu.cpp)
- [Keyboard mapping](../src/Io/KeyboardActionMapping.cpp), [configuration](../src/Application/GameConfig.h)
- [All-title keybindings controls](../test/Bin/GameTest/GameTests_KeyBindings.cpp)

- [HACKING.md](../HACKING.md), [CMakeLists.txt](../CMakeLists.txt)
- [build_mm7_macos.py](../tools/build_mm7_macos.py),
  [build_mm7_macos_dependencies.py](../tools/build_mm7_macos_dependencies.py)
- [SOURCES.json](../thirdparty/repo-source/SOURCES.json)
- [assemble.py](../launcher/assemble.py), [build.sh](../launcher/build.sh)
- [EncodingMac.cpp](../src/Utility/String/EncodingMac.cpp),
  [src/Bin/OpenEnroth/CMakeLists.txt](../src/Bin/OpenEnroth/CMakeLists.txt)
- [LICENSE](../LICENSE), [CREDITS.md](../CREDITS.md)

See also: [Testing](testing.md), [MM7 status](mm7-status.md), [Releases](releases.md), [Mods and Atlas](mods-and-atlas.md), [Source and privacy](source-and-privacy.md)
