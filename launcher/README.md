# The Atlas on macOS

`Enroth Continuum.app` is a local AppKit window containing an HTML interface.
It launches this fork's bundled, title-locked arm64 MM7 engine with an explicit MM7
data path and user path. It does not package original Might & Magic data.

## Current behavior

- MM7 launches, saves, exits, and reloads through The Atlas.
- **Play upstream OpenEnroth**, next to Play MM7, launches the current upstream
  OpenEnroth build on the same MM7 data, for playtesting upstream. It prefers an
  optional bundled `Contents/Helpers/OpenEnroth.app`; otherwise it uses the separate
  `/Applications/OpenEnroth.app` installation. Either route runs exactly
  `--data-path <MM7 data> --user-path <profile>`, which is upstream's own CLI.
  Upstream plays MM7 only and has no `--game` option. Its profile is
  `Profiles/MM7-OpenEnroth`, created before launch because upstream requires an
  existing folder, and never the fork's `MM7-Atlas`. Atlas removes
  `OPENENROTH_MM7_PATH` from its environment and passes no fork mod, artifact,
  storage or vendor settings, so upstream never falls back to `~/.openenroth` or another data
  folder. Upstream writes its config, saves and `logs/openenroth_*.log` into
  that profile and only reads the data folder, as its `GameStarter` source
  shows. On its first start with an empty profile it copies any `saves` folder
  from the data folder into the profile. Without the helper the button stays
  visible but disabled, with a short explanation.
- Two independent recording toggles apply to either Play button, and persist.
  Choose an existing folder on this Mac or an external drive before launching.
  **Record video** keeps a rolling display replay of the last two minutes.
  **Record diagnostics** keeps game log ranges, stable save snapshots with a
  checkpoint of changed saves every 10 minutes, the timeline, the build identity and
  launch command, the exit status, macOS crash reports for the helper and light
  CPU and memory samples. Diagnostics need no Screen Recording permission.
  Atlas versions with a single recording switch carry its setting into both
  toggles. With video on, press **Command-Shift-R** while the game runs
  to keep the replay in a new clip folder. If the game crashes, quits on a
  signal or exits with an error, Atlas tells the recorder and the replay is
  kept as a clip automatically. After every exit, the latest two-minute replay
  remains in the session's `video` folder; new chunks replace old ones while a
  recording runs.
  Diagnostics keep at most the newest 3 copies of each save per session and
  copy a save at a checkpoint only when it changed. Each recording start keeps
  the newest 20 sessions in the recording folder. Sessions with clips or crash
  reports are never deleted. Atlas reports them, and recordings over 2 GiB in
  all, when the game closes. Atlas warns when recording storage or system
  memory runs low, and the recorder stops below 2 GB free. Recording stops when the game
  exits, while normal gameplay and saves stay in its profile. Video needs macOS
  Screen Recording permission for Enroth Continuum. Atlas is ad-hoc signed,
  so macOS may ask again after each new install.
  The hotkey uses the Carbon hot key API, which needs neither Accessibility
  nor Input Monitoring permission. Atlas registers it only while a session
  with video runs, and other apps do not receive Command-Shift-R meanwhile.
  If an external drive is remounted or replaced, choose its folder again so
  Atlas can verify the destination before the next recorded launch.
- **Play MM6** launches the bundled, title-locked MM6 helper only when its own
  MM6 data folder is ready. It uses `Profiles/MM6-Atlas`, never an MM7 profile,
  and does not enable MM7 recording or private-mod settings. It is a playtest
  candidate: use it to exercise MM6 and report problems; it is not a claim that
  every campaign path has received a visible owner playthrough.
- **Play MM8** launches the bundled, title-locked MM8 helper when its own data folder is ready.
  Atlas creates `Profiles/MM8-Atlas` and passes it explicitly with `--user-path`; the helper initializes
  its native title marker and keeps configuration, logs and `.mm8` saves there. It opens the normal menu:
  start New Game or continue your own saved game. Atlas supplies no starting save or custom quest route.
  This opening-area playtest does not claim complete campaign coverage. MM7 recording and private-mod
  settings do not apply, and the Vault continues to list MM7 saves only.
- The Vault lists MM7 saves and creates local backup copies.
- The Atelier provides private portrait moods for four party positions,
  one MM7 armor template AC override, an optional fresh-vendor-stock-on-entry
  setting for MM6 and MM7, the MM7-only **All Artifacts + Storage** option,
  one Fortune's Turn row including chest reroll for each of MM7 and MM6, an MM6-only
  **All Artifacts** option, and a Vanilla/Private mods switch.
  The MM7-only Dragoon switch is separate, off by default, and stages its supplied
  class-selection icon into the private local mod folder only when enabled.
  Portrait moods can replace normal, condition and reaction art in party creation
  and game play. Voices and body art remain original; death and eradication art
  remain original unless their own mood PNGs are supplied. An armor AC change
  applies to every copy of that item type while the profile is active.
  MM7's vendor option applies on the next Private mods launch. MM6 keeps its
  own saved choice and applies it on its next launch, without Private mods.
  All Artifacts + Storage removes MM7's normal cap on randomly spawnable
  artifacts and relics and excludes each one only after the party collects it.
  Castle Harmondale's existing chests remain the persistent storage location.
  It does not grant quest artifacts, add backpack slots or affect MM6.

## Planned collection

The Mods view records **The Three Rings of Arcomage** as planned work associated with future MM6 Arcomage, after
MM8 delivery. Its expandable entry covers each championship chest, ring effects, learned-skill and investment
requirements, MM6's Master ceiling, matching sprite requirements and unique portable identities across the trilogy.
It is an informational entry with no gameplay toggle or collection/transfer implementation.
MM6, MM8 and standalone Atlas will use the inherited OpenEnroth Arcomage implementation, with shared rules/cards/AI
and separate presentation, quest/reward and persistence adapters. Existing MM7 behavior remains the baseline.
Additional opponent strategies/difficulty profiles adapted from ArcoMage HD are also planned, with pinned-source
and license references in [the AI plan](../docs/mods-and-atlas.md#deferred-additional-arcomage-ai-opponents).
[The collection specification](../docs/arcomage-three-rings.md) owns the complete requirements.
The Mods view also records a future per-title creation-point budget override. It will allow more or fewer attribute
bonus points while retaining each title's native stat rules. The informational entry has no active setting.
See [the creation-point mod plan](../docs/mods-and-atlas.md#planned-character-creation-bonus-point-mod).

## Private data

Game data, saves, backups, and mod files stay in the user's home folder.
The launcher never writes game archives. The mod folder is
`~/Library/Application Support/Enroth Continuum/Mods/MM7` and may contain
`portraits/<slot>/<mood>.png`, legacy `portrait-N.png`, `armor.tsv`, and the
launcher-staged `dragoon-class-icon.png` when the Dragoon option is enabled. Supported
moods are normal, talk, smile, sad, hurt, pain, afraid, cast, sleep, unconscious,
weak, cursed, drunk, insane, sick, paralyzed, stone, zombie, dead and eradicated.
Each slot needs a valid normal PNG; the legacy file supplies normal when the new
file is absent or invalid. Optional missing moods use normal, with pain using
hurt and unconscious using sleep first. Dead and eradicated keep original art
when their own PNG is absent. The engine reads that folder only when the
Private mods switch is on. Use **Open mods folder** in
the Atelier to inspect or edit these files. Atlas converts imported portraits
to PNG before placing them there. The Atelier can import a folder of named mood
PNGs for one party position. Imported changes take effect on the next launch.
On its first use, **Open mods folder** creates a local `README.md` that records
the supported layouts and a multi-row armor example. It never overwrites an
existing guide. Other files in this folder are not loaded.
The armor file format is:

```text
# item_id<TAB>base_ac<TAB>bonus_ac
66<TAB>20<TAB>3
```

Use actual tab characters in the file. The Atelier writes a one-row file for you;
hand-edited files may contain up to 32 valid armor rows. Invalid values are rejected
and the original game values remain in use. The
app keeps the active game data paths and mod switch in local macOS preferences.
The vendor, All Artifacts + Storage, and MM7 chest reroll options are stored in preferences
and do not edit game archives, the MM7 configuration file or existing saves.
When MM7 Private mods is active, Atlas passes
`ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY=1` to its bundled engine. Play MM6 passes
`ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY` as `1` or `0` from its own saved choice
(`mods.mm6.vendorRefreshOnEntry`), which the same toggle writes. Atlas also
passes `ENROTH_MM7_ALL_ARTIFACTS_STORAGE=1` only when its MM7 toggle
and Private mods are both on. Vanilla MM7, MM6 and upstream OpenEnroth receive
no active MM7 artifact/storage flag. Play MM6 passes `ENROTH_MM6_ALL_ARTIFACTS`
as `1` or `0` from its own toggle (`mods.mm6.allArtifacts`), with or without
Private mods. MM7 and upstream never receive it.
Fortune's Turn includes chest reroll. Atlas passes both title-local reroll flags together:
`ENROTH_MM7_CHEST_REROLL` and `ENROTH_MM7_MONSTER_LOOT_REROLL` for a Private mods MM7 launch.
`ENROTH_MM6_CHEST_REROLL` and `ENROTH_MM6_MONSTER_LOOT_REROLL` for an MM6 launch.
Each is explicitly `1` or `0`, and the other titles never receive it. Either legacy saved reroll preference
initially enables the unified option. Switching it off clears both. The small chest Reroll button stays
independent of the bottom-left X, which controls non-chest reward previews. Old generated chests without
reroll markers remain ineligible until map respawn. See [mods and Atlas](../docs/mods-and-atlas.md).

Atlas passes `ENROTH_MM7_DRAGOON_CLASS=1` only when Dragoon and MM7 Private mods are both on.
Vanilla MM7 sets the option to `0`. MM6 and upstream receive no Dragoon flag.

The source defaults for a future MM7 Atlas build are
`~/Library/Application Support/Enroth Continuum/Game Data/MM7` and the fresh
`~/Library/Application Support/Enroth Continuum/Profiles/MM7-Atlas` profile.
Atlas checks the same eight required MM7 archives as the engine before launch.
An explicitly chosen data folder remains valid if it contains those archives.
MM7 on macOS does not automatically copy saves from the data folder into the
fresh profile. Copy older saves into `Profiles/MM7-Atlas/saves` by hand.

The installed Atlas packages a Release build of the `MM7` target. Build it in a
separate tree with `cmake -B build-release -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
-DOE_BUILD_TESTS=OFF`, then pass `--mm7-app build-release/src/Bin/OpenEnroth/MM7.app`.
A Debug helper is about three times larger and noticeably slower.

## Local build

Launcher checks need no app build. Compile and run
`xcrun swiftc launcher/MM7ProfilePath.swift launcher/GameBuild.swift launcher/tests/main.swift -o <tmp>/atlas-tests`,
then run `node launcher/tests/atlas_page.js` for the page controls.

Build the fork's `MM7` target with CMake, then run
`launcher/build.sh --mm7-app build/src/Bin/OpenEnroth/MM7.app`. The assembler
checks the bundle ID, arm64 executable and title lock before staging the
signed app at `build/Atlas/Enroth Continuum.app`. Its helper is
`Contents/Helpers/MM7.app`; it cannot launch MM6 data. The bundle includes
the upstream license, CREDITS and upstream notes in
`Contents/Resources/Notices`. A wrong-title helper or failed build leaves the
previous staged Atlas intact. It locates the installed Apple SDK and Swift
compiler through `xcrun`, and packages the tracked `AtlasIcon.icns`, generated
from the editable `AtlasIcon.svg`. Packaging does not require Homebrew or SVG
conversion tools. If the icon art changes, regenerate and review the tracked
ICNS before committing the artwork.

For an owner-local MM8 helper, `--mm8-icon-source /path/to/MM8-Rel.exe` packages the original executable's dragon-head
icon. It defaults to `OPENENROTH_MM8_PATH/MM8-Rel.exe` when that data directory is supplied. The native 64x64 pixels
and transparency mask are preserved in a 64px ICNS entry, without resizing or external image dependencies. The GOG
cover-art ICO is a different image and is not selected. Only the staged `MM8.app` icon changes, before its existing
signing step. Atlas, MM7 and the MM6 icon path retain their own artwork. Without an owned source, public builders keep
the helper's existing icon. Generated artwork and the private `MM8-ICON-SOURCE.json` provenance stay in the staged
bundle, outside Git. Tests use synthetic resources: `python3 -m unittest discover -s launcher/tests -p 'test_*native_icon.py'`.

When staging an MM7 helper linked to the repository-owned media libraries,
pass `--mm7-deps-build-root` with the output directory from
[`build_mm7_macos_dependencies.py`](../tools/build_mm7_macos_dependencies.py).
The assembler checks the report's source pins and hashes of all nine static
archives and copied source notices, then includes those notices in
`Contents/Resources/Notices/MM7-Media`. This option is explicit because an
older cached-library helper cannot be identified as a source-built helper from
its bundle metadata alone. Keep the recipe output available until the staged
Atlas is assembled.

Pass `--openenroth-app path/to/OpenEnroth.app` to add the upstream helper. The
assembler checks its bundle ID `OpenEnroth`, executable and arm64 slice. It
cannot probe a title lock, since upstream has none. A `BUILD-INFO.txt` beside
the given app is copied to
`Contents/Resources/Helpers/OpenEnroth-BUILD-INFO.txt`, where the recorder reads
the upstream commit. `--reuse-from` keeps both the helper and that file.

For a title update, pass `--reuse-from` with an existing Atlas and `--mm6-app`
or `--mm8-app` only after its helper has passed the relevant headless gate and
the intended Atlas action is explicitly ready for playtesting.
The assembler carries forward any existing sibling helper not replaced by an
explicit input. It always writes a staged bundle, never directly to
`/Applications`; install only after verifying the playable title's launch and
save/load behavior.

Unless the owner explicitly says otherwise, once a rebuilt app has passed that
verification, remove all superseded installed and staged Enroth Continuum app
bundles completely. Do not retain an old app version as rollback protection:
repair or migrate saves for the new build if necessary. Profiles and saves are
not deleted by this app-bundle policy unless separately scoped for cleanup.

The source of OpenEnroth and its contributor history remain part of this
fork. See [../CREDITS.md](../CREDITS.md) and [../docs/upstream.md](../docs/upstream.md).
