# MM7 condition clearing and upstream risk triage

## Scope and commits

- Base: `26a95655a`; lane: `codex/mm7-audit-condition-clearing` in the protected reused checkout.
- Exactly three behavior thrusts: potion cure, event/scripting clears, defeat/respawn.
- Regression-first: `87bb17b50`; separate repair: `8656b614e`.
- Source ownership: `Character.{h,cpp}`, `EvtVariables.cpp`, `GameBindings.cpp`, `Game.cpp`.
- Tests: new `GameTests_MM7ConditionClearing.cpp`; CMake adds it and private `sol2::sol2`/`libluajit` header dependencies.
- No lane builds, game runs, app replacements, profile activity or save changes. Parent owns central verification.

## Defect and repair

`Character::SetCondition(Zombie)` saves the original face/voice and loads the zombie portrait. The existing
`ResetCondition(Zombie)` reverses those effects, but several clearing paths directly reset the condition timestamps.
That loses the flag while retaining the zombie face, voice and loaded portrait.

The new `ResetAllConditions` restores Zombie appearance **before** clearing timestamps, and only for MM7. Other
titles perform the same raw timestamp reset as before. Callers are Divine Restoration, Set/Add MajorCondition,
Lua clear-all, and the MM7 defeat loop. Lua single-condition clearing uses `ResetCondition` only for MM7.

Divine Restoration still preserves Dead/Petrified/Eradicated timestamps. Divine Intervention's existing MM7 Zombie
exclusion, Reanimate's intentional Zombie application, temple rules, Lich promotion, initialization and save loading
remain unchanged. This repairs newly executed clearing paths; it does not infer or migrate already corrupted
saved appearances whose Zombie flag was previously lost. No native-parity claim is made for this intended-rule repair.

## Verification

Parent reports the regression-only central build at `14ca3f41f` compiled cleanly. All seven new cases failed on
face/voice/live-portrait restoration; their other clearing, terminal-condition preservation and defeat assertions passed.
That is the failure-before proof, not a claimed successful audit gate.

Parent subsequently verified the exact repair `8656b614e`: all seven new cases plus the two existing
Divine Restoration/Divine Intervention controls passed (9/9). All four separate-process MM6 controls passed,
and changed C++ lint passed. No runtime changes beyond the committed repair were included. The baseline XML
confirms all seven failures were specifically appearance assertions; clearing, terminal-condition and defeat
assertions passed before the repair. Private logs remain under the ignored audit root as `condition-clearing-*`.

The broader gates and Release candidate rebuild remain pending this new runtime and the parent's independent
wand-acceptance/capture work. These focused results do not supersede those pending gates. Suggested focused filter:

```
MM7ConditionClearing.*:MM7Combat.DivineRestorationClearsTargetConditions:MM7Combat.DivineInterventionPreservesZombie:Issues.Issue2777*:MM7LichPromotion.*
```

The new tests use actual potion use, actual Set/Add event functions, exposed Lua clear-single/clear-all bindings,
and the real bounded defeat/respawn loop. They check original face/voice plus the live portrait resource, not merely
the Zombie flag. Potion checks include all four default party appearances. Death is a fixture, not a live combat claim.
The Lua binding fixture lives until process teardown because `GameBindings` owns a shared process-global query cache;
destroying a temporary binding mid-suite could invalidate the engine's cache. No production testing hook was added.

## Upstream issue dispositions, checked 2026-11-24

These are public primary-source checks plus current local source/tests, not new gameplay results.

- [#2867](https://github.com/OpenEnroth/OpenEnroth/issues/2867) is closed upstream. Its closure does not establish
  fork coverage: the direct-reset callers above remained in this fork and the new central regressions demonstrated them.
- [#2068](https://github.com/OpenEnroth/OpenEnroth/issues/2068) remains open. The linked assertion adjustment
  `abf115b9f` is inherited in `Party::setHoldingItem`, but the reporter still saw failures afterward. The suspected
  related [#2124](https://github.com/OpenEnroth/OpenEnroth/issues/2124) is closed by inherited `956183149` and
  `Issues.Issue2124_1283`; it concerns expired book-button pointers and is not proof that arbitrary inventory management
  is covered. `Issue2061` covers a border click, `Issue2066` invalid placement. No dedicated #2068 reproduction exists.
  A bounded input-driven item move/equip/unequip and edge-click packet with conservation checks is justified; no
  speculative inventory fix is justified from the report alone.
- [#1560](https://github.com/OpenEnroth/OpenEnroth/issues/1560) remains open as a data issue, but maintainers explicitly
  reported the crash fixed in October 2024. The remaining report concerns missing animation data for a localized
  Haunted Mansion portrait. Current `BLVFace::SetTexture` disables animation when the named sequence is absent and
  falls back to a static bitmap. The historic bounds-check commit exists in history, but current `animationFrame`
  does not have that guard; do not claim malformed animation tables generally safe. `Prs.Pr1440` covers valid frame
  timing, while Knight and painting tests cover other Mansion behavior. Missing-sequence fallback and a hidden
  portrait-facing check are the narrow remaining acceptance cases; do not label this an unfixed generic entry crash.
- [#2276](https://github.com/OpenEnroth/OpenEnroth/issues/2276) remains open and unconfirmed upstream; the latest
  maintainer request asks whether it still reproduces. The reported trigger is stepping into the trapped-floor
  doorway near circular bookcases. `MM7TempleOfMoon.PhysicalContestItemRoute` teleports to interactions;
  `Issues.Issue355_2520` stays at one position while exercising live trap projectiles. Neither proves the crossing.
  Identify the real doorway privately, then walk onto/across its authored plate and assert new floor contact, actual
  trap activity and continued movement; repeat with jump/landing. If the precise doorway cannot be established,
  label any broader authored-floor test as coverage rather than the reporter's exact reproduction. The inherited
  #2520 projectile repair is not established as a #2276 fix.

## Other historical list corrections

The earlier audit's issue list is not a current defect count. Primary upstream metadata shows #2982 closed as
AllMagic debug behavior and #1485 closed; neither establishes a normal bow/regen defect. #1808 is closed and has
`Issues.Issue1808` plus physical vase pickup/consumption coverage locally. #2778 is still open upstream but has
the fork's repeated-movie repair and `MM7ColonyZod` original/patched-shape controls.

#2470's late-save missing vase is not settled by a fresh-game pickup test. #1829's V-to-IX wrong arrival side is not
settled by the all-barrow test's destination-map assertion. #2278 is repeatable niche scroll acquisition and its
map-leave cleanup, not cast admission/cancellation. Upstream identifies that as inherited behavior.

The other named historical reports remain open upstream: #2502, #1463, #2770, #2763, #2786, #2071, #920/#2003,
#1530, #682, #586, #1917, #1918, #843, #2268, #2232, #1246 and #496. Metadata alone does not confirm present fork
failure, intended behavior, severity, or native divergence. In particular #586 is a confirmation/QOL request and
#2268 is a debated inherited loot exploit. Preserve bounded issue-linked dispositions instead of claiming every open
report is a demonstrated blocker. No source repair in those areas was attempted in this lane.

Private geometry, logs, raw captures, owner saves and assets remain outside Git. The parent owns final wiki/report
reconciliation and broad gate decisions.

## Final lane disposition

The three assigned behavior thrusts are complete and the lane is frozen for the parent's verified consolidation.
The parent ran all builds/tests; this lane performed no game runs, builds, installed-app actions or save writes.
