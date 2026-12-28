# Releases

Enroth Continuum's release tags, their provenance, how a release is built and checked, and the packaging follow-ups.

## Release line

| Tag | Title | State |
| --- | --- | --- |
| `ECv0.1.0` | MM7 | Published 2026-11-16 |
| `ECv0.1.1` | MM7 patch | Published 2026-11-20 |
| `ECv0.2.0` | MM6 alpha | Published 2026-12-06. Initial exact-tag acceptance passed. Post-tag owner repairs are installed. |
| `ECv0.3.0` | MM8, consolidated trilogy | Published 2026-12-24. Installed locally with all three helpers rebuilt. |
| `ECv0.3.1` | Trilogy patch | Published 2026-12-25. Installed locally with all three helpers rebuilt. |
| `ECv0.3.2` | Trilogy patch for MM6 play testing | Published 2026-12-28 UTC. Installed locally with all three helpers rebuilt. |

A release is an annotated Git tag on pushed source history. No GitHub Release page or binary asset is published, and
no release ever contains game data. A published tag is never moved or rewritten. Later documentation commits on
`master` do not change it.

## Tags in the repository

| Tag | Kind | Points at | Meaning |
| --- | --- | --- | --- |
| `ECv0.1.0` | Annotated, tag object `9757e16d394f`, pushed to `origin` | Commit `50d7d4197eece1805866a2cc33977f44b9a2dd87`, tree `dd124fb2abdf302eaeb2beb6dfeae0b8bf63a4d1` | The MM7 release |
| `ECv0.1.1` | Annotated, tag object `d5907f2d30e3`, pushed to `origin` | Commit `e7ed060979d2942f92f0dd10f312914a3efd0947`, tree `54e392993be87d53d30211d57af135c869af8879` | The MM7 patch |
| `ECv0.2.0` | Annotated, pushed to `origin`; tag object `6636b69739367ea68f3779b5deef117ab50ea1d2` | Commit `7859346b089f341355a75205d8869c8428f601b7`, tree `112904f105e392d5ef8bb8eea258d54c0002ff78` | MM6 alpha, offline native acceptance passed |
| `ECv0.3.0` | Annotated, pushed to `origin`; tag object `554979a9c22c6c9e64d2308fc9b4ab8bc1e926ee` | Commit `8f349d6e270962ccfb4fd7320fad9ebfaff9ec3f`, tree `06026691a6321c3385489e610a0eaef1267c3e84` | MM8 and the consolidated three-title source, the base for new branches |
| `ECv0.3.1` | Annotated, pushed to `origin`; tag object `b590170bcb0ed8bfd3436d52f2ab753429bdcb47` | Commit `89871e4024c76de69e009a2b6c0b948989b435e0`, tree `c8d5ad959fbfba19c2177afed48b7fe2aaf00a7b` | The MM8 play-test patch for all three titles |
| `ECv0.3.2` | Annotated, pushed to `origin`, tag object `84cc25c3bc3c` | Commit `1af920273644bfd5b1843ec782bf4cf3e7588c58`, tree `d1a3e0c33340` | MM6 play-test repairs in the shared trilogy build |
| `nightly` | Lightweight, local only | Upstream commit `8010ac364` (2026-11-09) | A stale local copy of upstream OpenEnroth's moving `nightly` tag. Not a fork release. |

Check a tag with `git tag -l` and `git show <tag> --no-patch`.

## ECv0.1.0

The tag message calls it the first playable MM7 milestone: The Atlas, durable MM7 saves, campaign and quest coverage,
movement and combat harnesses, playtest diagnostics and the optional MM7 private mods. The same source carries MM6 work
and a title-locked MM6 helper, but MM6 is a playtest candidate in this release, not a playable campaign. MM8 is not
implemented.

Evidence gathered before tagging:

- A fresh combined build and every style target passed.
- A focused MM6 gameplay selection and a focused unit selection passed, with private-fixture cases skipped as
  expected.
- The active MM7 movement and combat controls and the MM7 vendor and All Artifacts mod controls passed.
- The consolidated MM7 checkpoint before it passed the unit tests, the default game tests, the opt-in mod tests, every
  durable writer and reader pair, both fresh C0 to C7 campaign chains and both hidden capture tests.

## ECv0.1.1

An MM7 patch on `master`. It adds the two opt-in MM7 reroll mods, chest reroll and the click-loot popup that later grew
into Fortune's Turn (see [Mods and Atlas](mods-and-atlas.md)). Fixed rewards and gold keep their original path, and
MM7 keeps the `ECv0.1.0` save and profile paths. The Atlas `Info.plist` and the MM7 helper report `0.1.1`. The source
still builds the title-locked MM6 helper for owner playtests, without the later `claude/mm6` work, and MM6 is not
released.

Evidence gathered before tagging: the full default MM7 game tests, the opt-in mod combination, the unit tests,
`check_style`, the Atlas page and Swift checks, the MM6 item-event and decoration controls, every fresh-process MM7
checkpoint pair, both fresh C0 to C7 chains and two hidden MM7 captures. The exact-tag Release arm64 build carries tag,
commit and tree build-info records for both helpers. The staged and installed bundles matched and passed deep strict
signature verification. Graphical popup interaction, a game launch from the installed app and an installed-app save
and load were left for owner playtesting.

Later local installs carried post-tag MM7 commits into the installed Atlas: the themed reroll controls, the fuller
loot preview and Fortune's Turn. It still reports `0.1.1` and the tag did not move, so the installed MM7 helper is
ahead of the tag. The installed Atlas also carries a Release MM6 helper from `claude/mm6` at `626f5f431` for owner
playtests, which reports `ECv0.1.1-255-g626f5f431`.

## ECv0.2.0 alpha release and local installation

The [0.2 source tag](https://github.com/SklerosAI/Enroth-Continuum/tree/ECv0.2.0), published on 2026-12-06,
packages the continuing MM6/MM7 runtime with an updated local Atlas. MM6 is an alpha,
MM7 keeps its existing campaign and profile, and MM8 remains an opening-area playtest. This does not close
MM6's remaining ordinary campaign acceptance or MM8's validation roadmap.

The initial exact-tag app was installed at `/Applications/Enroth Continuum.app`. Full unit and MM6/MM7 regular checks,
including separately enabled optional controls, pass. The requested medium regression and the MM8 final source
checks also pass. The actual installed MM6, MM7 and MM8 helpers start and write engine journals with both the SSD
volume and development image unmounted, using verified copied profiles. Those bounded headless checks intentionally
stop the helpers and do not establish normal exit, visible buttons or fresh-process native save/reload.

Final native acceptance passes with both SSD volumes unmounted: all three actual Atlas buttons launch the correct
game, and each installed helper loads an existing copied profile, writes a quicksave, quits normally and reloads
that quicksave in a fresh process. MM8's real save preview renders correctly. All six copied-profile processes exit
normally. Each Atlas recording also finalizes normally with complete engine diagnostics, no gaps and video disabled.
These bounded checks do not establish a full campaign or heard-media acceptance.

All original save, backup and profile-marker payloads remain unchanged against the fresh verified external snapshot.
Reviewed configuration additions, window position, logs and recording-session preferences reflect ordinary launches.
The signed installed tree is unchanged. The exact superseded installed bundle, duplicate full stage and generated
helper bundles are removed. Compiler objects, dependency caches and private receipts stay on the SSD. Feature
development remains paused after delivery until the owner resumes it.

The Atlas and MM6 helper report `0.2.0`. MM7 retains its `0.1.1` title version and its exact newer source record.
The MM8 helper comes from the separately validated `codex/mm8` revision
`821b393ee1146d9ff357e339c9adb27d0409de30`, including the save-preview repair. Its implementation is not merged
into the MM6/MM7 runtime just to assemble this release. Each bundled helper retains its own build provenance.

Installed code, game data, profiles and active rolling diagnostics must resolve to local storage. The development
SSD holds caches, build artifacts, prior diagnostic archives and verified external save-protection snapshots.
The owner-reported offline failure was reproduced as a recording-directory symlink into the unmounted development
image. Repairing this link preserves the existing archive and gives active diagnostics a local directory.

The candidate has three artwork cards: **Play MM6**, **Play MM7** and **Playtest MM8**. Original artwork is supplied
from the owner's local game data during packaging and is never committed or distributed with source.

## December 10 grouped test replacement

The installed MM6/MM7 helpers are source `7863bd8f1`, with the same improved core renderer and original artwork.
Generated artwork remains off. Four earlier static-analysis findings are fixed; style and whole-file clang-tidy
for every changed C++ translation unit pass. Opus 5.5 authored the contract-preserving test consolidation.

MM6 save cases fall from 20 to 12; MM6 spell/save grouping removes 23 New Game setups and MM7 grouping removes 9.
The save scenarios remove eight save writes and four reloads per round. Native-record comparisons still follow a
clean reset and reload, and independent v5/v7 admission, fresh-process, corruption, atomicity, RNG and condition
boundaries remain covered. [Testing](testing.md#consolidated-coverage) owns the retained-contract map and minimum
routine/final cadence. Serial runner checkpoints preserve completed identical selections across interruption.

The frozen final matrix passes 1,321 unit, 675 MM6 and 824 MM7 cases, with all conditional
skips verified in enabled selections. Two fresh hidden GPU storage checks and copied-owner save gates pass.
The earlier 143-map and repeated-GPU renderer evidence remains historical at `96cf08e84`; graphics runtime code is
unchanged by this round. Signed installed code images match the tested builds. Atlas code, MM8's helper, original
profiles, saves and settings are preserved. Old and duplicate staged app bundles are deleted. The owner requested
headless checks only and will do visual testing later.

The published tags are unchanged. This is an owner-local helper replacement; Atlas is retained.

## December 10 renderer playtest replacement

The earlier December 10 signed Atlas and MM6/MM7 helpers were built from source `96cf08e84`, including this week's
core renderer and three audit repairs. Generated artwork remains off; original local game data is selected. The
published tags are unchanged. Claude Opus 5.5 authored the GPU regressions and found no blocking issues in a final
read-only review.

The guarded final matrix passes 1,321 unit, 828 MM7, 683 MM6 and 102 shared MM8 regular cases. Its 50 declared
conditional skips all pass in separately enabled selections, leaving no deferred cases. Six explicit offscreen
GPU tests pass. All 67 MM6 and 76 MM7 map entries pass hidden OpenGL load/frame checks without GL or texture
capacity/fallback warnings. Both titles pass 50 same-process GPU profile rebuild/readback iterations. MM6's copied
owner slot save/menu reload and MM7's fresh-process copied primary/backup loads pass headlessly. Style and changed-line
static analysis passed at that checkpoint; four pre-existing whole-file diagnostics were subsequently fixed
in the grouped test replacement above.

Deep strict signatures, arm64/system-only linkage and installed executable code-image identity pass. The latter
normalizes only signature payload/command fields and the signing-dependent `__LINKEDIT` sizes. Original profiles,
saves, backups and selected recording roots match a fresh verified external snapshot. Atlas preferences remain
unchanged. MM8's helper remains byte-identical. The old installed app and duplicate stage are deleted, including
the transient superseded copy on SSD.

The owner explicitly selected headless checks only and deferred visual testing. Earlier SSD-unmounted, native
save/relaunch and horseshoe-use results remain historical December 6 evidence; this replacement does not repeat
or relabel them. Ordinary long campaign, physical-input and heard-media acceptance remain open.

## December 6 post-tag owner repairs

The December 6 local Atlas and MM6/MM7 helpers came from `ca9c4464a`, replacing the initial `7859346b0` installation.
The published `ECv0.2.0` tag is unchanged. MM8 retains its separate `821b393ee` helper and opening-area playtest status.
Its horseshoe extension is planned only.

The MM6 replacement repairs horseshoe body and portrait use, lower-hand and sleeve layering with two-handed
weapons, and the native Arena. MM6 and MM7 gain separate default-enabled horseshoe options offering 2 through 10
skill points. Disabled options retain the immediate 2-point reward. Confirm consumes one shoe and Cancel keeps it.
The Arena rank counters use an optional MM6 v7 owner, with older saves retaining their admission path.

The replacement passes guarded unit/MM6/MM7 checks, focused counterfactual controls, fresh-process save continuation,
and inspected hidden UI captures. The canonical local app passes mechanical signature and helper-provenance checks.
Original saves, backups and profile markers remain unchanged after native checks against a fresh verified external
snapshot. Superseded bundles and duplicate stages are removed. All three installed Atlas buttons reach native menus
with the SSD unmounted. MM6/MM7 body-click horseshoe rewards, once-only consumption, copied-profile quicksave,
normal quit and fresh-process reload pass. The installed Atlas shows both horseshoe options enabled by default.
All three recorded launches finalize with complete engine diagnostics and video disabled. Owner INI payloads remain
unchanged. Ordinary log and recording-pointer changes are reviewed. Development is paused for owner play.
These checks do not establish ordinary full-campaign or heard-media acceptance.

Individual helpers can be rebuilt independently. [Helper-only staging](../launcher/refresh_helpers.py) retains Atlas
code and resources and untouched sibling helpers, apart from the enclosing signature changes required by macOS.
A staged candidate is signed and verified before a complete canonical-app replacement. This round also changes Atlas
controls, so it includes the updated launcher. Later helper-only changes need no Atlas recompilation.

## Post-tag personal MM7 audit candidate

The November 25 installed record is the fresh tracked-source Release `abc24bdafc65`, with source-owned media
libraries, sixteen audit repairs and native Atlas controls. It retains the inherited MM6 helper and its build
record, profiles and recordings. The exact artifact passes its automated, durability, hidden-reference and
installed identity gates. See [MM7 status](mm7-status.md) for that dated evidence.

Later source at `5a018ce4f` removes Dragoon promotion elemental bonuses and retires their damage test. The
consolidation also carries a shared rest-overlay repair with an MM7 regression. The combined gates pass, and the
November 26 `6e779e1dd` installed replacement includes those changes and the verified MM6 helper. Its exact bundle
and copied-save helper checks pass with original saves and settings unchanged. The superseded app was removed.
Later session-panel source is verified separately. Fixed published tags remain unchanged. The source-owned
component milestone passes, while a fresh current wrapper invocation and broader ordinary Mac, audible and
long-play acceptance retain their separate scope.

## How a release is built and checked

1. **Gate on source.** Run the full build, `check_style`, the unit tests and the title's game tests, plus the other
   title's controls for any shared-code change. The release title's campaign chains and durable save pairs must pass.
2. **Tag.** Run the [release privacy checks](source-and-privacy.md#history-and-publishing) before creating and pushing
   the annotated tag on the release commit.
3. **Build the exact tag.** Build Release arm64 from a clean export of the tagged source with the pinned dependency
   recipe, built from tracked dependency sources. `tools/build_mm7_macos.py` wraps
   `tools/build_mm7_macos_dependencies.py`, configures with the local-only options, checks link inputs and system
   libraries and stages `Atlas/Enroth Continuum.app` with the media source notices. It refuses an existing output root
   and never installs. See [Build and dev setup](build-and-dev-setup.md).
4. **Assemble.** `launcher/assemble.py` (through `launcher/build.sh`) puts each title's helper into the Atlas bundle,
   copies its `BUILD-INFO.txt` beside it as `<title>-BUILD-INFO.txt` and ad-hoc signs it. For a release the build info
   names the tag, the full commit and the tree.
5. **Verify.** Deep strict code-sign verification of the bundle, then a recursive comparison of the staged and the
   installed bundle. Open The Atlas visibly and check every title card shows its data and helper state.
6. **Install.** Replace `/Applications/Enroth Continuum.app` after verifying the replacement. Delete superseded installed
   bundles and staged app artifacts completely. Keep no rollback app copy. Git is the source record. Profiles and
   saves require a separately scoped repair or cleanup.

For `ECv0.1.0` the install check verified Atlas rendering and exact bytes. Neither game was launched in that final
check.

## ECv0.3.0

The first release with all three games on one source line. `master` fast-forwards to it, and new work branches from
there. It adds MM8 across the campaign, saves, required mods and the GrayFace ledger, with MM6 and MM7 on the same
shared engine and renderer. The Atlas turns upscaled artwork on by default when a title's Upscale pack is installed.

Evidence gathered before tagging: the final local run's full unit, MM6, MM7 and MM8 suites, mod passes and campaign
chains, focused rounds for every later engine change, `check_style`, the launcher checks and a clean game data scan of
the published history. The exact-tag Release arm64 build rebuilt the MM6, MM7 and MM8 helpers. The MM8-only stage
passed `launcher/verify_mm8_delivery.py`, and the three-helper stage carried the identical MM8 helper. Every helper
refused the other titles and named the tagged commit at headless startup, and the native-profile gates passed from the
same build. The installed Atlas matched the stage, and the owner's profiles were unchanged. The previous Atlas is kept
on the development SSD only. Visible launches, input, sound and long play are left to the owner's play testing.

## ECv0.3.1

A patch release for the owner's first MM8 play tests. It fixes behaviour that MM8 had taken from MM7's rules, each
checked against MM8-Rel.exe: trap plates fire only under the party and not under a levitating one, low plants no
longer block movement, portrait sparkles play, house and street-talk screens fill the view, teacher houses get map
pins and autonotes, boots draw over armor on the paper doll, and the spellbook status line and owner name match.
Outdoor maps show their own sky, characters waiting at the Inn recover at dawn, terrain footsteps use MM8's tile
sounds, and a rest ends only the buffs MM8 ends. Shop shelves, the stats page, the turn-based hand, the game menu
and creation class arrows match MM8 too. The enhanced Minotaur shows its path only at creation and gains the Cleric's
non-combat skill ceilings. The Atlas gives every card the same Play button and uses the artwork icons. The Atlas and
all three helpers report 0.3.1.

Evidence gathered before tagging: the full local unit, MM6, MM7 and MM8 suites with the mod selections, the MM8
Journey, Regional and Dungeon profile chain, focused red and green rounds for every fix, `check_style`, changed-file
clang-tidy and a clean game data scan of the new history. The exact-tag Release arm64 build rebuilds the MM6, MM7 and
MM8 helpers.

The MM8-only stage passed `launcher/verify_mm8_delivery.py`, and the installed three-helper stage carried the identical
MM8 helper. Every helper refused the other titles and named the tagged commit at headless startup, and the
native-profile gates passed, on the stage and again on the installed Atlas. The installed Atlas matched the stage, and
the owner's profiles were unchanged.

## ECv0.3.2

The MM6 turn-based hand and hourglass keep their native HUD dimensions with upscaled sprite packs. Written message
scrolls use the active title's item table and draw above the underlying text without covering their own contents with
the held item. The MM6 vendor refresh option includes spell guilds at physical entry. Indoor floor checks handle
concave outlines, allowing small walking steps across the open Dragoons' Caverns doorway.

Atlas 0.3.2 build 5 and all three 0.3.2 helpers were installed on 2026-12-28 UTC. The exact-tag build passed the
full regular unit and three-title suites with declared conditional skips and enabled complements. MM6 fresh-process
save and early campaign checks passed, along with MM8 native profile persistence. A copied owner save passed MM6
menu load, save and reload. Hidden captures confirmed native-sized indicators and unobstructed letter text.

The installed app matched the signed stage. All three helpers passed headless startup and refused the other titles.
Profiles, recordings and preferences matched the verified external snapshot, including original saves and backups.
Superseded app and staging copies were removed after verification. Ordinary owner play acceptance remains open.

## Local MM8 delivery gate

Run this gate from the clean candidate checkout. Use a new external build and staging root and the same
repository-owned dependency prefix for the helper and its test binaries. Keep the existing Atlas available as the
MM6 and MM7 comparison until staging passes. Record both siblings' Atlas launch evidence before replacement.
This gate also works for a personal candidate with no new tag.

### Frozen build and staged identity

Choose the Release arm64 local-only configuration in [Build and dev setup](build-and-dev-setup.md#atlas-assembly-and-title-preservation).
Use `tools/build_mm7_macos_dependencies.py` in Release mode for the pinned media libraries. Record the actual tools,
SDK, configuration arguments, dependency report and MM8 link command. Set `SOURCE_DATE_EPOCH` to the candidate commit
time before configuring so the embedded build time can be reproduced. Configure from the checkout's resolved path, because the
verifier compares the build's source directory with it and a path through a symbolic link does not match. The helper and GameTest must come from this
configuration. Use a fresh configure to establish version metadata.

Use `EC_LOCAL_ONLY_CONFIGURE=ON`, `EC_MM7_MAC_ICONV_ADAPTER=ON`, `OE_USE_PREBUILT_DEPENDENCIES=OFF`,
`EC_LOCAL_DEPS_PREFIX` pointing to the report's `prefix`, `CMAKE_OSX_ARCHITECTURES=arm64`,
`CMAKE_OSX_DEPLOYMENT_TARGET=11.0` and `OE_BUILD_TESTS=ON`. Resolve OpenGL to Apple's framework and PNG to the
recipe's static archive. Check the final MM8 link command for the nine reported static archives. Keep the
compiler, linker, SDK and configuration fixed for the repeat build. Compare pre-assembly helper files and record
any file that differs. Signing changes the bundle, so keep the final signed identity separately.

The following commands assume `build` and `dependencies` are the absolute build and dependency recipe roots,
`stage` is a new external Atlas app path, `installed` is the current Atlas app path, `icon_source` is the
owner's MM8-Rel.exe and `receipt` is an external JSON path outside both bundles. Without both `--mm8-icon-source` and
`--icon-source` the helper carries the tracked artwork icon, and the candidate check compares it with its record.

```sh
(
    set -e
    helper_dir="$build/src/Bin/OpenEnroth"
    {
        printf 'commit: %s\n' "$(git rev-parse HEAD)"
        printf 'tree: %s\n' "$(git rev-parse 'HEAD^{tree}')"
        printf 'version: %s\n' "$(git describe --always --tags HEAD)"
        printf 'architecture: arm64\n'
        printf 'cmake-cache-sha256: %s\n' "$(shasum -a 256 "$build/CMakeCache.txt" | cut -d ' ' -f 1)"
        printf 'dependency-report-sha256: %s\n' "$(shasum -a 256 "$dependencies/build-report.json" | cut -d ' ' -f 1)"
    } > "$helper_dir/BUILD-INFO.txt"
    python3 launcher/assemble.py --reuse-from "$installed" --mm8-app "$helper_dir/MM8.app" \
        --mm8-icon-source "$icon_source" --mm7-deps-build-root "$dependencies" --output "$stage"
    python3 launcher/verify_mm8_delivery.py candidate "$stage" --siblings-from "$installed" \
        --icon-source "$icon_source" --build "$build" --dependencies "$dependencies" > "$receipt"
)
```

The receipt checks strict signatures, plist version and identity, thin arm64 and Apple system linkage, upstream and
dependency notices, the helper icon and its provenance. It compares the carried MM6 and MM7 helpers and
their records with the prior Atlas. It captures a digest of the complete signed stage. Keep the build record,
receipt and private launch evidence together. Verify the embedded revision, startup, title refusal and saved-game
continuation through the staged executable checks below.

### All three helpers

`verify_mm8_delivery.py` checks an MM8-only stage and refuses changed MM6 or MM7 helpers by design. When a release
rebuilds all three, build them in the same configuration (`MM6`, `MM7`, `MM8` and `OpenEnroth_GameTest`), keep the
MM8-only stage above as the verified receipt, and assemble a second stage that also passes `--mm6-app`,
`--mm7-app` and `--mm6-icon-source`. Pass `--campaign-artwork-dir` with the installed campaign art, because a reuse
does not carry it. Check the second stage separately: its MM8 helper's tree digest equals the verified stage's, the
deep strict Atlas signature passes, each helper is strictly signed, thin arm64 and links only Apple system libraries,
and each helper's build record names the built commit. The second stage is the one installed. After installing,
compare its tree digest with the installed Atlas.

### Staged executable and native profile

`tools/check_staged_atlas.sh <atlas app> <release build dir> <output dir>` runs the refusal, headless startup and
native-profile checks below for every helper in one go, against a stage or the installed Atlas. It reads the expected
commit from the build's `BUILD-INFO.txt` and passes only when every check does. The visible main menu and the Atlas
Play buttons still need a person at the Mac.

- Run the staged `Contents/Helpers/MM8.app/Contents/MacOS/MM8` with `--game mm6 --headless` and
  `--game mm7 --headless` separately. Require nonzero exit and the exact MM8 title refusal in each case within
  five seconds. Inspect the actual process result and its output.
- Launch the staged helper with `--game mm8 --data-path "$mm8_data" --user-path "$scratch_profile"` and
  `--log-level info`. Use owned MM8 data and a new owner-only scratch profile outside the data root. Check the
  startup revision against `git log -1 --format=%h`, confirm the expected title and main menu, and quit normally.
  Keep logs private.
- Run the [native-profile GameTest chain](testing.md#game-tests) from the exact build with its
  three separate admitted processes. In the staged production helper, create a party, complete the starting
  greeting and manually save in a fresh scratch profile. Quit, relaunch with the same arguments, and load that
  slot from the main menu. Compare location, party and inventory to the saved scene and compare the slot hash
  across the load. This is continuation of a port-produced native-format save.

### Installed Atlas

After the staged gate passes and the owner authorizes replacement, follow the save protection and replacement
policy. Before accepting, compare the installed artifact to the stage receipt.

```sh
python3 launcher/verify_mm8_delivery.py installed "$installed" "$receipt"
```

Use the installed Atlas Play buttons and an approved disposable account/profile setup or an owner-controlled
session. For MM8 record the actual child PID, executable path under the installed Atlas, data argument, profile
argument and main-menu result. For MM6 and MM7 confirm the same points against the previous Atlas baseline and
quit each title normally. Check the actual game process if diagnostics interposes a supervisor. Keep owner data
comparisons and process evidence in the private release ledger.
## December 14 offline MM6 artwork and diagnostics replacement

The local replacement uses MM6 and Atlas source `e9cf8928e`. Release tags stay fixed. MM6's approved plain 4x pack
is enabled from local Application Support, with no link to the development SSD. Atlas recovers from an unavailable
or invalid optional artwork selection by using original artwork with the same title profile.

Full guarded unit and title checks pass, including every separately enabled conditional case. Hidden native/upscaled
renders, copied-owner save continuation, launcher checks, recorder tests and changed-line static analysis pass.
Installed MM6 executable code matches the tested build after accounting for signing metadata. MM7/MM8 helpers and
notices are preserved byte-for-byte. Original profiles are unchanged and verified MM6 snapshots remain local and on TB.
The requested current/candidate size comparison precedes superseded-app deletion, and duplicate staging is removed.

New recordings carry an interpretation guide. Expected empty sound slots, silent movies and no-action HUD clicks
are distinguished from actual failures. The retained earlier MM6 session has an added retrospective guide without
changes to its journals. See [gameplay diagnostics](gameplay-diagnostics.md#interpreting-a-session).
This installation has headless and hidden-render evidence. Visible launch, heard sound and extended play are not
newly claimed. The [MM6 status](mm6-campaign-status.md#december-14-offline-artwork-and-diagnostics-repair) owns that boundary.

## Packaging follow-ups

- **Post-install launch.** Neither `ECv0.1.0` nor `ECv0.1.1` launched a game from the installed app. The next
  release's install check should launch each playable title and do one save and reload.
- **Screen Recording permission.** The Atlas is ad-hoc signed, so macOS may ask again for Screen Recording after each
  install before the playtest recorder's video works.
- **MM6 helper version.** The 0.2 candidate sets explicit `0.2.0` bundle versions for the MM6 helper.
- **MM6 Release build path.** `tools/build_mm7_macos.py` builds only the MM7 helper. `ECv0.2.0` needs a documented
  Release build of the MM6 helper from a clean export of the tag.

## December 19 UTC current playtest replacement

The owner-directed replacement installs rebuilt Atlas source `efff2d24e`, MM7 source `efff2d24e` and MM8 source
`8468b48ab`. The existing MM6 `cfb68cfb6` helper retains its temple repair byte for byte. All helpers are native arm64,
use system-library runtime dependencies and retain title-specific local data and profiles. This personal update
changes no published release tag.

Each rebuilt candidate passes its guarded full affected regression and applicable enabled controls. Copied-owner
loads, native-profile continuation, signed staged/installed native headless checks and hidden delivered-page Play
routing pass. The Play audit uses production Swift models and message handling with a spawn spy. Native helper
execution is checked separately. It does not claim ordinary graphical interaction or heard-media acceptance.

A fresh verified external snapshot protects saves and recordings. The sole intentional setting migration replaces
MM7's stale SSD artwork path with the matching installed local pack. All other effective preferences and protected
profile/recording bytes and metadata are preserved. The old installed bundle and temporary staged app copies are
removed after verification. Source, cache, captures, plans and private delivery receipts remain on the SSD.

## Source

- [build_mm7_macos.py](../tools/build_mm7_macos.py), [build_mm7_macos_dependencies.py](../tools/build_mm7_macos_dependencies.py)
- [assemble.py](../launcher/assemble.py), [build.sh](../launcher/build.sh), [Info.plist](../launcher/Info.plist)
- [src/Bin/OpenEnroth/CMakeLists.txt](../src/Bin/OpenEnroth/CMakeLists.txt), the helper bundle metadata
- [CREDITS.md](../CREDITS.md)

See also: [Project overview](project-overview.md), [MM7 status](mm7-status.md), [MM6 campaign status](mm6-campaign-status.md), [Build and dev setup](build-and-dev-setup.md)
