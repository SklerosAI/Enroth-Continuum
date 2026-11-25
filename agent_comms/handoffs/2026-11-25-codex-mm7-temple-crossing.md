# MM7 authored Temple trap traversal acceptance

## Scope

Lane `codex/mm7-audit-temple-crossing`, base `7df82f438`, reused protected checkout. Exactly three thrusts:
walking, jumping/landing, and normal headless plus hidden OpenGL verification. No production runtime changes.

- Test draft: `1aa03406b`; capture-state/nonblank guards: `88ab4bac0`.
- Explicit hidden-filter admission: `f6c8dc637`.
- Owned files: `GameTests_MM7TempleOfMoon.cpp`, the two exact MM7 capture-filter comparisons in `GameTestMain.cpp`,
  this handoff and the lane claim. No CMake change or new build/worktree.

## Behavior and evidence limits

Fresh owned Temple data contains no pressure-plate faces in either base or initial delta. Its fire trap is an
authored timer with two opposite Fire Bolt casts. The new tests preserve that timer and all map/physics data.
They never invoke the trap event, change collision attributes, alter jump strength or directly assign velocity.

`WalkingAcrossTimedTrapRemainsMobile` walks up the authored stairs through changing runtime-selected floors,
waits for naturally timed projectile/HP damage at the lane, and then proves further movement. The second case,
`JumpingAcrossTimedTrapLandsAndRemainsMobile`, proves an actual rising/airborne interval, grounding, movement
after landing, natural damage in a separately labeled grounded phase, and further movement afterward.

Placement and deterministic timing/RNG are fixtures. Actors are disabled to isolate this trap; damage remains
enabled and the normal party health is retained. Frame time must be positive after settling. Floor indices come
from runtime queries, never the render-populated `faceId` field. Every loop is bounded.

This expands acceptance around upstream #2276; it does not establish the reporter's exact location or reproduce
the original crash. The report supplies no save or exact coordinates. The existing contest route teleports to
interactions; the old `Issue355_2520` trap trace is stationary. Neither previously covered this traversal.

## Central verification

Parent central compilation succeeded. The normal `--headless` packet passed 4/4:

- `MM7TempleOfMoon.PhysicalContestItemRoute`
- `MM7TempleOfMoon.WalkingAcrossTimedTrapRemainsMobile`
- `MM7TempleOfMoon.JumpingAcrossTimedTrapLandsAndRemainsMobile`
- `Issues.Issue355_2520`

No fixture calibration or runtime repair was needed. Private XML/logs/command are under the ignored audit's
`temple-floor-review/` directory. Production runtime remains the accepted `c78514742` repair set.

The initial hidden invocation was rejected by the preexisting exact-filter admission guard before game startup.
That was a harness admission failure, not a traversal failure, and produced no image or game window. The parent
authorized adding only the two exact regular Temple names to MM7's hidden capture allowlist, in a separate
test-only commit. Disabled-test opt-in, title locking, focus/grab guards and profile safeguards remain unchanged.

After the parent rebuilt the harness, both cases passed independently with hidden OpenGL (2/2) and their images
were inspected. Each ran alone with `--offscreen-gl --gtest_also_run_disabled_tests` and its exact filter. Optional
`MM7_TEMPLE_CROSSING_CAPTURE_PATH` must pass the existing normalized temporary PNG validation. Capture asserts
an already-playing game, a hidden non-grabbing real renderer, and a nonblank 640x480 frame. It cannot repair a
failed traversal's game state. Both runs passed movement, natural projectile/HP damage, landing/resumed-motion
and hidden/non-grabbing/nonblank capture assertions. No visible, audible, installed-app or campaign acceptance
is implied. The parent owns any additional CLI negative-admission checks; this handoff does not claim them.

The private progress images are `12-temple-walking.png` and `13-temple-jump.png`; adjacent logs and
`temple-crossing-captures.json` retain commands, hashes and mode boundaries. Both 640x480 images show a clear
blue/violet-lit Temple wall and torch, a stone foreground and complete HUD/minimap/party portraits. These are final
grounded endpoint frames, not images of the airborne interval or a projectile impact. The runtime assertions
provide that behavioral evidence. Neither image identifies the reporter's exact location.

No lane build or lane gameplay run was made. The subagent ran the two central hidden processes sequentially
under the parent's lease, with null/dummy audio, normalized temporary output paths and fresh RAMFS profiles.
No GameTest process remained when the lease was explicitly returned; the parent's two temporarily applied test
files were unchanged. There were no source, save, profile or installed-app mutations by the subagent in main.

This packet adds acceptance coverage and does not increase the production repair count. All three assigned
thrusts are complete, the lane is frozen for parent consolidation, and no runtime repair is proposed. Private map
geometry, raw logs and original-content images stay ignored; the parent owns public wiki and audit reconciliation.
