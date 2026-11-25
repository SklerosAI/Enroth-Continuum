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
gameplay/Temple lanes are merged and their refs retired. Removable managed checkouts are archived;
the protected chat checkout is temporarily reused for the three-thrust Mac MM7
identity preparation lane, then returns to neutral `master`. Claude manages its own
active MM6 lanes. Every MM7 worktree stayed within three major thrusts per round.
See [MM7 audit round](../project/MM7_FINAL_AUDIT_2026-11-24.md).

## Active and queued work

November 25 continuation: exact final `3dd3a3eec` durability/owner/helper-load
checks and four more hidden frames pass (22 references total). Two bounded
behavior lanes now reproduce inherited Telekinesis recipient and paperdoll
replacement quirks. The protected checkout runs `codex/mm7-telekinesis-recipient`;
managed `mm7-paperdoll-audit` runs the separate UI lane. Shared test builds are
serialized, the installed app stays fixed, and both lanes consolidate at round
end. See the [continuation register](../project/MM7_AUDIT_FOLLOWUP_2026-11-25.md).

| Title | Owner | Current state | Next coordination point |
| --- | --- | --- | --- |
| MM7 | Codex | Source-owned Release `3dd3a3eec`, fourteen repairs and native Atlas controls installed headlessly. Full 790 default/55 enabled selections, all unit cases, 47 Encoding/16 focused controls, 80 fresh save/chain children and four copied-owner loads plus expected off refusal pass. Eighteen references inspected. Inherited MM6, profiles/recordings unchanged; prior app/stages removed. All MM7 temporary refs consolidated; protected checkout neutral master. | Component dependency/engine/test/install milestone PASS; full audit remains open for visible/audible acceptance and native/reference questions. Final `3dd3a3eec` style overlay/rebuild, exact 790/55/unit/Encoding/focused gates and installation pass. Save/owner/render proofs remain pre-style `fa27de3dc` evidence, not final-binary reruns. See `project/MM7_SOURCE_OWNED_MILESTONE_2026-11-25.md`. |
| MM6 | Claude Code | Stage 2 active on `claude/mm6`, pushed to `origin` on 2026-11-23. Chain C0-C9 passes headlessly. An end-to-end playthrough is NO-GO: reading a spellbook, scrolls, wands, enchanted weapons and a few events end the game. | Fix the playthrough blockers, B1 first. See `docs/mm6-playthrough-go-no-go.md` and `docs/mm6-campaign-status.md` on `claude/mm6`. |
| Integration | Both title owners | `master` is neutral and has neither title's latest work. `claude/mm6` consolidated its docs into `docs/` on 2026-11-19, while `codex/mm7` still uses `.llm-wiki/` and `project/`. | Reconcile the two doc layouts when the branches next meet on `master`. |
