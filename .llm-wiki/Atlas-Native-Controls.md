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

November 25 verification also executed the unchanged production class body with
an alternate private test entry: activation prohibited, no application run loop,
WebView startup or visible window. Real AppKit menu objects, twelve selector/
shortcut contracts, Services/Window registration, Quit target resolution and
hidden idle/pending-process/close delegates passed. This strengthens native
plumbing evidence without claiming actual keyboard or window interaction.

The verified source-owned Release Atlas/MM7 replacement is now installed, with runtime
`abc24bdafc65`, superseding the earlier `3dd3a3eec` installation. The native launcher
source remains unchanged; the final candidate compiled and passed signing and
installed-helper checks. See the [source-owned milestone](../project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md).
The inherited MM6 helper/build record, profiles and recordings stayed
byte-identical; superseded bundles/stages were removed after verification.
Visible menu validation, actual fullscreen/minimize and keyboard/focus behavior
remain open under the owner's headless-only instruction.

The subsequent hidden WebKit check loaded hash-matched installed HTML with synthetic state and a recording-only
message bridge. All five views pass real DOM navigation at both 1180×760 and 900×620 logical sizes. Ten inspected
Retina viewport images are nonblank, with no document/main horizontal overflow; longer pages use their vertical
scroll pane. Refresh and four expected UI requests arrive at the inert bridge. This closes the real-WebKit gap
left by the fake-DOM Node tests; it does not execute production actions or native responder commands.

Activation was prohibited, the window remained invisible/non-key, and only a bounded callback run loop ran.
There was no production Atlas startup, helper, recorder, native dialog or owner-state write. Network and writes
outside private output/TMP were denied, with nonpersistent web data. Installed app and owner Profiles/Recordings
remain fingerprint-identical; private temporary/cache files and the global build slot are released. Immediate
frames may include a navigation background transition; settled animation and physical interaction are separate.

See also: [MM7 Final Audit](MM7-Final-Audit.md), [Runtime Isolation](Runtime-Isolation.md),
[MM7 Playtest Recording](MM7-Playtest-Recording.md).
