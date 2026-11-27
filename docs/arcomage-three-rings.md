# The Three Rings of Arcomage

The planned trilogy-wide artifact collection, associated with the future MM6 Arcomage implementation.

## Status and scope

Requested by the owner on 2026-11-27. This is planned work, deferred behind current MM8 delivery. No championship,
item effect, sprite, transfer or uniqueness mechanism is implemented by recording this specification.
Atlas's Mods view presents the three rings together as a planned collection. Collection ownership and transfer
controls remain future work. The [standalone Atlas minigame](mods-and-atlas.md#deferred-standalone-arcomage) remains
a separate goal. Standalone matches do not count toward campaign championships.

Use the inherited OpenEnroth [Arcomage implementation](../src/Arcomage/Arcomage.cpp) as the shared foundation for
MM6, MM8 and standalone Atlas, preserving existing MM7 behavior. Reuse its rules, cards and AI. Extract shared match
logic where needed, with title-specific presentation, tavern settings, quest/reward and persistence adapters.
Do not create independent replacement rule engines for these versions. Preserve OpenEnroth credit and notices.
The [additional opponent plan](mods-and-atlas.md#deferred-additional-arcomage-ai-opponents) adapts ArcoMage HD's
decision logic as optional AI strategies over this shared implementation. It remains future work.

## Collection and acquisition

Each game awards one unique, portable artifact ring for completing its Arcomage championship quest.

| Game | Artifact | Gemstone | Acquisition location |
| --- | --- | --- | --- |
| MM6 | The Magister's Ring | Sapphire | A new, unique locked chest in New Sorpigal, unlocked by winning at every MM6 inn/tavern. |
| MM7 | The Architect's Ring | Emerald | The existing Arcomage championship reward chest in Erathia. |
| MM8 | The Warlord's Ring | Ruby | The existing MM8 Arcomage championship reward chest. |

Equipped effects:

- **Magister:** +5 to all learned magic skills and maximum Meditation mastery regardless of class restrictions.
- **Architect:** +5 to all learned utility skills and Grandmaster Alchemy regardless of class restrictions.
- **Warlord:** +5 to all learned weapon, armor and martial skills and Grandmaster Armsmaster regardless of class
  restrictions.

All mastery grants remain subject to invested skill points and each destination game's skill availability and ceiling.

Port Arcomage into MM6 and establish its championship across all its inns/taverns, with a durable per-venue win
ledger. Winning repeatedly at one venue does not substitute for winning at another. Championship completion unlocks
the New Sorpigal chest. Claiming its ring is a separate, durable, one-time reward transaction.

Add the MM7 and MM8 rings to their existing championship reward chests while preserving every original reward and
the original quest and chest-unlock behavior. Verify MM8's exact chest/map binding before implementation. Do not
move its rewards to a new chest or replace its original artifact. The existing MM7 championship test identifies
the Erathia reward chest through its original artifact and event binding.

## Skills and mastery

- The +5 applies only to learned skills in that ring's category. It does not teach an unlearned skill or grant
  skill points. Define each title's explicit magic, utility and weapon/armor/martial membership before coding.
- Mastery grants override class restrictions only while the ring is equipped. The relevant skill must be learned
  and the required skill-point investment must be present. Equipment bonuses cannot replace that investment.
- Respect each destination's available skills and native mastery ceiling. MM6 stops at Master, including
  Meditation and any supported adaptation of the other mastery grants. MM7 and MM8 can use Grandmaster.
- Do not invent an absent skill or silently substitute an unrelated one. Where a skill/effect has no compatible
  destination mechanic, retain the ring's identity and effect definition, mark that effect inactive in the preview
  and tooltip, and preserve it for a later compatible destination.
- Unequipping removes the +5 and ring-granted class/mastery override. Preserve the character's legitimately earned
  skill-point investment and progression. Recompute effective mastery without erasing earned character state.

Before implementation, settle the exact per-title skill sets, mastery thresholds and equip/unequip behavior through
the title's rule catalog. These rings do not authorize a general class-cap removal or a new MM6 Grandmaster system.

## Portability and uniqueness

All three rings are portable among MM6, MM7 and MM8 through the future [Atlas interpreter](cross-game-characters.md).
Retain each artifact's stable collection identity, provenance, gemstone, engraving and compatible effects. Translate
native item and skill IDs at title boundaries. A matching numeric item ID is not evidence of the same artifact.

Preserve uniqueness across the linked trilogy collection. A transfer receipt and collection ledger must prevent
duplicate imports, repeated chest claims, transfer-and-reward duplication and retry duplication. A failed transfer
must leave the previous source, destination and collection ownership intact. Preserve original saves and historical
backups. Their retained records must not become additional claimable copies in the active linked collection.

Atlas eventually shows acquisition location, completion/claim state, current ownership, destination-compatible
effects and any inactive effect for each ring. Preview these facts before a transfer. No item may be silently
replaced, discarded or stripped of its identity to force compatibility.

## Visual design requirements

Create three matching custom artifact ring sprites with a shared silhouette, band treatment, scale, lighting and
inventory legibility. Distinguish the Magister by sapphire, the Architect by emerald and the Warlord by ruby.
Each ring also needs distinct engravings, recognizable without relying on gemstone color alone.

The final engraving motifs remain an art-design decision. Produce original custom artwork, validate each title's
inventory/paperdoll presentation and image-format requirements, and preserve the same visual identity on transfer.
This planning change creates no finished sprites and imports no proprietary artwork.

## Deferred implementation and acceptance

1. Finish the current MM8 work and the prerequisite title-owned skill, item, quest and durable-save interfaces.
2. Implement MM6 Arcomage and its all-tavern championship, then the locked New Sorpigal chest.
3. Add the three unique rings and matching sprites. Preserve MM7/MM8's original championship rewards.
4. Verify learned-only bonuses, class overrides, skill-point requirements, unequip behavior and MM6's Master ceiling.
5. Integrate Atlas collection state and safe transfers. Verify identity/effect preservation, unsupported skills,
   uniqueness, duplicate prevention, failed writes and fresh-process save/load across all three titles.

## Source

- Owner's feature specification, 2026-11-27. All ring names and effects above are planned custom content.
- [Atlas page](../launcher/Atlas/index.html), [Mods and Atlas](mods-and-atlas.md)
- [MM7 championship coverage](../test/Bin/GameTest/GameTests_MM7ArcomageChampion.cpp)
- [Existing Arcomage](../src/Arcomage/Arcomage.cpp), [MM6 skill rules](mm6-characters-items-spells.md)
- [Cross-game interpreter and classes](cross-game-characters.md), [MM8 mod plan](mm8-mods-and-custom-characters.md)

See also: [Project overview](project-overview.md), [Mods and Atlas](mods-and-atlas.md), [Cross-game characters](cross-game-characters.md)
