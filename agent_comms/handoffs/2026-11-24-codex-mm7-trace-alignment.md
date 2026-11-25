# MM7 retaliation trace alignment — 2026-11-24

Branch `codex/mm7-audit-traces`, based on `d2834a25d`.
Trace expectations: `9fe6d7869`. No runtime source change.

## Causal comparison

The full default sweep exposed RNG desynchronization in `Issues.Issue1051`
and `Issues.Issue1068`. Neither failure reached its independent assertion.
Under an exclusive central-build lease, only `Actor::_SelectTarget`'s
candidate-ID choice was temporarily changed back to zero. Both original
trace tests then passed (2/2). Restoring the corrected candidate index and
rebuilding reproduced both original RNG desynchronizations. The rest of the
runtime and all trace/save fixtures stayed unchanged during the comparison.
This isolates the corrected retaliation target as the cause of the new AI
random-call cadence; it does not indicate a collision or Learning regression.

## Bounded expectation adaptation

The existing Release MM7 helper retraced temporary copies using explicit
headless execution, private read-only game data and disposable user profiles.
Two independent retraces from the original public fixtures were byte-identical.
Recursive comparison restricts the delivered diff to numeric RNG checkpoints:
642 paint-event `randomState` values in Issue1051; the after-load RNG value and
29 paint-event values in Issue1068. No input event, event timing, configuration,
save-file-size declaration, start/end game state or descriptive string changed.
No new asset content or raw diagnostics enter Git.

`GameTests_1000.cpp` is unchanged. Issue1051 still checks the original 15ms
frame setting and plays the high-frame-rate collision scenario. Issue1068
still checks the original exact experience arrays, a gain of 446 XP for
every character with the Scholar bonus and no learned Learning skill.
Random, timing and game-state trace checks remain enabled in the final tests.
No paired `.mm7` save fixture was edited; source and temporary-copy fingerprints
were verified against the initial manifest after retracing and strict replay.

## Verification

All builds used the existing central GameTest tree through the global
`enroth-build` throttle; no extra build tree was created.

- Old candidate-ID choice with original expectations: both tests pass (2/2).
- Corrected candidate-ID choice with original expectations: both reproduce
  their original RNG failures (2/2 expected failures).
- Corrected candidate-ID choice with aligned expectations: both strict tests
  pass (2/2), including their original independent assertions.
- A second fresh GameTest process repeats both strict tests and all four
  `MM7ActorAudit` cases: 6/6 pass.
- Two fresh-profile Release retraces from the original files produce identical
  JSON outputs, with unchanged source and copied save bytes.
- `git diff --check` passes.

The strict command uses `build/test/Bin/GameTest/OpenEnroth_GameTest` with
`--game=mm7 --headless`, explicit private `--data-path`, `--test-path=test/Data`,
`--log-level=critical` and `--gtest_filter=Issues.Issue1051:Issues.Issue1068`.
The second process adds `:MM7ActorAudit.*` to that filter. Raw logs, manifests
and temporary candidates remain ignored under
`local-game-data/mm7/audit-2026-11-24/trace-alignment/` in the main checkout.

Main Actor/JSON files were restored exactly to its HEAD before returning the
exclusive lease. The central binary remains built with the corrected runtime
source. This branch is clean and frozen for integration. No visible game,
installed app, owner profile, owner save or MM6 checkout was changed. The
parent owns the remaining broad gates and final audit claims.
