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
total 127 (22 prior + 29 UI + 76 maps). Probe 12 is dialogue-obscured, some starts dark/close, and
one fractional fallback-sector query remains unattributed. See the [continuation
register](../project/MM7_AUDIT_FOLLOWUP_2026-11-25.md).

| Title | Owner | Current state | Next coordination point |
| --- | --- | --- | --- |
| MM7 | Codex | Fresh full tracked-source Release `abc24bdafc65`, sixteen repairs and native Atlas controls installed headlessly. Default 806=786+20 exact expected skips; enabled 55=54+1, all twenty covered; Unit 1,125+45 enabled, Encoding 47, MM6 controls ten. All 80 fresh durability children, four copied-owner loads/off refusal, native writer/two sealed-helper loads and final 29 UI/76 map frames pass. Curated 127 references. Inherited MM6 and owner files unchanged; zero staged apps. Temporary refs retired, protected checkout neutral. | Component route PASS; no current overlay exception or fresh wrapper end-to-end claim. Next headless follow-up: normal dismissal and world capture behind probe 12's story dialogue, plus attribution of one fractional fallback-sector query. No feature lane is currently active. Visible/physical input, heard media, long play, exhaustive semantics and Strange Temple settled-native placement remain open. |
| MM6 | Claude Code | Stage 2 active on `claude/mm6`, pushed to `origin` on 2026-11-23. Chain C0-C9 passes headlessly. An end-to-end playthrough is NO-GO: reading a spellbook, scrolls, wands, enchanted weapons and a few events end the game. | Fix the playthrough blockers, B1 first. See `docs/mm6-playthrough-go-no-go.md` and `docs/mm6-campaign-status.md` on `claude/mm6`. |
| Integration | Both title owners | `master` is neutral and has neither title's latest work. `claude/mm6` consolidated its docs into `docs/` on 2026-11-19, while `codex/mm7` still uses `.llm-wiki/` and `project/`. | Reconcile the two doc layouts when the branches next meet on `master`. |
