# MM7 trace alignment lane — 2026-11-24

Branch `codex/mm7-audit-traces`, based on `d2834a25d`.
Three thrusts: isolated retaliation-ID causal comparison; align the two
existing public trace expectation files while preserving their independent
assertions; repeat stability, unchanged-save checks and handoff.

Only tracked delivery files are `test/Data/issue_1051.json`,
`test/Data/issue_1068.json`, this claim and its handoff. Do not change the
paired save fixtures or `GameTests_1000.cpp`. Preserve Issue1051's 15ms frame
assertion and Issue1068's exact +446 XP per character assertion. No net runtime
change. Parent has granted an exclusive central build/verification lease;
main temporary writes are limited to Actor.cpp's candidate-ID line and these
two trace JSON files, restored to HEAD when the lease returns. Use the global
build throttle, disposable profiles and ignored private diagnostics. No
visible app, installed bundle, owner profile or save activity.
