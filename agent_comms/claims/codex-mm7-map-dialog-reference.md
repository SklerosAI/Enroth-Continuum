# MM7 dialogue-obscured map reference

Owner: Codex content audit lane, assigned by MM7 integration lead on 2026-11-25.
Branch: codex/mm7-map-dialog-reference in the protected existing audit-environment checkout, based on canonical codex/mm7.

One bounded test-only thrust. Exclusive source file: test/Bin/GameTest/GameTests_MM7OffscreenFrame.cpp. Add an explicit optional normal dialogue dismissal before capture, assert the actual game screen and released dialogue before the existing force-screen draw helper, verify defaults/refusal controls and one hidden world reference. No production code, CMake, shared capture helper, source-owned dependency or installed app changes.

Build only the layered owned GameTest with exact tracked test overlay, one global build slot/three jobs/network denial. Preserve frozen final-abc24 source/build, raw helper, installed app, owner files and private inputs. All scripts/logs/images stay ignored in canonical local-game-data. Root owns integration and final wiki/log updates. No fourth or unrelated thrust is authorized.
