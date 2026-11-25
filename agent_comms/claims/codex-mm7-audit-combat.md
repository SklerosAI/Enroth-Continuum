# MM7 combat and consumable admission audit lane — 2026-11-24

Branch: `codex/mm7-audit-combat`. Owner: Codex runtime audit subagent.

Three thrusts: Hour of Power armor consumer; scroll queue rejection retaining
its source item; wand queue rejection retaining charges. Scope:
`src/Engine/Objects/Character.cpp`, `src/Application/Game.cpp`,
`src/Engine/Spells/CastSpellInfo.{h,cpp}`, new
`test/Bin/GameTest/GameTests_MM7CastAdmission.cpp` and its CMake registration.

No lane builds. Tests commit before implementation so the central build can
establish failures. MM7-specific behavior changes preserve MM6 boundaries.
No Actor edits, owner profiles, private game data or installed app changes.
