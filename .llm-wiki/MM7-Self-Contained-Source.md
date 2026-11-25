---
type: synthesis
up: "[[Runtime-Isolation]]"
related: ["[[Source-and-Privacy-Boundary]]", "[[Agent-Handoff]]"]
tags: [mm7, build, ownership, attribution]
---

# MM7 Self-Contained Source

## Current accounting — 2026-11-25

**Source-owned dependency, engine/test and installed-helper component gates PASS.** Installed runtime
`abc24bdafc65` is a fresh complete tracked-source archive with sixteen repairs, not a retained fa27 archive plus
overlay. Its source/build/provenance are retained under `final-abc24bdafc65/` in the owned tools root. The
complete validated dependency unit remains unchanged: nine arm64 static archives, report, FFmpeg configuration
and 23 notices, originally built under network denial with caches disabled. Fresh Release MM7, both test targets
and style pass with only Apple system dynamic links.

Exact final gates pass: 806 default (786 pass/20 exact expected skips), 55 enabled (54 pass/one off-only skip,
all 20 covered), 1,125 default units plus 45 enabled private cases, 47 Encoding parsed from the same default
run, ten MM6 controls. All 80 fresh save/chain children, four copied-owner admissions/off refusal and one
writer/two sealed-candidate helper loads pass. Actual recorded snapshots are compared externally; retrace
built-in state/RNG checks remain bypassed. All 29 final UI frames match inspected bytes, all 76 map frames are
reviewed, and curated references total 127 (22 prior + 29 UI + 76 maps). Inherited MM6 and owner files remain
unchanged.

Deep strict signatures, title locks, four candidate replay smokes and installed NPC smoke pass; installed bytes
equal the frozen candidate, and old app/stages are removed. Fully headless work does not establish physical Mac
input, heard media or long graphical play. Probe 12's dialogue obscures the world, several starts are
dark/close, and one fractional fallback-sector query remains unattributed. This is the required personal Mac component cutover; a
fresh current end-to-end wrapper invocation, ordinary shared CMake defaults and optional distribution review are
separate. Earlier fa27/3dd reports are historical. See the [current
milestone](../project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md).

## Historical source-autonomy work

The [source-autonomy packet](../project/MM7_SELF_CONTAINED_SOURCE.md) tracks the remaining MM7 cutover after a clean tracked-source Mac build passed under network denial; see the [verified build page](MM7-Clean-Offline-Build.md). The historical MM7-only `codex/mm7-public-preview` branch was published on the SklerosAI remote at code commit `d76afb519` (documentation HEAD `c0f5eab63`), based on its public MM7 baseline without the integration branch's MM6 research history. Current continuing MM7 work is on `codex/mm7`; these old branch names are provenance, not a requirement to restore retired local refs.

The current Atlas helper already comes from this fork's MM7 source, but an unqualified CMake build may download OpenEnroth-hosted prebuilt dependencies. The [local arm64 build-input inventory](../project/MM7_SELF_CONTAINED_BUILD_INVENTORY.md) recorded one 21.7 MB archive with nine linked static libraries, 23 original gitlinks (about 126 MiB of checked-out trees), and seven cached nested source checkouts. Pinned `generator`, `fast_float`, `magic_enum`, `mio`, `small_vector`, `cmrc`, `cli11`, `fmt`, `spdlog`, `sol2`, GoogleTest, `gtest_parallel`, `luajit-cmake`, LuaJIT, Boost.Lambda2, cpptrace, cpplint, GLM and Dear ImGui sources are now tracked here with full licenses and provenance, leaving one external ztd.text gitlink. GoogleTest and `gtest_parallel` are optional test inputs. The owned LuaJIT source and CMake recipe now generate the same version header without nested Git. The first sixteen snapshots passed standalone checks; all nineteen now pass a cached-input arm64 MM7 link. The latest three also passed exact Git blob/mode comparison and focused C++/Python syntax checks. The normal `CMakeModules/Git.cmake` path runs a recursive submodule update, cpptrace fetches a pinned libdwarf-lite commit, and ztd.text fetches six floating `main` branches. The prebuilt ZIP has no complete source/license manifest or expected hash in the CMake download rule; ztd-family license wording and FFmpeg build terms need review before copying. The inventory is local evidence, not an offline-clone test.

An opt-in `EC_LOCAL_ONLY_CONFIGURE=ON` gate now skips the recursive submodule update, forbids the OpenEnroth dependency archive, disconnects nested FetchContent and fails with named missing repository-owned inputs. A fresh arm64 AppleClang configure reached that refusal without a download. Focused fake-Git and archive-guard checks passed. The gate now validates and links the local library prefix, uses tracked libdwarf and a scoped Mac iconv adapter, and passed the clean tracked-source build. The ordinary CMake lane still has upstream routes. The dedicated Mac MM7 wrapper selects the proven local-only path automatically. That historical Release helper used cached media libraries; the November 25 component-route cutover above supersedes that installed boundary.

Boost.Lambda2's exact pinned files identify the Boost Software License but did not include its full text. The repository adds an unmodified copy from [Boost's official license page](https://www.boost.org/LICENSE_1_0.txt) as separately marked metadata, with the source URL and hash in its provenance file. The integration cached-input MM7 target still builds.

The owned cpptrace snapshot includes its MIT license. Its exact pinned LGPL libdwarf-lite backend source is now tracked here with original notices. A standalone arm64 cpptrace/libdwarf build passed using that local source with FetchContent disconnected. The local-only integration CMake route now pins this source; the clean MM7 target built with FetchContent disconnected.

The five source families behind the Mac prebuilt archive are now ordinary tracked files under [`thirdparty/repo-source/`](../thirdparty/repo-source/README.md), at the dependency tag's exact commit pins. [`SOURCES.json`](../thirdparty/repo-source/SOURCES.json) records source URLs, archive hashes and primary license files; all 11,835 regular archive files matched the extracted bytes. Inherited ignore rules initially omitted 84 files, which were force-added, and Git attributes prevent line-ending normalization. An original [local recipe](MM7-Mac-Dependency-Recipe.md) has since built all nine arm64 archives from these sources, copied notices and checked FFmpeg's effective license-mode flags. The local-only MM7 target now links this recipe output; a headless control passed after the clean build. Binary distribution review remains open.

Scoped production headers and required CMake files from pinned inifile-cpp, tcpp and nlohmann/json are also tracked with licenses and provenance, replacing three more gitlinks. All 72 copied upstream files matched pinned Git blobs. The cached-library MM7 link, 12 focused JSON/preprocessor units and a headless MM7 control passed. Their upstream test-only Catch2 and GPL files were not copied. Only the ztd.text gitlink remains for ordinary builds. An original Apple iconv adapter now serves the opt-in Mac MM7 lane and passed its scoped build and headless control; full legacy/CJK API parity remains open.

The [upstream dependency release](https://api.github.com/repos/OpenEnroth/OpenEnroth_Dependencies/releases/tags/deps_r8_master) publishes a size and SHA-256 that match this Mac's cached arm64 ZIP. Its [pinned tag](https://api.github.com/repos/OpenEnroth/OpenEnroth_Dependencies/git/refs/tags/deps_r8_master) and [tree](https://api.github.com/repos/OpenEnroth/OpenEnroth_Dependencies/git/trees/866c037e528bb38ee286874f107fb488dd9fb354?recursive=1) identify exact FFmpeg, libpng, OpenAL Soft, SDL and zlib-ng revisions; the build script gives a recipe starting point. The [inventory](../project/MM7_SELF_CONTAINED_BUILD_INVENTORY.md) records those pins. They informed an original repository-owned recipe, which built the five source families in an isolated arm64 prefix. The upstream recipe repository lacks a top-level license, so its script was not copied.

The pinned source audit now records each family's primary license file and additional bundled-component notices in the inventory. FFmpeg's cached archives embed the tagged recipe's GPL/version3/nonfree disables and report LGPL-2.1-or-later, but the recipe permits automatic external-library detection and the archive lacks `config.h` or a build log. The new local recipe disables autodetection, checks generated FFmpeg license-mode flags and copies source notices. Its MM7 link and bounded headless runtime passed; visible play/save and binary distribution review remain open.

Atlas, the direct Mac helper and the installed app use private Enroth Continuum roots for MM7 data and saves, with Vault and transfer-path access on `Profiles/MM7-Atlas`, see the [runtime path cutover](MM7-Runtime-Path-Cutover.md). The legacy save locations stay intact. Neither game data nor saves enter Git.

The dedicated [`tools/build_mm7_macos.py`](../tools/build_mm7_macos.py) command now builds and stages the Mac MM7 helper from tracked source without an upstream fetch. A fresh tracked-source extraction ran that command end to end under network denial, with valid app versions, codesign and system-only dynamic links. The next route is to preserve OpenEnroth credit, use the proven remote-clone build, finish visible launch/save/reload from explicit private paths, then decide whether to switch the ordinary shared CMake defaults after MM6/MM8 and non-Mac regression checks. Completion requires the fresh-clone build to use no OpenEnroth checkout, dependency release, submodule origin, build-time URL or local dependency cache. Original GOG data and saves stay private and outside Git. The Apple SDK remains an external system input.

The one-command Mac MM7 build route is proven from a clean extraction of the published preview, including a fresh shallow remote clone with uninitialized submodules. Shared CMake defaults remain separate; the current installed source-owned component cutover now passes as recorded above. An optional `upstream` remote remains only for deliberate review of later source changes. OpenEnroth history, license, notices and authorship remain in the fork. The current source-owned replacement passed the scoped automated and save checks before installation. A cached local build is not a clean offline build.

On 2026-11-07 the same wrapper also passed against the current integration source under network denial. It built all nine local media archives, verified their MM7 link inputs and system-only dynamic libraries, staged 23 media notices, and passed strict signatures on the helper and Atlas. A bounded headless candidate launch survived with a disposable profile. A source-linked GameTest then passed the MM7 disposable writer and fresh-process reader 1/1 each with an unchanged slot, plus focused controls 3/3. That checkpoint left graphical play and save/reload before installation open. Current scoped save/load and component-route installation now pass above; graphical acceptance remains open.

The owner set this as a required eventual MM7 finish line. The gate also
calls for an audit of user-facing app identity, bundle metadata, Atlas
text, CLI defaults and local config/cache/log paths, so the installed helper
uses Enroth Continuum/MM7 identity and private paths throughout. OpenEnroth
links and authorship remain in credits and source provenance.
Internal inherited symbol names can be migrated separately when safe.

See also: [Runtime Isolation](Runtime-Isolation.md), [Source and Privacy Boundary](Source-and-Privacy-Boundary.md), [Agent Handoff](Agent-Handoff.md).
