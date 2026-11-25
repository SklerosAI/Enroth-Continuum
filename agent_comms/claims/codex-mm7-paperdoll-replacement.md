# MM7 paperdoll main-hand replacement

- Owner: Codex runtime-audit subagent; branch `codex/mm7-paperdoll-replacement`, base `e4a762e8e`.
- One major thrust: correct MM7 low-mastery spear main-hand replacement without weakening offhand eligibility.
- Exact owned files: `src/GUI/UI/UICharacter.cpp`, new `test/Bin/GameTest/GameTests_MM7PaperdollReplacement.cpp`, its CMake registration, this claim and final handoff.
- Real paperdoll-input regression commit precedes the separate repair commit. No Event files or other lane files.
- Native and earliest-source behavior share the overbroad guard. This is an explicit intended UI correctness improvement, not a native-parity restoration.
- Keep Spear Master requirements for retained-spear offhand/shield combinations, Sword/Dagger dual-wield routing and all non-MM7 behavior.
- No build, source-owned overlay, install, visible launch or owner writes in this lane. Central build access waits for the serialized Telekinesis verification window.
- After verification consolidate into `codex/mm7` and archive this temporary managed checkout/ref without losing private data.
- Focused status: original first three cases failed and last three controls passed; fixed run passes all six cases/25 scenarios within 47/47 combined controls. Broader integration remains pending. Production paperdoll scope is frozen; the same checkout's two later test-only capture thrusts have their own claim.
