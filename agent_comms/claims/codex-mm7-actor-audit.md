# MM7 actor audit lane — 2026-11-24

Owner: Codex subagent `rules_audit`, branch `codex/mm7-audit-rules`.

Three thrusts only: retaliation actor index, indoor summon height, and a
read-only review of monster Haste/Day of Protection semantics.

Owned files: `src/Engine/Objects/Actor.cpp`, new
`test/Bin/GameTest/GameTests_MM7ActorAudit.cpp`, its CMake registration, and
this lane's claim/handoff. Other MM7 lanes own character and spell dispatch.
MM6 remains Claude-owned. Changes preserve MM6 behavior behind MM7 checks.

Tests are committed before fixes. The parent runs builds and checks centrally;
this lane consumes no build slot. No private data, logs or derived content
enters Git.
