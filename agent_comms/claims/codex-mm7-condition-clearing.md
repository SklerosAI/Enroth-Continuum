# MM7 condition clearing

- Owner: Codex runtime-audit subagent.
- Branch: `codex/mm7-audit-condition-clearing`, protected reused checkout.
- Base: `26a95655a`.
- Exactly three behavior thrusts: Divine Restoration appearance; event/scripting appearance clearing; defeat/respawn appearance.
- Runtime scope: `Character.{h,cpp}`, `EvtVariables.cpp`, `GameBindings.cpp`, `Game.cpp`.
- Tests: new `GameTests_MM7ConditionClearing.cpp` and CMake registration/private scripting-header dependency.
- Explicit MM7 appearance gate preserves MM6 call-site behavior. Keep Divine Intervention's Zombie exclusion and Reanimate's intentional application.
- Tests and repair are separate commits. Parent owns all central builds and tests until it grants a verification lease.
- No private data, saves, captures or raw logs enter Git. No installed-app or profile work.
- Status: frozen for parent consolidation. Parent verified baseline seven appearance failures, repaired 9/9 focused cases, four fresh MM6 controls and changed C++ lint. Broad gates/candidate rebuild remain parent work.
