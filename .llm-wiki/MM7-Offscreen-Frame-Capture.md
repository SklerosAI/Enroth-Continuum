---
type: synthesis
up: "[[MM7-Clean-Offline-Build]]"
related: ["[[MM6-F4-Offscreen-Render-Capture]]", "[[MM7-Runtime-Path-Cutover]]"]
tags: [mm7, mac, graphics, verification]
---

# MM7 Offscreen Frame Capture

An explicit GameTest rendered one MM7 first-map frame through hidden macOS OpenGL without a visible window or focus change on 2026-11-07.

## Current source-owned references — 2026-11-25

The fresh `abc24bdafc65` [source-owned milestone](../project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md)
has 29 inspected interface frames and 76 exact-filename map probes. The curated set
has 127 references including 22 earlier progress images; failed attempts are separate.
Final interface pixels match their accepted packet references exactly. Source, test,
dependency, executable, game-data and owner-file fingerprints stayed unchanged.
All five options were off, the mod directory unset, user filesystems RAMFS and audio null/dummy.

Three additional exact filters capture five character views, fifteen book/map/spellbook
views and nine frontend/menu views: `MM7InterfaceCapture.DISABLED_CharacterScreens`,
`MM7InterfaceCapture.DISABLED_BooksAndSpellbook` and
`MM7FrontendCapture.DISABLED_MenusCapture`. Their path variables require fresh canonical
mode-0700 directories under `/private/tmp`, with the matching `mm7-interface-capture-`
or `mm7-frontend-capture-` prefix. Eight unsafe-path probes refuse. These packets preserve
screen/game state and assert hidden/non-grabbing/non-relative operation; Save/Load uses RAMFS.

Map probes retain the existing hidden-window assertions and startup focus/grab guard;
external PNG/RAMFS checks are separate evidence. A subsequent one-thrust test-only follow-up
adds `MM7_OFFSCREEN_CAPTURE_DISMISS_DIALOGUE=1`: normal Escape/two ticks, then actual gameplay/menu/dialogue
assertions before drawing. Two map controls, default-byte identity, enabled world capture and invalid-option
refusal pass. The inspected world image closes the dialogue obstruction (128 curated total); several other starts
remain dark or close to geometry. The fractional fallback diagnostic is now exactly reproduced from encounter-spawn
candidate arithmetic, supporting a source-based caller inference without a dynamic stack. No geometry repair is
established. The [continuation](../project/MM7_AUDIT_FOLLOWUP_2026-11-25.md) and
[test handoff](../agent_comms/handoffs/2026-11-25-codex-mm7-map-dialog-reference.md) record the evidence and limits. These frames do not prove
ordinary Mac input, display scaling, heard media, all-room traversal or graphical long play.

The separate hidden [Atlas WebKit packet](Atlas-Native-Controls.md) adds ten inspected viewport frames across
five views at default/minimum logical sizes, for 138 curated references overall. Its state and message bridge are
synthetic/inert; no production launcher startup or visible window is involved.

Two exact regular Temple walking/jumping filters are also admitted in the MM7 hidden allowlist. They retain the
required `--gtest_also_run_disabled_tests` opt-in and hidden/non-grabbing/focus safeguards. Optional
`MM7_TEMPLE_CROSSING_CAPTURE_PATH` uses the same normalized temporary PNG validation. Wildcards, missing
opt-in and unsupported-title capture commands still reject before game startup. Temple tests prove natural
projectiles/damage and continued motion; the saved endpoint images do not themselves depict every action.

## Earlier frame contract and history

The [public capture packet](../project/MM7_OFFSCREEN_FRAME_CAPTURE.md) is the source for the test contract. `--game mm7 --offscreen-gl` requires an explicit data path, an exact allowlisted test filter and the disabled-test opt-in; PNG captures require a normalized temporary destination. The existing `OffscreenCaptureGuard` blocks reveal/raise, cursor and mouse changes, and native message boxes; audio uses a null driver. The test starts a game, checks the first outdoor map and game screen, draws the world and HUD, flushes queued 2D work, then reads the hidden frame before display swap. Its MM6 counterpart remains title-locked.

As of 2026-11-23 two MM7 filters are admitted: `MM7OffscreenFrame.DISABLED_FirstOutdoorCapture` and `MM7OffscreenFrame.DISABLED_MapCapture` (`GameTestMain.cpp`). Both write the PNG named by `MM7_OFFSCREEN_CAPTURE_PATH`. `DISABLED_MapCapture` takes `MM7_OFFSCREEN_CAPTURE_MAP`, a map file name or a wrapping index into the map table, and `MapCaptureUsesTargetMapStart` covers its outdoor placement. Indoor captures now prefer a valid incoming scripted entrance, with named starts as fallback; `IndoorCapturesUseShippedEntrances` covers the formerly missing starts. `MM7_OFFSCREEN_CAPTURE_SCENE` selects `breeding-zone`, `wine-cellar-combat`, `stone-city-troglodyte`, `chest-reroll`, `click-loot-popup`, `weapon-shop`, `shop-stock` or `original-scenery` (`GameTests_MM7OffscreenFrame.cpp`). Exported frames are opaque and house captures decode the room movie. See [MM7 Capture Follow-ups](MM7-Capture-Followups.md) for the verified November 23 corrections.

The local-only Mac GameTest build passed **1/1** with private MM7 data. The private 640×480 frame was inspected locally: world, minimap, HUD and four portraits rendered. A host monitor took **98** samples at 10 ms intervals, finding **zero on-screen test windows** and **zero frontmost-app changes**. A wrong-filter invocation rejected before SDL startup. No capture, proprietary asset or private log is tracked.

The later progress-capture sweep exposed a diagnostic placement defect rather
than an established renderer defect. It asked every target map for `Party
Start`; Tatalia and Avlee have no such decoration, so the destination contract
kept the previous Emerald Island coordinates and the private frames viewed
terrain from an invalid position. The capture now selects the first available
party/north/south/east/west start after load and fails if none exists. A normal
Null-renderer check passed 1/1 across Tatalia, Avlee and Shoals and proved the
two missing-`Party Start` fallbacks. No new graphics process ran under the
owner's 2026-11-12 headless-only rule. On 2026-11-15 corrected hidden Tatalia,
Avlee and Shoals frames were generated and inspected. Tatalia and Avlee show
coherent terrain, HUD and minimaps. Shoals shows coherent seabed relief fading
into its source-authored Eucalyptus-green underwater fog; the explicit weak
and strong distances are 50 and 2000, and wetsuits do not alter fog.

The opt-in `wine-cellar-combat` scene composes bounded forward input with real
attack input, asserts key release, distance reduction, HP loss and settled
death, then captures the result. Its inspected frame shows the dungeon, HUD,
fallen quest target and killing-blow text. A separate Breeding Zone scene
initially exposed another diagnostic placement bug: literal indoor `(0,0,0)`
intersected a near-plane face and produced a large black occluder. Reusing the
authored, floor-resolved map start removed it; the corrected room frame was
inspected and no renderer change was required. See the [gameplay harness](MM7-Gameplay-Harness.md).

The MM7 health and mana bars flank the portrait art consistently. Their inherited render coordinates repeat at 115-pixel intervals. A slight visual offset remains a user observation, but the capture and source do not establish a better target position, so HUD geometry was left unchanged. A separate 1–2 pixel hover-hitbox discrepancy does not account for visible placement.

This diagnostic does not prove visible candidate-app launch, normal audio or input, save/quit/reload, installed-app cutover or a complete campaign. It rebuilt GameTest after copying test and startup files into the earlier temporary source extraction; that extraction was marked modified and is no longer pristine build evidence. The separately staged Atlas app was untouched. Continue using the protected installed MM7 app until candidate visible play and save/reload pass.

See also: [MM7 Gameplay Harness](MM7-Gameplay-Harness.md), [MM7 Clean Offline Build](MM7-Clean-Offline-Build.md), [MM7 Runtime Path Cutover](MM7-Runtime-Path-Cutover.md), [MM6 Offscreen Render Capture](MM6-F4-Offscreen-Render-Capture.md), [Source and Privacy Boundary](Source-and-Privacy-Boundary.md), [Agent Handoff](Agent-Handoff.md).
