# Current work board — 2026-11-25

The owner authorized the full MM7 audit on November 24 alongside Claude's MM6 completion work. Stage 1 closed on 2026-11-11; stages 2 and 3 are active.
The current round is fully headless with periodic private offscreen captures. This
board is the current coordination surface, and `PLAN.md` holds the stage
gates. Live notes between the agents go in the ignored `agent_comms/live/`
mailbox.

## Title authority and worktrees

- Codex is the sole arbiter and delivery owner for MM7. Codex assigns and
  accepts MM7 work.
- Claude Code is the sole arbiter and delivery owner for MM6. Claude assigns
  and accepts MM6 work.
- There is no worktree or branch count cap while a round is running. The
  10 GB free-disk floor is hard. Each round ends with one branch and one
  worktree per title. `tools/check_worktree_budget.py` still enforces an
  older five-per-owner cap, so read its counts, not its verdict.

Continuing checkouts: the main checkout on `codex/mm7` and
`enroth-worktrees/mm6-control-center` on `claude/mm6`. All bounded temporary MM7
gameplay/Temple and Telekinesis/paperdoll lanes are merged and their refs retired. Removable managed checkouts
are archived; the protected chat checkout is neutral `master`. Claude manages its own active MM6 lanes. Every
MM7 worktree stayed within three major thrusts per round. Twenty-eight historical claims are retired.
See [MM7 audit round](../project/MM7_FINAL_AUDIT_2026-11-24.md).

## Active and queued work

The November 25 continuation is integrated and installed at fresh tracked-source `abc24bdafc65`, with sixteen
repairs. No source/build/game lane remains active; current work is final reporting/postflight. Telekinesis
recipient and spear replacement are resolved intentional improvements to inherited quirks; monster preference
count is accepted preserved metadata. All exact final automated, durability, owner/helper-load and hidden
rendering gates pass. All 29 final UI frames match accepted bytes and all 76 map frames are reviewed: curated
total at that checkpoint is 127 (22 prior + 29 UI + 76 maps). The subsequent one-thrust test-only lane confirms
normal dialogue dismissal and exposes the world, preserving default pixels; it is merged/ref-retired. Exact
encounter-spawn candidate arithmetic supports attribution of the fractional query, without a dynamic stack.
Hidden Atlas WebKit passes five views at two sizes with ten inspected viewport frames and an inert bridge.
Current curated total is 138. The accepted app/build/owner files remain unchanged. Independent review found no
further demonstrated runtime defect or mandatory executable headless gate. Ordinary Mac input/window commands,
heard media, owner recording and long graphical play require a later phase outside the headless instruction.
See the [continuation
register](../project/MM7_AUDIT_FOLLOWUP_2026-11-25.md).

| Title | Owner | Current state | Next coordination point |
| --- | --- | --- | --- |
| MM7 | Codex | Fresh tracked-source Release `abc24bdafc65`, sixteen repairs/native Atlas controls installed. Final automated, 80-child durability, copied-owner/helper and hidden rendering gates pass. Diagnostic dialogue/world and source-based fractional query follow-ups are dispositioned; hidden WebKit five-view/two-size navigation passes. Curated 138 references. Installed app, frozen build, MM6 and owner files unchanged; zero staged apps. Temporary refs retired, protected checkout neutral. | Headless gates PASS within recorded scope; no further demonstrated defect or mandatory executable headless gate. Full acceptance awaits ordinary Mac input/window behavior, heard media, owner recording and long graphical play outside current headless instruction. Strange Temple settled-native reference remains unobserved, without a justified repair. No feature lane active; no repeated full gates/wrapper needed without a new change or reproducer. |
| MM6 | Claude Code | Stage 2 active on `claude/mm6`, pushed to `origin` on 2026-11-23. Chain C0-C9 passes headlessly. An end-to-end playthrough is NO-GO: reading a spellbook, scrolls, wands, enchanted weapons and a few events end the game. | Fix the playthrough blockers, B1 first. See `docs/mm6-playthrough-go-no-go.md` and `docs/mm6-campaign-status.md` on `claude/mm6`. |
| Integration | Both title owners | `master` is neutral and has neither title's latest work. `claude/mm6` consolidated its docs into `docs/` on 2026-11-19, while `codex/mm7` still uses `.llm-wiki/` and `project/`. | Reconcile the two doc layouts when the branches next meet on `master`. |
