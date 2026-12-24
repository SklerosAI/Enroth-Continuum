# Mods and the Atlas launcher

This page covers The Atlas, the macOS launcher app that runs the fork's title-locked engines, and the private mods it
can switch on.

## Renderer and generated artwork

The installed Atlas provides independent **Upscaled artwork · MM6**, **Upscaled artwork · MM7** and
**Upscaled artwork · MM8** controls. Each selects a separate verified private pack for that title's next launch.
Original artwork uses the same improved renderer. Artwork selection does not depend on MM7's Private mods switch.
The December 17 replacement delivers these controls from Atlas source `3b336ff7f` while preserving existing selections.

`tools/art-reference-edit/upscale-pack.py --game <mm6|mm7|mm8> --out <dir>` builds a private plain 4x upscale
from the installed archives. MM6/MM7 packs include sprites and world textures; MM8 keeps native world textures and
upscales sprites only. It resamples each image with premultiplied Lanczos and maps every pixel back to a colour index
the original already used, so monster ranks sharing a sprite keep their palettes. It scales each sprite frame whose
views are all replaced. MM6 keeps its frame table in `icons.lod`, MM7 in `events.lod`, MM8 in `EnglishT.lod`.

Atlas keeps the original game-data selection and the existing MM6 save profile. A generated-art launch passes the
pack's separate data root and a session-only texture scale. The engine restores the saved scale before writing its
configuration, so switching the artwork off returns to the original data on the next launch. Atlas never writes game
archives. If an enabled pack is missing or changed, Atlas switches that title to original artwork, explains the
fallback and launches with the same save profile. Choose a verified pack in Mods to enable upscaled artwork again.

A private pack contains `generated-art.json` and a runnable data tree. The MM8 sprite-only pack replaces only
sprites and the English frame-table archive, and must reference the selected original world bitmap archive. It retains the native UI and original map
files. Replacement bitmap, sprite and icon archives are separate files. Untouched files may reference the original
data. The pack builder atomically replaces pack-local manifest and README entries, including native-file aliases,
so writing pack documentation leaves the original files unchanged. The manifest identifies its title, format version,
verification status, resolution multiple and generated-asset count. It records each replacement archive's size and
SHA-256 and the matching original archive's SHA-256. Atlas checks the manifest and file sizes for display, then
verifies hashes before launching. A verified preview is labeled
as a preview and does not claim a complete generated pack.

The owner's 2026-12-16 decision keeps plain upscaled original sprites for all three optional game-use packs.
All generated reconstructions remain retained private experiments, including the selected single-frame favorites.
The installed MM8 helper now includes the bounded independent world/sprite-scale adapter. Its plain sprite pack
passes archive/source verification, matched hidden native/upscale world, portrait, trap and Perception frames,
copied retained-profile scale restoration and a three-process dungeon-return-progression journey. Static frames
sample the changed artwork. They do not establish full animation playback or exhaustive sprite acceptance.

The assembler probes each bundled helper's `--help` and records support for `--world-texture-scale` and independent `--sprite-scale` in Atlas metadata.
The helpers' normal help exit code 1 is accepted alongside 0 only with the matching executable's usage banner,
structured option rows and no stderr. Errors, timeouts and isolated flag strings do not advertise support.
The delivered metadata records world-scale support for all three titles and independent sprite scaling for MM8.
Older helpers without the required options still refuse the incompatible pack and fall back to original artwork
with the same profile. No UI render-scale capability is advertised by the installed helper set.
MM8 manifests name `data/englisht.lod` for frame metadata, distinct from MM7's `data/events.lod`.
The MM8 sprite-only pack declares `worldTextureScale: 1` and `spriteScale: 4`. It retains native world bitmaps.
Legacy MM6/MM7 manifests without `spriteScale` infer their existing combined world/sprite multiple. Atlas omits
`--sprite-scale` for these legacy launches. Independent scales require verified helper support for both options.

A title's artwork switch is on by default when the Atlas support folder holds a pack in `Mods/MM6/Upscale`,
`Mods/MM7/Upscale` or `Mods/MM8/Upscale`. That folder is also the selected pack until another is chosen. A switch the
player turned off stays off, and a title without a pack there launches with original artwork. Keep an active pack
and all its referenced original files on local storage for offline play. The owner's three plain packs live under the
Atlas support folder's `Mods/MM6/Upscale`, `Mods/MM7/Upscale` and `Mods/MM8/Upscale`, independently of the development
SSD. The replacement preserves pack bytes, native data, profiles, recordings, preferences and artwork selections. See
[Renderer settings](renderer-settings.md) for core renderer behavior and scaled-pack requirements.

## Optional upscaled UI packs

UI packs are separate choices from the existing sprite/world packs. They declare `nativeUIUnchanged: false` and
an explicit `uiScale` of 2, 4 or 8. Native-UI packs retain their existing contract, with absent or 1 UI scale.
Contradictory UI flags, unsupported scales and mismatched archive sets refuse selection.

MM6 UI packs replace bitmaps, sprites and icons. MM7 adds icons to its bitmap, sprite and event replacements.
MM8 adds icons to its sprite and English-table replacements, retaining the selected native world bitmaps.
Every changed archive keeps its own size, output hash and matching original hash. Existing packs stay selectable.

A UI pack needs a verified helper with session `--render-scale` support in addition to its world/sprite capabilities.
Assembly records this separately as `ECUIScaleSupportedTitles`. Selection and launch both check helper support.
UI packs default to a session render scale of 2. An explicit pack `renderScale` must be 1 through 4. Stored icon
`uiScale` is independent of framebuffer scale. Legacy packs omit the new launch flag and preserve saved choices.

Claude's UI renderer remains a separate active claim, outside the plain-pack delivery. The installed helpers refuse
UI packs. Logical layout and hit testing, safe framebuffer sizing/allocation and full-resolution readback,
native/upscaled comparisons, config restoration and copied-profile continuation remain required before UI delivery.
The optional UI payloads and all generated artwork remain retained; this replacement does not select them.

## The Atlas at a glance

Atlas also records a [planned trilogy agent interface](trilogy-agent-interface.md) after MM8 delivery. This covers
machine-readable gameplay state, actions, events and endings for eventual agent play in all three games. The source
page shows a read-only plan. Session controls and agent execution remain future work.

`Enroth Continuum.app` is a small AppKit window that hosts an HTML page in a `WKWebView`. The page posts named actions
(`play-mm7`, `mods-on`, `open-mm7-mods` and so on) to the Swift host, which launches helper apps, stores settings in
macOS user defaults and manages local files. The Atlas never packages or writes original game archives.

| Source | Role |
|---|---|
| `launcher/AtlasApp.swift` | App delegate: page bridge, play actions, data paths, recording, Atelier and Vault actions |
| `launcher/AtlasLifecyclePolicy.swift` | Keeps the launcher alive for its game process and recording callbacks |
| `launcher/GameBuild.swift` | `GameBuild` enum (`mm6`, `fork` = MM7, `upstream`): helper path, profile, arguments, child environment |
| `launcher/MM7ProfilePath.swift` | MM7 profile resolver, with a guarded disposable-profile override for visible gates |
| `launcher/Atlas/index.html` | The page itself (Play cards, recording toggles, The Vault, The Atelier) |
| `launcher/Info.plist`, `AtlasIcon.svg`, `AtlasIcon.icns`, `make_icon.py` | Bundle metadata and the compass icon that the MM7 CMake target packages. `make_icon.py` packs rendered PNG sizes into the tracked ICNS |
| `launcher/Icons/`, `launcher/game_icons.py` | Artwork icons for the Atlas and the MM6, MM7 and MM8 helpers, their 1024px masters and `ICON-SOURCES.json` provenance, and the code that installs them in a staged bundle |
| `launcher/assemble.py`, `launcher/build.sh` | Stage a signed Atlas bundle from verified helper apps |
| `launcher/tests/` | Swift checks for `GameBuild` and `MM7ProfilePath`, Node checks for the page controls |

## Deferred standalone Arcomage

The owner requests a standalone Arcomage minigame in Atlas on 2026-11-27, **after MM8 delivery**. This is a backlog
goal, with no implementation requested now. It does not preempt the active MM8 boot, campaign or required mod work.

Launch a match directly from Atlas, independently of the MM7/MM8 campaigns and engine sessions. Give it its own
match state and local settings. Cover match setup, opponent AI, legal card actions, costs and production, victory
or defeat, restart/resign and return to Atlas. Keep campaign saves, quest flags and tavern rewards separate.

The owner selects the inherited OpenEnroth [Arcomage code](../src/Arcomage/Arcomage.cpp),
[cards](../src/Arcomage/ArcomageCards.cpp) and [interface](../src/Arcomage/Arcomage.h) as the shared foundation for
MM6, MM8 and standalone Atlas, preserving existing MM7 behavior. Reuse its rules and AI, extracting the match
mechanism from campaign/global state. Add presentation, tavern, quest/reward and persistence adapters around that
shared implementation. Choose Atlas hosting, input presentation and resource sourcing when this
goal starts. Preserve the project's upstream attribution and private-data boundary.

Acceptance requires starting and completing matches from Atlas without launching MM7 or MM8, correct rule/AI
behavior and independent settings/state. The relative order of other deferred Atlas features can be reviewed after
MM8. The [cross-game character plan](cross-game-characters.md) remains its own later project.

## MM6 Arcomage championship

The native MM6 championship uses inherited OpenEnroth matches at all 21 taverns. Completing it unlocks the unique
reward chest at A Lonely Knight in New Sorpigal, containing **The Magister's Ring**. The optional version 7 `ARCO`
save owner preserves venue wins and the one-time claim. Match art and sound are borrowed by reference from the
existing MM7 installation; Atlas supplies its selected MM7 data path for MM6 launches.

[The Three Rings of Arcomage](arcomage-three-rings.md) owns the trilogy's equipment effects, matching sprites,
MM7/MM8 reward preservation, uniqueness and future portability. The standalone Atlas minigame above remains deferred.

## Deferred additional Arcomage AI opponents

The owner requests additional AI opponents from [ArcoMage HD](https://github.com/arcomage/arcomage-hd) on 2026-11-27.
This remains planning only for the shared minigame and future standalone Atlas, after current MM8 delivery.
Keep inherited OpenEnroth Arcomage as the common rules/card/match implementation. Adapt HD's decision logic into
additional selectable opponent strategies or difficulty profiles for the shared implementation and its title adapters.

Inspected revision `efa3ea4120ce2aef4625c50d492a733cf3afbbf7` exposes an `aiDecision` scoring pipeline with an
`aiLevel` input. Review that pipeline, its coefficients, play/discard filtering and randomized selection before
choosing the profiles. The number, names and strength of the eventual opponents remain to be designed and tested.

Use a narrow match-state/legal-action adapter. OpenEnroth remains authoritative for card effects, costs, turn order
and victory. Preserve the inherited opponent as a baseline. Verify each added opponent's legal decisions, play-again
and discard behavior, reproducible seeded choices and performance under the relevant tavern rules. Atlas can offer
opponent selection later. Campaign difficulty and championship qualification policy need an explicit design.

The repository identifies its code as MIT-licensed and separately describes its original-game assets and text.
Retain Tom Chen's copyright and MIT notice for reused code. Review the pinned source, dependencies and credit file
when implementation begins. This plan imports no code, artwork, card text or web application.

Pinned references:

- [AI entry](https://github.com/arcomage/arcomage-hd/blob/efa3ea4120ce2aef4625c50d492a733cf3afbbf7/src/ai/index.ts)
- [Decision logic](https://github.com/arcomage/arcomage-hd/blob/efa3ea4120ce2aef4625c50d492a733cf3afbbf7/src/ai/main.ts)
- [Coefficients](https://github.com/arcomage/arcomage-hd/blob/efa3ea4120ce2aef4625c50d492a733cf3afbbf7/src/ai/coefs.ts)
- [License](https://github.com/arcomage/arcomage-hd/blob/efa3ea4120ce2aef4625c50d492a733cf3afbbf7/LICENSE.md)
- [Credits](https://github.com/arcomage/arcomage-hd/blob/efa3ea4120ce2aef4625c50d492a733cf3afbbf7/CREDIT.md)

## Creation stat hints

MM6, MM7 and MM8 character creation show each stat's signed parameter bonus beside its raw value. These hints use the
game's existing parameter thresholds and update as points are spent or refunded. They do not change the point pool,
stat costs or class and race limits. The annotation is smaller than the raw number to fit the native columns.
See [creation rendering](../src/GUI/UI/UIPartyCreation.cpp) and
[threshold and point-input checks](../test/Bin/GameTest/GameTests_CreationStatBonuses.cpp).

## Character-creation bonus-point mod

In **Mods → Character creation budget**, turn on the title you want to customize. Atlas saves the budget per title and
uses it for New Game on the next launch. The slider runs from 10 to 200 points per created character. Its starting
value is the native budget per character, raised to 10 if needed.

| Title | Native pool | Initial slider | Original executable |
| --- | ---: | ---: | --- |
| MM6 | 50 shared across four characters | 12.5 | `MM6.exe` `0x4848D8`, party loop `0x484946–0x484952` |
| MM7 | 50 shared across four characters | 12.5 | `MM7-Rel.exe` `0x490912`, party loop `0x4909D2–0x4909DE` |
| MM8 | 15 for the protagonist | 15 | `MM8-Rel.exe` `0x491719`, protagonist selection `0x491713–0x491728` |

The two party sliders move by a quarter point per character so that each step adds one point to the shared pool.
MM8 moves by whole points. Atlas stores the integer pool as `mods.<title>.creationPointPool` and sends it as
`ENROTH_CREATION_POINT_POOL` to the selected title helper, independently of MM7 Private mods. Turning the setting off
clears the stored override. Upstream launches clear any inherited override.

The creation screen shows the actual points remaining. MM7 with the mod off opens on the native preset, with its
points already allocated. Clear returns to the 50-point pool. With the mod on, MM7 opens at base stats with the
selected pool and retains the default skill choices until Clear or player input. MM6 starts with the full pool
and restarts creation from New Game. MM8 Clear restores the current class's base stats and the selected pool.

Stat bounds, exchange rates and required skill picks stay native. In custom creation, the player can finish with
points left once no legal stat increase can use them. This allows budgets above what the stat caps can absorb.
Native creation still requires the pool to reach zero. The mod applies only in New Game character creation.
It leaves existing and recruited characters, loaded saves, class enhancements and skill mastery rules untouched.

`gameplay.fix_creation_point_budget` is on by default and allows the Atlas override. Turning the flag off keeps native
creation even if Atlas passes a value. An absent, malformed or out-of-range environment value also uses native
creation. The accepted whole-pool range is 40–800 in MM6 and MM7 and 10–200 in MM8.

See [creation accounting](../src/Engine/Objects/Character.cpp),
[creation tests](../test/Bin/GameTest/GameTests_CreationPointBudget.cpp) and
[Atlas launch settings](../launcher/GameBuild.swift).

## Helpers and title locks

The Atlas launches one of three helpers from `Contents/Helpers/<Name>.app`:

| Button | `GameBuild` | Helper | Arguments | Profile under `~/Library/Application Support/Enroth Continuum/` |
|---|---|---|---|---|
| Play MM7 | `fork` | `MM7.app` | `--game mm7 --data-path <data> --user-path <profile>` | `Profiles/MM7-Atlas` |
| Play MM6 | `mm6` | `MM6.app` | `--game mm6 --data-path <data> --user-path <profile>` | `Profiles/MM6-Atlas` |
| Play upstream OpenEnroth | `upstream` | `OpenEnroth.app` | `--data-path <data> --user-path <profile>` | `Profiles/MM7-OpenEnroth` |

`MM6.app` and `MM7.app` are the CMake targets `MM6` and `MM7` in `src/Bin/OpenEnroth/CMakeLists.txt`. They build on
macOS only, from the same sources as `OpenEnroth`, with `EC_MM6_ONLY=1` or `EC_MM7_ONLY=1` and their own bundle IDs
(`org.sklerosai.enrothcontinuum.mm6`, `org.sklerosai.enrothcontinuum.mm7`). `src/Bin/OpenEnroth/OpenEnrothOptions.cpp`
rejects a missing or different `--game` value with "This MM6 app only accepts --game mm6." or the MM7 equivalent.
That rejection is the title lock the assembler checks.

Each title keeps its own profile so saves and configs never mix. An MM7 Atlas profile holds
`enroth-continuum-mm7.ini` and `logs/enroth-continuum-mm7*.log` (names from `src/Application/Startup/GameStarter.cpp`).

### MM7

- Default data folder: `Game Data/MM7` under the Atlas support folder. A folder chosen in the page is stored in the
  `data.mm7` preference and wins.
- Before launch the Atlas checks for the eight archives the engine needs (`anims/magic7.vid`, `anims/might7.vid`,
  `data/bitmaps.lod`, `data/events.lod`, `data/games.lod`, `data/icons.lod`, `data/sprites.lod`, `sounds/audio.snd`),
  matching folder and file names case-insensitively.
- MM7 on macOS does not copy saves from the data folder into a fresh profile. Copy old saves into
  `Profiles/MM7-Atlas/saves` by hand.
- `ENROTH_CONTINUUM_MM7_DISPOSABLE_PROFILE` in the Atlas's own environment replaces the profile, for visible gates. The
  path must be absolute, an immediate child of the system temp folder named `mm7-visible-gate-*`, owned by the user,
  mode `0700`, not a symlink, and must contain a `.ec-mm7-visible-gate` marker with the exact text
  `EnrothContinuum-MM7-visible-gate-v1`. Anything else makes the profile invalid and the Atlas refuses to launch.

### MM6

- A staged MM6 helper gets the tracked `launcher/Icons/MM6.icns`. Local packaging can use the owner's native MM6
  dragon icon instead with `launcher/assemble.py --mm6-icon-source`, or any local ICNS with `--mm6-icon`. The native
  256-pixel PNG is wrapped unchanged as an ICNS resource. The staged MM6 helper's upstream icon catalog is removed so
  it cannot override the chosen icon.
- Default data folder: `Game Data/MM6/app` under the Atlas support folder, or the `data.mm6` preference.
- The readiness check looks for `anims/anims1.vid`, `data/games.lod`, `data/icons.lod` and `sounds/audio.snd`.
- On launch the Atlas copies `openenroth.ini` from the integration profile `Profiles/MM6` into `Profiles/MM6-Atlas`
  only when the Atlas profile has none. It then applies two one-time window defaults (resizable, and windowed on first
  run), tracked by a version number in preferences, so a player's later window choice is kept. A resizable window is the
  player's route to fullscreen, since macOS greys out the fullscreen button of a fixed-size window.
- MM6 supports the shared diagnostic recorder and gets no Private mods switch. The child environment drops `ENROTH_MM7_MOD_DIR`,
  `ENROTH_MM7_ALL_ARTIFACTS_STORAGE`, `ENROTH_MM7_CHEST_REROLL`, `ENROTH_MM7_MONSTER_LOOT_REROLL`,
  `ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY` and `OPENENROTH_MM7_PATH`.
- MM6 honours three Atelier options of its own, set on every Play MM6 launch whatever the Private mods switch says:
  - Fresh vendor stock on entry. Atlas sets `ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY` to `1` or `0` from the preference
    `mods.mm6.vendorRefreshOnEntry`. See [Vendor refresh on entry](#vendor-refresh-on-entry).
  - All Artifacts. Atlas sets `ENROTH_MM6_ALL_ARTIFACTS` to `1` or `0` from the preference `mods.mm6.allArtifacts`.
    See [All Artifacts for MM6](#all-artifacts-for-mm6).
  - Fortune's Turn, including chest reroll. Atlas sets both `ENROTH_MM6_CHEST_REROLL` and
    `ENROTH_MM6_MONSTER_LOOT_REROLL` to the same `1` or `0`. Either old saved reroll preference initially enables
    the combined option. Its switch then writes both keys. See [Fortune's Turn](#fortunes-turn).
- Vendor refresh has one "MM6 + MM7" row in the Atelier that writes both titles' preferences. All Artifacts and
  Fortune's Turn each have a "· MM6" row below the MM7 rows, with "On for next MM6 launch" when enabled.
- Play MM6 is a playtest entry. Play MM8 requires its own bundled title-locked helper and MM8 data.
  Atlas creates `Profiles/MM8-Atlas` before passing it with `--user-path`. The helper owns the native MM8 title
  marker, configuration, logs and saves. Launch opens the normal menu for New Game or the owner's saved game;
  Atlas supplies no starting save or quest route. MM8 remains an opening-area playtest, with complete campaign
  coverage still under validation. Shared diagnostic recording applies. MM7 private-mod settings and the MM7 Vault do not apply.

### Upstream OpenEnroth

The upstream button is for playtesting current upstream on the same MM7 data. It prefers a bundled
`Contents/Helpers/OpenEnroth.app` and otherwise uses `/Applications/OpenEnroth.app`. Without either, the button stays
visible but disabled. Upstream plays MM7 only and has no `--game` option, so the Atlas passes only `--data-path` and
`--user-path`. Its profile `Profiles/MM7-OpenEnroth` is created before launch, because upstream requires an existing
folder, and is never the fork's `MM7-Atlas`.

The upstream child environment drops `OPENENROTH_MM7_PATH` (upstream's fallback data path) and every fork mod flag,
so upstream cannot fall back to `~/.openenroth` or another data folder. Upstream reads only the data folder and writes
its config, saves and logs into the profile. On its first start with an empty profile it copies any `saves` folder from
the data folder into the profile.

## MM7 session mods panel

During MM7 play, Escape opens the pause menu. **Session mods** shows the current session's mod status. **Back** or
Escape returns to the pause menu, with play still paused. Another Escape resumes play.

The panel shows loaded custom portrait slots and accepted armor AC overrides, plus the Fresh vendor stock,
All Artifacts + Storage and Dragoon launch flags. Fortune's Turn reports the live monster and chest/other-loot
states separately. The panel also reports the native or custom creation point pool in MM7 and MM8.
An invalid armor file contributes no overrides. A custom portrait slot counts only when its normal portrait loaded,
including the supported legacy fallback.

This is a status panel. It changes no options, items, saves or launch flags, and displays no private paths. Change
launch options in Atlas before starting a new session. MM6 retains its own pause menu without this MM7 panel.

## Native Mac controls

The Atlas app supplies About, Services, Hide, Hide Others, Show All and Quit. File supplies Close Window. Edit uses
the AppKit responder chain for undo, redo, clipboard and selection commands. Window supplies Minimize, Zoom,
fullscreen and Bring All to Front. The resizable Atlas window explicitly permits native fullscreen.

| Command | Shortcut |
|---|---|
| Quit Atlas | Command-Q |
| Close Window | Command-W |
| Minimize | Command-M |
| Fullscreen | Control-Command-F |

Quit and last-window close follow the existing idle-app behavior. While a helper process or recording/finalization
callback owns the launcher, Quit is deferred and status text explains it. A close or reopen request during play
activates the game. Dock reopen otherwise restores Atlas. The lifecycle policy preserves title routing, profiles and
recording callbacks.

The November 25 audit checks real AppKit menu objects, selector/shortcut contracts and hidden lifecycle delegates.
Hidden nonpersistent WebKit checks load hash-matched installed HTML with synthetic state and an inert bridge, using
real navigation at default and minimum logical sizes. The inspected viewports have no horizontal overflow.
These checks execute no production launcher actions. Actual native commands, physical keyboard/focus/window input,
and settled display behavior retain their separately recorded ordinary Mac acceptance scope.

## Recording

One persistent **Record diagnostics** toggle applies to the bundled MM6, MM7 and MM8 helpers. Video recording is
disabled, including old saved video preferences. Atlas starts the passive diagnostic supervisor before launching
the helper, so the helper's earliest stdout and stderr are included. External upstream helpers do not provide this
engine journal and cannot use this toggle.

The recorder retains two completed one-minute blocks plus the current block, then freezes them when the game exits.
Inputs, semantic engine output, GUI text, sampled state, frame timing and process diagnostics are recorded without
screen or microphone capture. Earlier sessions remain intact. This is a diagnostic history, not deterministic replay
or an exhaustive memory dump. See [Gameplay diagnostics](gameplay-diagnostics.md) for coverage, limits and locations.

## Building and staging the Atlas

The source-owned MM7 route is documented in [Build and dev setup](build-and-dev-setup.md). The direct configured
helper example below retains that build tree's dependency choices. Assembly preserves sibling helpers only when
they are supplied explicitly or carried forward with `--reuse-from`.

`launcher/build.sh` runs `python3 launcher/assemble.py` with the same arguments.

```sh
cmake -B build-release -S . -G Ninja -DCMAKE_BUILD_TYPE=Release -DOE_BUILD_TESTS=OFF
cmake --build build-release --target MM7
launcher/build.sh --mm7-app build-release/src/Bin/OpenEnroth/MM7.app
```

A Debug helper works but is larger and slower, so the installed Atlas packages a Release `MM7` build.

| Option | Meaning |
|---|---|
| `--mm7-app PATH` | Title-locked `MM7.app`. Required unless `--reuse-from` supplies one |
| `--mm6-app PATH` | `MM6.app`, only after its play gate |
| `--mm8-app PATH` | Title-locked `MM8.app`, only after its relevant headless and playtest-readiness gates |
| `--openenroth-app PATH` | Upstream `OpenEnroth.app`. A sibling `BUILD-INFO.txt` is copied to `Contents/Resources/Helpers/OpenEnroth-BUILD-INFO.txt`, for helper provenance |
| `--mm7-deps-build-root DIR` | Output of `tools/build_mm7_macos_dependencies.py`. Verifies and bundles its source notices |
| `--reuse-from APP` | Existing Atlas whose helpers (and their `BUILD-INFO.txt`) are carried forward unless replaced explicitly |
| `--output PATH` | Default `build/Atlas/Enroth Continuum.app` |

What the assembler checks and does:

1. Finds the macOS SDK and `swiftc` through `xcrun`. It refuses an output under `/Applications`, so a build always
   stages first and installing is a separate, manual step after launch and save/load checks.
2. Verifies each helper: bundle ID and executable name from `Info.plist`, an arm64 slice (`lipo -archs`), and for
   `MM6`, `MM7` and `MM8` the title lock. It runs the helper with the other title's `--game` and `--headless` and
   expects the exact rejection text. A GUI bundle can stay resident after its `main` returns, so on a timeout it
   falls back to finding the rejection string in the binary. Upstream has no title lock to probe.
3. Checks the tracked `launcher/Icons/Atlas.icns` against its `ICON-SOURCES.json` digest and packages it as
   `AtlasIcon.icns`, with its provenance in `AtlasIcon-SOURCE.json`. Packaging needs no Homebrew or SVG tools.
4. With `--mm7-deps-build-root`, reads `build-report.json` and requires arm64, source commits equal to
   `thirdparty/repo-source/SOURCES.json`, exactly nine static archives with matching SHA-256 and no dylibs, and a
   matching notice set that includes each source's primary license. The notices land in
   `Contents/Resources/Notices/MM7-Media`. This is explicit because a helper linked against older cached libraries
   cannot be told apart from bundle metadata alone.
5. Compiles `AtlasApp.swift`, `AtlasLifecyclePolicy.swift`, `MM7ProfilePath.swift` and `GameBuild.swift` with `-O`
   against AppKit and WebKit
   into `Contents/MacOS/EnrothContinuum`. The Swift module cache lives in `~/Library/Caches/EnrothContinuum`.
6. Copies the page, the diagnostic supervisor, the icon, and `LICENSE`, `CREDITS.md` and `docs/upstream.md` (as
   `UPSTREAM.md`) into `Contents/Resources/Notices`.
7. Copies helpers with `ditto`, re-verifies them, and ad-hoc signs each helper and then the app (`codesign --sign -`).
8. Builds in a temporary folder beside the output and swaps it in with a rename. A failed build or a wrong-title helper
   leaves the previous staged Atlas intact.

The Atlas is ad-hoc signed. Its diagnostic recorder requires no Screen Recording permission.

## Launcher tests

Both checks run without building the app or the engine.

```sh
xcrun swiftc launcher/MM7ProfilePath.swift launcher/GameBuild.swift launcher/DiagnosticRecording.swift launcher/tests/main.swift -o "$TMPDIR/atlas-tests"
"$TMPDIR/atlas-tests"          # prints "MM7 profile path and game build checks passed"
node launcher/tests/atlas_page.js   # prints "Atlas page checks passed"
```

`tests/main.swift` checks the profile override rules (relative path, missing marker, wrong permissions), helper
discovery with stub executables (bundled first, external upstream fallback, disabled when absent), that upstream and MM6
never share the fork's profile, the exact argument lists per build, and the child environment per build. In
particular, upstream and MM6 receive no fork mod keys and no `OPENENROTH_MM7_PATH`, and vanilla MM7 gets the mod
flags forced to `0`. MM6 gets `ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY`, `ENROTH_MM6_ALL_ARTIFACTS`,
`ENROTH_MM6_CHEST_REROLL` and `ENROTH_MM6_MONSTER_LOOT_REROLL` from its own choices, and MM7 and upstream never get
them. `tests/atlas_page.js` runs the page script against a fake DOM and checks
the play, recording, vendor, artifact and reroll controls.
`launcher/tests/native_controls/main.swift` checks the pure lifecycle policy for idle, game-process and recording
callback states. The hidden AppKit/WebKit audit evidence is described under [Native Mac controls](#native-mac-controls).

## MM7 private mods

All private mods are opt-in. Fresh vendor stock on entry, All Artifacts, chest reroll and Fortune's Turn also exist
for MM6, each with its own MM6 variable, see [Vendor refresh on entry](#vendor-refresh-on-entry),
[All Artifacts for MM6](#all-artifacts-for-mm6), [Chest reroll](#chest-reroll) and [Fortune's Turn](#fortunes-turn).
The MM7 mods live in the user's home folder, never in the repository or in game archives. The engine sees them only
through environment variables that the Atlas sets for a Play MM7 launch when the **Use private mods** switch is on
(preference `mods.mm7.enabled`). With the switch off (Vanilla), the Atlas removes `ENROTH_MM7_MOD_DIR` and sets the
MM7 boolean flags to `0`.

| Variable | Set by the Atlas when | Read in |
|---|---|---|
| `ENROTH_MM7_MOD_DIR` | Private mods on. Value is `~/Library/Application Support/Enroth Continuum/Mods/MM7` | `AssetsManager::getCustomPortrait`, `ItemTable::ApplyPrivateArmorOverrides` |
| `ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY` | Private mods on and preference `mods.vendorRefreshOnEntry` | `GUIWindow_Shop::onHouseEntered`, `GUIWindow_MagicGuild::onHouseEntered` |
| `ENROTH_MM7_ALL_ARTIFACTS_STORAGE` | Private mods on and preference `mods.mm7.allArtifactsStorage` | `mm7::mods::allArtifactsStorageEnabled` |
| `ENROTH_MM7_CHEST_REROLL` | Private mods on and preference `mods.mm7.chestReroll` | `mm7::mods::chestRerollEnabled` |
| `ENROTH_MM7_MONSTER_LOOT_REROLL` | Private mods on and preference `mods.mm7.monsterLootReroll` | `mm7::mods::monsterLootRerollEnabled` |
| `ENROTH_MM7_DRAGOON_CLASS` | Private mods on and preference `mods.mm7.dragoonClass` | `mm7::mods::dragoonClassEnabled` |
| `ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY` | Every Play MM6 launch, `1` or `0` from preference `mods.mm6.vendorRefreshOnEntry` | `mm6::vendorRefreshPolicy` |
| `ENROTH_MM6_ALL_ARTIFACTS` | Every Play MM6 launch, `1` or `0` from preference `mods.mm6.allArtifacts` | `mm6::mods::allArtifactsEnabled` |
| `ENROTH_MM6_CHEST_REROLL` | Every Play MM6 launch, `1` or `0` from the unified Fortune choice | `mm6::mods::chestRerollEnabled`, see [Chest reroll](#chest-reroll) |
| `ENROTH_MM6_MONSTER_LOOT_REROLL` | Every Play MM6 launch, `1` or `0` from the unified Fortune choice | `mm6::mods::monsterLootRerollEnabled`, see [Fortune's Turn](#fortunes-turn) |

Every MM7 reader checks `GameTitle::MM7` first, so the MM7 variables do nothing in an MM6 run, and the MM6 readers
check `GameTitle::MM6`. The boolean flags
accept only the exact string `1`. Values such as `true` or `01` leave the mod off. None of these settings is written
into saves, the engine config or game archives, so turning a mod off restores vanilla rules on the next launch. Saves
do keep what a mod built up while it was on, such as the All Artifacts ledgers and which chests can still be rerolled. A
direct diagnostic launch of the engine may set the same variables by hand.

The mods folder may hold only these files. Anything else is ignored.

```text
Mods/MM7/
  README.md                  written once by "Open mods folder", never overwritten
  armor.tsv                  armor AC overrides
  dragoon-class-icon.png     optional Dragoon class icon
  portrait-<1..4>.png        legacy single portrait per party slot
  portraits/<1..4>/<mood>.png
```

After an MM7 run with private mods, the Atlas scans the newest profile log for the engine's "Ignoring invalid MM7
portrait" and "Ignoring private armor overrides" warnings and reports them in the page.

### Portraits

`src/Engine/Mods/PrivateMods.{h,cpp}` loads portraits once per run, on the first `getCustomPortrait` call. There are
20 moods: normal, talk, smile, sad, hurt, pain, afraid, cast, sleep, unconscious, weak, cursed, drunk, insane, sick,
paralyzed, stone, zombie, dead and eradicated. `mm7::mods::portraitMood` maps the engine's `PortraitId` frame and the
character's `Condition` to a mood. Eradicated, dead and zombie conditions take priority over the frame, because a
zombie uses the normal frame in the original frame table.

Loading rules:

- A slot is active only when it has a valid normal image, from `portraits/<slot>/normal.png` or else the legacy
  `portrait-<slot>.png`. Other moods for that slot are loaded only when the normal image is present.
- A PNG must be at most 4 MiB and between 32 and 512 pixels in each dimension. An invalid file logs a warning without
  its path and is skipped.
- Fallbacks: pain uses hurt, unconscious uses sleep, then any missing mood uses normal. Dead and eradicated never fall
  back. Without their own PNGs the original death art shows.
- Voices and body art stay original. Portraits apply in party creation and in play.

The Atelier imports single portraits or a folder of named mood PNGs for one slot, converting each to PNG before
placing it. Changes take effect on the next launch.

### Armor overrides (`armor.tsv`)

`ItemTable::ApplyPrivateArmorOverrides` runs at the end of item table loading. Each non-comment line is
`item_id<TAB>base_ac<TAB>bonus_ac`. Lines starting with `#` and blank lines are skipped, and a trailing CR is allowed.
The override writes the item template's `damageDice` (base AC) and `damageMod` (bonus AC), so it changes every copy
of that item type while the profile runs with private mods.

The file is all or nothing. Any bad row rejects the whole file and the original values stay. A row is bad when it is
longer than 128 characters, does not have exactly three tab-separated integers, names an item outside the valid item
range or one whose type is not armour, repeats an ID, has an AC outside 0 to 100, or is the 33rd row. The Atelier
writes a one-row file for an item picked from its fixed armor list. A hand-edited file may hold up to 32 rows.

### Vendor refresh on entry

#### MM7

With the flag set, entering a weapon, armor, magic or alchemy shop regenerates both its standard and special stock
once, and entering a magic guild regenerates its spellbooks once. The next deadline is then set from the house's
normal generation interval. One `VendorRefreshVisit` (`src/GUI/UI/Houses/VendorRefreshMod.h`) belongs to each house
window, so switching to a buy tab in the same visit does not reroll again. Closed and banned shops never open a
window, and non-vendor houses have no hook. With the flag off the original refresh-on-expiry path in the buy dialogue
is unchanged.

#### MM6

`ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY` accepts only the exact string `1` (`mm6::vendorRefreshPolicy` in
`src/Engine/MM6/MM6ShopRefreshBoundary.{h,cpp}`). Each MM6 shop and spell guild window (`GUIWindow_MM6Shop`) reads it
when the party enters and holds an `OnEntry` policy for that visit. MM6 rolls stock when a buy screen opens, so the
first buy screen of the visit regenerates the stock through the same generator and title RNG as the vanilla deadline
refresh, and writes the ordinary next deadline. A shop rolls both banks, a guild its spellbooks. Later buy screens of
the visit go back to the deadline rule, so switching between Buy Items and Special Items doesn't reroll. The result
lives in the normal stock and clock owners and is saved in `SHOP` and `SCLK` like any other stock. With the flag off
the deadline schedule resumes from the last written deadline.

#### Atlas

The Atelier shows one toggle, "MM6 + MM7". It writes two preferences, `mods.vendorRefreshOnEntry` for MM7 and
`mods.mm6.vendorRefreshOnEntry` for MM6, so each title keeps its own saved choice. MM7 applies its choice only with
Private mods. MM6 has no Private mods and applies its choice on every Play MM6 launch, as
`ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY=1`, or `0` when off. The MM7 and upstream launches drop the MM6 variable.

### All Artifacts + Storage

This mod removes the vanilla cap on random artifacts and adds "collected" to "generated" uniqueness. Each artifact
still exists once at most, with the mod on or off.
Treasure levels, the tier-six artifact roll, loot families, item statistics and the random artifact list
(`allSpawnableArtifacts()`) do not change. Fixed-location and quest artifacts are never added to random loot.

- `Party::isArtifactGenerated` is still kept up to date. With the mod on, `Item::GenerateArtifact` and the tier-six
  path in `ItemTable` exclude items in `Party::isArtifactCollected` as well as generated ones, so the `artifact_limit`
  config value no longer caps generation and no roll makes a second copy. The config value itself is not rewritten.
- `Party::recordArtifactAcquisition` marks an artifact collected when it goes onto the cursor
  (`Party::setHoldingItem`), into a character's inventory through `Party::addItemToParty`, or straight from a chest grab
  (`Chest.cpp`). Selling, dropping or storing it later does not clear the bit.
- Once every eligible artifact is collected, tier-six rolls fall back to ordinary loot.
- A timed refill keeps artifacts and relics in their chests or in place on the ground (`RefillArtifacts.h`).
  An artifact carried by a living monster remains available after refill.
- The shared setting `gameplay.fix_persistent_artifact_loot` defaults on. It keeps unlooted corpses that carry artifacts
  or relics through map refills, even with All Artifacts off. The corpse of a monster with a chance to drop an
  artifact stays through saves and refills until the party loots it. Its item is rolled when the party opens the
  corpse, so Fortune's Turn can still reroll it. These corpses have no cap. Each refill brings the monster back and
  keeps the old corpse, so a map refilled again and again without looting gains one corpse per such monster each time.
  A refilled chest too full for a kept artifact gives up one of its fresh non-artifact items to make room.
  Fixed locations in shipped maps are reserved from random rolls before the party visits them.
- The same setting keeps the artifacts that a map's artifact spawn points put on its floor, with the mod on or off.
  A spawn point whose every roll is an artifact (`isArtifactSpawn`) rolls on the first visit only. MM8's Dragon Cave,
  Castle of Fire, War Camp, Escaton's Palace and Old Loeb's Cave have the shipped ones. The artifact it rolled stays
  where it lay through every refill until the party takes it, and the spot never rolls another. One the party picks
  up and drops again follows the rule for dropped items above. A refill also takes away the map's own copy of an
  artifact, relic or special item on its floor or in its chests when the map no longer holds it. The party's
  Zokarr's Axe from MM7's Nighon Tunnels, Clanker's Amulet from the School of Sorcery, Mordred from MM6's Dragoons'
  Keep and the Snake from MM8's Dragon Hunter's Camp never come back as second ones.
- With the mod on or off, in all three titles, a monster whose map record carries an artifact or relic respawns with
  it only if a monster of the map still carried it before the refill (`settleRespawnedCarriedArtifacts`). The Dragon
  Caves' red dragon comes back without Hermes' Sandals once the party looted them. On a first visit a monster loses one
  the title's generated list already holds. A retained corpse's artifact stays with the corpse when its source respawns.
- Wizard Eye at any mastery shows every artifact and relic on the map as a purple dot on the minimap, on the ground, on
  a corpse (instead of its yellow dot) and in a chest. A chest's dot sits at `Chest::position`, the center of the faces
  that open it, or at the first decoration that opens it when no face does. A chest whose faces lie apart shows none.
  Monsters that still carry an artifact show none. This minimap rule is the same in all three titles.
- With `gameplay.fix_potential_artifact_minimap` enabled by default, Wizard Eye also shows unlooted
  artifact-capable corpses and unresolved chests that can roll tier-six loot in lilac. Those chests roll their
  random slots on the first opening attempt. A known artifact or a direct artifact marker takes precedence in
  deeper purple. The setting applies in all three titles while All Artifacts is on.

The collected ledger is saved in 39 previously unused bytes of `Party_MM7::field_7d7` in
`src/Engine/Snapshots/EntitySnapshots.{h,cpp}`, with a version marker, so `party.bin` keeps its native size and layout.
Once written, the ledger survives with the mod off. On first opt-in an older save is migrated conservatively. Only
artifacts in backpacks, equipment and the cursor are marked. Artifacts left in chests are marked when next taken.
Migration never moves, deletes or duplicates an item.

The mod adds no storage UI. Castle Harmondale's existing chests are the storage. The engine already saves every chest's
item records and grid in the indoor map delta, and the game tests check that a boundary chest keeps its items and the
collection ledger across a save round trip.

### Chest reroll

#### MM7

The Atelier's "Fortune's Turn · MM7" toggle adds a small Reroll button, in brass and dark wood, to the lower wooden
border of an MM7 chest that still holds an authored random-loot marker. The button is absent when the flag is off and
when no marker remains.

- The chest keeps each authored random marker as a hidden record. Its generated items link back to it through
  `Item::chestRerollSource`, saved in the formerly unused pad byte at offset 0x1B of `Item_MM7`, so the native chest
  record keeps its size. 0 is an ordinary item, 1 to 140 names the marker slot and 255 marks a hidden source marker.
- Each click draws one value from the gameplay RNG to seed a fresh roll of the chest's unclaimed random slots through
  the ordinary MM7 chest generator (`Chest::reroll`). The marker and the map's current treasure level give the same
  treasure-level range as the first generation. The chest type, flags, fixed items, trap and map state stay.
- Every artifact an earlier roll put into the chest stays through later rerolls, and so does its generated flag, so
  repeated rerolls can only add artifacts. All Artifacts + Storage keeps using its collected ledger.
- Taking or depositing an item removes the hidden markers, so the chest can't be rerolled after it is looted. This
  holds across save and load.
- A save whose chest was generated before the mod was on has no marker for it. That chest can't be rerolled until its
  map respawns.

#### MM6

`ENROTH_MM6_CHEST_REROLL` accepts only the exact string `1` (`mm6::mods::chestRerollEnabled` in
`src/Engine/Mods/PrivateMods.{h,cpp}`). Fortune's Turn also enables it. With either flag on, an MM6 chest whose random loot can still be rolled again shows a
Reroll button in the same brass and dark wood, on the chest's right-hand panel above the exit button. The page button
sits between them when the chest has more than one page.

- MM6 rolls a map's chests when the map loads, and the roll writes over the random-loot markers in the native chest
  record. MM6 data already uses the item record's pad byte, so MM6 keeps its own record of the roll instead. When a
  map's chests roll with the mod on, `mm6::noteRolledChests` keeps a layout for every chest that had a marker: per item
  slot, the marker (-1 to -7), an empty slot or a fixed item (`MM6ChestReroll.h`). With the mod off the roll forgets any
  layout those chests had.
- Each click puts the layout's markers and empty slots back over the chest's current record and runs the ordinary MM6
  chest generator and placement on it (`mm6::stageChestReroll`), with the chest random state and the map's treasure
  level, so the treasure-level ranges are those of the first roll. The chest type, flags, trap and fixed items stay.
- Every artifact an earlier roll put into the chest stays, in an empty slot of the layout, and stays on the generated
  list, also with [All Artifacts for MM6](#all-artifacts-for-mm6) on. The collected ledger gets it only when it is
  taken. A layout with no empty slot left for a kept artifact refuses the reroll.
- MM6 chests only let items be taken out. Taking an item or a gold pile forgets the chest's layout, so a looted chest
  can't be rerolled, also after a save and a load.
- A chest rolled before the mod was on has no layout and can't be rerolled until its map refills.

The layouts are saved in the optional `CHRL` section of a v7 save, after `ARTC`, only when there are any, so a game
that never used the mod saves the same bytes as before. A save without `CHRL` loads with no rerollable chest. A
first-map v5 save doesn't carry it, see [MM6 save format](mm6-save-format.md).

### Fortune's Turn

The Atelier's "Fortune's Turn · MM7" toggle is the launch switch. During play, a tiny two-by-two grid at the bottom
left pairs a skull in the upper-left square with the monster checkbox to its right. A chest in the lower-left square
pairs with the chest/other-loot checkbox to its right. An X means on, and hovering either row explains its sources.
Both change immediately without a relaunch. Monster loot
controls corpse popups. Chests & other loot controls chest reroll availability, randomized bookshelf rewards, random clicked/event rewards,
bounties, trades and MM7 weapon-enchantment rerolls. Every eligible popup uses the same paused stone frame (`UIMonsterLoot`) with
Reroll and Take. Item results show the item's art, name, attack or armor stats, magic bonus, value and description
without identifying the item. Escape declines corpse and clicked rewards and keeps bounty, trade and enchantment results.
When one interaction yields several clicked rewards, declining one opens the next. Loading a game drops an open popup,
its queued rewards and a pending enchantment reroll without granting them.

| Source | What Reroll repeats | What stays |
|---|---|---|
| Dead monster with an ungenerated random reward eligible for Fortune's Turn | Gold dice, item-drop chance, treasure level and type | Take grants it once and removes the corpse. Previews restore the artifact ledger. |
| Clicked heap, decoration or face that yields a random item | The item, at the event's treasure level and type | The event ran once and its other effects don't repeat. Take puts the item in hand. |
| Randomized bookshelf rewards | Authored item choices, including duplicate and empty edges | Gates, use counts and exhaustion run once. Fixed and quest rewards stay unchanged. |
| Monthly town-hall bounty | The monster, from that hall's normal eligible pool | The monthly deadline. A killed or claimed bounty can't be rerolled. |
| Ore smith services, global events 501 to 503 | The item, at the ore's treasure level and the smith's item type | The ore is consumed once. Take or Escape puts the selected item in hand. |
| MM6 Circus prize trades, global events 129 to 134 | The item, at the trade's treasure level and item type | The pyramid or keg is consumed once. Take or Escape puts the selected item in hand. |
| Successful Enchant Item on a regular weapon | The special enchantment, from the spell's weapon and mastery pool | The cast's mana and recovery, charged once, and the weapon |

Artifact-capable monster treasure is rolled when the corpse is opened, so its popup offers rerolls like any other
corpse. Monsters with carried or stored items or gold, fixed drops, authored gold, failed casts,
broken items, armor, deterministic weapon effects and ground items that already exist keep their normal path. Starting a new MM7 game with
the mod on arms a one-time test setup. On the first visit to Emerald Isle's Dragon's Lair in that session the first live
dragon is already a lootable corpse. Loading another save cancels it.

The bookshelf source handles the native fixed-book lottery in MM6 and MM7, which does not use the random-item
generator. It recognizes a pure book-choice branch with a common continuation and retains the exact authored edges.
MM6's native developer-area Shelves also retain their mixed equipment, reagent and book pool, scoped to that
specific shelf event. Unrelated desks and paid potion dispensers remain separate sources.
Only the selected shelf lottery rerolls. MM7's outer scroll-versus-book decision and outer empty outcomes keep their
native paths, and its existing random-scroll popup still works. Quest gates, messages, use counts and the separate
exhaustion roll execute once per original interaction. MM6's native four-use shelf remains four-use.

Shelf items use the title's ordinary fixed-item representation, including native identification and MM6 raw backing.
Previews do not acquire items or mark artifacts collected. Take uses the existing cursor relocation rules, and
Escape follows the existing clicked-reward decline policy. Fixed quest/lore shelves and unrelated mixed lotteries
keep their native route. Shelf offers require the launch flag and Chests & other loot checkbox,
independently of the monster checkbox. Accepted items and native shelf state use the existing title save owners.
The MM6 extension is included in the December 2 owner playtest build. MM7 support remains source-only.

#### Remaining loot-source coverage

The December 1 online search and owned-script/source audit identify these separate transactions outside the current
adapters. This is an implementation backlog, not a claim that each should receive unrestricted rerolls.

- **Other fixed-item lotteries:** wine racks, reagent props and developer-area desks can choose fixed item IDs through
  random branches. They need their own source binding, eligible outcomes and use-count handling.
- **MM6 Circus games and lamp exchanges:** paid stat games and the lamp-for-gem exchange use authored prize
  lotteries, separate from the implemented pyramid/keg equipment trades. Payment, prerequisites and consumption
  must execute once. The [firsthand walkthrough](https://www.mj-oystein.no/index_htm_files/MM6.pdf#page=105)
  documents the separate lamp exchange. Randomness is confirmed by the owned scripts.
- **MM7 ore mining:** several veins choose among multiple native ore grades. A damaging branch can still grant ore.
  Any future adapter stays within that vein's ore pool and preserves damage, depletion and texture changes. This is
  separate from the implemented ore-smith exchange.
- **MM6 gold/food and gold-hazard interactions:** direct random resource grants bypass the item popup. The audited
  original MM7 scripts do not use the corresponding random-resource writes. A
  [firsthand Snergle account](https://enjargames.com/might-magic-vi-snergle-s-caverns) documents gold-vein hazards.
- **MM7 stealing and pre-generated actor loot:** Ctrl-click theft is a separate transaction with success, amount,
  fines and hostility rules, as described in the [original manual](https://www.mocagh.org/nwc/mm7-manual.pdf#page=43).
  Telepathy and stealing cache only gold before death while `gameplay.fix_persistent_artifact_loot` is on, so random
  treasure is rolled when the corpse is opened. Current corpse rerolls conservatively reject stored or carried contents
  until provenance distinguishes random treasure from fixed or stolen items.

A disguised object that opens a chest uses the chest adapter when its original random-slot provenance is retained.
Drawers, ore carts and sarcophagi do not automatically require a separate loot provider. The
[original MM7 manual](https://www.mocagh.org/nwc/mm7-manual.pdf#page=29) distinguishes loose items, containers and
corpses. Already generated ground items, fixed quest rewards and displayed shop stock are not fresh item lotteries.
Vendor refresh remains a separate option. Mixed-effect wishing wells and calendar-based lamp bonuses are separate
mechanics from ordinary item loot.

The [firsthand developer-area account](https://enjargames.com/might-magic-vi-new-world-computing) identifies shelves,
counters and paid potion cabinets. Native source binding determines which adapter applies. Public pages retain only
source-family summaries. Detailed original script catalogs and reward inventories stay private.
#### Required MM8 bookshelf coverage

Bookshelves are a required MM8 Fortune's Turn source wherever the title supplies an eligible random bookshelf reward.
Audit the actual shelf/event route. Reuse the clicked-item preview/Reroll/Take flow and Chests & other loot control with the
shelf's native reward pool and eligibility. Fixed books, quest rewards and lore-only shelves keep their ordinary
behavior. Costs, traps and unrelated event effects execute once, and source consumption/pending offers survive
repeated clicks, refused delivery, travel, refill, reload and mod toggles without duplicate rewards. MM8's explicit
acceptance rows live in the [full implementation checklist](mm8-full-implementation-todo.md#22-fortunes-turn) and
[mod requirements](mm8-mods-and-custom-characters.md#fortunes-turn-coverage).

#### MM6

`ENROTH_MM6_MONSTER_LOOT_REROLL` accepts only the exact string `1` (`mm6::mods::monsterLootRerollEnabled` in
`src/Engine/Mods/PrivateMods.{h,cpp}`). The MM6 logic is in `src/GUI/UI/MM6FortunesTurn.{h,cpp}`, with thin
`GameTitle::MM6` hooks in the shared popup, `Actor`, the event interpreter and the HUD. It shares the MM7 popup, its
buttons and its exclusions, and rolls with MM6's own rules:

- A corpse rolls its gold dice and drop chance on the gameplay RNG and its item through MM6's item picker on the item
  LCG, the way `Actor::LootActor` does for MM6. Take gives both, removes the corpse, and marks a taken artifact
  generated in the `CHST` flags.
- A clicked decoration or face whose event runs GiveItem with no fixed item rolls through the same picker. The rest
  of the event runs as usual, once. Take puts the item on the cursor the way MM6 GiveItem does (`mm6::holdEventItem`),
  moving a held item to a backpack. GiveItem with a fixed item, which MM6 rolls and then renumbers, keeps its normal
  path. The shipped sources are the interactive decorations whose global events 426 to 428, 432 to 434, 437 and 439 to
  442 give random items, and map events of `cd2`, `d01`, `d02`, `d03`, `d05`, `d10`, `d12` to `d16`, `t3`, `t4` and
  `t5`, for example the hanging and bone cages of the Abandoned Temple (`d02`, events 16 to 23).
- The New Sorpigal, Misty Islands and Silver Cove town halls open the popup when the bounty topic shows a live bounty.
  Reroll draws from MM6's one bounty pool (MM6.exe 0x4A3238), and the NPC text follows the new monster.
- The Circus of the Sun's prize trades are MM6's closest match to the MM7 ore smith. Najat Ramadi, Kerman Murian and
  Irbil Baktarian, in the three Dragonsand tents (`outb3`, houses 267, 555 and 556), take a Golden Pyramid (item 472)
  for a level 6 armor, weapon or accessory (global events 129 to 131) or a Keg of Wine (473) for a level 4 one (132 to
  134). A trade that finds the prize consumes it once and opens the popup. Reroll rolls the item again through the same
  picker, and Take or Escape puts the shown item on the cursor the MM6 GiveItem way. `mm6::isCircusPrizeTrade` admits
  only the shipped scripts. A party without the prize gets the trader's refusal, as in vanilla.
- Each roll moves the item LCG on but leaves the generated artifact flags and the All Artifacts collected ledger alone,
  so a preview never uses up an artifact. A taken item carries the native record the picker made, so the game saves
  with it.
- Escape takes nothing from a corpse or a clicked source, keeps the bounty the popup showed, and takes the item a
  Circus trade showed.

#### Independent in-game checkboxes (MM6 and MM7)

Both titles use the compact skull/chest grid above. Monster loot is saved as `mm6_monster_loot_reroll_in_game` or
`mm7_monster_loot_reroll_in_game`. Chests & other loot is saved separately as `mm6_other_loot_reroll_in_game` or
`mm7_other_loot_reroll_in_game`. The new preference defaults on, preserving prior chest availability. Existing
monster preferences retain their values. Each title's profile stores its own settings.

Turning monster rerolls off leaves chests, garbage, heaps, decorations and other eligible non-monster rewards
available when the second checkbox is on. Turning the second off leaves monster rerolls available when the first
is on. The existing per-chest Reroll action remains manual. Both checkboxes are available when Fortune's Turn is
supplied at launch. A legacy chest-only launch shows only the Chests & other loot control and enables no monster
or other reward popups. Its tooltip names only chests.

Chest layouts and markers are retained while the live checkbox is off, so re-enabling it restores rerolls on an
eligible untouched chest. Taking or depositing an item still ends eligibility, even while rerolls are off. Fixed
rewards, artifact ownership and pending loot retain their existing guards. MM6 has no weapon-enchantment reroll
or new-game corpse setup. MM8 controls are unchanged.

### Horseshoe skill-point choice (MM6 and MM7)

The horseshoe mod is enabled by default independently for MM6 and MM7. Use a horseshoe on a character's body or
portrait to open a popup naming that recipient. Choose an integer reward from 2 through 10 skill points. A confirmed
choice consumes the held horseshoe once and adds the selected points to that character. Cancel or Escape keeps the
shoe and points unchanged. Saving is blocked while the choice is pending.

Atlas exposes separate **Horseshoe skill points · MM6** and **Horseshoe skill points · MM7** controls. They apply on
the next title launch independently of MM7 Private mods. A missing saved preference means enabled. Turning the option
off restores the original immediate 2-point reward. The title flags are `ENROTH_MM6_HORSESHOE_SKILL_POINTS` and
`ENROTH_MM7_HORSESHOE_SKILL_POINTS`, with `1` enabled and `0` disabled. Foreign title flags are removed at launch.
MM6 uses its native horseshoe item identity. MM8 support is [planned](mm8-mods-and-custom-characters.md), not enabled
by the MM6/MM7 implementation.

Source: [horseshoe policy](../src/Engine/Mods/HorseshoeSkillPoints.h),
[item use](../src/Engine/Objects/Character.cpp), [popup](../src/GUI/UI/UIMonsterLoot.cpp),
[input controls](../test/Bin/GameTest/GameTests_HorseshoeSkillPoints.cpp).

### Planned creation-point budget

A future Atlas mod lets the owner increase or decrease each game's starting character-creation bonus pool.
Defaults retain that game's verified native budget. MM6 starts with 50 shared points and refunds follow its normal
class-relative rules. Budget selection, remaining-point accounting and stat colors remain separate concerns.
This setting is planned, not a current Atlas control.

### Minotaur Cleric

The shared Atlas option enables MM6's Cleric-with-Axe variant and MM7's Minotaur martial and Cleric magic variant.
MM7 applies it during Private mods launches. Both borrow vanilla MM8 assets in place and keep four party members.
MM7 has priority. [Minotaur Cleric](minotaur-cleric.md) owns the rules and save requirements. Cross-game transfer
and procedural character translation remain future work.

### Dragoon

The MM7-only Dragoon option is off by default. It adds the Dragoon, Lancer, Dragon Knight and Dread Lancer family,
with Spear/Air creation, tiered growth, Knight-quest promotion adapters and guarded custom-class loads. Final
promotions have no class-specific elemental melee bonus. [MM7 Dragoon](mm7-dragoon.md) owns the complete skill,
growth and save rules, including the distinction between the latest source and the recorded installed helper.

### Candidate MM7 mods

- A read-only game-menu panel that lists the MM7 options Atlas supplied at launch and the live Fortune's Turn checkbox.
  The owner selected it for the backlog. It is not implemented.
- Fortune's Turn and the other MM8 mod ports are required by the [MM8 mod plan](mm8-mods-and-custom-characters.md).
  No MM8 mod runtime is implemented yet.
- From the save-and-reload tactics reviewed on 2026-11-20: an in-shop reroll button needs a purchase guard and is
  deferred, since vendor refresh on entry already covers the shortcut. Rerolling hireling professions would mutate the
  map's generated NPCs and is deferred. Repeating a dragon corpse's payout after Take is excluded.
- An equipment override for one item needs its own durable item identity. The `Item_MM7` pad byte is taken by chest
  reroll.

### All Artifacts for MM6

`ENROTH_MM6_ALL_ARTIFACTS` accepts only the exact string `1` (`mm6::mods::allArtifactsEnabled` in
`src/Engine/Mods/PrivateMods.{h,cpp}`). It is the cap-removal and collected-uniqueness half of All Artifacts + Storage.
MM6 has no storage half, see below.

MM6's random artifacts are items 400 to 429, its 15 artifacts and 15 relics, all 30 of which the generator can roll
(`items.txt` rarity, the `RNG % 30` candidate draw in MM6.exe's item picker). MM6.exe has two artifact pickers. The
item picker gives the drawn candidate at tier 6 with a 5% chance when it wasn't generated and fewer than 13
were, and a tier-7 chest marker goes to a direct picker that skips the artifacts the party carries. The port's safe
direct picker also skips generated ones and caps their union at 13. The port counts an artifact toward that cap only
once the party has picked it up (`mm6::collectedArtifactExclusion`), so artifacts left in chests don't stop later
rolls. Either picker still skips every generated artifact. With the mod on:

- Both pickers skip collected artifacts as well as generated ones, with no cap (`pickChestBaseItemId`,
  `pickDirectChestArtifactSafePolicy`). The direct picker still skips what the party carries. The draws are the same
  as without the mod, so a roll that would land on an artifact that exists nowhere gives it.
- The generated flags in `CHST` are still kept up to date, so turning the mod off returns to MM6.exe's rule on the
  next launch with an honest generated list.
- The rule reaches chest generation (`applyActiveChestLiveOwnerHandoff`), event GiveItem (`mm6::giveEventItem`),
  monster loot (`mm6::generateTitleItem`) and the tier-7 direct picker of random ground treasure
  (`mm6::spawnRandomTreasure`), so a party can get artifacts from monsters too. Shops and ground items never ask the
  generator for any item, so they roll no artifact either way.
- An artifact is collected when it reaches the cursor or a backpack, through `mm6::recordArtifactAcquisition`, with
  the mod on or off. Taking it from a chest puts it on the cursor. Throwing, selling or losing it later doesn't clear
  the mark.
- A timed refill keeps every artifact and relic on the map, indoors and outdoors. One in a chest goes back into the
  refilled chest record (`mm6::keepRespawnedChestItems`) and one on the ground stays where it lay. Corpse retention
  follows the shared persistent loot fix in either mode.
- Wizard Eye uses the same purple and lilac artifact markers as MM7.
- The first time the mod is consulted in a game, the ledger starts with the artifacts the party carries, in backpacks,
  on paperdolls and on the cursor (`mm6::initializeArtifactCollection` in `MM6ArtifactCollection.h`).
- Once all 30 are collected, rolls fall back to ordinary loot.

The ledger is saved in the optional `ARTC` section of a v7 save, after `TIMR`, once the party picked up an artifact or
the mod started it, so a game with neither saves the same bytes as before. A load takes it from the save, and a new
game or a save without `ARTC` starts empty. Once written, the ledger survives with the mod off. A first-map v5 save
doesn't carry it, a game loaded from one rebuilds it from what the party carries. See [MM6 save format](mm6-save-format.md).

MM6 has no storage the way MM7 has Castle Harmondale. The party owns no house, the port's MM6 chests only let items be
taken out, and every MM6 map refills, which regenerates its chests (`mapstats.txt` refill days 1 to 672, all 67 maps).
The four backpacks hold the collection. Artifact-carrying parties save and reload through the production EC6
route, covered by `MM6ItemSaveHeadless` and `MM6AllArtifactsHeadless`.

The Atelier shows "All Artifacts · MM6" next to the MM7 toggle. It writes `mods.mm6.allArtifacts`, and Play MM6 passes
it as `ENROTH_MM6_ALL_ARTIFACTS=1`, or `0` when off. The MM7 and upstream launches drop the variable.

## Source

- [AtlasApp.swift](../launcher/AtlasApp.swift), [AtlasLifecyclePolicy.swift](../launcher/AtlasLifecyclePolicy.swift),
  [GameBuild.swift](../launcher/GameBuild.swift),
  [MM7ProfilePath.swift](../launcher/MM7ProfilePath.swift), [index.html](../launcher/Atlas/index.html)
- [assemble.py](../launcher/assemble.py), [build.sh](../launcher/build.sh), [make_icon.py](../launcher/make_icon.py),
  [launcher README](../launcher/README.md)
- [tests/main.swift](../launcher/tests/main.swift), [tests/atlas_page.js](../launcher/tests/atlas_page.js)
- [OpenEnroth CMakeLists.txt](../src/Bin/OpenEnroth/CMakeLists.txt) (`MM6`, `MM7` targets),
  [OpenEnrothOptions.cpp](../src/Bin/OpenEnroth/OpenEnrothOptions.cpp) (title lock)
- [PrivateMods.h](../src/Engine/Mods/PrivateMods.h), [PrivateMods.cpp](../src/Engine/Mods/PrivateMods.cpp),
  [PrivateMods_ut.cpp](../src/Engine/Mods/PrivateMods_ut.cpp)
- [MM7SessionMods.cpp](../src/GUI/UI/MM7SessionMods.cpp), [UIGame.cpp](../src/GUI/UI/UIGame.cpp),
  [GameMenu.cpp](../src/Application/GameMenu.cpp),
  [GameTests_MM7SessionMods.cpp](../test/Bin/GameTest/GameTests_MM7SessionMods.cpp)
- [MM6ArtifactCollection.h](../src/Engine/MM6/MM6ArtifactCollection.h),
  [MM6ArtifactCollectionSection.cpp](../src/Engine/MM6/MM6ArtifactCollectionSection.cpp),
  [MM6ChestBaseItemPicker.h](../src/Engine/MM6/MM6ChestBaseItemPicker.h),
  [MM6ChestDirectArtifactPicker.h](../src/Engine/MM6/MM6ChestDirectArtifactPicker.h)
- [Chest.cpp](../src/Engine/Objects/Chest.cpp), [UIChest.cpp](../src/GUI/UI/UIChest.cpp),
  [UIMonsterLoot.cpp](../src/GUI/UI/UIMonsterLoot.cpp), [TownHall.cpp](../src/GUI/UI/Houses/TownHall.cpp),
  [MM6FortunesTurn.cpp](../src/GUI/UI/MM6FortunesTurn.cpp), [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp)
- [Bookshelf event capture](../src/Engine/Evt/EvtInterpreter.cpp), [mouse interaction](../src/Engine/Engine.cpp),
  [MM7 bookshelf controls](../test/Bin/GameTest/GameTests_MM7Bookshelves.cpp),
  [MM6 Fortune controls](../test/Bin/GameTest/GameTests_MM6FortunesTurn.cpp)
- [AssetsManager.cpp](../src/Engine/AssetsManager.cpp), [ItemTable.cpp](../src/Engine/Tables/ItemTable.cpp),
  [Item.cpp](../src/Engine/Objects/Item.cpp), [Party.cpp](../src/Engine/Party.cpp),
  [EntitySnapshots.cpp](../src/Engine/Snapshots/EntitySnapshots.cpp)
- [VendorRefreshMod.h](../src/GUI/UI/Houses/VendorRefreshMod.h),
  [VendorRefreshMod_ut.cpp](../src/GUI/UI/Houses/Tests/VendorRefreshMod_ut.cpp),
  [Shops.cpp](../src/GUI/UI/Houses/Shops.cpp), [MagicGuild.cpp](../src/GUI/UI/Houses/MagicGuild.cpp),
  [MM6ShopRefreshBoundary.h](../src/Engine/MM6/MM6ShopRefreshBoundary.h),
  [MM6Shop.cpp](../src/GUI/UI/Houses/MM6Shop.cpp)
- Game tests: [GameTests_MM7Vendor.cpp](../test/Bin/GameTest/GameTests_MM7Vendor.cpp),
  [GameTests_MM7AllArtifactsEngine.cpp](../test/Bin/GameTest/GameTests_MM7AllArtifactsEngine.cpp),
  [GameTests_MM7HarmondaleStorage.cpp](../test/Bin/GameTest/GameTests_MM7HarmondaleStorage.cpp). The artifact tests
  skip unless `ENROTH_MM7_ALL_ARTIFACTS_STORAGE=1` is set (one control test skips when it is set). The same file's
  `MM7ChestReroll`, `MM7MonsterLootReroll` and `MM7FortunesTurn` tests skip unless their own flag is set, except the
  preview test, which always runs. The vendor tests
  skip unless `ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY=1` is set. The MM6 vendor tests in
  [GameTests_MM6Houses.cpp](../test/Bin/GameTest/GameTests_MM6Houses.cpp) (`MM6Houses.*VendorRefresh*`) and the MM6
  artifact tests in [GameTests_MM6AllArtifacts.cpp](../test/Bin/GameTest/GameTests_MM6AllArtifacts.cpp), the MM6
  Fortune's Turn tests in [GameTests_MM6FortunesTurn.cpp](../test/Bin/GameTest/GameTests_MM6FortunesTurn.cpp) and the
  MM6 chest reroll tests (`MM6ChestReroll.*`) in [GameTests_MM6Chest.cpp](../test/Bin/GameTest/GameTests_MM6Chest.cpp)
  set their own flag. The MM6 ledger's fresh-process pair runs in `tools/run_mm6_firstmap_gate.py`.

See also: [Build setup](build-and-dev-setup.md), [Testing](testing.md), [MM7 status](mm7-status.md), [Upstream](upstream.md), [Source and privacy](source-and-privacy.md)
