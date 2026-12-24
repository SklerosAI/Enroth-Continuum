# The Atlas on macOS

`Enroth Continuum.app` is a local AppKit window containing an HTML interface.
It launches this fork's bundled, title-locked arm64 MM7 engine with an explicit MM7
data path and user path. It does not package original Might & Magic data.

## Current behavior

- MM7 launches, saves, exits, and reloads through The Atlas.
- **Play MM6** and **Play MM7** are the released launcher actions. The obsolete upstream comparison button is removed.
- **Record diagnostics** applies to the bundled MM6, MM7 and MM8 helpers and persists across launches.
  Video is disabled. The recorder keeps normalized inputs, engine output requests, rendered GUI text,
  sampled state, frame timing, logs, stdout/stderr and process diagnostics in two completed one-minute
  blocks plus the current block. The window freezes on exit or crash. Previous sessions remain intact.
  It uses no screen or microphone capture and does not create save snapshots or deterministic replay.
  Failures or overflow mark the journal incomplete while gameplay continues.
  See [Gameplay diagnostics](../docs/gameplay-diagnostics.md) for coverage, bounds and failure handling.
  Active recordings default to local `Application Support/Enroth Continuum/Recordings/<title>`.
  Keep this directory local for SSD-independent play. Archived sessions and development caches can stay on the SSD.
  Choose an available recording folder before launching. If its drive is remounted or replaced, choose
  its folder again so Atlas can verify the destination. External upstream engines do not support this journal.
- **Play MM6** launches the bundled, title-locked MM6 helper only when its own
  MM6 data folder is ready. It uses `Profiles/MM6-Atlas`, never an MM7 profile,
  and does not enable MM7 private-mod settings. Shared diagnostic recording applies. The 0.2 release marks it as an alpha: use it to exercise MM6 and report problems; it does not claim that
  every campaign path has received a visible owner playthrough.
- **Play MM8** launches the bundled, title-locked MM8 helper when its own data folder is ready.
  Atlas creates `Profiles/MM8-Atlas` and passes it explicitly with `--user-path`. The helper initializes
  its native title marker and keeps configuration, logs and `.mm8` saves there. It opens the normal menu:
  start New Game or continue your own saved game. Atlas supplies no starting save or custom quest route.
  Atlas labels the MM8 helper engine “0.3”. The Vault lists MM7 saves only.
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

MM8 also has independent next-launch controls for fresh vendor stock and default-enabled horseshoe choices.
The horseshoe popup offers 2–10 points and Cancel preserves the item. Turning it off retains native two-point use.
These December 12 source controls are pending the integrated development checks and are not yet installed.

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

Replacement world artwork is separate from the renderer. The **Upscaled artwork · MM6** and **Upscaled artwork · MM7**
rows each select a verified private pack and switch between it and original artwork for that title's next launch. They
are off by default. UI artwork stays original, and both choices retain the improved renderer. The MM8 control is
deferred to its own pack. Atlas preserves the selected original data folder and the title's save profile. It passes a separate pack data root
and a session-only scale when enabled, and does not copy replacement archives over the originals. Missing or changed
enabled packs fall back to original artwork and disable that title's artwork switch, with an explanation. The save
profile stays the same. Choose a verified pack to enable it again. Keep active packs on local storage for offline play.
See [renderer and generated artwork](../docs/mods-and-atlas.md#renderer-and-generated-artwork) for the private pack contract.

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
`xcrun swiftc launcher/MM7ProfilePath.swift launcher/GameBuild.swift launcher/DiagnosticRecording.swift
launcher/tests/main.swift -o <tmp>/atlas-tests`,
then run `node launcher/tests/atlas_page.js` for the page controls.

Build the fork's `MM7` target with CMake, then run
`launcher/build.sh --mm7-app build/src/Bin/OpenEnroth/MM7.app`. The assembler
checks the bundle ID, arm64 executable and title lock before staging the
signed app at `build/Atlas/Enroth Continuum.app`. Its helper is
`Contents/Helpers/MM7.app`; it cannot launch MM6 data. The bundle includes
the upstream license, CREDITS and upstream notes in
`Contents/Resources/Notices`. A wrong-title helper or failed build leaves the
previous staged Atlas intact. It locates the installed Apple SDK and Swift
compiler through `xcrun`, and packages the tracked `Icons/Atlas.icns`, checked
against its digest in `Icons/ICON-SOURCES.json`. Packaging does not require
Homebrew or image conversion tools. The older compass `AtlasIcon.svg` and
`AtlasIcon.icns` remain only for the MM7 CMake target's own bundle.

Replaced MM6, MM7 and MM8 helpers get the tracked artwork icons in `Icons/`, and Atlas uses `Icons/Atlas.icns`.
The owner approved these crops of each game's own art. `Icons/ICON-SOURCES.json` records each source image, crop and
digest, and each staged icon writes its `{title}-ICON-SOURCE.json` beside it. `--mm6-icon`, `--mm7-icon` and
`--mm8-icon` take another local ICNS. `--mm8-icon-source /path/to/MM8-Rel.exe` and `--mm6-icon-source` package the
original executable icon instead, preserving its 64x64 pixels and transparency mask without resizing. The data path
no longer selects the original icon on its own. Tests use synthetic resources: `python3 -m unittest discover -s launcher/tests -p 'test_*native_icon.py'`.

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
The assembler carries forward any existing signed sibling helper and its build
and icon records without re-signing the helper or replacing its icon. It always writes a staged bundle, never directly to
`/Applications`; install only after verifying the playable title's launch and
save/load behavior.

Follow the [local MM8 delivery gate](../docs/releases.md#local-mm8-delivery-gate) for the frozen build,
read-only candidate receipt, staged executable checks and installed Atlas checks.
### Refresh game helpers without rebuilding Atlas

`refresh_helpers.py` stages one or more already validated MM6, MM7 or MM8 helpers in a copy of the current signed
Atlas. It does not compile Swift, rebuild sibling games, update launcher resources or write an installed bundle.
For example, after building and checking the `MM6` target:

```sh
python3 launcher/refresh_helpers.py \
  --from-atlas '/Applications/Enroth Continuum.app' \
  --mm6-app /path/to/MM6.app --mm6-build-info /path/to/MM6-BUILD-INFO.txt \
  --output '/path/to/staging/Enroth Continuum.app' --receipt /path/to/staging/refresh.json
```

Add `--mm7-app`/`--mm7-build-info` or `--mm8-app`/`--mm8-build-info` for other replacements. Every requested helper
needs its exact, explicit title-matched build record with a full source commit. A replaced helper gets its tracked artwork
icon unless `--retain-icons`, a custom `--mmN-icon` or a native `--mm6-icon-source`/`--mm8-icon-source` is supplied.
`--restyle-icons MM6 MM7 MM8` changes only the icons of kept helpers, and `--atlas-icon` installs the tracked Atlas icon.
The helper verifier checks title identity, arm64 and wrong-title rejection. Existing dependency notices are retained.
Use the full assembler when launcher resources, dependency notices or the packaging contract change.

The output and receipt must be new staging paths outside Applications and outside all inputs. Linked paths or bundle
payloads are refused. The receipt records exact before/after manifests and rejects changes outside requested helpers,
their build/icon records and the parent signature. Atlas executable bytes outside its existing final embedded signature
must remain identical. Unselected helpers and every Atlas resource must remain identical.

The changed nested helper and the outer app are re-signed because macOS seals nested code. The staged wrapper still
replaces the installed app after save protection and native acceptance. This avoids recompiling Atlas and rebuilding
other games while preserving the single installed bundle. Test the staging boundary with
`python3 -B -m unittest discover -s launcher/tests -p 'test_refresh_helpers.py'`.

Unless the owner explicitly says otherwise, once a rebuilt app has passed that
verification, remove all superseded installed and staged Enroth Continuum app
bundles completely. Do not retain an old app version as rollback protection:
repair or migrate saves for the new build if necessary. Profiles and saves are
not deleted by this app-bundle policy unless separately scoped for cleanup.

The source of OpenEnroth and its contributor history remain part of this
fork. See [../CREDITS.md](../CREDITS.md) and [../docs/upstream.md](../docs/upstream.md).

## Optional per-save MM8 repair scaffold

MM6, MM7 and MM8 retain unreadable saves in their profile's `quarantined-saves` folder with the same notice. Atlas
scans all three profiles when it starts and after MM6, MM7 or MM8 exits, and names the game in its alert. When more
than one notice is waiting it first lists them all. The game that just exited comes first, then the others, newest first.
The retained-save alert offers **Fix with Claude…** for a save within the repair limit below. A larger save, one over
64 MiB that the game moved aside unread included, is listed with its size and offers only Show File and Keep for Later.
Atlas reads only its notice and file metadata. The native File menu's **Review Retained Saves…** also lists
acknowledged files. Choosing that option prepares a local review. It does not send a file. The review names the
game, the selected filename, byte count, SHA-256, failure reason, the game's source commit, declared Anthropic / Claude Opus 5.5
destination, configured model identifier, pinned CLI and API budget. Only **Send this save** authorizes one attempt.
Cancel, Show File and Keep for Later perform no transfer. No remembered or global send approval exists.

This is a scaffold. Atlas does not choose a model identifier, configure an account, verify the vendor, validate a
returned gameplay save or import it. It is disabled without an explicit owner-only `MM8 Save Repair.json` in Atlas's
Application Support folder. A sample configuration is shown with `enabled` false and placeholder identity values:

```json
{
  "formatVersion": 1,
  "enabled": false,
  "provider": "Anthropic",
  "modelDisplayName": "Claude Opus 5.5",
  "modelIdentifier": "REPLACE-WITH-VERIFIED-MODEL-ID",
  "executable": "/absolute/path/to/verified/native/claude",
  "executableSHA256": "REPLACE-WITH-LOWERCASE-SHA256",
  "maximumBudgetUSD": 0.25
}
```

The configuration must be a regular file owned by the player, with mode0600. The executable must be canonical,
regular, executable, owned by the player or root, and not writable by a group or other users. Its bytes must match
the configured SHA-256. Use a reviewed pinned native CLI rather than a wrapper that selects a changing executable.
The configured identifier is displayed exactly. The provider/model label is a local declaration, not proof that the
CLI talks to that vendor or resolves that model. Do not enable an unreviewed executable or managed hooks.

The adapter uses the locally inspected CLI print/bare/restricted flags, no available model tools, an empty strict
MCP configuration, disabled skills, no session persistence and an explicit static system prompt. Its working, home,
configuration and temporary directories are a new private attempt directory on the save profile's volume. The child
environment contains only minimal locale/path values and a preexisting `ANTHROPIC_API_KEY`, if present. Atlas reads no
CLI credential store, performs no login, and sets no credentials. A Finder-launched app may lack this API-key
environment, and CLI authentication and actual model connectivity remain unverified by the source fixtures.

Atlas assembles one stdin JSON object containing only the selected save as base64 and the reviewed filename, size,
hash, failure and build ID, plus a protocol version. It rechecks source and configuration hashes before calling the
transport. It forwards no directory, game assets, other saves, local logs or environment values as model context.
The CLI adapter reads stdout through a bounded nonblocking pipe, retaining at most4MiB in memory and writing no
stream to disk until a successful bounded completion. It creates an owned process group atomically with
`posix_spawn`, observes the leader without reaping it while signalling that group, then reaps the leader. The normal
deadline is two minutes, followed by TERM/KILL cleanup. Further attempts stay blocked while a killed child has not
finished reaping. The source/response limits are 2MiB / 4MiB. Larger retained saves stay local and cannot use this scaffold. A valid response echoes the source
hash and contains one base64 candidate, with no output path field. Model and CLI output remain untrusted.

Every result is stored outside `saves/` in a unique retained transaction directory as `candidate.mm8.unvalidated`.
No existing file is overwritten, and no candidate is loaded. A receipt records both hashes and `validated:false`.
Failed attempts retain the original and require another full review. Candidate quality, native semantic validation,
import/installation, managed CLI policy behavior and a real Anthropic round trip are still open acceptance work.

The source-only mock fixture is `launcher/tests/save_repair/main.swift`. It covers no-consent and replay refusal,
per-file consent identity, source/config/executable changes, limits, symlinks, directory admission, response errors,
no-overwrite collisions, exact payload keys and child argument/environment filtering. Compile it with
`launcher/SaveRepair.swift` and `launcher/SaveQuarantine.swift`, then give it one empty owner-only SSD artifact
folder. It never runs the configured executable or contacts a service.

`launcher/tests/save_repair_cli/main.swift` exercises the production adapter with explicit local fake executables.
It uses no real Claude binary, network or credential. It checks success, malformed JSON, nonzero exit, a fast
unbounded producer, a TERM-ignoring deadline with an inherited child, and a successful leader that left a child.
The fixture checks leader reaping, ordinary owned-group child termination and the disk-output cap. Its shorter
internal deadlines do not change the production120-second default or the configured API budget. Process groups are not a security sandbox, and independently daemonized or session-escaping descendants are
outside this scaffold's cleanup guarantee.
