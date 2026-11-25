# MM7 Mac identity completion

- Owner: Codex rules-audit subagent; branch `codex/mm7-macos-identity`, base `ca64b4595`, reused protected checkout.
- Exactly three thrusts: visible MM7 helper icon/plist selection; explicit selected-title startup banner; accurate Mac MM7 data-path help.
- Owned files: `src/Bin/OpenEnroth/{CMakeLists.txt,Info.plist.in,OpenEnrothOptions.cpp}`, `src/Engine/{Engine.cpp,Engine.h}`, `src/Application/Startup/{GameStarter.cpp,GameStarterOptions.h}`, this claim and the lane handoff.
- Reuse the existing tracked Atlas icon. Retain upstream artwork, history, notices, credit and internal identifiers. Preserve general/MM6 output and non-Mac runtime behavior.
- No engine configure/build, game execution, installation, profile/save changes or main-checkout edits. Parent owns central compilation, runtime checks and source-owned cutover.
- Focused template/resource verification and C++ lint pass. Runtime acceptance is pending central validation; no full-suite tests added for these identity-only changes.
- Frozen source: `c96824d8c` plus `14aa83f45`; see the November 25 identity handoff. No further lane work or builds.
