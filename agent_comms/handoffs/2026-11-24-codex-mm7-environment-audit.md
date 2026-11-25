# MM7 environment audit handoff — 2026-11-24

Branch `codex/mm7-audit-environment`, based on `143c64fd1`.
Test-only commits: `0c206ecc5`, fixture correction `b1e57876f`.
Implementation: `3b66df863`.

## Three bounded thrusts

### Sunrise cache

`OutdoorLocation::ExecDraw` calls the sunlight update when the minute changes,
but `UpdateSunlightVectors` formerly stored the minute only during daylight.
After resting through the night, 5:00 could equal the cached daytime minute
and retain the preceding sunlight until 5:01. MM7 now stores the current
minute whenever that update runs. The daylight vector and dimming formula
are unchanged. Other titles retain current behavior.

Evidence: cached GrayFace Misc revision `83152de`,
`MMPatches/MMCommon/MMHooks.pas`, `FixBright5AM` at line 3632 and its
MM7-specific hook at line 4093. The patch updates the minute on entry.
Claude's independent MM6 precedent is `d038a41ad`; it is read-only evidence,
not merged wholesale. The original decompiled daylight-only behavior is in
`03842a0b1:Engine/Graphics/Outdoor.cpp`, `UpdateSunlightVectors`.

Tests: a real Rest-dialog wait through the night checks every recorded 5:00
frame and the following 5:01 update; separate night-cache and daytime vector
controls cover representative hours.

### Collision pressure plates

The indoor collision result was discarded after upstream `5284aecf8` fixed
a floor-lift retrigger. MM7 now reports only non-floor collision plates and
runs their last event once at the end of the movement frame. Floors and
walkable slopes remain on the preceding step-on path. MM6's collision output
and discarded-result behavior on this branch are unchanged.

Static native-behavior evidence:
`03842a0b1:Engine/Graphics/Indoor.cpp`, lines 5661, 5686, 5699 and 5764,
feeds collision plate events into the movement frame's event dispatcher.
Claude's MM6 precedent `f068fd65f` separates floor and collision events for
the same upstream regression. Its code was reviewed read-only and adapted
with an explicit MM7 boundary.

A read-only parse of the shipped indoor base records found non-floor plate
flags in several maps. Flag inventory does not imply collision reachability:
some authored faces are ethereal. The initial Dragon Caves fixture was
replaced after that check with Lincoln's collidable wall plate and its
explicit authored map-variable prerequisite. It exercises actual forward
input, door movement and traversal. A synthetic in-memory ceiling/floor
fixture checks collision output classification and restores the exact face
attributes and events afterward. No synthetic event is dispatched.
Required integration controls include `Issues.Issue2244`, `Issue2244b` and
`Issue1290d`; their lift/floor behavior must remain intact.

### Monster Haste and Day of Protection: evidence boundary

No effect was invented. Current `Actor.cpp` writes both buffs and reads them
for recast admission, while recovery consumers in `Actor.cpp` and
`TurnEngine.cpp` read Slow and the resistance consumer reads Hour of Power.
The earliest decompiled source `03842a0b1:Engine/Objects/Actor.cpp` and
`Engine/TurnEngine/TurnEngine.cpp` has the same pattern. The cached GrayFace
MM7 patch review found no corresponding monster-effect correction.

This is stronger historical-source corroboration than the earlier current-
consumer-only finding, but it is not a trace of the owner's native executable.
Haste multipliers, stacking and turn-based timing, or substituting Day of
Protection in the resistance consumer, require original-executable evidence
before changing them. The audit retains that named semantic uncertainty.

## Verification and ownership

Changed source and new test C++ lint pass. `git diff --check` passes.
No lane build or game process ran. The parent owns failure-before/pass-after
verification, focused lift/floor controls and MM6 controls before integration.
This handoff makes no passing runtime, full-suite or campaign claim.

Owned source: `src/Engine/Graphics/Outdoor.cpp`, `Indoor.cpp`,
`Collisions.{h,cpp}`. New test: `GameTests_MM7EnvironmentAudit.cpp`, with
CMake registration. No Actor, Character, Item, Conditions, Engine, Atlas,
MM6 checkout, installed app, owner profile or save changes. No checkpoint
pair added. Private data, detailed inventories and raw outputs stay local.
