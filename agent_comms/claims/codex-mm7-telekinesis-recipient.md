# MM7 Telekinesis event recipient

Owner: Codex content audit lane, assigned by MM7 integration lead.
Branch: codex/mm7-telekinesis-recipient in the reused protected checkout.
Base: e4a762e8e69306eb5ed0f6d01f5bf3759ff5a299. One major thrust, maximum three.

Exclusive source scope: src/Engine/Evt/EvtContext.h; src/Engine/Evt/EvtInterpreter.h; src/Engine/Evt/EvtInterpreter.cpp; src/Engine/Spells/CastSpellInfo.cpp; test/Bin/GameTest/GameTests_MM7Telekinesis.cpp; test/Bin/GameTest/CMakeLists.txt. Claim/handoff files are lane-owned coordination.

Reproduce before repair, using private shipped data only locally. Explicit caster context is only supplied for MM7 Telekinesis map events. Resolve every active-character recipient while preserving fixed, party and random targets, normal interactions, MM6 behavior, mana and admission/recovery rules. This deliberately corrects inherited behavior; native parity is not claimed.

Validation: failure-first cauldron and locked-door plus damage/reaction/animation and target-policy controls; focused source-owned GameTest rebuilds with exact tracked overlays, one global build slot, three jobs, network denied. Preserve original source/provenance, full dependency unit and raw/installed helper. Run existing MM7 and MM6 shared-event controls. No installation or visible execution. Raw data, saves, hashes and logs remain private/ignored.

Verified 2026-11-25: production commit `5e6590a76`, final regression follow-up `4b34cd6b9`. Seven legal failure-first recipient cases reproduce; all 47 focused MM7 checks and 10 MM6 checks pass without skips. One major thrust completed; awaiting parent review/integration. External source overlay additionally carries the separately owned Paperdoll regression/fix, with independent tracked provenance; no Paperdoll source is committed on this branch. Raw/installed MM7 helpers and complete dependency unit remain unchanged. See the lane handoff.
