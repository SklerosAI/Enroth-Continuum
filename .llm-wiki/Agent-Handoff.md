---
type: index
up: "[[Home_Enroth-Continuum]]"
tags: [handoff, agents, mm7, mm6]
---

# Agent Handoff

The starting brief for an agent picking up Enroth Continuum. Check it against the repository before acting.

## Read first

1. Run `git status --short --branch`, `git worktree list` and `git log -1 --oneline` in the checkout you mean to use.
2. Read [AGENTS.md](../AGENTS.md), `agent_comms/CURRENT_WORK.md` and the [Current Delivery Order](Current-Delivery-Order.md).
3. For MM7 read [Campaign Status](Campaign-Status.md), [MM7 Playthrough Go/No-Go](MM7-Playthrough-Go-No-Go.md),
   [Open Questions](Open-Questions.md) and the [audit checklist](../project/MM7_AUDIT_CHECKLIST.md). For MM6 switch to
   `claude/mm6` and read its `docs/index.md`.
4. For the engine read the [Engine Architecture and Runtime Map](Engine-Architecture-and-Runtime-Map.md), and for what
   may enter Git the [Source and Privacy Boundary](Source-and-Privacy-Boundary.md).

## Current state — 2026-11-25

- **MM7** is owned by Codex on `codex/mm7` in main. Fresh complete tracked-source Release `abc24bdafc65` and
  native Atlas controls are installed, with sixteen repairs. Exact 806/55 GameTest gates, all units plus 45
  enabled fixtures and 47 Encoding cases, ten MM6 controls, 80 fresh durability children and copied-owner/helper
  loads pass. The curated set is 127 inspected references (22 prior + 29 final UI + 76 map frames), with failed
  attempts separate. All temporary MM7 refs are merged/retired, managed checkouts archived, protected checkout
  neutral `master`; 28 historical claims retired. Fully headless operation remains required. Current
  source/build/provenance are retained in `final-abc24bdafc65/` under the owned tools root, with no current
  overlay exception. See [MM7 Final Audit](MM7-Final-Audit.md) and the
  [exact resume handoff](../agent_comms/handoffs/2026-11-25-codex-mm7-abc24-installed.md).
- **Headless diagnostic closure.** The test-only normal-Escape map follow-up is merged/ref-retired and its world
  image inspected; default pixels are unchanged. The fractional sector warning has an exact encounter-spawn
  arithmetic reproduction (source-supported caller inference, no dynamic stack). Hidden Atlas WebKit navigation
  passes five views at two sizes with ten inspected viewport images and an inert bridge. Curated total is 138;
  installed runtime/frozen build remain unchanged. No further demonstrated defect or mandatory executable
  headless gate was found. Ordinary Mac, heard-media, owner recording and graphical long-play acceptance need a
  later phase outside the current headless instruction; see the [completion matrix](../project/MM7_AUDIT_COMPLETION_MATRIX_2026-11-25.md).
- **MM6** is owned by Claude Code on `claude/mm6`, in `enroth-worktrees/mm6-control-center`, pushed to `origin`.
  Its curated `docs/` is the MM6 source of truth. The MM6 pages and `project/MM6_*` packets on this branch are not current.
- **MM8** is reserved. The Atlas detects its data and offers no Play action.
- **Installed app.** November 25 fresh tracked-source Release MM7 runtime `abc24bdafc65` with native Atlas controls; deep
  strict signatures, inherited MM6 identity and headless installed-helper smoke pass. MM6 remains `626f5f431`
  byte-identically. Profiles/recordings are unchanged; prior app/stages and superseded raw helper removed with records. All 13 postflight checks pass; fresh abc24 source/build/raw helper remain retained. The required source-owned
  [component build/test/install route passes](../project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md); a fresh
  current end-to-end wrapper run and visible/audible acceptance are not claimed. See [Release Milestones](Release-Milestones.md).

## App replacement policy — 2026-11-21

Unless the owner says otherwise, every app rebuild removes all superseded installed and staged app bundles once the
replacement is verified. No old app version is kept for rollback. Saved games are repaired or migrated for the new
build when needed. The policy does not by itself allow deleting profiles or saves.

## Title ownership and checkouts

Codex is the sole arbiter and delivery owner for MM7: the working gate, audit, defects, acceptance evidence and lane
decisions. Claude Code owns all MM6 work on the same terms. Neither may redirect, accept or change the other title's
work without a new owner instruction. `master` is neutral integration.

While a round runs there is no cap on worktrees or branches, and at least 10 GB of disk stays free. A round ends with
one branch and one worktree per title. Use `codex/` and `claude/` branch prefixes. `tools/check_worktree_budget.py`
still enforces an older five-per-owner cap, so read its counts, not its verdict. Never build an MM6 helper into the MM7
slot or touch another title's profile, see [Runtime Isolation](Runtime-Isolation.md).

## Evidence and reporting standard

Label evidence precisely. **Inventory** means found or indexed. **Parse** means bounded decoding. **Semantic** means a
field or rule meaning checked against evidence. **Offline implementation** means title-specific effects executed in
focused tests. **Runtime** means seen or heard in the installed engine. **Campaign** means progression and durable
save and reload observed. Advance a checklist item only at the level its wording requires.

A finding reports its source and locator, method and commit, the observed fact, the engine consumer, confidence, the
change or acceptance check it needs, and its privacy class. Per-ID tables, decoded data, hashes, save bytes, captures
of original game content and command logs stay in ignored local storage. Public pages state conclusions.

The owner's shipped GOG data settles exact content and IDs and stays private. Guides explain intended mechanics and are
reconciled against the data and the engine. Source shows what the engine does now, not that the game is correct.
Record a disagreement with its source, date and confidence instead of silently picking one side.

## Attribution

Preserve OpenEnroth history, LGPL notices and contributor credit. See [CREDITS.md](../CREDITS.md),
[project/UPSTREAM.md](../project/UPSTREAM.md) and [LICENSE](../LICENSE).

See also: [Current Delivery Order](Current-Delivery-Order.md), [Campaign Status](Campaign-Status.md), [Open Questions](Open-Questions.md), [Release Milestones](Release-Milestones.md), [Agent Play Knowledge and Control Contract](Agent-Play-Knowledge-and-Control-Contract.md), [Private Companion Wiki](Private-Companion-Wiki.md).
