# MM7 cast admission and armor handoff — 2026-11-24

Branch: `codex/mm7-audit-combat`, based on `d591c09d7`.
Tests: `6c0fca088`, with reference reset `d8004ee84`.
Implementation: `e4ca9761c`. Deferred-message and pending-replacement coverage:
`7ca0a1334`. Exit regressions: `a7c870e35`, `40149c3a4`, `c89402fdc`.
Canceled-target queue cleanup: `ddd78d7cf`.

## Three completed implementation thrusts

1. MM7 character hit checks read Hour of Power's own armor power, retaining
   maximum selection with Stoneskin. This agrees with the existing
   actor-versus-actor consumer. MM6 retains its preceding behavior.
2. `pushSpellOrRangedAttack` returns queue admission success. MM7 scrolls
   return their source item when a wait/movement stage or a full queue refuses
   admission. Existing callers may ignore the result. The refund applies to
   immediate item-target use and the deferred portrait-use message through the
   shared scroll entry point. Further exit inspection found an orphan cast:
   closing canceled MM7 targeting refunded its source and destroyed its window
   while leaving the queue slot pending. The fix releases that slot only while
   targeting flags remain set. Completed target selections still resolve;
   the inventory screen retains its preceding two-step Escape behavior.
3. MM7 wands spend charges and destroy their exhausted source only after
   successful queue admission. Successfully admitted casts retain their
   preceding charge timing, including subsequent effect failures.

The new `MM7CastAdmission` suite checks deterministic Hour of Power/Stoneskin
armor equivalence with different Shield powers and melee/range modifiers;
actor-target, item-target and non-targeted scroll rejection at all three
queue boundaries; real item-use rejection; last-charge wand preservation;
and successful wand single-charge spending. Additional controls execute the
real deferred scroll-use message after queue admission changes, and replace
a pending targeted scroll while preserving both source items exactly once.
The exit regressions cover paused Attack/Pass keys retaining targeting,
queued Attack cancellation, actual Control-click Steal cancellation, all three
scroll target kinds escaping without orphan casts, the inventory two-step
Escape branch and successful clicked-character resolution. Source inspection
shows ordinary Attack/Pass keys are ignored while targeted UI pauses the
game; their action handlers already refund when reached. No new consumption
bug was found in those handlers. The orphan queue state is observable through
`hasPendingSpellCastForSave`, but that helper currently gates MM6 saves only;
this work does not claim an observed MM7 save refusal.

## Verification and boundaries

`git diff --check` and changed-file C++ lint passed in the lane. No builds or game processes ran here:
central integration owns the before/after build and runtime verification.
Run `MM7CastAdmission.*`, `MM7Scrolls.*`, relevant spell/wand controls and
changed-file lint there, then the integrated milestone gates. The tests were
committed separately so baseline failures can be recorded before applying the
implementation. This handoff records implementation, not a passing test claim.

Changed code: `src/Application/Game.cpp`, `src/Engine/Objects/Character.cpp`,
`src/Engine/Spells/CastSpellInfo.{h,cpp}`. New test:
`test/Bin/GameTest/GameTests_MM7CastAdmission.cpp`, registered in its
`CMakeLists.txt`. No Actor code changed.
No checkpoint pairs were added. No installed app, profile, save or private
asset was touched. Public source and synthetic test fixtures only.
