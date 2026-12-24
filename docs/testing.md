# Testing

This page covers how tests are built, run and filtered for MM6, MM7 and the MM8 foundation: unit and game tests, tapes, data-path env vars,
hidden frame captures, the gate runners in `tools/` and playtest recording.

## Rules live elsewhere

How to write a test is not repeated here:

- [HACKING.md](../HACKING.md#testing) covers the upstream test framework, traces and retracing.
- [.claude/CLAUDE.md](../.claude/CLAUDE.md) covers the rules for game tests: act through input, tick minimally, observe
  through tapes, name the test after its issue, and revert the fix to watch the test fail.

## Targets

### Required regression cadence

Use [tools/test_policy.py](../tools/test_policy.py) for local regular C++ unit and game regression rounds.
Keep a private plan with the Git base before the whole unaccepted batch. The guard validates affected-title
coverage, shared controls and source, binary, data and setting identity before running or reusing checks.
Never invoke broad `Run_*` targets or regular binaries directly to bypass it. The targets below describe framework
capabilities. Existing specialized hidden-capture runners retain their own admission and resource checks.

Shared renderer changes require `Prs.Pr2354`, `Prs.Pr2956` and `Issues.Issue840`, relevant MM7 behavior and affected
MM6/MM8 checks. Full unit and affected-title suites belong to shared integration and final-candidate boundaries.
Documentation, storage and tooling checks do not trigger gameplay suites. The guard's self-tests are
[test_test_policy.py](../tools/tests/test_test_policy.py).

Batch **3–4 coherent implementation steps before each routine test round**. Keep the steps in small, reversible
commits and review/build the affected code as the batch takes shape. Do not turn each new helper, commit or document
edit into another test-suite cycle.

This policy applies to Codex, Claude, subagents and local regression runners. Choose tests from the changed runtime
paths, including indirect shared callers, rather than from the branch name or the title of the feature.
The [remaining-work plan](remaining-work-plan.md) applies this cadence to future slices and early playtests.
Its planning revision authorizes no test execution and does not change the guard's required checks.

| Change or boundary | Required checks |
| --- | --- |
| Documentation, storage inspection or tooling only | Relevant document/tool checks. No game-suite cycle. |
| Isolated title-owned implementation | Focused unit/game checks for that title. No unrelated sibling reruns. |
| Shared engine or UI batch | Three MM7 baseline controls, relevant MM7 behavior tests and targeted affected-title checks. |
| Shared-runtime integration milestone | Full unit and affected-title suites. Run affected save/transaction gates. |
| Save/world/event milestone | Fresh-process continuation and relevant campaign chains in addition to affected subsystem checks. |
| Frozen candidate or app replacement | Full unit and affected regular title suites, applicable save/campaign gates and installed acceptance. |

For the active MM8 systems objective, the owner directs full rebuild and full regression checkpoints after
**25 additional fixed checklist requirements**. Use incremental compiles and focused checks within that batch.
The status page and SSD continuation state record the current counter and next full-checkpoint trigger.

Batch **3–4 coherent implementation steps before routine test rounds**. Keep small reversible commits and build/review
as needed. A completed shorter task, actual failure or shared ABI/save consistency issue can justify an earlier
focused round. Record that reason. Do not turn each helper, commit or documentation edit into a suite cycle.

Shared changes require `Prs.Pr2354`, `Prs.Pr2956` and `Issues.Issue840`, plus coverage of the actual changed behavior.
They are a baseline, not a substitute for relevant tests. Include targeted MM6 checks when MM6 can execute the changed
path. Omitting MM6 requires an explicit reachability review, not merely an MM8 feature label. A title guard inside a
shared file does not automatically make the change title-only. Unknown shared impact is treated conservatively.

Full suites, exhaustive equipment/capture catalogues and campaign chains do not run at routine batch boundaries.
Collect full suites at the meaningful integration boundaries above. Rerun catalogues/captures when their rendering,
layout, input or equipment paths change. Do not defer every broad check until the very end of shared-core work.

Reuse passing evidence while the tested code, relevant callers, data/settings and test artifact remain applicable.
A new source/binary/data dependency, failure or acceptance gate can invalidate it. Mounting storage, reading status,
changing docs or repeating an unchanged build command does not by itself invalidate gameplay evidence. A focused
rerun does not replace missing final acceptance. Never relabel an old result as a new test run. The guard's `--reuse`
below is the only way to carry a regular-suite result into a new receipt.

### MM8 campaign checkpoint placement

The owner directs MM8 campaign coverage to follow the MM6/MM7 checkpoint approach. Reuse generic targeting and
instant placement at representative native interaction sites. Exercise real input, native script effects, item
ownership, rewards, service costs, progression and ordinary-file continuation there. A few end-to-end journeys
retain walking/travel coverage. Do not hand-script every intermediate route or duplicate quest scripts in the
runtime. Declare spatial/prerequisite fixtures and do not credit them as natural travel or acquisition.

For new catalogue and transaction matrices, initialize the game once and prepare only each row's explicit
prerequisites. The owner specifically requires combined MM8 spell learning and casting in one test. Retain separate
processes for actual persistence boundaries, rather than restarting for every spell, skill or item row.
`MM8CampaignSpellCatalogue.LearnAndCastEveryNativeSpellFromOneInitializedGame` covers all 111 usable spells in
one session, including actual book learning and racial teacher purchases. Its ordinary input commits each spell;
paid-cost, zero-cost, healing/restoration, world, inventory and control effects have explicit observations. Starting
classes, ranks, available books, targets, funds and scene placement are declared prerequisites. Innate grants and
unused cells are reported separately from learned spells. Actor observations are bounded across scene replacement.


`MM8SpellMasteryConsumers` compares every usable native spell's four cost/recovery fields with independent
original executable addresses, then exercises each supported learned mastery through spellbook and target input.
Positive-cost rows include an insufficient-SP attempt before an independent funded attempt. The matrix initializes
once and declares class, known-spell, rank, scene and nonfree-hour fixtures. It distinguishes native target
confirmation recovery from final recovery and does not infer a frame-isolated Divine Intervention debit from
its composite full restoration. The ordinary learning catalogue remains the acquisition witness.

The MM8 queue-conservation matrix uses real learned, scroll and Wand inputs with explicit first/fifth and held
owner/capacity prerequisites. Its observer supplies and immediately restores declared phase/full-queue states
at the actual consumer. Those states are not credited as natural turn progression. Successful last-charge and
empty-Wand policy controls retain separate observations. The supported monster Dispel matrix uses a declared
program because the original catalogue has no authored caster. It observes actual AI windup/completion, complete
native personal/party records, physical overlays and signed save boundaries without natural encounter credit.

`MM8NativeClassDomains` reconciles all native class/form creation fields against the selected original executable,
checks actual vital getters at three level endpoints, enumerates class/topic eligibility and exercises paid repeated
training through ordinary house input. Each matrix initializes once. Supplied class, ranks, resources and placement
are declared fixtures. These consumers contribute to accepted native catalog, growth, training and teaching requirements. Natural
prerequisite acquisition, saved cache journeys and installed play retain their own gates.

`MM8SystemsSkills`, `MM8SystemsTraining`, `MM8SystemsCombat`, `MM8SystemsEquipment`, `MM8SystemsConditions`,
`MM8SystemsMagic` and `MM8SystemsRoster` provide batched consumer matrices. Each case initializes once and declares
its row fixtures. `MM8SystemsJourney` instead uses five exact disposable-profile phases for actual file boundaries.
Its damage-protected warp continuation retains earned quest sources and native transactions. The unsaved full-party
refusal branch leaves the incoming manual/quick save endpoints unchanged before the mainline reload.
`MM8SystemsActionLedger.h` publishes unique source-bound properties only after passing actions. Acceptance counts
properties from whole passing cases, validates the input XML identities and excludes replays or setup credit.
Hidden capture filters remain exact, isolated and separate from the regular gameplay matrix.
`MM8SystemsCombat.NativeSlayingEnchantmentsUseOriginalMonsterKindsOnActualHits` exercises actual attacks for each
native slaying branch and its MM7-numbered negative control through main-hand, offhand and bow roles. The matrix
initializes once, supplies legal body/item and encounter fixtures, and conserves mana, owner HP, experience and
all fifty physical inventories. `MM8WeaponSlaying.*` separately checks original operand decoding, malformed input,
artifact role and branch precedence. These bounded controls do not establish all combat or gear combinations.
The remaining physical-consumer matrix covers legal one/two-dagger threshold endpoints, spear occupancy and
historical Unarmed masteries through actual attacks. A separate one-game wand matrix reads all original native
spell identities independently, then observes damage or control effects, charge debit, unchanged SP and unchanged
learning. Native bow identities sharing MM7 blaster numbers still deliver actual arrows. These matrices each use
one initialized game and retain their explicit prerequisites.
The native hit-boundary matrix injects the declared original RNG bound and the roll immediately below or exactly
at its threshold, then attacks through ordinary input. Natural/halved armor, native Hour of Power/Shield power,
greater Stoneskin and standalone Shield have distinct positive and negative controls. Each input observes one
hit draw, target HP, recovery, mana, owner HP, all experience and all fifty physical inventories. The exact hidden
weapon-impact filter also supports the declared defense capture mode. This is a bounded COMBAT-02 witness.

The native armor matrix initializes once and observes actual enemy windups and physical contacts for Leather,
Chain and Plate at every mastery, worn, broken and carried. Supplied native classes admit each mastery at rank ten.
Odd, even and larger representable monster-dice hits distinguish original coefficient rounding. The observer
conserves all fifty physical inventories, XP and unaffected vital owners while sharing one catalog context per
whole observation. The hidden weapon-impact filter also supports an armor inventory capture after an actual hit.
These explicit prerequisites do not prove natural acquisition or complete the remaining defense consumers.

Further one-initialization defense matrices observe ranged and incoming hit thresholds, native Fate consumption,
historical arrow-only Unarmed evasion, defensive weapon/shield AC and Dodging ownership gates. Actual Fire/Dark
contacts confirm body armor does not reduce nonphysical damage. Native acquisition ceilings and historical stored
masteries remain distinct fixtures. The hidden weapon-impact filter also admits an evasion scene after actual
arrow contact. The diagonal range matrix observes real arrow impact coordinates and checks an independent original integer
distance calculation before its expected hit result. Finite direct monster damage/effect-save consumers bind all
ten resistance channels and native immunity projection, with separate actual physical contacts. These consumers
complete the declared headless defense predicate, leaving other fixed requirements at their separate scope.

The action matrices share one initialization per coherent consumer: real-time melee/bow/Pass recovery and repeated
input, turn attack/movement phase gates and movement completion, and paused learned actor/character targeting in
both modes. Spellbook confirmation queues a cast for the next frame, so targeting observations wait for that
normal dispatch. The hidden weapon-impact filter also supports an actions capture after an actual movement step.

The participation matrices initialize once per consumer. Actual actions cover all occupied positions at sizes one
through five in both modes, with nonadjacent retained sources and full-roster conservation. Recovering inspection,
unconscious portrait refusal and long-recovery queue membership have separate observations. Explicit production
round refresh covers all six action-blocking conditions and is distinguished from naturally advanced rounds.
The fixture clears MM8's four extended skills, which the generic skill segment does not enumerate. The hidden
weapon-impact capture also supports a five-member participation scene with an unconscious ally and fifth-slot bow.

The condition/lifecycle matrices each initialize once. They cover stored condition pairs, native onset timestamps,
functional protection ownership/charges, every legal cure mastery and strict age endpoints. Actual contacts bind
Endurance/Preservation decisions and original Death-special protection. Native-catalog absence controls distinguish
unavailable Unconscious/Eradication specials from their separate public onset and actual revival witnesses.
Wake/defeat/focus cases call the real production boundary without ticking synthetic death or screen state.
Existing actual defeat journeys supply end-to-end respawn and continuation evidence.

`MM8ItemStates` checks ordinary equipment identification, breakage and functional recovery through actual
inspection, repair and re-equipping. One initialization uses native-eligible wearer, identifier and repairer
roles, with actual cursor/portrait transfers between them. Repair does not refill stored resources or Wand charges.
A separate one-game matrix checks zero-difficulty item types without learned inspection/repair skills. Unknown
flag bits remain conservation canaries. These cases do not close the remaining harmful/Relic state requirement.

`MM8EquipmentCatalog` uses one initialized game per finite matrix for native type/skill branch families at legal
class-ceiling skill endpoints, hand occupancy/mastery/Spear settings and all six ring slots. Missing native class
prerequisites are recorded separately from playable input cases. Whole item owners are checked after acceptance
and refusal. These matrices compose with existing native body/class artifact, fifth-member and registered fit/pose
controls, without duplicating the complete item template catalog or claiming natural gear acquisition.

`MM8ItemTransfers` batches actual whole-record portrait transfers and full-pack refusals across occupied sizes and
positions. It checks read-only inactive inspection, failed grid swap/boundary/overlap placement and recovery after
space is freed. Each matrix initializes once. The additional artifact acquisition case checks held-cursor ground
refusal, actual portrait transfer, later pickup and source exhaustion. Existing actual chest, paperdoll, retained
hire/dismiss/rehire and parked-map witnesses retain their separate input/file boundaries.

`MM8ItemRoles` exhausts positive/opaque entity and chest leaves, direct removed-carrier cleanup and positive-only
refusals. `MM8ItemMutations` checks complete record conservation across copy/move, native Reset, flag edits and
native weapon expiry endpoints. Each matrix initializes once. Wire fixtures and direct APIs remain distinct from
actual UI/spell and fresh-file witnesses in the item producer/effect/continuation suites. These matrices cover
storage and mutation ownership, while complete effect and transaction catalogs retain their separate requirements.

`MM8ItemCatalog.NativeTemplatesClassificationAndGenerationFamiliesUseOneInitializedGame` checks original base
and effective live item catalogs separately, including the three declared Arcomage overlays. One initialization
covers complete template/enchantment definitions, scalar classification, InitSpecial and finite native-family
choice endpoints across tiers and generation modes. It composes with the separate footprint and artifact controls.
`NativeUnmappedClubSelectorKeepsTheOriginalEmptyPoolFallbackAtEveryTreasureTier` preserves the original selector29
empty pool. The three-phase item continuation profile consumes both29 and47 after actual file restoration.

`MM8ItemLifecycle.NativeSecondGemFamilyMatchesTheOriginalGemSelectorAcrossEveryTreasureTier` compares native
selectors46/47 at every tier in both selection and forced modes. Active actor admission and both native delta
formats retain47. The exact existing `MM8ItemContinuationProfile` write/continue/verify filters also retain an
active selector47 actor and consume its restored selector through the factory. These isolated profiles supplement
the existing hardening, recharge and permanent-potion continuation. No broader profile or capture admission is added.









`MM8EarlyQuestProfile` provides four exact disposable-profile filters: `DISABLED_AcceptLetter`,
`DISABLED_DeliverLetter`, `DISABLED_TrainProgress` and `DISABLED_VerifyProgress`. They continue the accepted temple
party through an offered letter, delivery and two paid earned levels. The existing exact retained-profile hidden
capture can inspect their saves. These names add no broader arbitrary-profile or offscreen admission.

#### MM8 original campaign continuation

Run `MM8EarlyQuestProfile.DISABLED_ImportAndDeliverLetter`,
`MM8EarlyQuestProfile.DISABLED_ContinueImportedLetterReward` and
`MM8EarlyQuestProfile.DISABLED_VerifyImportedAssignment` in that order in the same fresh MM8 disposable profile, one
headless process per filter. Set `ENROTH_MM8_NATIVE_SAVE_DIR` for the writer. Its original-game fixture is a manual save with
the letter already acquired and the hand-in still open. The writer loads it through the menu, approaches the
recipient from a declared placement, turns in the letter and saves the reward in a new port slot before quitting.
The second process reloads the reward, accepts and saves the next assignment, and quits with the reward save as the
exact overwrite backup. The third reloads the assignment and confirms the repeat topic gives no second letter or reward.

Use a new disposable profile for each configuration. Run a baseline with the optional mods off, including
`ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE=0`, then repeat
with `ENROTH_MM8_MONSTER_LOOT_REROLL=1`, `ENROTH_MM8_ALL_ARTIFACTS=1` and `ENROTH_MM8_STORAGE=1` in all
three processes. Combine the latter with the separate `MM8FortuneStorageProfile` chain for direct mod transaction and
persistence coverage. Record the fixture provenance, effective flags, and exact checkpoint filters per run. The
letter checkpoint covers early quest continuation. Later original imports and the
[required mod combinations](mm8-validation-plan.md#p4-attach-required-mods-to-proven-native-owners) need their own
applicable campaign checkpoints.

#### MM8 save policy and long-session continuation

Run [the save policy audit](../tools/mm8_save_policy_ledger.py) with `--data-path` pointing to the MM8 installation and
`ENROTH_MM8_LEDGER_DIR` set to a fresh private directory outside Git. The audit checks the native executable version
and maps the live save guard predicates to refusal and retry cases or explicit dispositions. A clean private ledger
has zero unclassified rows. Game behavior is checked separately by the disposable-profile steps.

Run `MM8SaveStateProfile.DISABLED_WriteProfile`, `MM8SaveStateProfile.DISABLED_ContinueProfile` and
`MM8SaveStateProfile.DISABLED_VerifyRetainedProfile` in order. The writer checks file preservation on refusal and
retries after each state ends. The readers load and continue the retained saves in fresh processes.

Use a different profile for the long-session chain. Run the writer, continuation and reader of `MM8JourneyProfile`,
then the begin, continuation and reader of `MM8RegionalJourneyProfile`, then `MM8LongSessionProfile.DISABLED_StayNights`,
`MM8LongSessionProfile.DISABLED_ContinueStay` and `MM8LongSessionProfile.DISABLED_VerifyStay`. Run each exact filter in
its own process with the same disposable profile. The two long-session writers return to the main menu through Quit
and check that all save files survive before the harness exits the process.

### Required regular-suite guard

Agents MUST use [tools/test_policy.py](../tools/test_policy.py) for local regular C++ unit/game regression rounds.
CI checks that `AGENTS.md`, `.claude/CLAUDE.md` and `HACKING.md` require this guard and its cadence. It also rejects
obsolete broad unit/game target instructions in the HOWTO testing section.

Build the `OpenEnroth_UnitTest` and `OpenEnroth_GameTest` binaries separately. Do not invoke `Run_*` suite targets or
launch regular binaries directly to bypass the guard. Policy/tool self-tests and existing CI jobs are separate checks.

Create a private JSON plan before launching a round. `base` is the source revision before the entire unaccepted
batch, including already committed steps. Do not reset it to HEAD to hide shared changes. The guard includes staged,
unstaged, deleted, renamed and untracked paths. It conservatively treats unclassified runtime paths as shared.
Vendored libraries under `thirdparty/` and every `CMakeLists.txt` count as shared runtime code.
Add `shared_reason` when title-owned files affect shared callers indirectly. Path classification is a lower bound,
not a proof of reachability. The agent/reviewer remains responsible for the stated coverage reasons.

An isolated MM8 batch can use this shape, with the real base revision and applicable exact suite names:

```json
{
  "base": "HEAD~3",
  "title": "mm8",
  "boundary": "batch",
  "steps": ["Connect selection", "Connect input", "Check refusal"],
  "checks": [
    {"kind": "game", "title": "mm8", "filter": "MM8CharacterUI.*", "reason": "Changed character input"}
  ]
}
```

For shared work, include an MM7 selection containing the three baseline names and relevant additional tests, plus
targeted MM6 coverage. If MM6 cannot execute the change, supply a top-level `mm6_unaffected` explanation instead.
That explanation cannot exempt edits to MM6-owned paths. MM6/MM7 work can similarly review MM8 out with
`mm8_unaffected`. The active title and the MM7 shared baseline cannot be exempted. These explanations apply only
at `batch` boundaries. A shared change at a `checkpoint` or `final` boundary needs every title's full suite.
Unit checks use `kind: "unit"`
and an exact-suite filter.
Focused filters allow exact suite names and wildcard case names, without exclusions or wildcard suite names.

A selection runs in one configuration. The runner removes inherited test settings (`ENROTH_MM6_*`, `ENROTH_MM7_*`,
`ENROTH_MM8_*`, `ENROTH_MINOTAUR_*`, `ENROTH_CONTROLS_*`, `ARCOMAGE_*`, `MM6_*`, `MM7_*`, `MM8_*`, `EC_MM*_*` and the
data-path variables), then applies the selection's own `env` object. `env` accepts only names in that namespace, and
path-valued settings must be absolute. Data paths still come from the `--mm*-data` options. Run the same tests with a
mod or reference setting on and off as two selections with different `env`. Path-valued settings stay in the private
plan and receipt.

Some regular cases skip unless a setting is on, and some need it off, so one full suite cannot run every case. A full
selection lists each case it expects to skip in `expected_skips`, with the exact `Suite.Case` name, a `reason` and the
`trigger` that will enable it. Wildcards are refused and focused selections cannot skip at all. The skipped set must
match the list exactly. A case that skips without being listed fails the round, and so does a listed case that ran
or never appeared. A skip is located by the longest suffix of its recorded source path that is a tracked or changed
repository file, so binaries built in another checkout map correctly, and a skip that maps to no such file fails.
When the skipped case's test file or skip location is among the plan's changed paths, the same
case must pass in another selection of the plan with its setting on. Gated runtime code changed outside the test file
is the reviewer's to cover. Exhaustive capture and equipment catalogues stay skipped with the changed
rendering/layout/input/equipment trigger above.

```json
{"kind": "game", "title": "mm7", "full": true, "reason": "Shared commerce checkpoint",
 "expected_skips": [{"test": "MM7Promotions.DragoonCreationMasteryAndCavalierQuest",
                     "reason": "Needs the optional Dragoon class", "trigger": "Dragoon or MM7 promotion changes"}]}
```

#### MM8 optional class selections

`ENROTH_MM8_ENHANCED_MINOTAUR` and `ENROTH_MM8_DRAGOON_CLASS` are read at startup. The full MM8 selection runs with
both `0`, and the cases that need a class skip there. Two focused selections run them. With only the Minotaur option
`1`, select `MM8EnhancedMinotaur.*`, `MM8MinotaurConsumers.*`,
`MM8MasteryTeachers.EnhancedMinotaurTrainsEverySchoolRankAndNeedsTheLordOnlyForGrandmaster` and
`MM8ModCombination.EnhancedMinotaurWearsNativeGearAndEarnsTheLetterAward`. With both `1`, select `MM8Dragoon.*`,
`MM8Valkyrie.*` and
`MM8ModCombination.MinotaursDragoonsAndCustomRecruitsKeepTheirEquipmentPortraitsAndHorseshoeRewardsTogether`.
The enhanced Minotaur save chains run under [run_mm8_campaign_chain.py](#run_mm8_campaign_chainpy).

`boundary: "batch"` rejects `full: true`, whole-title filters and unrelated sibling game reruns. A short batch needs
`early_reason`. `boundary: "checkpoint"` requires full unit and affected-title regular suites with a concrete
`reason`. Use it at integration or transaction milestones. Earlier focused consistency/failure investigations use a
batch with `early_reason`. At `boundary: "final"`, the guard also requires full unit and affected-title regular
suites. Full selections use `full: true` instead of `filter`.
Every selection needs a behavior-specific `reason`. No fixed MM6/MM7 test count or percentage replaces this review.

A full **game** selection at a `checkpoint` or `final` boundary may set `shards` to an integer from 2 through 64.
The guard runs fresh processes with the same binary, full title filter, data and settings. `--jobs 1` runs them
serially. `--jobs 2` may overlap eligible shards within the global process budget described below. Unit checks,
focused selections and batch boundaries cannot request shards. For example, a check inside a checkpoint plan can be:

```json
{"kind": "game", "title": "mm6", "full": true, "shards": 4,
 "reason": "Full MM6 regular coverage across fresh processes"}
```

Before starting the engine, the guard discovers the selected tests through an unsharded machine-readable XML list
from that binary. It excludes disabled cases and preserves registration order for Google Test's native partitions.
Each shard must run its exact partition. Their disjoint union must cover every discovered regular case exactly once,
with no missing, duplicate or foreign cases. The aggregate skipped set must match `expected_skips` under the same
rules above. Discovery, every shard and the aggregate retain their proof files and hashes, with source, binary and
data fences around each phase. A failed or interrupted shard leaves incomplete evidence and cannot pass the full
selection. Receipts identify this as full regular coverage across fresh processes. It does not establish one
long-lived process, a campaign chain or installed acceptance, and it does not change the cadence or resource floors.

```sh
python3 -B tools/test_policy.py --plan "$ENROTH_ARTIFACT_ROOT/test-policy/plan.json"
python3 -B tools/test_policy.py --plan "$ENROTH_ARTIFACT_ROOT/test-policy/plan.json" --run \
    --receipt "$ENROTH_ARTIFACT_ROOT/test-policy/new-round.json"
```

Validation alone launches nothing. `--run` uses explicit filters, no inherited Google Test sharding and the standard
headless/RAM-only game admission. Only the guard supplies native shard settings for an explicit `shards` selection.
Supply title data through `--mm6-data`, `--mm7-data`, `--mm8-data` or their usual environment variables. A full
unit selection needs all three, because the unit tests that read MM6, MM7 or MM8 data skip without it. Use the SSD
wrapper and tool environment on the owner's Mac. Receipts and XML/log output stay outside public source or in an
ignored private directory.

`--jobs` accepts 1 or 2. The default is 2 on macOS and 1 elsewhere. `--jobs 1` preserves serial execution, and
parallel resource admission currently requires macOS. One coordinator owns a single global budget of at most two
regular GAME child processes, including discovery and native shards. It does not allocate two workers per title
or selection. UNIT selections run exclusively. Checks containing the required MM7 baseline finish before other
game workers start. Scheduling changes neither required coverage nor the regression cadence above.

An exclusive UNIT job may fork its own death-test helper. The current owner-local checkpoint wrapper retains all
descendant RSS and whole-group cleanup while counting scheduled test roots separately. It refuses nested GAME jobs,
unresolved unit ancestry and overlap between a UNIT root and another scheduled test root.

On POSIX hosts, the guard holds a nonblocking regular-coordinator lock in the common Git directory, shared across
worktrees. The owner's wrapper also holds the existing build and game locks for the whole round. Children inherit
the guard's process group so group pause, resume and termination reach every worker. Do not run multiple independent
coordinators, bypass locks or compile, reconfigure or edit the checked source while workers run. Specialized
profile phases, retained captures, hidden GL captures and campaign chains remain serialized under their existing
runners and locks. Their mutable files and ordered transactions are outside regular parallel admission.

The Mac scheduler admits a first game worker at 35 percent free memory and a second at 50 percent, with normal
memory pressure. It aborts proactively below the owner's 10 GiB free-disk floor, below 30 percent free memory or on
critical pressure. The 10 GiB floor is itself the safety stop, with no extra reserve above it. These margins do not
lower the owner's hard 25 percent free-memory floor or any stronger wrapper/SSD reserve. A resource refusal stops
new launches, terminates and reaps active children, and preserves failed or cancelled evidence. The requested job
count is a ceiling, not a reason to ignore resource admission.

Parallel receipts retain format 2 and add scheduling metadata for process launches, finishes, return codes,
dependencies and resource samples. Atomic checkpoints may have `status: running` while work is active. Only a
terminal receipt can donate completed passing selections through `--reuse`. Running receipts are refused, and
cancelled or incomplete selections cannot donate acceptance. Final coverage, expected skips, source/binary/data
fences and proof hashes retain the same requirements as serial execution.

Before the first selection the guard ties each test binary to the source under test. The binary must sit in a
Ninja build tree whose `CMakeCache.txt` names this checkout, or a checkout with the same runtime source identity
described under `--reuse` below. It must also be newer than every source file and header that Ninja records for it,
and none of them may be missing. `build.ninja` must be newer than every file CMake generated it from, and a Ninja dry
run of the binary's target must have no work left. A build step that was skipped or failed, or a CMake change that was
never configured, therefore refuses the round instead of testing the previous binary.

The runner refuses missing/zero tests, missing or skipped named baseline controls, nonzero exits, failures and
skips that do not match `expected_skips`. It records the plan, source fingerprint, binary hashes, a metadata digest
of every data folder and path-valued setting, and the XML/log hashes. It rechecks the source fingerprint, every
binary hash and every selection's data metadata before the first selection, after each one, fresh or reused, and
before accepting the round, and refuses the round if any of them moved. The metadata digest covers names, sizes and modification times, following symlinks. It notices ordinary
data changes, not a rewrite that keeps size and time. A passing receipt states its verdict: `all-enabled-passed`
when every case passed in at least one selection, otherwise `passed-with-declared-conditional-skips`. The receipt's
`declared_skips` keeps every declared skip with the selection it skipped in. A skipped case that passed in another
selection of the plan is marked `enabled_verified_in` and printed as enabled and verified. The rest form the
receipt's `deferred` list and print as `deferred:` with their trigger. The second verdict is not acceptance of the
deferred cases.

`--reuse RECEIPT`, repeatable, lets an identical selection stand on earlier evidence instead of running again. This is
how a round resumes after a later selection failed. A selection is reused only when an earlier entry has the same
kind, title, filter or full suite, `env` and expected skips, passed, ran the same effective Google Test filter and
the binary with the current hash against the
current runtime source identity and data metadata, and its XML and log still have their recorded hashes and still
pass under the current rules. The runtime source identity covers tracked and untracked files as Git would commit
them, except `docs/`, Markdown files and the guard itself, so committing tested content or editing documentation
keeps evidence. Anything else runs fresh and the reason is printed. Receipts written before this format are refused.
Serial runs atomically checkpoint completed selections. SIGINT/SIGTERM preserves a terminal failed receipt whose
completed selections can be reused under the same identity/hash/data checks. Running checkpoints and incomplete
selections remain ineligible. An interrupted partial shard set still reruns as a full selection.
For a sharded result, reuse also revalidates the complete ordered discovery inventory and every shard's phase
metadata, XML and log against their recorded hashes and coverage. Top-level aggregate
counts alone cannot be reused as proof.
The new receipt names the receipt and entry each reused result came from. Reuse never changes what the plan must
cover, so a missing or failing selection still fails the round. The checks catch stale and inconsistent receipts,
but a receipt and its XML rewritten together consistently would pass, because receipts carry no signature.

```sh
python3 -B tools/test_policy.py --plan "$ENROTH_ARTIFACT_ROOT/test-policy/plan.json" --run \
    --receipt "$ENROTH_ARTIFACT_ROOT/test-policy/resumed-round.json" \
    --reuse "$ENROTH_ARTIFACT_ROOT/test-policy/new-round.json"
```
Semantic coverage still requires review. Skips expected in data-free CI remain CI dispositions,
not passing local acceptance. The guard tests run independently in CI without game data.

Existing fresh-process save/profile, campaign, retrace and hidden-capture runners retain their specialized safety
and admission checks. They are not executed or certified by this regular-suite guard. Run them only at the applicable
boundary above, retain their exact receipts and review them before final acceptance. The final regular-suite verdict
alone is not a complete campaign, installation or release verdict.

Before ending a batch or merging, report completed steps, changed/shared paths, selected checks, results, deferred
checks with their trigger, and the next boundary. A handoff cannot silently turn deferred checks into completed ones.
CI/manual release jobs remain independent backstops. This policy governs local development scheduling.

Use the shared SSD compiler cache for CMake and standalone compilation. Cache probes and build validation do not
require rerunning unit/game suites when product behavior has not changed. See [build setup](build-and-dev-setup.md#shared-compiler-cache-and-allocation).

All targets are defined under [test/Bin](../test/Bin/CMakeLists.txt). `OE_TESTDATA_PATH` is `test/Data` and is passed
as `--test-path`.

| Target | Runs |
|---|---|
| `Run_UnitTest` | `OpenEnroth_UnitTest`, every unit test in one process. |
| `Run_GameTest_Headless_Parallel` | `OpenEnroth_GameTest --headless` under `thirdparty/gtest_parallel`, one process per test. |
| `Run_GameTest`, `Run_GameTest_Headless`, `Run_GameTest_Parallel` | The same binary visible or in one process. |
| `Run_RetraceTest`, `Run_RetraceTest_Headless`, `Run_RetraceTest_Parallel`, `Run_RetraceTest_Headless_Parallel` | `OpenEnroth_RetraceTest` over the traces in `test/Data`. |
| `Run_AllTests_Headless_Parallel` | Unit tests, headless parallel game tests and headless parallel retrace tests. |

The game-test targets pass no `--game`, so they run MM7 only. With no filter, an MM7 run selects `*-MM6*.*:MM8*.*`,
an MM6 run selects `MM6*.*` and MM8 selects `MM8*.*` ([GameTestMain.cpp](../test/Bin/GameTest/GameTestMain.cpp)). MM6 game tests are run by hand or by
the gate runners below.

MM7 game tests find their data through `ENROTH_CONTINUUM_MM7_PATH` or `OPENENROTH_MM7_PATH`, or `--data-path`.

## Unit tests

Unit tests are `*_ut.cpp` files in a `Tests/` folder next to the code. In `src/Engine/MM6` each test file is its own
`OBJECT` library linked into `OpenEnroth_UnitTest`. MM6 suite names start with `MM6`. To run only them:

```sh
build/test/Bin/UnitTest/OpenEnroth_UnitTest --gtest_filter='MM6*'
```

Most MM6 unit tests use synthetic bytes built in the test. Some run the production readers over the real install
through [MM6TestData](../test/Testing/Unit/MM6TestData.h), which opens the folder named by `OPENENROTH_MM6_PATH` and
exposes `games.lod`, `icons.lod`, decompressed table entries, map names and the list of active event scripts. Without
the variable these tests skip with "Set OPENENROTH_MM6_PATH to the MM6 data folder". CI has no MM6 data, so they skip
there. Tests that read `MM6.exe` (for example `MM6Executable.*`) use the same helper.

MM8 owned-data unit tests use `OPENENROTH_MM8_PATH` and
[MM8TestData](../test/Testing/Unit/MM8TestData.h) or the runtime resource providers. They cover executable rules,
map/table decoding and language/media reads without entering a live session. Missing owned data is an explicit CI
skip and must be supplied for local acceptance. The raw native-record and world-source unit controls use
`--gtest_filter='MM8CharacterRecord.*:MM8PartyRecord.*:MM8WorldSource.*'` and require no owned data themselves.
Partial runtime projection controls add `MM8CharacterSnapshot.*`, `MM8CharacterStatusSnapshot.*`,
`MM8PartyGlobals.*`, `MM8PartyContinuation.*`, `MM8PartyItemStores.*` and `MM8PartyFieldProjection.*`. They use synthetic original backing
and explicit portrait rules, cover inactive records and late refusal, and do not establish native session-save admission. Item-store controls
cover every physical stock group, retained row-zero bytes, opaque null seeds, current-owner transfers and checked
signed deadline arithmetic. Guild game controls cover all 144 restock draws and the ordinary visible shelves.
Continuation controls check motion widths, retained facet/row-zero/artifact tails, event clocks and regeneration
count boundaries. `MM8NpcState.*` checks all 551 records, canonical name rebinding without pointer repair, unsigned
groups, current owned field edits, frozen unowned fields and late refusal. A headless owned-data control binds the
complete authored NPC table and captures synthetic native-shaped backing without changing the live NPC store.
`MM8PartyBuffs.*` covers every native party-effect key, retained inactive caster provenance, nonzero overlay/power
metadata, raw flag preservation and strict runtime flag/expiry representations. `MM8OverlaySnapshot.*` covers
all 1,008 bytes, source-owned leading/tail words, Reset behavior, target PIDs, definition bounds and atomic failure.
The composed projection checks party overlay bounds without claiming complete session resource admission.
`MM8Overlays.*` exercises allocation, release versus expiry, absent/high metadata words, decoration-state isolation
and all seventeen ordinary cast metadata cases with a nonadjacent fifth caster. Membership tests cover inactive
mana/CanAct and damage sources, while native world-source controls preserve legacy occupied-slot conventions.
`MM8ItemRecord.*`, `MM8InventoryRecord.*` and `MM8ItemSnapshot.*` cover raw physical inventory preservation and
nonempty item scalar projection. Synthetic MM8 gold/potion contexts check union dispatch without MM7 numeric ranges.
`MM8InventorySnapshot.*` adds exact ordinary-inventory graph round trips, source-backed moves/transfers/removal,
current vacated metadata and refused unsupported graphs. The party projection checks all 50 inventories and late
inactive refusal. `MM8ItemLeaves.*` covers world null/marker roles, strict default-null refusal and pure generated
creation/rebinding. `MM8ChestSnapshot.*` covers all 140 physical chest owners, hidden stash records, opaque matrix
tails and late refusal. `MM8CharacterFlagsSnapshot.*` checks numeric award/player-event bit boundaries and full
record preservation. `MM8CharacterResistances.*` checks full unsigned16 banks, ten named storage pairs and the
retained unnamed pair. `MM8Resistance.*` checks native EVT writes and MM8 getters across high-bit values.
Physical EVT selectors remain no-ops, and MM6/MM7 signed storage semantics remain separate.
`MM8CharacterBuffs.*` covers all 27 personal slots, unsigned powers, raw
metadata preservation, exact cleared reset/expiry conversion and strict unknown-metadata refusal. Hammerhands keeps
its full metadata word, while the other personal slots refuse nonzero overlays. `MM8PersonalBuffs.*` exercises all
twenty buff potions through the fifth portrait, targeted spells, nonadjacent roster membership, high Hammerhands
capture and Haste's live weakness notification. The composed projection covers lifecycle states in all fifty records.
An invalid native potion cursor refuses before effects, recovery or consumption, with its original backing retained.
`MM8PartyHeader.*` distinguishes current and default dimensions, retains opaque header words and checks native widths.
`MM8CapturePreparation.*` checks signed32 boundaries, rounding/truncation, inactive beacons and unchanged source on
late refusal. `MM8CharacterPresentation.*` checks copied expression/talk bindings and exact RNG-free state restore.
`MM8CharacterBeacons.*` covers raw dormant slots, full-slot cleanup, replacement word retention, map identity and
explicit preview policy. `MM8CharacterResources.*` checks original archive order and actual portrait head/texture
bindings. Composed controls cover these groups across all fifty records. `MM8Saves.*` includes ordinary fractional
movement, fifth-caster beacon input, live preview validation, exact talk restore and native hazard intervals.
`MM8SaveEnvelope.*` checks exact no-op/equal-size paths, variable resize/insertion/removal, complete fresh ledgers,
opaque metadata and gaps, reversed physical order, empty anchors, aliases and the native entry budget.
`MM8CharacterUsage.*` checks native potion order,
raw receipt/counter bits, canonical booleans and platform counter limits. The party projection composes these groups
across inactive records too, including refusal after earlier edits. These do not activate live item producers or
establish playable save/load.

## Game tests

Game tests live in `test/Bin/GameTest/GameTests_*.cpp`. MM7 tests follow the upstream number-ranged files
(`GameTests_0000.cpp` and so on). MM6 tests are in `GameTests_MM6<Area>.cpp`, with suites named `MM6<Something>`. The
test framework is in [test/Testing/Game](../test/Testing/Game/GameTest.h): `GAME_TEST`, `TestController`,
`EngineController` and the tape recorders.

`Inventory.*` in `src/Engine/Objects/Tests/Inventory_ut.cpp` is also a GameTest family. Run it under `--game mm7`
against MM7 data because its legacy cases assert MM7 item footprints. Its explicit-geometry cases cover detached
bindings, cached footprints, MM8 table IDs and transactional native clearing. The MM8 Inn input transfer case uses
synthetic item provenance after authored recruitment. It verifies backing ownership through actual inventory and
portrait clicks, followed by dismissal/rehire, without claiming native-save import.

`MM8ItemWire.*` runs under MM8 and checks explicit actor/sprite leaves, both native delta formats and late item or
extra-metadata refusals. Its owned-data sweep round-trips native actor, sprite and chest item records without repair or generation. Live
input checks cover hero starting owners, retained by-ID destination seeds, paperdoll swap versus simple unequip,
and generated inventory-to-cursor drops through outdoor/indoor map parking. These controls exercise map parking
independently of durable save admission.

`MM8ItemLifecycle.*` has unit and MM8 GameTest cases. The units check native reset without a running engine. Game
cases cover each generator return, standard/special/artifact branches, exact random draw counts, artifact overlay
failure, current seed bytes, source-specific post-generation and actor gold/carried/death-drop owners.
`MM8ItemProducers.*` checks authored roster backing, generated overrides, fixed scripts and artifact ledgers,
guild/shop stock and actual alchemy input, including late cursor or vacant-seed refusals before publication.

### Options

[GameTestOptions.cpp](../test/Bin/GameTest/GameTestOptions.cpp) defines them. Run `OpenEnroth_GameTest --help` for the
full list.

| Option | Meaning |
|---|---|
| `--test-path PATH` | Test data folder, normally `test/Data`. Required. |
| `--game mm6\|mm7\|mm8` | Title. Defaults to `mm7`. MM8 tests default to restricted RAM-only admission. |
| `--data-path PATH` | Game data. Required for MM6/MM8 and for MM7 `--offscreen-gl`. |
| `--headless` | Null platform and null renderer. |
| `--offscreen-gl` | Hidden OpenGL window for a capture test. macOS only. |
| `--mm7-disposable-profile PATH` | Real MM7 profile for the MM7 save gates and campaign chain. Needs `--headless` and `--data-path`. |
| `--mm8-disposable-profile PATH` | Real isolated MM8 profile for the three disabled native save/reload gates below. |
| `--mm6-chain-profile PATH` | Real MM6 profile for one MM6 campaign chain chapter. Needs `--game mm6`, `--headless` and `--data-path`. |
| `--speed`, `--tracing-rng`, `--log-level`, `-v` | Playback speed, tracing RNG, logging. |

User data defaults to a RAM filesystem. `--mm7-disposable-profile` and the isolated MM8 option replace it with the
given folder. MM6 tests that write real saves send them through the MM6 save code to a native temp profile instead.

### MM6 rules

- `--game mm6` needs `--headless` or `--offscreen-gl`, never both, and an explicit `--data-path`. Env vars are not read
  for MM6 game-test data.
- An MM6 filter must name only `MM6*` suites. Anything else is refused.
- `game.startNewGame()` is not used by MM6 tests. Each MM6 test file has a static helper that makes a party on the
  creation screen with input, `startNewGameThroughInput` or `enterFirstMapFromNewGame`.
- The MM6 save tests and the campaign chain write real `.ec6` files. The MM6 save code accepts a test profile root only
  if it is an owner-only `mm6-restart-*` directory directly under the system temp folder. These tests are `DISABLED_`
  and also check an `ENROTH_MM6_*_ENABLE` variable for an exact value, which the gate runner supplies.

Run all regular MM6 game tests in one process:

```sh
build/test/Bin/GameTest/OpenEnroth_GameTest --game mm6 --headless \
    --data-path "$MM6_DATA_PATH" --test-path test/Data
```

Or one process per test, the same way `Run_GameTest_Headless_Parallel` runs MM7:

```sh
python3 thirdparty/gtest_parallel/gtest-parallel build/test/Bin/GameTest/OpenEnroth_GameTest -- \
    --game mm6 --headless --data-path "$MM6_DATA_PATH" --test-path test/Data
```

Add `--gtest_filter=MM6Houses.*` (the `=` is required) to narrow the run.

Regular MM8 game tests require `--game mm8`, explicit `--data-path "$MM8_DATA_PATH"` and `--headless`.
On macOS, isolated disabled capture tests use `--offscreen-gl` instead. Regular tests keep user data in RAM.
Only the exact disabled persistence gates below admit a native MM8 test profile. Focused recruitment
coverage uses `--gtest_filter='MM8Inn.*:MM8Recruitment.*:MM8TurnBased.*:MM8WorldSource.*'`. The authored Inn
dismiss/rehire route can capture its selected-recruit frame in a hidden OpenGL window:

```sh
MM8_OFFSCREEN_CAPTURE_PATH=/tmp/mm8-inn.png build/test/Bin/GameTest/OpenEnroth_GameTest \
    --game mm8 --offscreen-gl --data-path "$MM8_DATA_PATH" --test-path test/Data \
    --gtest_also_run_disabled_tests --gtest_filter='MM8OffscreenFrame.DISABLED_InnCapture'
```

The screenshot must use a normalized PNG path under `/tmp/` or `/private/tmp/`. It is private evidence, not a Git asset.

`MM8Arena.WallTorchesBurnWithMM7Art` needs `ENROTH_MM8_MM7_DATA` naming an original MM7 installation and skips with
that reason without it. `MM8Arena.DISABLED_WallTorchCapture` needs the same setting and writes the lit Arena hall to
`ENROTH_MM8_ARENA_TORCH_CAPTURE`.

The internal saved-world control is `MM8Saves.RestoredWorldPreservesSavedOwnersWithoutGeneration`.
It captures, stages, restores and recaptures a session entirely in RAM. `ENROTH_MM8_RESTORE_INDOOR=1` selects its
indoor variant. For a private fresh-process fixture, `ENROTH_MM8_RESTORE_WRITE` optionally writes that packet to
an explicit disposable `PROFILE/saves/SLOT.mm8` path through the title-owned atomic writer. The disabled `MM8Saves.DISABLED_FreshProcessMainMenuRestore` reads only
`ENROTH_MM8_RESTORE_READ`, with the same indoor selector. It uses a synthetic Main Menu load callback;
RAM-preview load actions stay refused. The explicit native-profile gate below uses ordinary GUI actions. Independent
`ENROTH_MM8_RESTORE_PREFLIGHT_FAULT`,
`ENROTH_MM8_RESTORE_PUBLICATION_FAULT`, `ENROTH_MM8_RESTORE_WORLD_FAULT` and
`ENROTH_MM8_RESTORE_COMPLETION_FAULT` controls exercise refusal before publication, quarantine after Party
publication, quarantine before map callbacks and cleanup of windows/messages after callback failure. These fixture paths are
private test artifacts, never installed profiles or repository content.

The session fixtures include native bounty boards and progress words, arena selection/victories, Armageddon skill/timer, high-bit
resistance storage, ring claims and inactive-character legacy Architect traits. The pre-event checkpoint checks
native reload cancellation of arena selection and the active effect without losing wins or skill.
`MM8PartyServices.*`, `MM8ForkState.*` and `MM8SessionSchema.*` cover raw preservation, complete ID bindings, late
atomic refusal, insertion-order independence and required extension pairing. Current producer packets require both
`ec8session.bin` and `ec8fork.bin`. Compatibility controls accept earlier port packets with neither owner and neutral
fork state, but reject a lone owner, unknown schema or incompatible character identity/version. Extended custom
character serialization and native-import campaign acceptance remain separate.

`MM8Bounties.*` exercises actual authored NPC offer/claim input, independent board mechanics, strict expiry,
occupied-member awards, unsigned reward counters and repeated claims. The initial death control calls
`Actor::Die` directly. `OriginalHostileActorDiesThroughAttackBeforeOneNativeClaim` instead uses a controlled
native offer, an existing hostile map actor and attack-key input. It softens that actor, strengthens/protects the
hero and explicitly prepares the five matching boards. This is bounded transaction evidence, not unmodified
campaign hunting. `MM8BountyRules.*`, `MM8PartyServices.*` and
`MM8PartyGlobals.*` cover native operands, progress storage and full-width counters.
`MM8Bounties.DISABLED_AuthoredBountyCapture` requires the exact hidden capture filter and
`MM8_BOUNTY_CAPTURE_STEM`. It writes offer, reward and already-claimed frames through the original rooms.
The capture sets a killed receipt to isolate presentation. `MM8Bounties.DISABLED_AttackHuntCapture` uses the same
stem for offer, post-combat world and reward frames, with the attack fixture described above.

`AuthoredNpcClaimAtExactDeadlineAndNextMonthGenerateOnlyOnce` and
`AuthoredNpcExpiredDeathReceiptCannotClaimThePreviousMonth` exercise calendar boundaries through the actual
provider dialogue. Calendar and killed-receipt fixtures isolate strict expiry, a single renewal draw and payout
refusal after a missed deadline. `MM8Bounties.DISABLED_MonthRolloverCapture` uses the same stem for offer,
deadline-reward and next-month frames. It is a hidden RAM-only capture, separate from the profile filters.
`MM8Maps.OwnedTownHallCommandsHaveNoDirectBaseMapBindingsOrLocalRetargets` checks original scripts and base
geometry, with other house bindings as a positive control. It checks direct face/decoration references, callback
headers, local retargets and NPC relocations. It does not execute a campaign or inspect imported/modded maps.

The exact headless bounty profile filters are `MM8BountyProfile.DISABLED_WriteProfile`,
`MM8BountyProfile.DISABLED_VerifyPendingAutosave`, `MM8BountyProfile.DISABLED_ReloadProfile` and
`MM8BountyProfile.DISABLED_VerifyRetainedProfile`. They require the existing marked disposable MM8 profile.
The writer uses an original dungeon entrance and confirmation to exercise the travel autosave, then manually
saves indoors. Provider approaches use explicit map/position fixtures. Separate processes load the pre-transition
autosave, load the manual file and claim/resave, and
verify the retained claimed state through ordinary Main Menu input. All five progress words and receipts,
independent deadlines, unsigned bounty totals, occupied awards and repeated-claim refusal are checked.
Read-only processes preserve saved bytes. The original pending manual save becomes the overwrite backup, and
the prior autosave and its backup remain unchanged. These fixtures do not establish native-import continuation.

The native-profile gates are `MM8SessionPersistence.DISABLED_WriteNativeProfile`,
`MM8SessionPersistence.DISABLED_ReloadNativeProfile` and
`MM8SessionPersistence.DISABLED_VerifyRetainedNativeProfile`. Run each in a separate process with `--game mm8`,
`--headless`, explicit `--data-path`, `--mm8-disposable-profile PATH`, `--gtest_also_run_disabled_tests` and its exact
filter. Other filters, offscreen capture and another title's profile option are refused.
With `MM8_ARCOMAGE_PROFILE_SCENARIO=champion-hand-in` set for all three processes, the same gates run the Arcomage
championship instead. The writer saves partial and eligible results, the second process hands in to Tonk, saves the
unclaimed ring in its chest and then claims it, and the third reloads both saves and checks that the chest never
offers a second ring.

The profile must be an ordinary canonical owner-only directory directly under the system temporary directory,
named `mm8-session-profile-*`. Its `.codex-mm8-disposable-profile` marker must contain exactly
`disposable-mm8-session-profile-v1` followed by a newline. Symlinks and foreign saved data are refused. The writer
starts with an empty save directory. Both readers require primary `save000.mm8`. The allowlist contains that slot,
`autosave.mm8`, `quicksave0.mm8`, `quicksave1.mm8` and their backups. Test resets preserve the disposable marker and
production `.enroth-mm8-profile` marker, and the reader retains the save directory. These are private disposable
profiles, never installed profiles or repository fixtures. The writer checks real door travel over a damaged
autosave. The trip writes a readable autosave, keeps the valid backup and moves the damaged file into
`quarantined-saves/save-0000` with its notice, and the temple chest survives the round trip. The second process
checks GUI load, loaded-session F5/F9, authored arrival dialogue and failed-write menu/receipt preservation over a
damaged `save000.mm8`. Opening the Load menu then moves that file into `quarantined-saves/save-0000` and the slot
loads from its backup. Both processes remove `quarantined-saves` after checking it, because the next process refuses
it like any other entry the allowlist doesn't name. The third process loads the retained resave through Main Menu
and checks the preserved unknown entry. See [MM8 status](mm8-status.md) for verified gate results.

`MM8SaveBoundaries.DISABLED_UnreadableSavesRefuseQuickSave`, `MM8SaveBoundaries.DISABLED_UnreadableSavesRefuseSaveMenu`
and `MM8SaveBoundaries.DISABLED_UnreadableSavesRefuseLoadMenu` are exact writer filters for the same disposable
profile, one process each. Each one saves a hero through the Save menu, makes the profile's saves folder unreadable,
then presses F5 or opens Save or Load from the game menu. The status line must name the saves folder, the game keeps
running and `save000.mm8` stays unchanged. The tests restore the folder's permissions and skip when run as root.

`MM8ModStateProfile.DISABLED_DamagedStashOrReceiptRefusesQuickLoad` and
`MM8ModStateProfile.DISABLED_FailedSaveKeepsTheOldSaveAndTheStash` are exact writer filters for the same disposable
profile, one process each, run with `ENROTH_MM8_STORAGE=1`. The first deposits an item in the stash, quick saves,
withdraws it and presses F9 over the quick save twice, once with its stash item damaged and once with its Fortune
receipt block damaged. Both refuse with a status line, the game, the stash and the file stay as they were, and the
undamaged quick save then loads the stash. The second makes the saves folder read-only and saves over `save000.mm8`
from the Save menu with a deposited item. The save refuses, the menu stays open and the file and stash are kept.
With the folder writable again the next save writes the stash and backs up the old file. It skips when run as root.

`MM8SaveBoundaries.DISABLED_QuickSaveWhileWalking` is an exact writer filter for the same disposable profile. It holds
the forward key while pressing F5 and expects an ordinary quick save.

`MM8SaveBoundaries.DISABLED_TurnBasedModeRefusesSaving` is an exact writer filter for the same disposable profile. It
presses F5 and opens Save from the game menu, once in real time and once in turn-based mode. Turn-based mode refuses
both with a status line that names it, and the Save menu never opens.

`MM8SaveBoundaries.DISABLED_ModalScreensIgnoreQuickSave` is an exact writer filter for the same disposable profile. It
opens the character screen, the quest book, the rest screen and the game menu in turn, presses F5 over each and closes
it. None of them saves or shows a save refusal, and the F5 on the game screen at the end makes one quick save.

`MM8SaveBoundaries.DISABLED_TargetedSpellRefusesQuickSave` is an exact writer filter for the same disposable profile.
It casts First Aid from the spell book and presses F5 while the spell waits for its target. The save is refused with a
status line and the spell still waits. After the spell lands on the first member, F5 makes one quick save.

`MM8Arena.DISABLED_LeavingSaysNothingAboutSaving` is an exact writer filter for the same disposable profile. It rides
into the Arena and leaves by the Arena's exit. The status line never says the Arena refuses saving, and the autosave
from the ride in stays as it was.

`MM8SaveBoundaries.DISABLED_CrashAutosaveWritesOnlyItsOwnSlot` is an exact writer filter for the same disposable
profile. It passes a test exception through `callWithCrashAutosave` four times: with the crash autosave off, on the
game screen, over the character screen and on the game screen again. Only the two on the game screen write
`crashsave.mm8`, the second replaces the first, the new game's autosave never changes and the Load menu lists
the localized warning/Autosave title. `MM7CrashAutosave.WritesOnlyItsOwnSlot` and `MM6InGameSave.CrashAutosaveWritesOnlyItsOwnSlot` do
the same in the RAM profile and in a temporary MM6 profile.

`MM8FatalCrashProfile` adds an isolated fatal-exit chain. `DISABLED_Prepare` creates one actual ordinary save.
Fresh processes load that save before `DISABLED_Abort`, `DISABLED_Terminate` or `DISABLED_FatalSignal` terminates
through the native handler. The driver expects the original fatal signal, checks all ordinary save bytes, then
runs `DISABLED_Verify` to load the new crash slot. `DISABLED_AbortWithoutCrashFix` is the explicit off control.
`DISABLED_Capture` displays the actual crash slot through hidden rendering. Only this exact profile family admits
`crashsave.mm8` and its backup at startup. No production owner profile is involved.

`BoundedCrashAction.*` uses isolated subprocess deaths for abort, termination, fatal signals, failed debug asserts,
reentry, forced-stall timeout, a crash reason blocked on a full stderr pipe and normal watcher cleanup. `MM7CrashAutosave.LoadMenuUsesTheCurrentLanguageForItsCrashSlot`
replaces the Autosave translation in an explicit in-memory localization fixture, then opens the actual Load menu.

`MM8SaveQuarantine.DISABLED_LoadMenuRetainsMalformedFilesAndUsesAValidBackup` is an exact disposable-profile
writer. One ordinary hero creates a real manual save, from which explicit truncated collision fixtures are derived.
The actual Load menu first leaves those files in place with the fix off, then moves them aside with the fix on,
retaining their exact bytes and the healthy primary. The logical backup slot remains visible and is actually loaded.
This does not establish semantic corruption classification or a repair service. The Foundation-only Atlas fixture
in `launcher/tests/quarantine/main.swift` checks acknowledgement, missing payloads, path traversal, symlink refusal,
that each game's scan returns only its own notices, that a notice for an unreadable save over 64 MiB is listed, and
the order notices are reviewed in after a game exits, using
caller-owned SSD scratch data. No private game assets or owner saves are used by that fixture.

`MM7SaveRetention.*` and `MM8SaveRetention.*` in `GameTests_SaveRetention.cpp` are regular tests.
`NativeSaveProfileForTest` moves the running game onto an owner-only native profile in the system temp folder for the
test and removes it afterwards. The tests write an unreadable crash save or quicksave, or leave a slot with only its
backup, then save through input and check the saves folder, the retained files and their notices.

`launcher/tests/save_repair/main.swift` uses a mock transport and explicit local metadata fixtures to exercise
per-save consent, replay refusal, selected-byte and destination revalidation, retained candidates, response limits,
path admission and no-overwrite collisions. It also checks the CLI's outbound arguments and environment. No real
Claude call, account, credential, private save or game asset is used. Its success is a boundary check, not evidence
that an actual damaged game can be repaired. Real CLI/provider/model behavior and native candidate validation
remain separate acceptance work.

`MM8WalkingSaveProfile.DISABLED_WriteProfile`, `MM8WalkingSaveProfile.DISABLED_ContinueProfile` and
`MM8WalkingSaveProfile.DISABLED_VerifyProfile` are exact filters for the same disposable profile, run in that order
in three processes. The writer starts with an empty saves folder. It holds the forward key and presses F5, then checks
that the quick save holds the position and time of the frame before the save, and writes `save000.mm8`. The second
process loads the quick save through the Load menu, checks position, time, gold and map, walks on and saves over
`save000.mm8`. The third process loads that save, checks it and walks on. Neither reader may change the files it
finds.

`MM8CombatSaveProfile.DISABLED_WriteProfile`, `MM8CombatSaveProfile.DISABLED_ContinueProfile` and
`MM8CombatSaveProfile.DISABLED_VerifyProfile` are exact filters for the same disposable profile, run in that order in
three processes. The writer starts with an empty saves folder. It puts a hostile monster near the party, presses the
rest key, which refuses because of the monster, then presses F5 and writes `save000.mm8` through the Save menu. The
second process loads the quick save, presses the rest key and sees the same refusal, then saves over `save000.mm8`.
The third process loads that save and sees the refusal again. Neither reader may change the files it finds.

`MM8SavePreviews.DISABLED_PanelRowsHeadersAndScrolling` is an exact headless writer filter for the same disposable
profile. It opens the empty Load panel from the Main Menu, because every new MM8 party writes an autosave before the
player gets control. It then makes ten saves through the Save panel, a quicksave and an autosave.
It checks the panel images, the visible rows and their highlight, the map, date and preview of the selected slot,
and the Up, Down and scroll bar controls of both panels. The profile keeps `save001.mm8` to `save009.mm8`
afterwards, so the save readers above refuse it.

`MM8SavePreviews.DISABLED_ScreenshotKeepsTheViewProportions` is an exact writer filter for the same disposable profile
that needs `--offscreen-gl`, because the null renderer draws every preview black. It saves through the Save panel
twice, with `fix_mm8_save_screenshots` on and off, and compares each preview in the Load panel with the view behind the
open Save panel. With the fix the preview shows the middle of the view at its own proportions. Without it the whole
view is squeezed into the preview. It writes two ordinary saves and no images.

`MM8RegisteredCreation.NativeStatAndSkillPixelsChangeOnlyTheirDisplayedOwners` clicks the native stat and skill
slots by screen coordinates. `VoiceControlsKeepTheSelectedFaceClassAndAttributes` checks independent voice input,
Default and complete bounded voice cycles for both native sexes. The existing exact creation capture filters
show the native font, portrait, image buttons and two-column skills before broader regression checks.

`MM8CreationLayout.NativeLongSkillLabelsRemainCompleteInAvailableAndSelectedSlots` checks complete wrapped labels,
column bounds and removal by clicking the second line. Its character uses native class and appearance definitions.
The exact hidden-GL filter `MM8CreationLayout.DISABLED_NativeSkillLayoutCapture` writes three full creation frames
to `MM8_NATIVE_CREATION_CAPTURE_STEM`: the native starting Knight, selected optional skills and a male Knight.
It does not install a registered-class or appearance fixture.

Creation help checks cover all stat labels and values, the actual class form, selected skills, both available-skill
pages, empty cells, read-only character state and stale resources. The exact
`MM8RegisteredCreation.DISABLED_CreationHelpCapture` filter uses hidden GL and
`MM8_CREATION_HELP_CAPTURE_STEM` to write stat, class and second-page skill frames. It compares uncovered stat-label
pixels with the screen before help opens, detecting text-batch clipping that headless observers cannot see.

`MM8CharacterTabs.StatsHelpUsesTheClassHeaderAndRejectsBlankSpace` checks the class header's inclusive edges, nearby
blank space and the separate skill-points target. The exact hidden-GL filter
`MM8CharacterTabs.DISABLED_HelpLayeringCapture` uses `MM8_CHARACTER_HELP_CAPTURE_STEM` to write stat, class, skill and
blank-space frames on the fifth member. Popup interiors must match an isolated render, uncovered labels must match
the prior frame, and a blank-space right click must leave the complete Stats panel unchanged.

`MM8Inn.*` includes read-only retained-character inspection through Inspect and a card double click. Its native
fixture distinguishes retained roster identity from occupied slot identity. Input checks cover conditions, skills,
inventory hints, biography scrolling, ordinary/racial spell pages, known spells without a learned school, Escape,
held-item preservation and unchanged original inventories and selection. Resource replacement, lost availability
and messages from an earlier record refuse further actions. These fixtures do not establish full family, custom,
imported-save or installed acceptance.

`MM8Inn.*` also walks the authored one-time offers. The Abandoned Temple's priest greets the party on every visit
until it answers, and once declined the priest waits at the Inn beside the two recruits the first map registers. A
recruit who joined from a house and was dismissed at the Inn waits there, and the house stays empty. The cave dragon
declined in its own house leaves it for the Inn, and the out05 artifact quest accepts its award in place of the
artifact before its offer opens. The exact disabled `MM8RecruitOfferProfile.DISABLED_WriteProfile` and
`MM8RecruitOfferProfile.DISABLED_VerifyProfile` run in two separate processes through the native disposable-profile
guards. The writer declines the priest, leaves the temple and saves on the island. The second process loads that
save, finds the temple silent and the priest at the Inn, hires the priest there and rewrites no save.

The exact hidden-GL filter `MM8Inn.DISABLED_RetainedInspectionCapture` uses
`MM8_RETAINED_INSPECTION_CAPTURE_STEM` to write nine frames: Stats, Skills, Inventory, Awards, Biography, its final
scroll position, Fire, Dragon Ability and its spell hint. Capture reservation must cover the whole batch.
The exact hidden-GL `MM8Spellbook.DISABLED_CaptureNativeSpellbook` filter also accepts the optional
`MM8_SPELLBOOK_CAPTURE_PAGE` canonical page name. A selected page initializes one game and writes only its
associated frames. Omitting the selector retains the complete twelve-page, sixteen-frame audit. An unknown name
refuses before game initialization. Capture reservation must cover the selected frame count.
`MM8Spellbook.RacialSpellHelpUsesTheDisplayedSchoolInsteadOfTheLegacyMagicPage` checks ordinary active-character
racial help, unchanged mana and the native 460-pixel spell-popup width.

`MM8CustomRecruits.FullPartyRefusesEveryHireUntilAMemberLeavesThenTheRecruitTakesTheFifthSlot` and
`MM8CustomRecruits.FifthSlotRecruitKeepsHerBodyThroughATempleTripAndAFifthSlotRehire` cover the full party, repeated
refusals, the fifth slot and a real door trip with an active custom recruit in ordinary headless runs.

`MM8CustomRecruits.ExternalDefinitionsHireDismissAndRehireOneRetainedBody` also inspects the dismissed custom
record before rehiring it. The ordinary `MM8CustomProfile` writer, reader and retained-resave processes preserve
a retained biography and opaque item backing. The reader inspects the inactive custom body after a fresh load,
with changed definition defaults and an inserted instance, before saving the separate custom-only occupied order.
`MM8CustomProfile.DISABLED_RefuseRemovedManifest` runs after `VerifyRetainedProfile` with the profile's whole
`mods` directory moved out, which is how a player removes the recruit file. The Load menu lists every custom slot
with its refusal.
A new game and a trip into the Abandoned Temple try to write over the custom autosave. Both are refused, the trip's
status line names the off mods, and every save file keeps its bytes. The runner then puts the same manifest back
and runs `VerifyRetainedProfile` again, which loads the untouched custom save.

`MM8RecruitVersionProfile` runs five processes on one disposable profile whose `mods/mm8/recruits.json` holds one
definition, `test.version:knight` (native class 4, portrait 0, voice 0, `equipment: "none"`), and its one instance
`test.version:alpha`. The runner swaps the manifest between steps. `DISABLED_WriteVersion1` uses version 1, named
"First Knight" at level 2. It hires the recruit at the Dagger Wound Inn and saves `save000.mm8` through the Save
menu. `DISABLED_MigrateVersion2` uses version 2, "Second Knight" at level 7 with `compatibleVersions: [1]`. It loads
the slot through the Load menu, checks the recruit kept the saved body and the files kept their bytes, then saves
over the slot and checks the new file records version 2 and `save000.mm8.bak` holds the old file.
`DISABLED_RefuseVersion3` uses version 3, "Third Knight" with `compatibleVersions: [1]`, which accepts the backup
but not the primary. The Load menu lists the slot with a refusal that names both versions. Selecting the slot shows
the refusal where the preview goes, and pressing Load leaves the menu open. `DISABLED_RefuseRemovedPack`
runs with the whole `mods` directory moved out, and the refusals name the missing definition. The runner then puts
the version 2 manifest back for `DISABLED_VerifyVersion2`, which loads the upgraded slot in a fresh process. The
three refusing and verifying steps check that no save file changed.

`MM8ClassVersionProfile` runs the same five-step shape on a class-pack profile. `mods/mm8/classes.json` holds one
form, `test.version:form` on native class 4 with Knight rules, and `mods/mm8/recruits.json` holds the version 1
definition `test.version:formknight`, "Form Knight", whose `classForm` names the current form version, and its
instance `test.version:formalpha`. `DISABLED_WriteForm1` uses form version 1, hires the recruit at the Dagger Wound
Inn and saves `save000.mm8` through the Save menu. `DISABLED_MigrateForm2` uses version 2 with
`compatibleVersions: [1]`. It checks that staging changes no packet entry except the class owner, loads through the
Load menu, saves over the slot and checks the new file records version 2 and the backup holds the old file.
`DISABLED_RefuseForm3` uses version 3 with `compatibleVersions: [1]`. `DISABLED_RefuseRemovedPack` runs with `mods`
moved out, and `DISABLED_VerifyForm2` loads the upgraded slot again.

`MM8AppearanceVersionProfile` continues the `MM8AppearanceProfile` route after `DISABLED_ExportPack` and
`DISABLED_WriteProfile`, which leave a hero saved with `test:render-face` version 2 on `test:render-model` version 3.
The runner rewrites the exported `appearances.json` in the profile before each step. `DISABLED_MigrateVersion` uses
appearance version 3 with `compatibleVersions: [2]` on model version 4 with `compatibleVersions: [3]`, loads and
saves through the menus and checks the backup. `DISABLED_RefuseVersion` uses appearance version 4 and model version
5 with the same lists, which accept the backup but not the primary. `DISABLED_RefuseRemovedPack` runs with `mods`
moved out, and `DISABLED_VerifyVersion` puts the version 3 manifest back. Each refusal step checks the named message
and that no save file changed. The exported pack is native-derived and stays in the private profile.

The exact `MM8CustomProfile.DISABLED_CaptureRetainedInspection` filter admits hidden GL with its marked disposable
profile and ordinary startup recruit manifest. `MM8_RELOADED_INSPECTION_CAPTURE_STEM` writes Stats, Inventory,
Biography and spellbook frames. It uses the loaded retained record and does not replace resources or character
state for the capture. This filter requires `--offscreen-gl`, `--mm8-disposable-profile`, explicit data and
`--gtest_also_run_disabled_tests`. Wildcards, combined filters, headless capture, absent/unmarked profiles and
another title refuse before test execution. Native imports, registered custom forms and full family acceptance
remain separate.

The exact `MM8AppearanceProfile` disabled modes exercise ordinary appearance files across processes. `WriteProfile`,
`ContinueProfile`, `VerifyRetainedProfile`, `RefuseRequiredProvider` and `RefuseRenderedFit` use the protected headless
profile route. `CaptureLoadedProfile` alone permits `--offscreen-gl` with that marked profile and writes the retained
inventory to `MM8_APPEARANCE_PROFILE_CAPTURE_PATH`. Broad, combined and wildcard filters remain refused. These
profiles permit only the bounded `mods/mm8/appearances.json` and flat ordinary PNG directory. Only the provider
refusal mode permits an absent pack. `ExportPack` stays RAM-only and exports a native-derived test pack into a new,
empty marked temporary directory given by `MM8_APPEARANCE_EXPORT_ROOT`. `MM8_APPEARANCE_PROFILE_FACE` selects its
explicit fixture variant: absent or `0` uses the Minotaur model, and `1` uses the female human model with a retained
male voice. Other values refuse. Export writes the matching native template, and each reader checks the requested
face, native sex and independent voice. These assets and saves stay private.

The same isolated command with `MM8OffscreenFrame.DISABLED_QuickReferenceCapture` captures the native five-column
quick reference. Focused input controls use `MM8CharacterUI.*`. `MM7CharacterKeys.*` checks legacy fifth-digit hireling
behavior. `MM8PartyPanel.*` checks the party panel's faces, covers, bars, gems, ring and condition masks
through its drawn quads. Capture tests are explicitly enabled one at a time and are not part of regular headless coverage.

`MM8Paperdoll.*` and `MM8CharacterSkills.*` cover the native character-record equipment layers, fifth member,
portrait-only fallbacks, jewelry targets, native skill groups, rank purchases and stale-message refusal. The exact
disabled `MM8Paperdoll.DISABLED_OffscreenCapture` accepts `MM8_PAPERDOLL_CAPTURE_STEM` and writes three private PNGs
with suffixes `-native.png`, `-unavailable.png` and `-skills.png`. The last uses an explicitly synthetic learned-skill
fixture to show all four extra MM8 skill rows. Review these hidden frames before broader UI verification.

`MM8PartyDeath.*` includes detached penalties and combat-driven defeat controls. `MM8CharacterResources.*` and
`MM8CharacterPresentation.*` cover native expression binding, including dedicated dead/eradicated images and invalid
field refusal. The exact disabled `MM8PartyDeathProfile.DISABLED_WriteProfile`,
`MM8PartyDeathProfile.DISABLED_ContinueProfile` and `MM8PartyDeathProfile.DISABLED_VerifyRetainedProfile` use an ordinary
native disposable profile and run in three separate processes per route. The private runner pins
`MM8_PARTY_DEATH_PROFILE_ROUTE` to `island` or `dungeon`. The writer saves before actual combat defeat, overwrites after
revival and checks the exact backup. The continuing reader moves and quicksaves. The retained reader preserves all slots.
`MM8PartyDeathProfile.DISABLED_LethalFrameQuicksave` is a separate exact-filter disposable-profile writer probe. It
presses F5 after real lethal damage but before defeat processing, then reloads the saved party into one revival.
`MM8PartyDeathProfile.DISABLED_CaptureRetainedProfile` uses the existing hidden OpenGL profile-capture admission and
`MM8_PARTY_DEATH_CAPTURE_PATH` to draw the reloaded quicksave without altering any saved bytes. It is not a regular-suite
case or a writer. These native profile gates do not load custom definitions. Results belong in [MM8 status](mm8-status.md).

`MM8SpecialJump.*` includes
current-sprite ownership, authentic scheduled-event execution, an explicitly synthetic face binding for Space
dispatch and malformed midflight-packet refusal. Its exact disabled `MM8SpecialJump.DISABLED_WriteProfile` and
`MM8SpecialJump.DISABLED_ReloadProfile` run in separate processes through the same native disposable-profile guards.
The writer manually saves the active flight and quicksaves; the reader loads primary `save000.mm8`, resumes motion
through ordinary release and retains a new quicksave. These gates require an ordinary profile without a custom
manifest. Source registration is separate from successful runtime verification; current results belong in
[MM8 status](mm8-status.md).

`MM8NativeBookshelves.*` clicks the shipped MM8 shelves with Fortune's Turn off. It covers the empty and lore shelves,
the two door shelves, the shared use of d09's nine-face shelf and an Uplifted Library shelf count across its real door
and a refill. The exact disabled `MM8BookshelfProfile.DISABLED_WriteProfile`, `MM8BookshelfProfile.DISABLED_ContinueProfile`
and `MM8BookshelfProfile.DISABLED_VerifyRetainedProfile` run in three separate processes through the same native
disposable-profile guards. The writer leaves two library shelf counts in the parked map and saves on Dagger Wound. The
second process loads that save, walks back into the library, uses both shelves and quicksaves. The third loads the
quicksave, finds both counts and rewrites no save.

`MM8UseCountLatches.*` clicks shipped MM8 objects that keep a use count or a once-only state. It covers the three gold
fountains, the d18 levers, the d10 crystal puzzle, the d24 gates, the d29 and d46 wall clicks, the d19 guard doors, the
d19 brazier door, the Ravenshore door that trades the four hearts, the Dagger Wound stone gates, the out13 offering, the
Abandoned Temple's light puzzle, which forgets unfinished progress on every return, and an emptied island barrel. Each
is checked on repeat clicks, and most through a real door out of the map and back. The fountains, the d18 levers, the
d24 gates and the barrel are also checked across a refill of their map. The d19 guard doors are checked a day short of
and after the guild's two-month calm-down, with the calm-down fix on and off, and on the last day before and the first
day of the guild's real refill interval, with the nights slept at the Shadowspire tavern. The exact disabled
`MM8UseCountProfile.DISABLED_WriteProfile`, `MM8UseCountProfile.DISABLED_ContinueProfile` and
`MM8UseCountProfile.DISABLED_VerifyRetainedProfile` run in three separate processes through the same native
disposable-profile guards, with monsters left in. The writer uses the Ravenshore fountain once, starts the d10 crystal
puzzle, leaves d10 and saves in Ravenshore. The second process loads that save, takes the fountain's last payout, moves
the puzzle on and quicksaves. The third loads the quicksave, finds the fountain refusing and the puzzle where it was
left, and rewrites no save. The exact disabled `MM8UseCountGateProfile.DISABLED_WriteProfile`,
`MM8UseCountGateProfile.DISABLED_ContinueProfile` and `MM8UseCountGateProfile.DISABLED_VerifyRetainedProfile` run the
d24 gate walls, which keep their state in face bits, through the same three-process shape. The writer opens two gates
and saves inside d24. The second process loads that save, swaps one gate for its rival, leaves through the dungeon's
exit and quicksaves outside. The third loads the quicksave, walks back in, finds the walls as they were left, resets
them with the first gate, and rewrites no save.

`MM8ObjectInteraction.*` stands the party in front of a d20 door, shelf, button, floor item and friendly actor and a d32
chest, 24 units of view depth on either side of MM8's 512 reach. It checks the status bar while pointing, Space and a
click at both depths, an actor in front of a shelf taking the Space, and the Dagger Wound barrel, whose click reach counts
its radius and whose Space reach doesn't. When a hall wall hides the d25 exit door, Space skips the door and a click
on the wall says "Nothing here". Space in front of the door offers to leave. The MM7 and MM8
`SpacePicksUpGoldBesideAWall` cases check that a wall also leaves another reachable target available to Space.

`MM8MovingWorld.*` rides the Plane of Earth lift down its shaft and back up from its own plate floor, and watches the
Arena's six platforms rise and sink on their timers, where a timer that fires while its platform moves leaves it alone.
It steps twice onto an Abandoned Temple plate that sprays poison at the party, and checks that the temple's light puzzle
timer stops its four moving walls where they are.

`MM8PartyMovement.*` holds each movement key for half a second on flat Shadowspire and Plane of Earth ground, with
Always Run on and off, and checks the distances and turns against MM8-Rel.exe's speeds. It jumps outdoors and indoors,
walks off an Ogre Fortress platform and the Plane of Earth's bridge, runs into a wall outdoors and indoors, runs at a
steep Shadowspire ridge and slides down it, and walks onto Dagger Wound's east teleporter pad.

`MM8FortuneChests.*` rerolls MM8 chests with Fortune's Turn on. The exact disabled
`MM8FortuneProfile.DISABLED_WriteProfile`, `MM8FortuneProfile.DISABLED_VerifyDisabledProfile`,
`MM8FortuneProfile.DISABLED_ResaveProfile`, `MM8FortuneProfile.DISABLED_ContinueProfile` and
`MM8FortuneProfile.DISABLED_VerifyRetainedProfile` run in five separate processes, in that order, through the same
native disposable-profile guards. `ENROTH_MM8_CHEST_REROLL` is `1` for every process but the disabled one, which gets
`0`, and `ENROTH_MM8_MONSTER_LOOT_REROLL` stays unset. The writer rerolls the first Dagger Wound chest once and saves it
unclaimed. The disabled process finds no Reroll button and rewrites no save. The resaving process rerolls the chest
until it shows an item that needs identification, checks that all of them are identified, because that chest ships with
the flag that identifies its loot, and saves the chest unclaimed over the first save. The continuing process does the
same rerolls from that second save, then takes the authored item and quicksaves. The last process finds the chest closed
to rerolls and rewrites no save.

Apart from the bookshelves, the trash heaps (global events 281 to 283) are the only clicked random rewards in the
shipped MM8 scripts. `MM8FortunesTurn.*` checks a pending offer from the Ravenshore heap through a trip into d09, a
refill of Ravenshore and the HUD other-loot switch, and a pending Topaz trade at the Murmurwoods tree through the
switch. The exact disabled `MM8FortuneHeapTreeProfile.DISABLED_WriteProfile`,
`MM8FortuneHeapTreeProfile.DISABLED_VerifyDisabledProfile`, `MM8FortuneHeapTreeProfile.DISABLED_ContinueProfile` and
`MM8FortuneHeapTreeProfile.DISABLED_VerifyRetainedProfile` run in four separate processes, in that order, through the
same native disposable-profile guards.
`ENROTH_MM8_MONSTER_LOOT_REROLL` is `1` for every process but the disabled one, where it stays unset. The writer leaves
a Topaz trade and a heap offer pending and saves in Ravenshore with the heap emptied. The disabled process finds both
offers kept, gets the switch prompt from the heap and from the tree, keeps a second Topaz in hand and rewrites no save.
The continuing process reopens both offers, takes each once and quicksaves. The last process finds nothing pending,
gets nothing more from the heap and rewrites no save.

`MM8FortuneStorageProfile.DISABLED_WriteProfile`, `MM8FortuneStorageProfile.DISABLED_ContinueProfile` and
`MM8FortuneStorageProfile.DISABLED_VerifyRetainedProfile` run Fortune's Turn, All Artifacts and Storage together, in
three separate processes in that order, through the same guards. `ENROTH_MM8_ALL_ARTIFACTS`, `ENROTH_MM8_STORAGE` and
`ENROTH_MM8_MONSTER_LOOT_REROLL` are `1` for every process. The writer rerolls a Dagger Wound corpse into an artifact,
takes it and stores it, leaves a second corpse's artifact offer pending, walks into the Abandoned Temple and back and
saves through the Save menu. The continuing process rerolls the pending offer, refills the island through the temple
door, takes the same artifact from a new corpse, stores it, leaves a third offer pending and saves over the first save.
The last process rerolls and takes the third offer and rewrites no save. No offer in the chain ever shows an artifact
that was already collected.
Every native artifact roll uses the sequential RNG fixture, and the refill sets the island's refill interval to zero.

`MM8Sounds.*` checks typed native interface routing and raw-ID separation. Its game cases cover donation, turn-mode,
chest/book/page input, fizzle and quit confirmation, plus a raw native-ID API control. `MM7InterfaceSounds.*` pins the
vanilla turn-mode and quit cues.
The optional-media fallbacks in `MM8Media.*` and `MM8Sounds.UndecodableBookSoundLeavesTheQuestBookWorking` swap data
files through an in-memory overlay of the data file system and restore it afterwards. They cover truncated movie
archives, missing, undecodable and cut-short room movies, missing, undecodable and cut-short map music and an
undecodable sound. `MM8Media.WaitingUntilDawnKeepsTheIslandTrackPlaying` and
`MM8Media.TheIslandTrackPausesInATavernAndPlaysOnOutside` check that a night's wait leaves the map's track alone and
that a house pauses it until the party leaves.
`MM8DungeonTravel.DoorsFromRegnaThroughItsPirateDungeonsPlayEachMapsTrack` and
`MM8BorderTravel.WalkingFromRavenshoreIntoAlvarPlaysAlvarsTrack` walk doors and a border and check each arrival's
mapstats track. `MM8DungeonTravel.TempleOfTheSunDoorLeavesMurmurwoodsTrackPlaying` walks a door whose two maps share a
track, with the harness's door movie off, and checks that the track plays on.
`MM8Ambient.MurmurwoodsCallsItsWoodpeckerAndBirdsOnTwoTimers` waits half an hour in Murmurwoods and checks the order
of the bird calls and woodpecker pecks its two script timers play.
`MM8Ambient.TempleOfTheSunHearsNoneOfMurmurwoodsForestSounds` walks into the Temple of the Sun and back and checks
that none play inside and that the timers count again from the return. Each bird is random, so both tapes only tell a
bird from the woodpecker.
The logo and intro movies are requested only once per process, at startup, after the instrumented harness has already
turned video off. Their case builds the real startup state machine at the Main Menu with video on
and checks that it passes every movie state. The script movie case pulls the Balthazar Lair lever, whose script shows
a movie between two of its effects.
Video request tapes record startup, house and fullscreen movies the game asked to show, also with video off.
`MM8Media.LairLeverMovieReturnsToTheGameWithTimeAndMusicRunning` and
`MM8Media.DragonsRevengeReturnsToDeftclawWithHisReply` turn video on and play the shipped script movies. They skip
them with Escape, Space or a click, and the lever's case also lets its movie run to the end, which takes about sixteen
seconds of real time. Both check on every frame what the player sees, whether a movie is open and whether time and
music are stopped. `MM8Media.RoomMovieStaysThroughSpaceAndAClickAndClosesWithTheHouse` checks that the same inputs
leave a house and its room movie alone, and `MM8Media.NewGameReachesTheIslandWithoutAMovie` that a new game shows no
movie. Pausing a movie by switching away from the game can't be driven, because the harness doesn't wait for messages
while a test runs.
`MM8Round52Media.MediaLedgerMatchesTheRuntime` checks that every movie, track and sound the engine and the MM8 data
tables name resolves to a shipped file, with the counts and shipped gaps of the private ledger that
`tools/mm8_media_ledger.py` writes from the data folder. Keep the ledger outside the repository.
`MM8Round52Media.EndingPlaysTheWinMovieBeforeTheCertificate` turns video on and reaches the ending. Its second case lets
the win movie run to the end, which takes about eighty-five seconds of real time.
`MM8Round52Media.DefeatShowsItsMovieAndTheRevivedPartyPlaysOn` and
`MM8Round52Media.PromotionKeepsTheRoomMovieWithoutAFullscreenMovie` cover the defeat movie and a promotion's room movie.
Sound tapes record requested playback attempts, not successful audible output. `MM8MagicGuilds.*` checks seven outdoor
guild doors and exact/insufficient book and skill payments. The exact disabled `MM8MagicGuildsProfile.DISABLED_WriteProfile`,
`MM8MagicGuildsProfile.DISABLED_ContinueProfile` and `MM8MagicGuildsProfile.DISABLED_VerifyRetainedProfile` use three separate
ordinary native disposable-profile processes. They verify independent purchased-item/gold expectations and all 144 stock
records plus one deadline for one guild. They do not cover every guild or raw opaque pack bytes/placement.
`MM8MagicGuildsProfile.DISABLED_CaptureRetainedProfile` uses the hidden native-profile capture admission with
`MM8_MAGIC_GUILD_CAPTURE_PATH`. Its pixel check requires the forced shelf prompt to replace an earlier status message,
and it preserves every retained save endpoint. `MM8BankTemple.*` and `MM8MasteryTeachers.*` cover native service input
and prerequisite/payment boundaries. `MM8MonsterSpells.*` checks the actual Paralyze-caster path
with the shared fix enabled and disabled, waiting for a native cast to finish before checking its effects.

### Look and flight bindings

`MM6KeyBindings.*`, `MM7KeyBindings.*` and `MM8KeyBindings.*` exercise the Controls entry point, page-two row
selection, rebinding, both exit routes, conflict refusal and serialized configuration reload. Each title has an
isolated disabled hidden-OpenGL capture for the Controls screen and page two. These share the existing explicit
single-filter capture admission and do not launch a visible game window.

### Map event triggers

`MM8MapTimers.*` runs synthetic periodic banks through registration, polling and callback transitions, and two
shipped timers through real doors and rest input. Dagger Wound's 10:00 greeting is checked after a temple trip through
10:00 with the timer fix on and off, and the Temple of the Sun's five-minute countdown on a second entry. The exact
disabled `MM8MapEventsProfile.DISABLED_WriteProfile` and `MM8MapEventsProfile.DISABLED_VerifyProfile` run in that
order through the disposable-profile guard, with monsters left in and no damage. The writer walks into the Abandoned
Temple, quicksaves and quick-loads there, leaves by the temple's door and saves `save000.mm8` on the island. The
second process loads the quicksave and leaves the same way. Each load runs the temple's arrival script, whose priest
greets the party, and no leave script. The door runs the leave script. Neither save may change.

### Date-bank runtime and persistence

`MM8DateRuntime.*` and `MM8DateSchedule.*` cover native registration, retained raw bytes and calendar bounds.
`MM8EvtDialect.*` covers operand decoding and source ordering. `MM8Events.DateBankRegistersInSourceOrderAndInputEnablesRetainedTimer`
uses explicit synthetic instructions for registration, pause handling, callbacks, real decoration input and map
lifetime. The shipped MM8 script census has no date instructions. The three native-profile persistence controls also
carry an enabled synthetic bank and dormant raw bytes through fresh processes. These checks do not establish
original-save import compatibility or complete campaign acceptance.

### Consolidated coverage

For a broad catalogue such as spells, items or books, prefer a sweep through one input-created party and one loaded
session when the cases can share that state. Report the current case with `SCOPED_TRACE` and verify each result before
moving on. Do not replace normal item use or casting with direct writes to the learned-spell or effect state.

Keep focused regression tests where they isolate a failure, need a different map, exercise rejection, or verify fresh
process save durability. Consolidated sweeps complement those tests. A fresh process for every catalogue entry is not
required.

Target the smallest practical set of distinct behavioral contracts. Success and rejection variants that share a
fixture can be table rows in one scenario; an edit does not require a new positive/negative pair for every line.
Retire an older case when a retained scenario demonstrably contains its assertions and relevant input/restore path.
Record that coverage mapping and preserve the bug description. Group compatible interactions under one party/map
initialization and remove redundant save/load cycles, while keeping a clean reset before persistence assertions.
Do not merge corruption/atomicity faults or fresh-process admission into an ordinary happy-path scenario.
Mechanical and lint-only changes use existing relevant tests and static/build checks; test-only consolidation uses
retained-contract checks. Neither needs a new synthetic regression for unchanged behavior.


`MM6ItemUse.AllSpellbooksAreLearnedInOneSession` begins with all 99 books across the party's inventories and learns all
99 on one character through ordinary item use in one headless session. It verifies the matching learned bit, total
learned count, book consumption and empty cursor after every book. Fixture setup grants inventory and school skills,
then clears the starting learned spells. It does not grant learned spells. Player casting admission remains a separate
check from book learning.

`MM6ConsolidatedSpells.SevenPartyBuffsShareOneSession` casts seven compatible party buffs through the spellbook in
one input-created game. Earlier effects keep their power, mastery and expiration while later spells take their own
mana and recovery. The test checks the HUD draw calls, effect durations and conserved party state after each cast.
Its fixture grants the seven learned spells, Expert school skills and one initial mana pool. It never resets effects
or recovery or refills mana between casts. The focused spell regressions and the all-99 learning sweep remain.

The grouped MM6 save scenarios retain distinct first-map and multi-map boundaries. First-map monster loot
and an herb share one initialized party, save and clean-reset reload. The multi-map scenario acquires random
floor treasure, an NPC reward, a monster drop, corpse-carried loot, an event-generated weapon and a fixed floor
item before one save/reset/reload. It checks the full carried-record list and complete 28-byte native records for
every acquisition. Their expected native view includes current item flags and preserves every opaque record byte.
Legacy v5 admission remains covered by the separate Beacon and slot tests. Hive artifacts, a relic and a special
bonus share one save-only scenario. Equipped poison
resistance, post-load pickup, parked-map records, generated-NPC/RNG owners and fresh-process durability stay separate.
See [MM6 save tests](../test/Bin/GameTest/GameTests_MM6Autosave.cpp).

MM6 Master protection casts share one party while checking each resistance delta and the other resistances after
every cast. The seven-buff scenario subsumes the old repeated Expert party-buff case. MM7 event and Lua zombie
clearing routes share one party with a separate character per route; the potion appearance sweep also shares one
party. The five-recipient trumpet matrix retains event discovery, acquisition and exact once-only reward checks,
replacing the overlapping three-recipient case. See [MM6 spells](../test/Bin/GameTest/GameTests_MM6PlayerSpells.cpp),
[MM7 conditions](../test/Bin/GameTest/GameTests_MM7ConditionClearing.cpp) and
[MM7 war results](../test/Bin/GameTest/GameTests_MM7WarAlternatives.cpp).

`MM6MonsterAiAudit.*` exercises all 173 native monster variants through real-time AI and the public turn-movement
seam in an input-created session. It preserves each row's AI, maximum health and speed while supplying explicit
provocation, wounds and previous-flee fixtures. NoDamage protects the observer party during the catalogue sweep.
Separate native-map controls cover authored-friendly actors, acquisition and activation boundaries, flying pursuit,
pain flags, stationary overrides, short flee timing and integer distance rounding. These controls complement the
existing monster-family, encounter, spell and combat suites. Native table data and disassembly evidence stay private.

`MM6SkillAudit.*` checks all native and optional Minotaur class tiers against independent original-game skill
availability, Master-only caps, HP/SP growth and ordinary invested-rank costs. Creation checks cover the shared
50-point pool, class floors and caps, mandatory skills and every optional choice. Real guild and teacher controls
cover purchases, fees, each skill's distinct Master prerequisites, promotions and honorary alternatives. Equipment-only
Meditation cannot teach an unlearned skill or spend points as though its effective rank were invested.

`MM6SystemsAudit.*` exercises both Minotaur appearances beside native Cleric and Archer controls. Books, spellbook
casting, mana and recovery, condition removal, potions, rest, melee, broken weapons and bow damage use normal input
routes. Developed attributes and learnable skill ranks are explicit fixtures. These checks complement the spell
effect and campaign suites rather than establishing every possible combat or spell combination.

`MM6MinotaurEquipment.ExhaustiveLegalUiCatalogue` and
`MM7MinotaurEquipmentAudit.ExhaustiveLegalUiCatalogue` enumerate each title's populated equipment definitions on both
Minotaur bodies. They exercise permitted and rejected UI equips, all ring slots, actual removal clicks, item
conservation and hand conflicts. Armor combinations cover representative one-handed and two-handed grips. They do
not enumerate the full Cartesian product of every equipped slot. Source item rules and compatible borrowed-model
families remain invariant. Native classes supply weapon-family controls where the hybrid cannot learn a skill.

### Tapes

A tape records one value every frame while taping is on. `GAME_TEST` hands the body three recorders: `tapes`
([CommonTapeRecorder](../test/Testing/Game/CommonTapeRecorder.h)), `charTapes`
([CharacterTapeRecorder](../test/Testing/Game/CharacterTapeRecorder.h)) and `actorTapes`
([ActorTapeRecorder](../test/Testing/Game/ActorTapeRecorder.h)). `tapes.custom(lambda)` tapes anything else. Nothing is
recorded until `test.startTaping()`. Compare whole tapes with `EXPECT_EQ`, `EXPECT_CONTAINS` or `delta()` as
[.claude/CLAUDE.md](../.claude/CLAUDE.md) describes.

`test.prepareForNextTest()` resets trace-relevant config entries, clears the RAM profile, goes back to the main
menu, zeroes the game clock, clears the spellbook's selected spell and restarts the random number generators. A test
that sets a config value, such as a `gameplay.fix_*` flag, does so after the reset. A new game keeps the game clock, and AI and walking animations run off
it, so without the reset a test would depend on the tests that ran before it in the same process. The UI animation
clock isn't reset. Graphics settings are excluded by `EngineTraceStateAccessor` and survive between tests.
Renderer checks use a fresh config for defaults and restore each live setting they change, together with its cache.

`TestTape` inherits `Accessible`, whose `map`, `filter` and `flatten` operations eagerly materialize the values
already recorded. Derive those views after the taped actions, or observe a live source with `tapes.custom`.
A view made before `startTaping()` stays empty. Assert that a view has values before calling `back()`.

Animation clocks quantize platform time to128Hz ticks and truncate when converting back to milliseconds. A100ms
test step can miss a native100ms animation bin at its boundary. Use a smaller declared test step and sample inside
the bins against an independently pinned native timeline. Do not lower frame-count or wrap expectations.

Page-conservation checks retain empty rows and repeated text. Compare complete source entries with independently
pinned page limits, and exercise reverse navigation plus first/last-page button no-ops. `DrawnTextBounds` records the
submitted string and the union of drawn glyph cells. Its text can include an unrendered continuation, and its bounds
include transparent cell pixels. It does not report a clipped substring or nontransparent ink bounds.

### Fixtures and test data

`test/Data` holds MM7 traces (`.json`) and saves (`.mm7`) only. MM6 has no trace support. The `MM6` app refuses the
`play` and `retrace` subcommands. MM6 game tests build their state in code from a new party. The campaign chain chapters
name their fixtures, such as raised stats or teleports, in a comment at the top of the test.

The [event-trace controls](../src/Core/Trace/Tests/EventTrace_ut.cpp) cover committed platform text in the generic
event trace. Cloning preserves the exact text;
trace deserialization rebinds the event to the current window. Legacy key-only traces keep their existing representation.
Synthetic `EngineController` key helpers emit native MM8 text only while that editor owns input; raw `postEvent`
replay never invents a second text event. This trace primitive does not admit MM8 `play`/`retrace` or native-profile
deterministic trace recording. Those remain refused until a title-correct trace/save path is accepted. Passive
diagnostic journals are a separate supported path and do not establish deterministic replay admission.

## Hidden frame captures

A capture test renders real frames into a hidden window and writes PNGs, without taking focus or the mouse.
`--offscreen-gl` sets this up in [GameStarter.cpp](../src/Application/Startup/GameStarter.cpp):

- OpenGL renderer, initially 640x480 windowed, no mouse grab, not user-resizable, null audio.
- `SDL_MAC_BACKGROUND_APP=1`, so the process does not become the frontmost app.
- `OffscreenCaptureGuard` refuses showing or raising the window, cursor and mouse changes and native message boxes.

The runner admits `--offscreen-gl` only with `--gtest_also_run_disabled_tests` and an exact filter for one capture test:

| Title | Filters |
|---|---|
| MM6 | `MM6OffscreenFrame.DISABLED_` + one of the names below |
| MM7 | `MM7OffscreenFrame.DISABLED_` + `FirstOutdoorCapture`, `MapCapture` |
| MM6 | `MM6MinotaurEquipment.DISABLED_HiddenGlItemAndPortraitCatalogue` |
| MM7 | `MM7MinotaurEquipmentAudit.DISABLED_HiddenGlItemAndPortraitCatalogue` |
| MM8 | `MM8Currency.DISABLED_OffscreenCapture` |
| MM8 | `MM8CreationScaling.DISABLED_PresentedWindowCapture` |
| MM8 | `MM8BorderTravel.DISABLED_BorderOfferAndArrivalCapture` |
| MM8 | `MM8DungeonTravel.DISABLED_EntranceAndReturnCapture` |
| MM8 | `MM8WorldSweep.DISABLED_CaptureNecromancersGuildDormitoryFurniture` |
| MM8 | `MM8FrameComposition.DISABLED_Capture` + `Hud`, `CharacterScreens`, `HouseDialogue`, `Shop`, `Spellbook`, `Map`, `QuestBook` or `SaveLoad` |

`MM8FrameComposition` writes the native 640x480 frame at the same swap that samples the text, draw and control
tapes. Set `MM8_SYSTEMS_CAPTURE_PATH` to the output PNG or batch prefix. Capture `SaveLoad` with explicit MM8 data.
That exact filter creates its own temporary profile and writes one ordinary save through the menu before sampling
the Save and Load panels. Inspect the PNGs for layering and legibility after the geometry assertions pass.

`MM8WorldSweep.DISABLED_CaptureNecromancersGuildDormitoryFurniture` writes one frame of the repaired
furniture near a dormitory bed to `MM8_WORLD_CAPTURE_PATH`.

Ordinary `MakeFullScreenshot` captures read the internal render canvas, not the final scaled window.
`MM8CreationScaling.DISABLED_PresentedWindowCapture` separately reads the final OpenGL backbuffer before swap.
It programmatically resizes the hidden window through eight modes, compares the scaled native canvas and black
borders, and posts mouse events directly in independently specified window coordinates. The additional modes set
larger internal render resolutions or disable filtering while creation retains its native canvas. Nearest sampling
accepts either equidistant source pixel at an exact boundary. Linear sampling permits two color levels of rounding.
`MM8_CREATION_WINDOW_CAPTURE_STEM` selects the normalized output prefix, with `native`, `double`, `wide`, `tall`,
`linear`, `high-resolution`, `wide-render` and `unfiltered` PNG suffixes. Reserve the complete eight-frame batch.
Regular controls verify cancellation, reentry and first-map completion restore the configured gameplay resolution
without editing video settings. `MM8WindowInput` exercises the engine's window-mode cycle, coordinate mapping for
record tabs at 800x600 internal resolution and the handling of synthetic focus events. Native fullscreen, Retina
backing, physical input and higher-resolution gameplay composition still use installed acceptance.

`MM8BorderTravel.DISABLED_BorderOfferAndArrivalCapture` writes five native-canvas frames selected by
`MM8_BORDER_CAPTURE_STEM`: `offer`, `confirm-hover`, `cancel-hover`, `cancelled` and `arrived`. Reserve the complete
batch before running it. Its ordinary-file counterparts are the exact headless filters
`MM8BorderTravel.DISABLED_WriteBorderDepartureProfile` and
`MM8BorderTravel.DISABLED_ReadBorderDepartureProfile`, through the existing marked disposable-profile guard.
The writer creates a departure autosave and an ordinary arrival checkpoint. The fresh reader menu-loads the
autosave, observes the reoffered border and cancels without consuming resources or changing saved bytes.
`MM8BorderRollbackProfile.DISABLED_WriteProfile` and `MM8BorderRollbackProfile.DISABLED_VerifyProfile` run in that
order through the same guard. The writer fails the destination of a border crossing, cancels the reoffered border,
backs away from the edge and writes `save000.mm8`. The second process loads it and crosses the same border.
`MM8TravelRollbackProfile.DISABLED_WriteProfile` and `MM8TravelRollbackProfile.DISABLED_VerifyProfile` run in that
order through the same guard. The writer enters the island temple, fails the island as the destination of its exit,
writes `save000.mm8` inside the temple and checks that every map other than the temple is byte-identical to the
departure autosave. The second process loads it and leaves through the same exit.
`MM8DoorFailureProfile.DISABLED_WriteProfile` and `MM8DoorFailureProfile.DISABLED_VerifyProfile` run in that order
through the same guard. The writer wounds the hero and declares Mistform, then confirms the island temple's door three
times. The first try writes its autosave and the temple fails to load. The second try finds the saves folder
read-only and the temple fails again. The third try is refused its autosave and walks in. The first try's autosave
must hold the party as the door found it, the later tries must leave that autosave and its backup alone, and no try
may change the wound or the buff. Neither failed try may change the temple's delta. The temple's exit then writes
the next autosave, which must hold the island the refused autosave parked in memory. The second process loads that
autosave and leaves through the same exit, still wounded and buffed.

`MM8DungeonTravel.DISABLED_EntranceAndReturnCapture` uses `MM8_DUNGEON_CAPTURE_STEM` for five frames:
`special-entrance`, `still-entrance`, `still-side`, `return-offer` and `returned`. Reserve all five before running.
Its modal picture check reads eight rendered frames per view against opaque native source pixels at the original
portrait coordinates. It excludes the upper 16 image rows, which long native headings can overlap. The side
camera is an explicit fixture for distinguishing a close entrance surface from a missing world. The selected
profile is RAM-only. Ordinary-file durability uses the existing three-phase `MM8SessionPersistence` profile gate.
`MM8DungeonPassageProfile.DISABLED_WriteProfile` and `MM8DungeonPassageProfile.DISABLED_VerifyProfile` run in that
order through the same disposable-profile guard. The writer walks Regna, d31 and d33 through their real doors, clears
an actor and sets a map variable in each dungeon, and writes `save000.mm8` on Regna. The second process loads it,
enters d33 through the door its saved quest bit opens, crosses to d31 and leaves. Both dungeons must hold what the
save holds without a refill, and `save000.mm8` must not change.

`MM8DungeonReturnProfile.DISABLED_WriteProfile` and `MM8DungeonReturnProfile.DISABLED_VerifyProfile` run in that
order through the same guard. The writer enters Lord Brinne's tomb through its Ravenshore door, leaves through the
tomb's own door and writes `save000.mm8` where that door put the party. The second process loads it and checks the
scripted point and facing before it uses both doors again. `save000.mm8` must not change.

`MM8SeerProfile.DISABLED_WriteProfile` and `MM8SeerProfile.DISABLED_VerifyProfile` run in that order through the
same guard. The writer sells an artifact at Dagger Wound's weapon shop and writes `save000.mm8`, which must remember
the sale. The second process loads it and asks the Seer in Ravenshore, who must not give the artifact back.
`save000.mm8` must not change.

`MM8MapMusicProfile.DISABLED_WriteProfile` and `MM8MapMusicProfile.DISABLED_VerifyProfile` run in that order through
the same guard. The writer walks from Dagger Wound into the Abandoned Temple and writes `save000.mm8` there. The
second process loads it from the main menu, walks out to the island and loads it again from the game menu. Each load
must play the temple's mapstats track and the walk the island's. `save000.mm8` must not change.

`MM8AutomapProfile.DISABLED_WriteProfile` and `MM8AutomapProfile.DISABLED_VerifyProfile` run in that order through
the same guard, with no damage. The writer enters the Abandoned Temple, writes `quicksave0.mm8` with F5 at the
entrance, walks down the entrance tower, is placed back at the entrance and writes `save000.mm8` there. The second
process loads both. The map book of `save000.mm8` must draw every wall of `quicksave0.mm8`'s and more, and walking
out must find the island still uncovered where the party started. Neither save may change.
`MM8Automap.DISABLED_CaptureTempleMap` writes the temple's map book at the entrance, after the walk and fully zoomed
in, to `MM8_AUTOMAP_CAPTURE_STEM`.

`MM8ExplorationProfile.DISABLED_WriteProfile` and `MM8ExplorationProfile.DISABLED_VerifyProfile` run in that order
through the same guard, with no damage. The writer enters the Abandoned Temple, opens the secret door behind a wall
panel, walks out to the island and back in, walks out again and writes `save000.mm8` on the island. The door must
stay open and the panel seen through the return, and the island must stay uncovered where the party started. The
second process loads the save and walks into the temple. The start must still be uncovered, the door open and the
panel seen, and `save000.mm8` must not change.

`MM8WorldReturnProfile.DISABLED_WriteProfile` and `MM8WorldReturnProfile.DISABLED_VerifyProfile` run in that order
through the same guard, with no damage. The writer donates twice at Shadowspire's temple, takes an item from a
trapped chest and slays a Necromancer, then walks across the west border and writes `save000.mm8` in Ravenshore.
The save must hold Shadowspire's refill day, reputation and dead actor. The second process loads it and walks back
across the border, well inside the refill interval. Shadowspire must hold what the save holds without a refill, and
`save000.mm8` must not change.

`MM8WorldConnections.DISABLED_WriteConnectionLedger` uses a fresh disposable profile and writes
`connections.tsv` to the existing absolute directory in `ENROTH_MM8_LEDGER_DIR`. Keep that directory private and
outside the repository. The report classifies authored border, script and transport entries and spell destinations.
A clean run passes the graph checks and reports zero unclassified rows. The map sequences show graph reachability.
The ordinary world-connection and travel tests exercise the routes through input.

`MM8AutosaveBoundaryProfile.DISABLED_WriteProfile`, `MM8AutosaveBoundaryProfile.DISABLED_ContinueProfile` and
`MM8AutosaveBoundaryProfile.DISABLED_VerifyProfile` run in that order through the same guard, with no damage. The
writer checks the new party's autosave against the start of the game, then walks the island temple's door in and out
and leaves the Pirate Outpost through its exit that doesn't ask. Each departure autosave holds the departing map and
the backup holds the autosave before it. The temple's leave script runs before its autosave and the outpost's after
it, which their quest bits show. The Prophecies of the Sun, the Pirate Leader's Key, the temple recruit's bit and the
outpost placement are declared fixtures. The writer saves `save000.mm8` past the outpost. The second process loads
the outpost autosave, which must not change any save file, leaves again and overwrites `save000.mm8`. The third
process loads both and finds the quest bit only in the save.

`MM8WarlordRingProfile.DISABLED_WriteProfile` and `MM8WarlordRingProfile.DISABLED_VerifyProfile` run in that order
through the same guard, with monsters left in and no damage. The writer hands the championship in to Tonk, takes the
Warlord's Ring from the reward chest, refills Ravenshore through the d09 door and writes `save000.mm8` there. The inn
wins, the d09 door's quest bit and a legacy Architect trait on the hero are declared fixtures. The second process
loads the save, finds the ring claimed and carried, the trait kept and no second hand-in, and refills Ravenshore again.
Neither the saved chest nor the restocked one holds another ring, and `save000.mm8` must not change.

`MM8NativeQuestions.DISABLED_WriteQuickKeysQuestionProfile` and
`MM8NativeQuestions.DISABLED_VerifyQuickKeysQuestionProfile` run in that order through the same guard, with no damage.
The writer quick saves on the question's map, asks the first question in its house and types the right answer. F5 is
ignored while the question waits. F9 loads the quick save without running either answer, and the quick save must not
change. The question asked again after the load is solved, and the writer saves `save000.mm8`. The second process
loads the quick save and finds the question unsolved, then loads `save000.mm8` and gets only the solved hint when it
asks again.
| MM6 | `MM6HdRendering.DISABLED_RealGpuOddWidthStorageAndReload`, `MM6HdRendering.DISABLED_RealGpuWorldTextureState` |
| MM6 | `MM6HdRendering.DISABLED_` + `RealGpuTerrainEdgeBloodsplat`, `RealGpuEveryOutdoorMapModelFacesSampleTheirBitmaps`, `RealGpuRetexturedOutdoorFacesSampleTheirBitmaps` |
| MM7 | `MM7Rendering.DISABLED_RealGpuIndexedAndWorldTextureState` |
| MM8 | `MM8Rendering.DISABLED_RealGpuIndexedAndWorldTextureState` |

The renderer-state tests check indexed sprite storage and the exact sampler and storage state
of every world array under the default, a lower anisotropy request and the legacy opt-out, each rebuilt through a
real draw. Optional `ENROTH_RENDERER_STATE_CAPTURE` names a normalized PNG path under the allowed capture roots.
The tests append the map type and profile to that name and save each real frame for visual inspection.
The runner creates a fresh private output directory. See [Renderer settings](renderer-settings.md).

The outdoor model checks compare assigned array layers with native bitmap decoding. The dedicated MM6 tests cover
the final terrain tile, every outdoor map and texture changes after the first draw. They use the same isolated
OpenGL admission and disposable state as the renderer-state checks.

These world-state tests also read back synthetic opaque-black, opaque-white, dark-color and transparent texels
through the real world-array upload and mipmap paths. Set `ENROTH_RENDERER_BENCHMARK=1` with the capture output path
to collect optional native-art legacy/default comparisons for both map types. The helper alternates profiles across
eight rounds, uses desktop OpenGL timer queries, and records CPU submission and synchronized wall time separately.
The fixed 640 by 480 scene is paused and every frame is serialized with `glFinish`, so the results describe GPU
workload rather than interactive FPS. See [GPU verification and timing](renderer-settings.md#gpu-verification-and-timing).

The MM6 names are `FirstOutdoorCapture`, `MapCapture`, `PartyCreationCapture`, `CharacterScreenCapture`,
`MissileCapture`, `ScreensCapture`, `NpcDialogueCapture`, `SpellbookCapture`, `SpellbookSchoolsCapture`,
`HousesCapture`, `QuestionCapture`, `TurnBasedCapture` and `MenusCapture`. The tests are spread over the area files
(`GameTests_MM6Houses.cpp`, `GameTests_MM6Menus.cpp` and so on).
The output path comes from an env var and must be a normalized `.png` under `/tmp/`, `/private/tmp/`, or
`/Volumes/EnrothDev/Enroth-Continuum/artifacts/`
(`isOffscreenCapturePath` in [OffscreenCaptureForTest.h](../test/Bin/GameTest/OffscreenCaptureForTest.h)). Some MM6
tests have separate destination checks and take a `/private/tmp/` prefix instead. The SSD artifact root supports
direct capture output, including nested session directories. Traversal, repeated separators and other volume roots
are rejected by the shared helper.
For older binaries whose checks accept only temporary paths, `/private/tmp/enroth-captures/` is a compatibility
link to the external capture directory. Case-specific MM6 prefix guards still apply; point their required prefix at
external storage before running them. Reserve the full batch with the shared private budget manager at
`$ENROTH_ARTIFACT_ROOT/maintain-progress-budget.py --reserve N`; it counts resolved external paths and checks the
shared byte budget. Legacy count-limit/prune arguments do not authorize deletion under the current policy.
Progress images share the mounted development image's capacity and have no independent count cap. Capture a fresh
free space left in the development image. Legacy count-limit/prune arguments do not authorize deletion under the current policy.
Progress images share the development image with everything else and have no independent count cap. Capture a fresh
image after each development update. Reserve space for the full batch and preserve useful comparison evidence. The private single-frame runner is
`/Volumes/EnrothDev/Enroth-Continuum/artifacts/runners/capture-update.py`, launched through `tools/dev-on-ssd.py`.
It serializes the budget and game-test locks, records a receipt and verifies the image is physically on the SSD.

The two equipment catalogues require a fresh owner-only directory under `/private/tmp/mm6-equipment-audit/` or
`/private/tmp/mm7-equipment-audit/`, selected by `MM6_EQUIPMENT_AUDIT_ROOT` or `MM7_EQUIPMENT_AUDIT_ROOT`. They write
private manifests connecting every attempted equip to its acceptance reason, model, skin, screenshot and any failure.
Opaque-pixel checks reject missing or clipped layers. Accessory detail, live portrait contexts and framed portrait
resources are recorded separately. Successful GL output still requires image inspection for grip and silhouette quality.
Exact PNG-byte aliases reduce storage without dropping any case. Call and byte limits remain explicit, and capture
writes preserve at least 10 GiB free space. MM7's dedicated underwater suit remains a separately declared renderer
outside this borrowed Minotaur model catalogue. No proprietary capture output belongs in Git.

| Variable | Used by |
|---|---|
| `MM6_OFFSCREEN_CAPTURE_PATH` | Every MM6 capture test. Output PNG or prefix. |
| `MM6_OFFSCREEN_CAPTURE_MAP` | `MapCapture`. A map file name, or an index into the map table that wraps around. |
| `MM6_OFFSCREEN_MINOTAURS` | `PartyCreationCapture` and `FirstOutdoorCapture`. Selects both optional Minotaurs through creation input. Requires `ENROTH_MM6_MINOTAUR_ICONS`. |
| `MM6_OFFSCREEN_SECOND_MINOTAUR` | `FirstOutdoorCapture`. Uses the second party member for the optional character and equipment captures. |
| `MM6_OFFSCREEN_BUTTONS_PATH` | `PartyCreationCapture`. Optional text dump of the screen's button rectangles and messages. |
| `MM6_OFFSCREEN_<PART>_CAPTURE_PATH`, `<PART>` one of `CHEST`, `CHARACTER`, `ARMOR`, `WEAPON`, `WEARABLE`, `CLOAK` | `FirstOutdoorCapture`. Optional extra frames. |
| `MM6_OFFSCREEN_SELECTION_ANIMATION_CHECK` | `FirstOutdoorCapture`. Set to `1` to also check the selected-portrait animation. |
| `MM7_OFFSCREEN_CAPTURE_PATH` | Both MM7 capture tests. |
| `MM7_OFFSCREEN_CAPTURE_MAP` | MM7 `MapCapture`. Indoor captures prefer a valid shipped incoming placement, with named starts as fallback. Outdoor captures use named starts. |
| `MM7_OFFSCREEN_CAPTURE_SCENE` | MM7 `FirstOutdoorCapture`. Optional scene such as `breeding-zone`. |

Example:

```sh
MM6_OFFSCREEN_CAPTURE_PATH=/tmp/mm6-houses.png \
build/test/Bin/GameTest/OpenEnroth_GameTest --game mm6 --offscreen-gl --data-path "$MM6_DATA_PATH" \
    --test-path test/Data --gtest_also_run_disabled_tests --gtest_filter=MM6OffscreenFrame.DISABLED_HousesCapture
```

Captures contain proprietary game frames. Keep them out of Git. Use the SSD artifact root for development capture
output. Temporary captures may use `/tmp/` or `/private/tmp/`.

### MM8 world sweep

Run the guarded `MM8WorldSweep` reachability, resource and same-session return tests against the installed MM8 data.
The sweep uses shipped arrivals and the common transition path. The dungeon and border tests separately exercise
travel input. The fresh-process round uses `MM8WorldSweepProfile.DISABLED_WriteProfile` followed by
`MM8WorldSweepProfile.DISABLED_VerifyProfile` in the same marked disposable MM8 profile. The verifier checks the
visit records and rebuilds the parked maps that keep their state on return. The manual checkpoint stays byte-identical.

For the independent archive ledger, point `ENROTH_MM8_LEDGER_DIR` at an existing private directory outside the
checkout and installation, then run `python3 tools/mm8_world_ledger.py "$MM8_DATA_PATH"`. The command writes
`mm8-world-ledger.json` in that directory. A clean ledger has an empty `unclassified` list and reviewed
`classifiedExceptions`. The ledger records the shipped resources. The game tests check the effective runtime
bindings, including the Guild texture repairs and the Arena's optional MM7 torch provider. Keep the ledger private.

## Gate runners

The runners in `tools/` drive `build/test/Bin/GameTest/OpenEnroth_GameTest` in fresh headless processes. None opens a
visible window or touches an installed profile. Each prints its options with `--help`.

### `run_mm6_firstmap_gate.py`

The MM6 save and reload gate. Each child is a separate `--game mm6 --headless` process that must report exactly one
passing test. A skip counts as a failure. Groups run in their own owner-only `mm6-restart-*` temp profile, removed
afterwards:

- the seven-child first-map chain, then the fault-retry and paperdoll children
- the normal Save and Load menu children, including a production load and resave
- a new game saved, loaded and saved again
- save anywhere after travel, buffs across a fresh process, autosave and quick save, map visits
- a chest's second page across a fresh process
- the All Artifacts ledger across a fresh process
- the native item records of carried artifacts across a fresh process
- three MM7 control tests

```sh
MM6_DATA_PATH=... MM7_DATA_PATH=... python3 tools/run_mm6_firstmap_gate.py
python3 tools/run_mm6_firstmap_gate.py --list         # print the children, no build, no data
python3 tools/run_mm6_firstmap_gate.py --skip-build   # use the existing binaries
```

Without `--skip-build` it builds `OpenEnroth_GameTest` in `build/` with `~/enroth-tools/venv/bin/cmake` if present,
otherwise `cmake` from `PATH`, and refuses a CMake under `/opt/homebrew/`. `ENROTH_GATE_CHILD_TIMEOUT` raises the
per-child timeout (default 240 s, save and load children get at least 1500 s). `--stage-f5a-profile` keeps a
first-map save slot in a temp profile and prints the `MM6` app command to load it for a visible check.

### `run_mm6_map_sweep.py`

Runs `MM6MapSweep.DISABLED_EnterTickAndFireEvents` once per MM6 map, a process each. A map that does not finish runs
again without actors, then without the timer wait, then past each event that ended the run. Records, logs and a
`summary.md` go to `local-game-data/mm6/sweep-<date>` by default. The runner refuses an output folder Git does not
ignore. The summary ranks the first throw of each map by the main-quest maps it blocks, read from a private
`--main-quest` list.

```sh
MM6_DATA_PATH=... python3 tools/run_mm6_map_sweep.py --jobs 2 [--maps oute3 15] [--main-quest FILE]
```

It drives the test through `ENROTH_MM6_MAP_SWEEP_MAP` (`list` writes the map list), `_RESULT`, `_MAX_FRAMES`,
`_NO_ACTORS`, `_SKIP_TIMERS` and `_SKIP_EVENTS`.

Map/combat sweep frame budgets and comma-separated skip IDs accept whole non-negative decimal integers through
`INT_MAX`. Malformed text, overflow and empty list entries fail explicitly; unset/empty skip lists remain empty.
Zero frame budgets remain supported, and the default budgets remain 3000 map frames and 150 combat frames.

### `run_mm6_combat_sweep.py`

Runs `MM6MapSweep.DISABLED_MonstersAttackParty` per map. Each kind of monster on the map gets the party to itself for
`--frames` frames. A throw ends the process, and the map runs again without that monster. Output goes to
`local-game-data/mm6/combat-sweep-<date>`. `--main-quest` is required and its maps are the default set. The test reads
`ENROTH_MM6_COMBAT_SWEEP_MAP`, `_RESULT`, `_FRAMES` and `_SKIP_MONSTERS`.

### `run_mm7_campaign_chain.py`

Runs the campaign chapters `<Suite>.DISABLED_ChapterN` in order, one fresh headless process each, keeping each
chapter's save in a marked owner-only temp profile. A chapter passes when its process exits cleanly, it wrote a
regular save, and earlier saves are unchanged. The runner then writes a `.passed` marker holding the save's SHA-256.
A rerun resumes after the last passed chapter.

| `--title` | Suite | Chapters | Profile option |
|---|---|---|---|
| `mm7` (default) | `MM7CampaignChain` | 8 | `--mm7-disposable-profile` |
| `mm7-dark` | `MM7DarkCampaignChain`, sharing the first 3 chapters of `MM7CampaignChain` | 8 | `--mm7-disposable-profile` |
| `mm7-war-dark` | `MM7DarkCampaignChain`, with `MM7CampaignChain` C0 to C2 and `MM7WarCampaignChain` C3 | 8 | `--mm7-disposable-profile` |
| `mm6` | `MM6CampaignChain` | 10 | `--mm6-chain-profile` |

```sh
python3 tools/run_mm7_campaign_chain.py --title mm6 --through 3            # data from MM6_DATA_PATH
python3 tools/run_mm7_campaign_chain.py --title mm7 --data-path ... --through 7
python3 tools/run_mm7_campaign_chain.py --title mm6 --profile /tmp/mm6-restart-chain-XXXX --through 5
python3 tools/run_mm7_campaign_chain.py --title mm6 --profile /tmp/mm6-restart-chain-XXXX --remove-profile
```

The per-chapter timeout is three hours. Status of the chains is on [MM6 Campaign Status](mm6-campaign-status.md) and
[MM7 Status](mm7-status.md).

### `run_mm8_campaign_chain.py`

Runs fresh campaign checkpoints through all four alliance combinations and repeats early original-save continuation.
Each exact filter runs in a fresh headless process against a marked, owner-only temporary profile. Alliance branches
copy the previous checkpoint, and the original imports and direct Fortune, All Artifacts and Storage transaction
checks each start in separate profiles. Profiles are removed on exit. The selected filters, settings and private
logs stay in a new output directory outside the repository.

```sh
python3 tools/run_mm8_campaign_chain.py --binary "$GAME_TEST" --data-path "$MM8_DATA_PATH" \
    --native-save-dir "$MM8_ORIGINALS" --output-dir "$PRIVATE_OUTPUT"
```

The defaults run vanilla, Fortune's Turn with All Artifacts and Storage, and enhanced Minotaurs. The enhanced
Minotaur configuration also runs the `MM8EnhancedMinotaurProfile` and `MM8EnhancedMinotaurRecruitProfile` save chains
in their own profiles. Their first steps write a native save with the option off, the last
`MM8EnhancedMinotaurProfile` step reads the converted save with the option off again, and the last recruit step runs
with `ENROTH_MM8_MINOTAUR_DEFAULT_PATH=dark`. Repeat `--configuration` to select specific configurations. The first
boat to Ravenshore runs between accepting and delivering the letter. The original inputs are the three owner-provided
saves used by the [original campaign continuation](#mm8-original-campaign-continuation) and pre-offer checks.

### `run_mm7_pretag_checkpoints.py`

Runs every registered MM7 checkpoint writer and reader pair, one at a time, each in a fresh marked temporary profile,
and stops at the first failure. It is a local gate before a new release tag, never part of ordinary builds, default
game tests or CI. It never creates or moves a tag.

```sh
python3 tools/run_mm7_pretag_checkpoints.py --list
python3 tools/run_mm7_pretag_checkpoints.py --candidate-tag ECvX.Y.Z \
    --binary build/test/Bin/GameTest/OpenEnroth_GameTest --data-path "$OPENENROTH_MM7_PATH" --test-path test/Data
```

`run_mm7_priest_checkpoints.py` and `run_mm7_lich_checkpoint.py` run the promotion pairs on their own.
`probe_mm7_owned_save.py` loads a copy of one owner save as primary and as backup in fresh processes, see
[MM7 Status](mm7-status.md).

### `run_mm7_gameplay_harness.py`

Runs the `MM7GameplayHarness` and `MM7CombatHarness` suites, and with `--with-barrows` `MM7BarrowTraversal`, each in a
fresh headless MM7 process. It fails if the binary lacks a required suite.

```sh
python3 tools/run_mm7_gameplay_harness.py --data-path ...
python3 tools/run_mm7_gameplay_harness.py --list
```

The harness helpers (`driveMovementInput`, `fightActorWithAttackInput`) are in
[MM7GameplayHarness.h](../test/Bin/GameTest/MM7GameplayHarness.h) and
[MM7CombatHarness.h](../test/Bin/GameTest/MM7CombatHarness.h).

## Environment variables

| Variable | Read by | Meaning |
|---|---|---|
| `OPENENROTH_MM6_PATH` | Engine path resolver, `MM6TestData` | MM6 data folder. |
| `ENROTH_CONTINUUM_MM7_PATH`, `OPENENROTH_MM7_PATH` | Engine path resolver | MM7 data folder. The first is macOS only and wins when both are set. |
| `MM6_DATA_PATH`, `MM7_DATA_PATH` | `tools/run_*.py` only | Data folders the runners pass as `--data-path`. |
| `ENROTH_GATE_CHILD_TIMEOUT` | `run_mm6_firstmap_gate.py` | Per-child timeout in seconds. |
| `ENROTH_MM6_RESTART_PROFILE` | MM6 save game tests | The `mm6-restart-*` profile the gate created. |
| `ENROTH_MM6_*_ENABLE` | Individual `DISABLED_` MM6 tests | Admits one gate child, with the exact value the runner sets. |
| `ENROTH_MM6_MAP_SWEEP_*`, `ENROTH_MM6_COMBAT_SWEEP_*` | `MM6MapSweep` tests | Set by the sweep runners. |
| `MM6_OFFSCREEN_*`, `MM7_OFFSCREEN_*` | Capture tests | See [Hidden frame captures](#hidden-frame-captures). |
| `ENROTH_MM8_NATIVE_SAVE_DIR` | `MM8OriginalSaves` | Absolute read-only fixture folder. Run each exact case separately with `--headless` and `--gtest_also_run_disabled_tests`. |
| `ENROTH_MM7_NATIVE_SAVE_DIR` | `MM7OriginalSaves.ManualSaveControl` | Absolute read-only fixture folder. The control uses the ordinary RAM test profile. |

`MM8SaveSchema.DISABLED_OldNeutralMigratesAndFutureRngRefusesBackup` uses an automatic disposable profile without
original fixtures. Run that exact filter alone with `--headless` and `--gtest_also_run_disabled_tests` to exercise
old-neutral migration and the Load menu refusal of a save with a newer required RNG owner and a readable older backup.
| `ENROTH_MM7_MOD_DIR`, `ENROTH_MM7_ALL_ARTIFACTS_STORAGE`, `ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY` | Engine, MM7 mod tests | See [Mods and Atlas](mods-and-atlas.md). |
| `ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY` | Engine, MM6 vendor refresh tests | See [Mods and Atlas](mods-and-atlas.md). The tests set it themselves. |
| `ENROTH_MM8_ENHANCED_MINOTAUR`, `ENROTH_MM8_DRAGOON_CLASS` | MM8 optional class tests | Read at startup. See the [optional class selections](#mm8-optional-class-selections). |
| `ENROTH_MM6_MINOTAUR_CLERIC`, `ENROTH_MM6_MINOTAUR_ICONS` | MM6 Minotaur Cleric tests | To run the complete suite, set the class flag to `1` and the art path to the original MM8 `icons.lod` in the selection's `env` object. |
| `EC_MM7_MAX_SAVE_SNAPSHOTS`, `EC_MM7_MAX_SESSIONS` | `mm7_playtest_capture.sh` | Recorder caps when the option is absent. |

`git grep -n "getenv\|OPENENROTH_\|ENROTH_" src test tools` lists every one.

## Installed MM8 media acceptance

`MM8Media.MusicStaysMutedAcrossFocusReturnAndResumesAtNonzeroVolume` checks the Controls slider and the engine's
response to synthetic window activation. With `gameplay.fix_muted_music_resume` enabled by default, MM6, MM7 and MM8
leave a zero-volume music stream paused on focus return and when a room closes. Raising the slider lets the same
track resume. Headless checks can observe opened tracks, emitted cues and movie scenes. Physical output and display
acceptance require the installed Mac helper.

Use a disposable playtest profile and record the installed helper revision, macOS version and output devices.

- On Dagger Wound, change Music, Sound and Voice separately in Controls. Try zero, a middle setting and maximum.
  Walk, trigger an interface cue and trigger a party voice. Check that each slider affects its own channel and
  that a nonzero setting restores playback.
- Switch to another app and back twice with music off, then twice with it on. Check that the chosen volume
  persists, active map music pauses while unfocused and returns on focus, and muted music stays silent.
- Change the macOS output between the built-in device and a second available output during play. Repeat after
  relaunching on the second output, then return to the first. Record the route and whether audio recovers in session
  or requires a relaunch. Check the score, effects and voice after each route change.
- Launch through the installed entry point and watch a startup scene. Relaunch and skip the scene. Open, leave and
  reopen a house with a room movie. If a disposable quest checkpoint is available, play its fullscreen movie through,
  then reload and skip. Check picture placement and audio on scenes with an audio track. Verify that finish and skip
  return to the expected screen with working controls, and that reopening the house starts the room scene.

Keep any recordings and save donors in private storage. Attach a pass or failure to each action and report any
unavailable device or scene as pending.

## Playtest recording

Atlas uses [the passive supervisor](../tools/engine_diagnostic_recording.py) with the engine's bounded rolling
journal for the bundled MM6, MM7 and MM8 helpers. See [Gameplay diagnostics](gameplay-diagnostics.md) for its coverage
and failure contract. Tooling checks run with `python3 tools/tests/test_engine_diagnostic_recording.py`.
`RollingDiagnostics.*` and `EngineDiagnostics.*` are regular unit selections and require the regression guard.

Keep `ENROTH_RECORDING_PATH` unset for regular GameTest rounds because TestController owns the engine observer.
Native recording acceptance uses the installed helper's ordinary CLI with fresh disposable profiles and private
recording sessions. Verify recording off creates no journal, and recording on preserves inputs, semantic outputs
and clean final status. Live retirement checks exceed 180 seconds of wall time and verify older owned chunks
retire while three remain. Advancing game time alone does not prove this boundary.

After native Quit, check the desktop process inventory instead of requesting another accessibility tree from the
closed app. A desktop tool may relaunch an app while obtaining its state. Bind each UI observation to the installed
helper's actual PID and disposable profile arguments, and record unexpected default-profile launches separately.

The older [MM7 capture script](../tools/mm7_playtest_capture.sh) and its
[reference](../tools/MM7_PLAYTEST_CAPTURE.md) describe the previous optional video recorder. Atlas no longer bundles
or invokes it. Its existing sessions are preserved. Legacy capture checks do not establish continuous engine-input
coverage for the current recorder.

## Source

- [Regression guard](../tools/test_policy.py), [guard tests](../tools/tests/test_test_policy.py)

- [test/Bin/CMakeLists.txt](../test/Bin/CMakeLists.txt), [test/Bin/GameTest/CMakeLists.txt](../test/Bin/GameTest/CMakeLists.txt)
- [test/Bin/UnitTest/CMakeLists.txt](../test/Bin/UnitTest/CMakeLists.txt)
- [GameTestOptions.cpp](../test/Bin/GameTest/GameTestOptions.cpp), [GameTestMain.cpp](../test/Bin/GameTest/GameTestMain.cpp)
- [OffscreenCaptureForTest.h](../test/Bin/GameTest/OffscreenCaptureForTest.h),
  [final-window creation controls](../test/Bin/GameTest/GameTests_MM8CreationScaling.cpp)
- [GameTest.h](../test/Testing/Game/GameTest.h), [TestController.cpp](../test/Testing/Game/TestController.cpp), [TestTape.h](../test/Testing/Game/TestTape.h)
- [MM6TestData.h](../test/Testing/Unit/MM6TestData.h)
- [MM8 native-profile controls](../test/Bin/GameTest/GameTests_MM8SessionPersistence.cpp),
  [session persistence](../src/Engine/MM8/MM8SessionPersistence.h), [profile guard](../src/Engine/MM8/MM8SessionProfile.h)
- [MM8 session controls](../test/Bin/GameTest/GameTests_MM8Saves.cpp), [resistance controls](../test/Bin/GameTest/GameTests_MM8Resistance.cpp)
- [MM8 native services](../src/Engine/Snapshots/MM8PartyServices.h), [fork state](../src/Engine/Snapshots/MM8ForkState.h),
  [producer schema](../src/Engine/Snapshots/MM8SessionSchema.h)
- [GameStarter.cpp](../src/Application/Startup/GameStarter.cpp), [PathResolver.h](../src/Application/Startup/PathResolver.h)
- [run_mm6_firstmap_gate.py](../tools/run_mm6_firstmap_gate.py), [run_mm6_map_sweep.py](../tools/run_mm6_map_sweep.py), [run_mm6_combat_sweep.py](../tools/run_mm6_combat_sweep.py)
- [run_mm7_campaign_chain.py](../tools/run_mm7_campaign_chain.py), [run_mm7_gameplay_harness.py](../tools/run_mm7_gameplay_harness.py)
- [mm7_playtest_capture.sh](../tools/mm7_playtest_capture.sh), [MM7_PLAYTEST_CAPTURE.md](../tools/MM7_PLAYTEST_CAPTURE.md)

See also: [Build and Dev Setup](build-and-dev-setup.md), [MM6 Port Architecture](mm6-port-architecture.md), [MM6 Campaign Status](mm6-campaign-status.md)

## Native macOS MM6 helper linkage

Before staging an owner-playtest helper, check `otool -L build/src/Bin/OpenEnroth/MM6.app/Contents/MacOS/MM6`.
The GL dependency must be Apple's `OpenGL.framework`, as in the installed sibling helpers. A local development
cache can instead select XQuartz. Configure `OPENGL_gl_LIBRARY` to the active macOS SDK's
`System/Library/Frameworks/OpenGL.framework/OpenGL.tbd`, rebuild the helper, then sign and verify the staged
bundle. Use the SDK stub, since the runtime framework binary may live only in the macOS dyld cache. A successful
headless test does not establish this graphical linkage.

A Debug-to-Release cache change can also leave `PNG_LIBRARY_RELEASE` pointing at Homebrew even when the
Debug PNG archive was static. Pin that Release entry to the existing local static `libpng16.a` and check the
finished helper with `otool -L`; it must have no Homebrew or XQuartz runtime dependency before Atlas assembly.
