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

This policy applies to Codex, Claude, subagents and local regression runners. Choose tests from the changed runtime
paths, including indirect shared callers, rather than from the branch name or the title of the feature.

| Change or boundary | Required checks |
| --- | --- |
| Documentation, storage inspection or tooling only | Relevant document/tool checks. No game-suite cycle. |
| Isolated title-owned implementation | Focused unit/game checks for that title. No unrelated sibling reruns. |
| Shared engine or UI batch | Three MM7 baseline controls, relevant MM7 behavior tests and targeted affected-title checks. |
| Shared-runtime integration milestone | Full unit and affected-title suites. Run affected save/transaction gates. |
| Save/world/event milestone | Fresh-process continuation and relevant campaign chains in addition to affected subsystem checks. |
| Frozen candidate or app replacement | Full unit and affected regular title suites, applicable save/campaign gates and installed acceptance. |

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

### Required regular-suite guard

Agents MUST use [tools/test_policy.py](../tools/test_policy.py) for local regular C++ unit/game regression rounds.
CI checks that `AGENTS.md`, `.claude/CLAUDE.md` and `HACKING.md` require this guard and its cadence. It also rejects
obsolete broad unit/game target instructions in the HOWTO testing section.

Build the `OpenEnroth_UnitTest` and `OpenEnroth_GameTest` binaries separately. Do not invoke `Run_*` suite targets or
launch regular binaries directly to bypass the guard. Policy/tool self-tests and existing CI jobs are separate checks.

Create a private JSON plan before launching a round. `base` is the source revision before the entire unaccepted
batch, including already committed steps. Do not reset it to HEAD to hide shared changes. The guard includes staged,
unstaged, deleted, renamed and untracked paths. It conservatively treats unclassified runtime paths as shared.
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
`mm8_unaffected`. The active title and the MM7 shared baseline cannot be exempted. Unit checks use `kind: "unit"`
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
Supply title data through `--mm6-data`, `--mm7-data`, `--mm8-data` or their usual environment variables. Use the SSD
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
memory pressure. It retains an 11 GiB free-disk reserve and aborts proactively below 30 percent free memory or on
critical pressure. These margins do not lower the owner's hard 25 percent free-memory floor or any stronger
wrapper/SSD reserve. A resource refusal stops new launches, terminates and reaps active children, and preserves
failed or cancelled evidence. The requested job count is a ceiling, not a reason to ignore resource admission.

Parallel receipts retain format 2 and add scheduling metadata for process launches, finishes, return codes,
dependencies and resource samples. Atomic checkpoints may have `status: running` while work is active. Only a
terminal receipt can donate completed passing selections through `--reuse`. Running receipts are refused, and
cancelled or incomplete selections cannot donate acceptance. Final coverage, expected skips, source/binary/data
fences and proof hashes retain the same requirements as serial execution.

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
Build freshness and semantic coverage still require review. Skips expected in data-free CI remain CI dispositions,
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
skip and must be supplied for local acceptance. MM8 game-test selection currently refuses runtime startup.

## Game tests

Game tests live in `test/Bin/GameTest/GameTests_*.cpp`. MM7 tests follow the upstream number-ranged files
(`GameTests_0000.cpp` and so on). MM6 tests are in `GameTests_MM6<Area>.cpp`, with suites named `MM6<Something>`. The
test framework is in [test/Testing/Game](../test/Testing/Game/GameTest.h): `GAME_TEST`, `TestController`,
`EngineController` and the tape recorders.

### Options

[GameTestOptions.cpp](../test/Bin/GameTest/GameTestOptions.cpp) defines them. Run `OpenEnroth_GameTest --help` for the
full list.

| Option | Meaning |
|---|---|
| `--test-path PATH` | Test data folder, normally `test/Data`. Required. |
| `--game mm6\|mm7\|mm8` | Title. Defaults to `mm7`. MM8 tests use restricted RAM-only admission. |
| `--data-path PATH` | Game data. Required for MM6/MM8 and for MM7 `--offscreen-gl`. |
| `--headless` | Null platform and null renderer. |
| `--offscreen-gl` | Hidden OpenGL window for a capture test. macOS only. |
| `--mm7-disposable-profile PATH` | Real MM7 profile for the MM7 save gates and campaign chain. Needs `--headless` and `--data-path`. |
| `--mm6-chain-profile PATH` | Real MM6 profile for one MM6 campaign chain chapter. Needs `--game mm6`, `--headless` and `--data-path`. |
| `--speed`, `--tracing-rng`, `--log-level`, `-v` | Playback speed, tracing RNG, logging. |

User data lives in a RAM filesystem. `--mm7-disposable-profile` replaces it with the given folder. MM6 tests that
write real saves send them through the MM6 save code to a native temp profile instead.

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

### Consolidated coverage

For a broad catalogue such as spells, items or books, prefer a sweep through one input-created party and one loaded
session when the cases can share that state. Report the current case with `SCOPED_TRACE` and verify each result before
moving on. Do not replace normal item use or casting with direct writes to the learned-spell or effect state.

Keep focused regression tests where they isolate a failure, need a different map, exercise rejection, or verify fresh
process save durability. Consolidated sweeps complement those tests. A fresh process for every catalogue entry is not
required.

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

`test.prepareForNextTest()` resets every config entry to its default, clears the RAM profile, goes back to the main
menu, zeroes the game clock, clears the spellbook's selected spell and restarts the random number generators. A test
that sets a config value, such as a `gameplay.fix_*` flag, does so after the reset. A new game keeps the game clock, and AI and walking animations run off
it, so without the reset a test would depend on the tests that ran before it in the same process. The UI animation
clock isn't reset.

### Fixtures and test data

`test/Data` holds MM7 traces (`.json`) and saves (`.mm7`) only. MM6 has no trace support. The `MM6` app refuses the
`play` and `retrace` subcommands. MM6 game tests build their state in code from a new party. The campaign chain chapters
name their fixtures, such as raised stats or teleports, in a comment at the top of the test.

## Hidden frame captures

A capture test renders real frames into a hidden window and writes PNGs, without taking focus or the mouse.
`--offscreen-gl` sets this up in [GameStarter.cpp](../src/Application/Startup/GameStarter.cpp):

- OpenGL renderer, 640x480 windowed, no mouse grab, not resizable, null audio.
- `SDL_MAC_BACKGROUND_APP=1`, so the process does not become the frontmost app.
- `OffscreenCaptureGuard` refuses showing or raising the window, cursor and mouse changes and native message boxes.

The runner admits `--offscreen-gl` only with `--gtest_also_run_disabled_tests` and an exact filter for one capture test:

| Title | Filters |
|---|---|
| MM6 | `MM6OffscreenFrame.DISABLED_` + one of the names below |
| MM7 | `MM7OffscreenFrame.DISABLED_` + `FirstOutdoorCapture`, `MapCapture` |
| MM6 | `MM6MinotaurEquipment.DISABLED_HiddenGlItemAndPortraitCatalogue` |
| MM7 | `MM7MinotaurEquipmentAudit.DISABLED_HiddenGlItemAndPortraitCatalogue` |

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
Progress images share the total 128 GB SSD development budget and have no independent count cap. Capture a fresh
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
| `ENROTH_MM7_MOD_DIR`, `ENROTH_MM7_ALL_ARTIFACTS_STORAGE`, `ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY` | Engine, MM7 mod tests | See [Mods and Atlas](mods-and-atlas.md). |
| `ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY` | Engine, MM6 vendor refresh tests | See [Mods and Atlas](mods-and-atlas.md). The tests set it themselves. |
| `EC_MM7_MAX_SAVE_SNAPSHOTS`, `EC_MM7_MAX_SESSIONS` | `mm7_playtest_capture.sh` | Recorder caps when the option is absent. |

`git grep -n "getenv\|OPENENROTH_\|ENROTH_" src test tools` lists every one.

## Playtest recording

[tools/mm7_playtest_capture.sh](../tools/mm7_playtest_capture.sh) passively records an owner-played MM7 session, either
the fork's `MM7` helper or the upstream OpenEnroth helper. It never starts or configures the game. Atlas starts it after
Play. It can also run by hand with the subcommands `start`, `note`, `clip`, `status` and `stop`.

A session keeps the build identity, a timeline, byte-range copies of the game logs, changed saves (newest 3 copies of
each), CPU and memory samples, crash reports after an abnormal exit and, with `--video`, a rolling screen recording that
keeps only the last two minutes. `clip`, or an abnormal exit, saves the rolling window into a kept clip. The newest 20
sessions are kept. The recorder refuses a destination tracked by Git or inside the MM7 profile, and stops if the
destination volume is missing or replaced.

The full option list, file layout and caps are in [tools/MM7_PLAYTEST_CAPTURE.md](../tools/MM7_PLAYTEST_CAPTURE.md).
`python3 tools/tests/test_mm7_playtest_capture.py` tests the recorder against stubs without recording the screen.

## Source

- [Regression guard](../tools/test_policy.py), [guard tests](../tools/tests/test_test_policy.py)

- [Regression guard](../tools/test_policy.py), [guard tests](../tools/tests/test_test_policy.py)

- [Regression guard](../tools/test_policy.py), [guard tests](../tools/tests/test_test_policy.py)

- [test/Bin/CMakeLists.txt](../test/Bin/CMakeLists.txt), [test/Bin/GameTest/CMakeLists.txt](../test/Bin/GameTest/CMakeLists.txt)
- [test/Bin/UnitTest/CMakeLists.txt](../test/Bin/UnitTest/CMakeLists.txt)
- [GameTestOptions.cpp](../test/Bin/GameTest/GameTestOptions.cpp), [GameTestMain.cpp](../test/Bin/GameTest/GameTestMain.cpp)
- [OffscreenCaptureForTest.h](../test/Bin/GameTest/OffscreenCaptureForTest.h)
- [GameTest.h](../test/Testing/Game/GameTest.h), [TestController.cpp](../test/Testing/Game/TestController.cpp), [TestTape.h](../test/Testing/Game/TestTape.h)
- [MM6TestData.h](../test/Testing/Unit/MM6TestData.h)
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
