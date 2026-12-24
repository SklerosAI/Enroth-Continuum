# Enroth Continuum agent notes

This repository is a fork of [OpenEnroth](https://github.com/OpenEnroth/OpenEnroth). Preserve its history, license,
notices, and attribution. Read `CREDITS.md` and `docs/upstream.md` before changing attribution.

## Docs

`docs/` is the project's knowledge base, built on the University of Notre Dame CRC `llm-wiki-memory-template` pattern.
Start with `docs/README.md` and `docs/index.md` when looking for durable project knowledge, and follow `docs/SCHEMA.md`
when updating it. Treat current source and tests as authority over docs pages. Update the page that owns a fact in the
same change that alters it, and add a line to `docs/log.md` for a dated milestone. Routine fixes need no docs entry.
Reasoning about a change goes in its commit message, not in a docs page or a handoff file.

`master` is the single base branch. The `ECv0.3.0` release consolidated MM6, MM7 and MM8 on one source line, and new
work for every title branches from `master`. `ECv0.1.0` and `ECv0.1.1` are the fixed MM7 release tags. The former
per-title branches `claude/mm6`, `codex/mm7` and `codex/mm8` are retired, and their history stays reachable through
`master`. Read `docs/agent-workflow.md` before parallel work. It describes who orchestrates, writes code, reviews and
runs cluster jobs. `mm8-isolated-runtime` is reserved, not an implemented MM8 runtime.

For a resumed task, start with the title's status page, `docs/mm7-status.md`, `docs/mm6-campaign-status.md` or
`docs/mm8-status.md`, and
`docs/open-questions.md`. Then open only the source, tests and docs page for the named gate. Docs pages are
references, not a required full reread. Follow the required regression cadence and guard in `docs/testing.md`. Full
chains belong to affected transaction/campaign milestones.

On the owner's Mac there is one checkout on the development SSD, on `master`. Cache, capture and development-artifact
counts on the SSD are uncapped and the mounted development image's size is the only space limit there. Keep at least
10 GiB free on the Mac system disk. Preserve uncommitted changes, local-only commits and ignored private files before
retiring a temporary branch. Keep a branch ref until its work is merged or judged equivalent. Never merge an
experimental branch merely to free space.

## Testing policy

Agents MUST follow `docs/testing.md#required-regression-cadence` and use `tools/test_policy.py` for local regular
C++ unit/game regression rounds. Batch 3–4 coherent steps, then run focused checks. Isolated MM8 work requires no
unrelated MM6/MM7 reruns. Shared changes require the three MM7 baseline controls and relevant affected-title tests.
Full suites belong to meaningful shared-runtime integration or final-candidate checkpoints. Campaign/save gates
follow the affected transaction boundary. Do not invoke broad `Run_*` targets or regular binaries directly to bypass
the guard. Existing specialized capture/profile/campaign runners retain their safety checks and the same cadence.
A short task, failure or ABI/save issue needs a recorded reason for an earlier check. Report deferred checks and
their next trigger. Documentation, storage inspection and tooling changes do not trigger gameplay suites.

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
