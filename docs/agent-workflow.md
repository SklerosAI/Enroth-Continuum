# Agent workflow

This page is how agents share this repository: who does what, where work branches from, how it is checked and how
it lands. Since 2026-12-24 all three games live on `master`, and the per-title branches are retired.

## Roles

| Who | Does | Rule set |
| --- | --- | --- |
| Owner | Sets priorities, answers design questions, play tests the installed Atlas and approves pushes and releases. | |
| Claude Code (Opus) | Plans, briefs workers, verifies their results, integrates, commits and releases. | [CLAUDE.md](../.claude/CLAUDE.md), [HACKING.md](../HACKING.md) |
| Opus subagents | Write code and tests for one bounded task each, given by the orchestrator. | The orchestrator's brief |
| Sol | Writes code for bounded tasks. OpenAI `gpt-6.2-sol` through the Codex CLI, driven only by the orchestrator. | [AGENTS.md](../AGENTS.md) and the brief |
| Astra | Reviews only, with a read-only sandbox, and never writes code. OpenAI `gpt-6.3-astra` through the same CLI. | The review brief |

The owner allows OpenAI models to read project source and evidence. Code is written only by Sol or Opus. A worker
gets everything it needs in its brief: the checkout, the branch, the scope, the data paths and the build and test
commands. It has no other context, and it reports back to the orchestrator, never to another worker.

Fixes to shared behavior apply to every title that runs the code, unless the owner gates them to one title. A fix
that follows the game's intended behavior is preferred over a faithful copy of an original bug.

## Branches

`master` is the base for all new work. Tag `ECv0.3.0` marks the point where MM6, MM7 and MM8 first shared one source
line, see [releases](releases.md).

- Branch new work from `master` as `claude/<topic>` or `codex/<topic>`. One task per branch.
- Keep a branch current by rebasing it onto `master` and pushing with `--force-with-lease`. Never merge `master` into
  a branch.
- Land finished work on `master` as a fast-forward or a reviewed pull request. Nobody pushes unreviewed work to
  `master`.
- Commits are never amended and pushed history is never rewritten without an explicit owner request. Fixes go on top.
- Release tags are annotated and stay fixed once pushed. An unpublished local tag may move to a later commit.
- Retire a branch once `master` contains it. Before deleting a branch that `master` lacks, keep its commits in the
  private SSD archive.

## Checkouts

The development SSD holds one checkout, on `master`. A parallel task that needs its own files gets a temporary
worktree next to it, on its own branch, and the worktree is removed once its branch lands. Two writers never share a
working tree or the same files. A worker that only reads may use the main checkout.

The checkout's `build` link points at the shared development build. A worktree builds into its own folder. See
[build and dev setup](build-and-dev-setup.md) for the storage layout and the build wrapper.

## Resources

- **Disk.** The Mac's system disk keeps at least 10 GiB free. That owner floor is the safety stop itself, with no
  extra margin on top. The SSD launcher keeps its own reserve, see
  [external storage](build-and-dev-setup.md#external-development-storage).
- **Memory.** The build wrapper aborts below 30 percent free memory. Check actual load before adding heavy work.
- **Builds.** One local build runs at a time through the wrapper's lock. Leave jobs that you didn't start alone.
- **Worker usage.** The orchestrator checks its own and the OpenAI usage before each wave of workers, and stops at
  the owner's limits rather than buying extra usage.

### Notre Dame CRC

The owner's Notre Dame CRC group workspace runs what the Mac can't afford:

- Diagnostic and full-suite sweeps across many cores, inside one container image built for the project.
- Release-configuration builds with up to 64 cores when the queue accepts them.
- `check_tidy`. Its clang-tidy package lives only in the CRC workspace, so nothing extra is installed on the Mac.

Game data, saves and logs may live in that workspace while it is in use. The Git privacy rules still hold for
anything that comes back. The workspace is removed when a campaign of work ends, and its container package is kept
on the SSD so it can be rebuilt. CRC results find bugs and give green evidence. The final local run on the Mac is what
accepts a release.

## Checks

The [regression policy](testing.md#required-regression-cadence) applies to every writer. Use
[the regular-suite guard](../tools/test_policy.py) with a source-based plan, batch 3–4 coherent steps before focused
checks, and keep full suites for integration and final-candidate checkpoints. Shared changes run the MM7 controls
`Prs.Pr2354`, `Prs.Pr2956` and `Issues.Issue840` plus the tests covering the changed behavior. Never commit or move
`HEAD` while a guarded round or a build runs, because the guard refuses a round whose source changed under it.

A behavior fix needs a green run with the fix and a red run with the fix reverted, see the game test rules in
[.claude/CLAUDE.md](../.claude/CLAUDE.md). For a long checklist, one red build can cover many rows at once. A row whose
fix is green but whose red run is still pending is recorded as such, not accepted. A row closes as not applicable only
on the owner's sign-off.

A milestone cannot be claimed while a required full suite, fresh-process save gate, campaign run or installed check
is missing. A routine batch may defer those, naming the trigger that runs them. Don't repeat unchanged broad checks
to finish another small commit.

## Reviews

Astra reviews a change or a whole release candidate read-only. A review names the revision it read, the files
inspected and the tests it considered. Findings come ordered by severity. The orchestrator verifies each finding
against the source before acting. A finding that would change a game rule or split one title off the shared path goes
to the owner first. Fixes land as new commits.

## Captures

Each meaningful change to what the player sees gets a capture set on the SSD under
`/Volumes/EnrothDev/Enroth-Continuum/artifacts`, with no count cap beyond the disk floor. Captures go to the owner
directly and never into Git. Inspect the whole frame, not only the part under test. Check the HUD, the portraits, the
side panels and the status bar, and say what you saw in the report. The [testing page](testing.md) covers offscreen
capture.

## Where work is recorded

| What | Where |
| --- | --- |
| Why a change is what it is | The commit message, a paragraph on what was wrong and why this is the fix |
| A durable fact the code can't say | The `docs/` page for that subsystem, in the same change |
| Evidence gathered along the way | The report to the orchestrator, private SSD receipts, or a pull request comment |
| Owner decisions and work logs | Private session files on the SSD, outside Git |
| Title status | [MM6](mm6-campaign-status.md), [MM7](mm7-status.md), [MM8](mm8-status.md) |
| Open questions and known bugs | [open-questions.md](open-questions.md) |

A durable fact is something the next engineer needs and can't get from the code: an executable address and what it
does, how the original game behaves, why a rule is what it is. Test counts and dated progress notes are not durable.
Private evidence stays outside Git, see [source and privacy](source-and-privacy.md).

## The live mailbox

`agent_comms/live/` is a local mailbox for agent sessions on this Mac that run apart from the orchestrator. Its
[README](../agent_comms/live/README.md) is the protocol, and Git ignores everything else in it. Write a new file,
never an existing one, and never put game data, passwords, personal data, raw logs, saves or screenshots in it. An
unresolved message moves to a commit message, a docs page or [open questions](open-questions.md) before a session
ends.

## Source

- [tools/test_policy.py](../tools/test_policy.py)
- [tools/check_private_data.py](../tools/check_private_data.py)
- [agent_comms/live/README.md](../agent_comms/live/README.md)
- [.claude/CLAUDE.md](../.claude/CLAUDE.md)
- [HACKING.md](../HACKING.md)
- [AGENTS.md](../AGENTS.md)

See also: [Project overview](project-overview.md), [Testing](testing.md), [Source and privacy](source-and-privacy.md),
[Releases](releases.md)
