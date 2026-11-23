# MM7 hidden OpenGL frame gate

Status: **first Emerald Island world frame rendered in a monitored hidden window** (2026-11-07). This is an opt-in GameTest diagnostic, not an installed-app or save/reload acceptance. The private PNG remains outside Git.

`--game mm7 --offscreen-gl` requires an explicit `--data-path`, macOS, `--gtest_also_run_disabled_tests`, and one of the exact filters `MM7OffscreenFrame.DISABLED_FirstOutdoorCapture` or `MM7OffscreenFrame.DISABLED_MapCapture`. A wrong filter is rejected before SDL starts. The MM6 capture filters are a separate exact list (`GameTestMain.cpp`). `GameStarter` installs the existing `OffscreenCaptureGuard` before the window is configured; it forces a hidden 640×480 OpenGL window, windowed mode, no mouse grab and null audio. The guard blocks reveal/raise, cursor changes, mouse grab/relative mode/warp and modal boxes. The test starts an MM7 game through the normal test controller, verifies Emerald Island and game screen, draws the world and HUD, flushes queued 2D work, reads pixels before swap and writes only to a normalized temporary PNG path.

Set `MM7_OFFSCREEN_CAPTURE_SCENE` to `breeding-zone`, `wine-cellar-combat`,
`stone-city-troglodyte`, `chest-reroll`, `click-loot-popup`, `weapon-shop`,
`shop-stock` or `original-scenery` to draw that scene
instead of the first outdoor frame, under the same hidden-window guard.
`MM7_OFFSCREEN_CAPTURE_PATH` sets the output file, and the map capture reads
`MM7_OFFSCREEN_CAPTURE_MAP` (a map file name or a wrapping map-table index).
See `GameTests_MM7OffscreenFrame.cpp`. The
owner-local capture helper retains at most 100 private PNGs in
`local-game-data/progress-captures/`, atomically replacing the oldest at
capacity.

The opt-in test passed **1/1** using the tracked-source local-only Mac dependency build and private MM7 data. The captured 640×480 frame has a recognizable Emerald Island scene, minimap, HUD and four colored portraits. A host monitor sampled the process **98** times at 10 ms intervals: **zero on-screen test windows** and **zero frontmost-app changes**. The negative wrong-filter invocation exited before platform startup. The diagnostic does not prove visible app launch, menu interaction, sound, saving or reload.

Historical placement diagnostic (through 2026-11-12): the all-map tool originally requested `Party Start` for
every target. Tatalia and Avlee do not provide that decoration, so the normal
destination contract left the party at its prior Emerald Island coordinates;
their private frames consequently viewed the target terrain from an invalid
position. The diagnostic now scans `Party`, north, south, east and west start
decorations in that order after map load, fails if none exists, and places the
party at the first real target-map start before drawing. A normal Null-renderer
test passed 1/1 across Tatalia, Avlee and Shoals, including explicit proof that
Tatalia and Avlee use a fallback rather than `Party Start`. No replacement
OpenGL frames were produced under the owner's 2026-11-12 headless-only rule,
so the apparent world rendering and Shoals fog still require a later hidden
recapture before any renderer defect is claimed.

The health and mana bars flank each portrait consistently in the private frame. MM7's inherited render coordinates place each type at exact 115-pixel intervals; the visible bars sit roughly 4–5 pixels outside the portrait art on each side. The owner's earlier slight-offset observation remains unresolved because no source-backed target position is established. Later-character hover hitboxes differ from the drawn bar positions by 1–2 pixels, but this does not explain the visible placement. No HUD geometry was changed in this gate.

The focused test binary was rebuilt in the retained local-only build tree after copying the five changed test/guard files plus the current `LogStarter` pair into its temporary source extraction. That extraction is modified by the diagnostic and is not a pristine source-only extraction. No proprietary assets, screenshots, detailed inventories, saves or logs are tracked here.

## November 23 capture follow-ups

Indoor diagnostics now prefer a valid incoming shipped `MoveToMap` placement and retain named-start fallback.
This supersedes the earlier all-map limitation when a map has no named start or that start faces unusable geometry.
An ordinary headless check covers the previously problematic indoor maps. Opaque PNG export removes misleading
viewer compositing of undrawn transparent pixels. House/shop scenes decode the room movie and draw it before
world/HUD capture, with null audio and the existing hidden-window guard. The optional original-scenery fixture
changes only the disposable configuration, on the game/OpenGL-context thread.

See [MM7 Capture Follow-ups](../.llm-wiki/MM7-Capture-Followups.md) for the verified findings and evidence boundary.
