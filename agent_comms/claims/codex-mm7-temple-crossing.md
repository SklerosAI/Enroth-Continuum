# MM7 Temple trap crossing

- Owner: Codex runtime-audit subagent.
- Branch: `codex/mm7-audit-temple-crossing`, reused protected checkout, base `7df82f438`.
- Exactly three thrusts: walking acceptance; jumping/landing acceptance; normal headless and hidden-GL verification.
- Owned tracked file: `test/Bin/GameTest/GameTests_MM7TempleOfMoon.cpp`; this claim and final handoff.
- Authorized verification extension: `GameTestMain.cpp` admits only the two exact Temple names to MM7's hidden capture filter list. Required disabled-test opt-in, title isolation, hidden/focus/grab and profile safeguards are unchanged.
- No production code, data manipulation, synthetic pressure plates or manually invoked trap events. This is an authored timer trap.
- Parent owns central builds/runs until a verification lease. No lane build tree, visible app, installed profile or save changes.
- Exact upstream #2276 location is unconfirmed; the packet covers a nearby authored stair/trap traversal without claiming the reporter's exact reproduction.
- Optional hidden capture requires the existing validated temporary PNG path and hidden/non-grabbing real-renderer assertions.
- Status: frozen for consolidation. Central compilation and all four headless cases passed; both independent hidden OpenGL cases/captures passed and were inspected. No runtime repair. Private geometry and logs stay ignored.
