# MM7 actor audit handoff — 2026-11-24

Lane: `codex/mm7-audit-rules`, based on `d591c09d7`.
Three allocated thrusts are complete: retaliation index correction, indoor
summon height correction, and read-only monster-buff evidence review.

## Commits and ownership

- `fc79c15d3`: claim plus four `MM7ActorAudit.*` tests and CMake registration.
- `6b4cb79e4`: MM7-only corrections in `src/Engine/Objects/Actor.cpp`.
- This handoff records the evidence boundary; no other files are owned.

The tests must first run with the test-only commit, then with the repair, in
the parent's central build. This lane ran no builds or game processes and
consumed no build slot. `git diff --check` passed. Compilation, expected
failure, fixed results and other-title controls are pending parent validation.

## Regressions and controls

Retaliation tests use friendly actors and distinct nonzero groups. They
require retaliation against a nonzero-index attacker and against actor zero
when another actor is nearer. Controls reject same-group and inactive
attackers. MM7 uses the loop candidate's actor ID; MM6 retains its old zero.

Summon tests find real flat floors dynamically, without private coordinates.
The regression selects a floor more than 1024 units from legacy Z=64;
controls cover an ordinary floor and a position outside the level. A spawned
minion must retain the summoner's height, sector, group and summoner ID. MM7
queries and compares the summoner's actual Z; MM6 retains the legacy radius.
No save/checkpoint pair was added.

## Monster Haste and Day of Protection review

Current source confirms the two buffs have no gameplay consumers. Haste is
applied in `Actor::AI_SpellAttack` and read only for recast admission in
`Actor::ActorSpellUntargeted`. Day of Protection follows the same pattern.
UI names and buff-to-spell mappings are descriptive, not effect consumers.

`Actor::CalcMagicalDamageToActor` reads Hour of Power when choosing the six
elemental/body/mind resistance bonuses. This is a separate suspicious mapping
which requires original-behavior evidence, not enough reason to substitute
Day of Protection by assumption. Haste requires checking the native recovery
calculation in both combat modes before adding a multiplier.

The earlier private audit contains a static consumer finding, not a native
executable result or runtime proof of the intended effect. No stronger local
evidence was located in the reviewed prior notes. No monster-buff semantics
were changed. Those questions remain open in the final audit.

## Remaining acceptance

Parent should build and run `MM7ActorAudit.*`, recording test-only failure
before the fix and all fixed/control results afterward. Dynamic indoor floor
selection is deliberately asserted; lack of a qualifying fixture is a setup
failure, not a skip or gameplay pass. Run MM6 controls and the planned MM7
milestone suite centrally before accepting the shared-file changes.

The branch is ready for parent integration and retirement after validation.
No ignored files, private assets, logs or build outputs were created here.
All published material is source behavior and high-level test intent.

## Verified central results — 2026-11-24 follow-up

This section supersedes the pending compilation/focused-test statements above.
The parent reported its central fixed-source run at `ceb7eb0cb`: all **23
focused tests passed**, comprising 18 new audit cases across the actor,
consumable admission and event suites plus five existing MM7 scroll tests.
This includes all four `MM7ActorAudit.*` cases. The lane itself still ran no
builds or game processes.

The initial fixture needed corrections: `pActors` is a deque, the summon
monster field stores the enum's underlying value, and indoor map loads need
valid public test anchors. Follow-ups `68c23fcc0`, `e588c1963`, `f350adae6`
and `42c247590` correct the fixtures. No production workaround was used.

The initial high-floor selection was insufficient: in a multilevel sector,
`BLV_GetFloorLevel` can choose an accepted lower floor when queried at Z=64.
The corrected regression now explicitly requires the legacy query to reject
while the actual-height query is valid and within two units of the source
floor. It searches from existing public campaign anchors in Castle Gloaming,
Castle Lambent and Colony Zod. This supersedes the earlier source-height-only
criterion in the regression description above.

With the corrected tests and Actor.cpp still unchanged, the parent observed
18 cases run, 16 passing and two expected failures: retaliation selected the
wrong target, and the valid indoor summon left one actor instead of two.
After the actor repair was applied, both failures passed in the 23-test
focused run at `ceb7eb0cb`. The two other actor cases pass as controls.

The parent subsequently confirmed all four MM6 controls passed, each in a
fresh process: startup/chest guard, first-map monster spells, archer, and
Goblin King. The broad MM7 unit/game suite, full campaign chains, installed app and graphical
acceptance are not established by this focused run. Monster Haste and Day of
Protection remain research questions with no semantic change in this lane.
