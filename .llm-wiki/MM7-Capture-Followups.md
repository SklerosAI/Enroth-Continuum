---
type: synthesis
up: "[[MM7-Offscreen-Frame-Capture]]"
related: ["[[Open-Questions]]", "[[MM7-Playthrough-Go-No-Go]]", "[[MM7-Dragoon-Mod]]"]
tags: [mm7, captures, fixes, verification]
---

# MM7 Capture Follow-ups

The November 23 capture notes were checked against source, reproduced where appropriate, and resolved in a focused maintenance round.

## Confirmed fixes

- **Loot preview status overlap** (`9088b0a19`): the HUD status text was submitted underneath the modal and could paint over its contents. `StatusBar::draw` now suppresses that text while the loot screen covers the status strip. The existing preview regression proves a pending background event is absent during the modal and returns after it closes.
- **Lloyd's Beacon scroll slots** (`fbca6c44e`, upstream issue 2864): slot count used the reader's Water mastery before applying the scroll's Master skill. None, Novice and Expert readers now get all five slots from the scroll. `Issues.Issue2864` verifies slot four, an empty slot zero and zero mana spent; the existing selected-slot test no longer needs an Expert-reader fixture.

## Capture diagnostics

`0e6ff1580` improves diagnostics without changing campaign entrances:

- Indoor captures prefer a valid incoming `MoveToMap` placement discovered from the shipped event programs. Named starts remain a fallback and continue to drive outdoor captures. The four problematic indoor maps pass a normal headless placement check, including maps with no named start.
- The earlier "white left third" report is superseded: the image contained transparent undrawn pixels at a poor named start. Exported frames are now opaque. Recapturing that room from a shipped entrance gives a usable interior view; no renderer geometry or game art repair was needed.
- The capture draw includes the normal house movie stage. `weapon-shop` and `shop-stock` scenes exercise the real shop door and menu through input and decode the room movie in the hidden, null-audio window. They no longer produce a misleading empty room background.
- `original-scenery` disables seasonal substitutions only in the disposable capture. Its configuration callback runs on the game/OpenGL-context thread. It does not change owner preferences.

The scenes use the existing `MM7OffscreenFrame.DISABLED_FirstOutdoorCapture` filter and `MM7_OFFSCREEN_CAPTURE_SCENE`. The map filter and temporary-only output policy remain as documented in the [capture packet](../project/MM7_OFFSCREEN_FRAME_CAPTURE.md).

## Explained observations

- Snow and bare trees come from the existing `graphics.seasons_change` enhancement, enabled by default, combined with the New Game winter date. `seasons_change=false` selects non-seasonal MM7 scenery. The default and the owner's setting were preserved.
- The Wine Cellar vampire's unusual name is shipped unique-name data, so it was preserved.
- The portrait below the minimap is a hireling portrait. Current engine policy suppresses hirelings in Shoals and Lincoln. That explains the two omissions; comparison with the original executable remains separate from this source-policy check.

## Verification and remaining work

The new Beacon, modal-status and opacity assertions failed before their fixes and passed afterward. The normal MM7 run passed 731 cases with 20 expected opt-in skips. A complementary enabled-mod run passed 23 cases with one expected off-only skip. All 20 default-skipped cases were exercised enabled. Unit tests passed 1,125 cases with 45 expected private-MM6-fixture skips. Both fresh Light and Dark C0-C7 chains passed, as did eight hidden captures and changed C++ lint.

The reviewed MM7 optional-class plan is now tracked through a narrow ignore exception. Its numbered body is historical design; only Dragoon is implemented. MM6 and MM8 plans were left under their existing ownership and ignore rules.

## Installed result

The updated Release arm64 MM7 helper from clean source `e87904f06` is installed in Atlas. Deep strict signatures,
helper build-info hashes and all installed files matched the verified stage. Its dynamic dependencies are Apple
system libraries only. The installed Atlas rendered its ready campaign controls. The MM6 executable and its build
record were inherited unchanged; no MM6 worktree, profile or save was modified. The previous app and temporary
staging were deleted without retaining a backup.

The full MM7 audit has not started. Original-behavior comparisons, broader visible play and the other issues in [Open Questions](Open-Questions.md) remain open. Private screenshots, logs and event contents remain outside Git.

See also: [MM7 Offscreen Frame Capture](MM7-Offscreen-Frame-Capture.md), [Open Questions](Open-Questions.md), [MM7 Playthrough Go/No-Go](MM7-Playthrough-Go-No-Go.md), [MM7 Dragoon Mod](MM7-Dragoon-Mod.md).
