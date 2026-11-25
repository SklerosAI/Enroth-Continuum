# Mac MM7 identity corrections

Lane `codex/mm7-macos-identity`, reused protected checkout, base `ca64b4595`.
Source commits: `c96824d8c` and `14aa83f45`. Exactly three thrusts; frozen for central acceptance.

## Final changes

1. The dedicated Mac `MM7` target packages the existing tracked `launcher/AtlasIcon.icns` instead of the inherited
   griffin icon and Tahoe catalog. Its plist selects `AtlasIcon` and omits `CFBundleIconName`, so a catalog cannot
   override that artwork. A target-scoped post-build step removes exactly `Contents/Resources/Assets.car` and
   `Contents/Resources/OpenEnroth.icns` from `MM7.app`, covering incremental rebuilds. Upstream artwork remains tracked;
   general and MM6 targets retain their original icons and catalog selection.
2. `GameStarter` passes the selected `GameTitle` and a dedicated-helper identity option to startup diagnostics before
   engine initialization. Only Apple `EC_MM7_ONLY` parsing enables that default-false option. The MM7 helper banner is
   `Enroth Continuum MM7 (based on OpenEnroth)`, followed by the existing revision/build information. General executables,
   GameTest, MM6 and non-Mac builds retain the exact legacy banner. OpenEnroth credit and internal names remain.
3. Mac `EC_MM7_ONLY` data-path help describes the preferred and legacy exclusive overrides, then the private support
   root before the current directory. Other executable/platform help text is unchanged. Runtime path resolution is unchanged.

Owned production files: `src/Bin/OpenEnroth/{CMakeLists.txt,Info.plist.in,OpenEnrothOptions.cpp}`,
`src/Engine/{Engine.cpp,Engine.h}`, and `src/Application/Startup/{GameStarter.cpp,GameStarterOptions.h}`.
No launcher, dependency-recipe, proprietary data, profile, save or installed-app changes.

## Verification and next gate

- CMake script-mode rendered the actual plist template with both entry selections. General/MM6 intermediate output
  matched the baseline template byte-for-byte. Parsed MM7 output selected the Atlas icon, omitted the catalog name and
  retained its bundle ID, executable and upstream copyright.
- The exact post-build removal paths were exercised on disposable MM7/MM6 resource sentinels. Only the two stale MM7
  upstream resources were removed; the MM7 Atlas icon and every MM6 sentinel remained.
- C++ lint passed on all five changed C++ headers/sources; `git diff --check` passed. No implementation-mirroring test
  suite was added for these identity-only changes.
- No engine configure, compilation, linking, game execution or installation occurred in this lane. Template script-mode
  verification is not a compiled bundle or runtime pass.

Parent next builds the fresh source-owned Release candidate from this frozen tip. Confirm generated bundle metadata,
Atlas icon bytes, absence of both inherited MM7 resource files, title lock, signatures and library provenance. Check MM7
helper `--help` and a bounded startup log for the scoped text and credit. Verify the default-false option keeps the
general/MM6 diagnostic contract; no claim of compiled or runtime verification is made here. Required source-owned
load/save/relaunch and graphical acceptance remain separate from this identity repair. Parent owns integration and
updates shared audit/wiki evidence after verification.

## Central compiled acceptance

The parent subsequently built the fresh source-owned Release `MM7` candidate from frozen tip `fa27de3dc` and reported
all three grouped identity acceptance checks passing:

- Actual bundle plist and packaged Atlas icon matched the intended identity; both stale upstream resource files were absent.
- The compiled helper's `--help` described the real Mac MM7 path precedence (its normal help exit code is 1), and attempts
  to select MM6 or MM8 were rejected by the title lock.
- The bounded headless issue248 startup passed and logged `Enroth Continuum MM7` with OpenEnroth credit.

All nine repository-owned media link inputs, arm64 architecture and system-only dynamic links passed. The frozen source,
dependencies, helper and fixture remained unchanged throughout acceptance. The 903-step build took 171.79 seconds,
with peak memory 636 MiB and at least 39.95 GiB free disk space, as measured by the parent.

These are compiled source-owned helper and narrow headless acceptance results. Unit/GameTest integration was compiling
separately when recorded; broader tests, installation and graphical/load/save/relaunch acceptance were not yet accepted.
No new lane code, build, game execution or installation accompanied this documentation update. The lane is frozen again
for parent merge and return of the protected checkout to neutral.
