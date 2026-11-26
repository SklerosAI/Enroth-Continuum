# MM7 Telekinesis event recipient — verified handoff

Branch `codex/mm7-telekinesis-recipient`, reused protected checkout, base `e4a762e8e`.
Claim committed `4ad80f405` before source edits. One major thrust.
Production fix: `5e6590a76`; final regression follow-up: `4b34cd6b9`.

## Problem and intent

A Telekinesis target pick gives its caster the existing 300-tick recovery, which can select another active member before the target event runs. Active-target rewards, damage and reactions therefore land on that next member or a random one. [Upstream issue 2786](https://github.com/OpenEnroth/OpenEnroth/issues/2786) and [PR 2989](https://github.com/OpenEnroth/OpenEnroth/pull/2989) describe the same failure and intended correction. This repair deliberately corrects an inherited quirk; native parity is not the acceptance claim.

## Change

- `EvtContext` carries a default-absent acting-character index. Only MM7 Telekinesis supplies its caster, for map-decoration, interactive-global-decoration and face events.
- The interpreter resolves that index only for `CHOOSE_ACTIVE`: initial recipient, `ForPartyMember`, `ReceiveDamage`, `ShowFace` and `CharacterAnimation`. Resolving the initial active target precedes the ordinary no-active random fallback, so an only-ready caster remains the recipient.
- Explicit fixed, party and random choices retain their meaning. Ordinary events retain their active and random fallback behavior. The MM6 resolver path ignores the acting context. Continuations naturally retain the copied context.
- Recovery, mana, admission, active-slot selection and final spell-cast portrait animation are unchanged. Chest opening/disarm, its no-active refusal, sprite collection and actor loot retain their existing global-active behavior. This does not claim that every Telekinesis consumer uses the caster.

Owned source: `src/Engine/Evt/{EvtContext.h,EvtInterpreter.h,EvtInterpreter.cpp}`, `src/Engine/Spells/CastSpellInfo.cpp`, new `test/Bin/GameTest/GameTests_MM7Telekinesis.cpp`, and its GameTest CMake registration.

## Failure-first evidence

The final legal pre-repair fixture uses a Wizard with learned Telekinesis and Earth 10/Master, ordinary mana cost and no AllMagic. Seven recipient regressions fail before the production change:

- Original cauldron via actual spellbook, deferred admission, projected decoration, mouse click and frames, from a floor-resolved dry position. The bonus lands on the next ready member.
- Original cauldron while the caster is the only ready member; all are recovering after the pick and the bonus lands elsewhere.
- Original locked-door event after selecting its authored locked branch; the original status message confirms that path, then the wrong member reacts.
- The original well damage instruction, isolated from random reward branches, damages the wrong member.
- Active aliases in `ForPartyMember`, `ShowFace` and `CharacterAnimation` each affect the wrong recipient.

Preliminary terrain/no-active accessor, deferred-UI and current-stat-storage setup issues remain separately classified in private logs. They are excluded from product failure counts. The final caster portrait is intentionally overwritten by the existing spell recovery reaction; tests preserve that behavior and separately check the exact contextual face/reaction opcode effect.

## Verified results

- 47/47 focused MM7 cases pass without skips: 10 Telekinesis tests, 6 separately owned Paperdoll tests, existing Telekinesis decoration/global/map and duplicate-gold controls, plus event/condition/scroll/admission controls.
- 10/10 MM6 cases pass without skips: explicit acting-context scope guard, event variable/first-map/reputation/skill/character-bit checks, startup, and three existing monster-combat controls in separate fresh processes. MM6 data and nine existing rules were explicit read-only inputs; rules seeded RAMFS and remain byte/metadata unchanged. A missing-rules preflight refused before tests and remains separately recorded.
- Changed-file cpplint and diff checks pass. Parent production review of immutable `5e6590a76` found no issue; independent peer review is managed by the parent.

All builds used the existing source-owned Release prefix, network denial, isolated toolchain, three jobs and one global build slot. Only GameTest was rebuilt. Full dependency contents and raw/installed `3dd3a3eec` MM7 helper identities remain unchanged. No app assembly, installation, visible execution, owner-save probe or live profile write occurred.

## Integration and ownership

The owned external source tree contains the original fa27 archive plus the tracked `3dd3a3eec` encoding style overlay, this lane's exact tracked files, and a separately owned Paperdoll test/fix. The Paperdoll regression comes from `31f8e2a28`, and `UICharacter.cpp` from parent-reviewed `e81b1a5c3`; they are not committed into this branch. Their baseline has three failing replacement tests and three passing controls, then all six pass with the independent fix. Parent owns branch consolidation and the next fresh tracked-source integration build.

Raw logs, original-data locators, detailed source manifests, exact binary identities and per-scope overlay proofs remain ignored under `local-game-data/mm7/audit-2026-11-24/telekinesis-recipient/`. No proprietary files or detailed asset inventory entered Git. Shared wiki/audit updates are left to the parent after integration. After verified consolidation, return the protected checkout to neutral `master` and retire this temporary ref.
