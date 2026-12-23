# Cross-game Dragoon and Minotaur plan

The first two character families planned for MM6, MM7 and MM8 and the deferred Atlas transfer interpreter.

## Scope and present boundary

On 2026-11-27 the owner selects **Dragoon and Minotaur** as the first character-transfer cohort along
**MM6 → MM7 → MM8**. Both custom class families must be available in all three games before their transfer route
is accepted. Support individual case-by-case mappings first, with procedural conversion profiles and explicit
overrides as a later option. This is a planning request and does not authorize immediate cross-game class or
transfer implementation. Current MM8 C4/C5 foundation work continues independently.

MM7 Dragoon is already implemented, with its source-backed behavior in [MM7 Dragoon](mm7-dragoon.md).
MM8 has a native Minotaur family in the owned data, but no playable fork runtime yet. The enhanced MM8 definition,
MM6/MM7 Minotaur, MM6/MM8 Dragoon and the transfer interpreter remain planned work.

## Minotaur magic and progression

Self Magic means **Body, Mind and Spirit**, with the complete progression in all three schools. Add full **Light**
progression in MM6 and MM8. In MM7, the Light route uses Light and the evil/Dark route uses **Dark instead of Light**.
The alignment choice is part of the character's saved class progression, rather than a cosmetic name.

| Game | Self schools | Additional school | Final mastery target |
| --- | --- | --- | --- |
| MM6 | Body, Mind, Spirit | Light | Master, the title's current highest mastery |
| MM7 | Body, Mind, Spirit | Light on the Light route, Dark on the evil route | Grandmaster at the appropriate final promotion |
| MM8 | Body, Mind, Spirit | Light | Grandmaster at Minotaur Lord |

The existing MM8 plan remains precise: base Minotaur can train each of Body/Mind/Spirit/Light through Master,
and Lord unlocks Grandmaster. Promotion raises eligibility. Skill points, paid training, books, spell learning and
casting costs follow ordinary title rules. See [the MM8 class definition](mm8-mods-and-custom-characters.md#minotaur-and-minotaur-lord).

MM6 has three sequential class forms. MM7 has a base form, a first promotion and alternative Light/Dark final forms.
MM8 has a base form and one promotion. Define promotion names, intermediate caps and class-specific quest
adapters separately for MM6/MM7 before implementation. MM7's pre-alignment school availability also needs an explicit
rule. The final definition must provide every requested school and its full progression on the selected route.
MM6 currently has no Grandmaster mechanic, so the planned native ceiling there is Master.

Preserve the Minotaur's martial identity and the MM8 equipment/mastery targets already agreed. Derive HP/SP,
Meditation and trainer access from each title's verified rules and an explicit class definition. Record the MM6/MM7
balance choices before coding them. Creation, training, spellbooks, casting, promotions and saved characters must
consult the same definition, including characters imported from another title.

## Dragoon in all three games

Use the implemented MM7 Dragoon as the reference for its Spear/Air identity, optional skills, growth, promotions
and guarded saves. Keep its existing base, first promotion and Light/Dark final forms intact. Its current definition
has no special elemental melee packet or Aegis ability.

Add separate MM6 and MM8 definitions through the shared class-registration contract, adapting to their three-form
and two-form families. Map skills and mastery ceilings to mechanics each title supports. MM6's absent
MM7-only skills need explicit substitutions or omissions in its definition. Do not import MM7 native numbers,
quest IDs or class formulas as though they were shared game data.

MM6/MM7 entry uses their creation and character-import paths. MM8 also uses the generic Adventurer's Inn offer,
hire, dismiss and rehire hooks. Porting these families does not require adding MM8's roster model to MM6 or MM7.

## Atlas identity and conversion contract

Give each class family a stable namespaced key, with separate promotion and alignment tags and per-title
definitions. Give each individual character its own stable identity. Neither a class name nor a current party slot
is an individual identity. Native class, skill, spell, item, portrait and roster numbers remain title-specific.

The versioned neutral character record preserves earned progression, equipment provenance, appearance bindings and
required mod capabilities. A conversion profile maps that record into a new destination character and previews
changes before committing a new save slot. Preserve the source save and its other party members. Do not transfer
quest bits, event state or native file bytes. First prove the Dragoon/Minotaur pair, without requiring support for
every class or a fixed two-person limit on the games themselves.

Manual conversion records the reviewed mapping for that character. Procedural conversion selects a versioned
profile by source title, destination title, family, promotion and alignment, then applies explicit per-character
overrides. Translate earned mastery and legal training eligibility separately. A destination's higher ceiling does
not automatically grant the extra rank, spells or promotion rewards.

The MM7 evil Minotaur creates a specific boundary: Dark progression must receive a reviewed mapping when the next
title's planned Minotaur uses Light. Define that profile's mastery, learned-spell and progression substitutions
before enabling this route. Preview each change and retain the lossless source record. An unmapped spell or class
feature blocks publication until a case-specific choice or procedural rule resolves it.

Use verified native portrait/body resources where suitable and validated private custom assets where needed.
Keep a safe, explicit appearance fallback. Missing required class definitions or incompatible feature toggles
refuse the load or transfer before changing the running party. Never erase custom progression to force compatibility.

## Deferred implementation order and acceptance

The [Three Rings of Arcomage](arcomage-three-rings.md) are a planned portable collection for this interpreter.
Their stable artifact identities, compatible effects and cross-game uniqueness require their own reviewed mappings
and transfer receipts. Recording that requirement does not enable item transfer now.

1. Finish the relevant vanilla title, class/catalog hooks and durable save boundaries.
2. Specify and implement both families per title, retaining MM7 Dragoon's existing behavior. Include creation,
   promotions, ordinary training/casting, equipment, UI and native save extensions.
3. Prove fresh-process save/load for each family and the MM7 Minotaur's Light and evil/Dark branches.
4. Add reviewed individual MM6-to-MM7 and MM7-to-MM8 transfers for the Dragoon/Minotaur pair, with previews and
   unchanged source saves. Test destination party capacity, missing definitions, unsupported items and failed writes.
5. Generalize those mappings into procedural profiles with deterministic results, explicit overrides and saved
   conversion receipts. Cover MM6 Master versus later Grandmaster eligibility and the MM7 Dark-to-MM8 Light boundary.

This plan adds no current runtime feature and does not block C4/C5. Class-definition and transfer acceptance are
separate milestones from parsing MM8 data or loading its first map.

## Transfer rows outside the MM8 checklist

The owner moved these rows off the MM8 acceptance list. They remain the planned acceptance for the deferred
Atlas interpreter.

- **FUTURE-05** Design the deferred Atlas MM6→MM7→MM8 character/party interpreter after campaigns and durable
  saves work.
- **FUTURE-06** Define title-neutral transfer records with independent source readers, mapping policies and
  destination writers.
- **FUTURE-07** Start with reviewed manual mappings for the Dragoon/Minotaur cohort, then add procedural profiles
  and explicit overrides.
- **FUTURE-08** Preview losses, substitutions, promotion/mastery limits, Light/Dark incompatibilities and missing
  mod dependencies.
- **FUTURE-09** Preserve source saves and create a new destination with conversion receipts.
- **FUTURE-10** Never copy quests, native IDs, event state or raw file bytes across titles.

## Source

- [MM7 Dragoon](mm7-dragoon.md), [MM8 class and recruit plan](mm8-mods-and-custom-characters.md)
- [MM6 characters and mastery](mm6-characters-items-spells.md), [MM6PlayerSpell.h](../src/Engine/MM6/MM6PlayerSpell.h)
- [Deferred Atlas interpreter](mm8-implementation-plan.md#deferred-atlas-party-interpreter)
- [Class identities](../src/Engine/Objects/CharacterEnums.h), [MM8 architecture](mm8-architecture.md)

See also: [Project overview](project-overview.md), [MM8 implementation plan](mm8-implementation-plan.md), [Mods and Atlas](mods-and-atlas.md)
