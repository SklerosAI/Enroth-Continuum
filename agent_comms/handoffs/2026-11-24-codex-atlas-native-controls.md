# Atlas native controls — bounded round handoff

- Branch: `codex/atlas-native-controls`, based on integrated MM7 `9edde14dd`.
- Source commit: `4d9e1d46c`.
- Three thrusts completed: native menus/window support; protected quit/close/reopen lifecycle; headless verification.
- Files: `launcher/AtlasApp.swift`, new `launcher/AtlasLifecyclePolicy.swift`, `launcher/assemble.py` source inclusion, new `launcher/tests/native_controls/main.swift`.

## Behavior

The native application menu includes About, Services, Hide/Hide Others/Show All and Quit. File supplies Close Window.
Edit supplies Undo/Redo, Cut/Copy/Paste/Select All. Window supplies Minimize, Zoom, Toggle Full Screen and Bring All to
Front. Standard shortcuts route through AppKit's responder chain, including Command-Q/W/M and Control-Command-F.
The existing resizable titlebar now explicitly allows primary fullscreen.

Quit and idle last-window close retain the existing single-window application behavior. A game process—including its
pending exit callback—or recorder/finalization state prevents launcher termination. A close request while playing
hides the Atlas and activates the running game; during finalization it keeps the status window. Dock reopen activates
a running game or restores the Atlas. No modal permission prompt is added. Existing helper launch/exit and recorder
implementation is untouched, as are GameBuild.swift and HTML title routing.

## Checks

All compiler processes were sequential and held one machine-wide slot using `/private/tmp/enroth-build-slots/slot-N`
with the existing pid/owner protocol. Each compilation used a unique temporary validation directory; only the
produced executables were removed afterward. The full launcher executable was never run.

- Optimized complete launcher compile passed without warnings:
  `xcrun swiftc -O -framework AppKit -framework WebKit -framework Carbon launcher/AtlasApp.swift launcher/MM7ProfilePath.swift launcher/GameBuild.swift launcher/AtlasLifecyclePolicy.swift -o <temporary>/atlas-launcher-compile-only`
- Pure lifecycle check compile and execution passed:
  `xcrun swiftc launcher/AtlasLifecyclePolicy.swift launcher/tests/native_controls/main.swift -o <temporary>/atlas-native-policy-tests`
  The explicit scenario matrix covers idle, game, callback pending, recorder, finalization and slow-finalizer states.
- Existing profile/GameBuild checks and merged Fortune's Turn/MM6 isolation checks passed:
  `xcrun swiftc launcher/MM7ProfilePath.swift launcher/GameBuild.swift launcher/tests/main.swift -o <temporary>/atlas-profile-tests`
- `node launcher/tests/atlas_page.js` passed.
- Python AST parsing of `launcher/assemble.py` and `git diff --check` passed.

## Limits and integration

No visible launcher/menu/fullscreen/key-input checks were performed under the owner's headless-only instruction.
No app was assembled, installed, replaced or launched. No helper, profile, recording, save or private game-data file
was changed. Parent should record the compiled-source status and remaining native runtime verification in its final
wiki/audit update. After accepted merge, parent owns switching this reused primary checkout to neutral master and
retiring this temporary branch; this agent has not archived or removed any checkout.
