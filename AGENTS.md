# Enroth Continuum agent notes

This repository is a fork of [OpenEnroth](https://github.com/OpenEnroth/OpenEnroth). Preserve its history, license,
notices, and attribution. Read `CREDITS.md` and `docs/upstream.md` before changing attribution.

## Docs

`docs/` is the project's knowledge base, built on the University of Notre Dame CRC `llm-wiki-memory-template` pattern.
Start with `docs/README.md` and `docs/index.md` when looking for durable project knowledge, and follow `docs/SCHEMA.md`
when updating it. Treat current source and tests as authority over docs pages. Update the page that owns a fact in the
same change that alters it, and add a line to `docs/log.md` for a dated milestone. Routine fixes need no docs entry.
Reasoning about a change goes in its commit message, not in a docs page or a handoff file.

For parallel work, read `docs/agent-workflow.md` and run `git worktree list` before editing. `master` is neutral
integration. `codex/mm7` is the single continuing MM7 branch and `ECv0.1.0` and `ECv0.1.1` are the fixed MM7 release
tags. MM6 lanes integrate into `claude/mm6`. Use temporary branches and worktrees for concurrent changes, then
consolidate verified work into the title's branch and remove the temporary checkouts and refs at round end.
`mm8-isolated-runtime` is reserved, not an implemented MM8 runtime. Coordinate file ownership through lane branch names
and the local `agent_comms/live/` mailbox, and leave active Claude MM6 worktrees alone.

For a resumed task, start with the title's status page, `docs/mm7-status.md`, `docs/mm6-campaign-status.md` or
`docs/mm8-status.md`, and
`docs/open-questions.md`. Then open only the source, tests and docs page for the named gate. Docs pages are
references, not a required full reread. Follow the required regression cadence and guard in `docs/testing.md`. Full
chains belong to affected transaction/campaign milestones.

On the attached SSD, worktree, cache, capture and development-artifact counts are uncapped. The mounted development image's
size is the only space limit. Use resources that accelerate development and reconcile temporary work at round end. Codex leads MM8 planning
and assigns Claude and subagent lanes. Maintain at least 10 GB free disk space. At round end, keep one branch and one
worktree per title. Preserve uncommitted changes, local-only commits and ignored private files before retiring temporary
checkouts. Keep branch refs until their work is merged or judged equivalent, then retire temporary refs. Never merge an
experimental branch merely to free space. Prefer Codex's worktree archive action for managed worktrees when it is
available.

## Testing policy

Agents MUST follow `docs/testing.md#required-regression-cadence` and use `tools/test_policy.py` for local regular
C++ unit/game regression rounds. Batch 3–4 coherent steps, then run focused checks. Isolated MM8 work requires no
unrelated MM6/MM7 reruns. Shared changes require the three MM7 baseline controls and relevant affected-title tests.
Full suites belong to meaningful shared-runtime integration or final-candidate checkpoints. Campaign/save gates
follow the affected transaction boundary. Do not invoke broad `Run_*` targets or regular binaries directly to bypass
the guard. Existing specialized capture/profile/campaign runners retain their safety checks and the same cadence.
A short task, failure or ABI/save issue needs a recorded reason for an earlier check. Report deferred checks and
their next trigger. Documentation, storage inspection and tooling changes do not trigger gameplay suites.

## Testing policy

Agents MUST follow `docs/testing.md#required-regression-cadence` and use `tools/test_policy.py` for local regular C++ unit/game
regression rounds. Batch 3–4 coherent steps before focused checks. Shared changes require the three MM7 baseline
controls and relevant affected-title checks. Full suites belong to shared integration and final-candidate boundaries.
Do not invoke broad `Run_*` targets or regular binaries directly to bypass the guard. Specialized capture runners
retain their own admission and resource checks. Documentation, storage inspection and tooling need no game suite.

## App replacement policy

Unless the owner explicitly says otherwise, every installed-app rebuild replaces
the prior Enroth Continuum app completely. Delete superseded installed bundles
and staged app artifacts after the replacement is verified. Do not keep an old
app version as a rollback copy: repair or migrate saved games for the current
build when necessary. This policy does not authorize deleting profiles or saves
outside an explicitly scoped repair or cleanup task.

Never copy or upload private GOG installers, extracted game files, proprietary strategy-guide text, saves, backups,
local logs, private mods, or detailed asset inventories to this public repository or its docs. `local-game-data/*` is
ignored except its tracked README. Summarize private checks only at a high level and without redistributable content.
See `docs/source-and-privacy.md`.

Do not treat an MM6 or MM8 title screen, parser probe, or partial map load as a playable campaign. Keep MM7, MM6, and
MM8 runtimes and profiles separate. Consult `docs/mm7-status.md`, `docs/mm6-campaign-status.md` and
`docs/project-overview.md` for current evidence.
