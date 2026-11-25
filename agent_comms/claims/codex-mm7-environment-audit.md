# MM7 environment audit lane — 2026-11-24

Branch `codex/mm7-audit-environment`, based on `143c64fd1`.
Owner: Codex runtime audit subagent.

At most three thrusts: sunrise-minute caching; non-floor collision pressure
plates with lift/floor controls; document unresolved monster Haste/Day of
Protection behavior without inventing effects.

Own `src/Engine/Graphics/Outdoor.cpp`, `Indoor.cpp`, `Collisions.{h,cpp}`,
new `test/Bin/GameTest/GameTests_MM7EnvironmentAudit.cpp` and its CMake
registration, this claim and the handoff. Item lane owns Character, Item,
Conditions and Engine; Atlas worktree belongs to its separate lane.

No lane builds. Tests precede source changes in separate commits. MM6
precedents are read-only references; preserve current MM6 behavior explicitly.
No profiles, installed apps, private assets or private inventories are changed.
