---
type: synthesis
up: "[[Runtime-Isolation]]"
related: ["[[MM7-Final-Audit]]", "[[MM7-Playtest-Recording]]"]
tags: [atlas, mac, menus, lifecycle, verification]
---

# Atlas Native Controls

The November 24 launcher source adds standard Mac menus and window commands while preserving title routing and recording.

The App menu supplies About, Services, Hide, Hide Others, Show All and Quit.
File supplies Close Window. Edit supplies Undo/Redo and standard clipboard and
selection actions through AppKit's responder chain. Window supplies Minimize,
Zoom, fullscreen and Bring All to Front. The existing resizable window explicitly
allows native fullscreen. Standard shortcuts include Command-Q, Command-W,
Command-M and Control-Command-F.

Quit and last-window close keep the existing idle-app behavior. The launcher
stays alive while a game process or recording/finalization callback owns it.
A close or reopen request during play activates the game; Dock reopen otherwise
restores Atlas. Status text explains a deferred Quit; no modal approval prompt
was added. `GameBuild.swift`, HTML play routing, helpers and recorder implementation
were unchanged.

Source commit `4d9e1d46c` was merged into `codex/mm7`. The optimized complete
launcher compiled without warnings and was never executed. Pure lifecycle tests,
existing profile/title-isolation tests, Atlas page tests and assembler syntax
checks passed. The assembler includes the new pure policy source. See the
[handoff](../agent_comms/handoffs/2026-11-24-codex-atlas-native-controls.md).

Visible menu validation, keyboard commands, actual fullscreen/minimize and
installed-app cutover remain open under the owner's headless-only instruction.
No app, helper, profile, save or recording was replaced by this round.

See also: [MM7 Final Audit](MM7-Final-Audit.md), [Runtime Isolation](Runtime-Isolation.md),
[MM7 Playtest Recording](MM7-Playtest-Recording.md).
