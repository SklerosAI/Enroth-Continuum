# The Three Rings of Arcomage

The trilogy-wide artifact collection, its native MM7 Architect reward and the planned MM6/MM8 counterparts.

## Status and scope

The MM7 Architect's Ring is implemented in the native C++ engine. It is an addition to Gina Barnes's existing
championship reward chest and requires no optional class or loot mod. The Magister and Warlord rings, MM6 Arcomage,
standalone Atlas Arcomage, cross-game transfers and the linked trilogy ownership ledger remain planned work.
Standalone Atlas matches will not count toward campaign championships. Earlier deferral behind MM8 no longer
applies to the owner-authorized MM7 ring implementation.

Use the inherited OpenEnroth [Arcomage implementation](../src/Arcomage/Arcomage.cpp) as the shared foundation for
MM6, MM8 and standalone Atlas, preserving existing MM7 behavior. Reuse its rules, cards and AI. Extract shared match
logic where needed, with title-specific presentation, tavern settings, quest/reward and persistence adapters.
Do not create independent replacement rule engines for these versions. Preserve OpenEnroth credit and notices.
The [additional opponent plan](mods-and-atlas.md) adapts ArcoMage HD's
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

MM7's exact utility set, thresholds and equip/unequip rules are defined below. Settle the MM6/MM8 equivalents through
each title's rule catalog before their implementation. These rings do not authorize a general class-cap removal
or a new MM6 Grandmaster system.

## Portability and uniqueness

All three rings are planned to be portable among MM6, MM7 and MM8 through the future Atlas interpreter.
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

The Architect uses a tower and arch engraving. The other engraving motifs remain an art-design decision.
Validate each title's inventory/paperdoll presentation and image-format requirements, and preserve the same visual
identity on transfer. The MM7 vector and PNG are original project artwork. The other two sprites remain planned.

## Native MM7 Architect implementation

The ring uses the stable collection identity `enroth.arcomage.architect` and the otherwise unused MM7 item ID 799.
Its original emerald and tower/arch engraving are supplied by the project's vector source and embedded PNG.
It never enters random artifact pools, cannot be sold, and does not replace a vanilla item or chest reward.

After Gina's normal championship hand-in, opening the original Erathia reward chest adds one ring if it has room.
The chest is identified through its shipped quest-lock and open-chest event. Original gold, experience, Forge
Gauntlets, contents and unlock behavior remain. If the chest is full, the ring can be added after space is made.
An unclaimed ring survives saves in that chest. Acquiring it records a separate durable claim, independent of the
optional random-artifact collection. Map refills and repeated completion cannot create another claimable ring.
An already-completed championship can receive its ring on the next opening of the same reward chest.

MM7 utility skills are Identify Item, Identify Monster, Merchant, Repair Item, Bodybuilding, Meditation, Perception,
Disarm Trap, Stealing, Alchemy and Learning. Armsmaster, Dodge, Unarmed, weapons, armor and magic are excluded.
Each learned utility receives +5 effective ranks within the engine's normal effective-skill ceiling. Unlearned
skills receive no ring bonus. A broken or unequipped ring grants no effect.

The wearer can purchase Alchemy from ordinary shops even if the class normally cannot learn it. Expert, Master and
Grandmaster still need their native teachers, gold, invested ranks 4/7/10 and prior mastery. The +5 is not invested
rank and cannot qualify the wearer early. The ring does not automatically grant a trained mastery. Training and
investment remain recorded when the ring is removed, but ring-enabled Alchemy is limited to the class's normal
ceiling until re-equipped. Native Herbalist/Apothecary assistance remains active at its ordinary mastery,
independently of the ring. Each party member trains their own Alchemy and can use the same physical ring.

Native potion tables, ingredient use, mixing failures, recipe discovery and permanent stat-potion restrictions
remain. Permanent stat potions retain their one-use-per-character-per-attribute ledger across saves.
Fresh-process checkpoint coverage writes the earned ring and two characters' Alchemy permissions, reloads them
through the normal Load menu, transfers the ring and saves/reloads the new wearer.
The MM7 save extension stores the ring's claim and four character training-permission flags in the remaining five
reserved party bytes, independently of the existing random-artifact ledger. Native record sizes remain unchanged.

## Deferred trilogy implementation and acceptance

1. Implement MM6 Arcomage and its all-tavern championship, then the locked New Sorpigal chest.
2. Add the Magister and Warlord rings and matching sprites. Preserve MM8's original championship rewards.
3. Respect learned-only bonuses, ordinary investment, equipment permissions and MM6's Master ceiling.
4. Integrate Atlas collection state and safe transfers. Verify identity/effect preservation, unsupported skills,
   uniqueness, duplicate prevention, failed writes and fresh-process save/load across the linked trilogy.

## Source

- Owner's collection specification, 2026-11-27, and MM7 implementation request, 2026-11-28.
- [ArcomageArtifacts.cpp](../src/Engine/Mods/ArcomageArtifacts.cpp),
  [Character.cpp](../src/Engine/Objects/Character.cpp), [NPCTopics.cpp](../src/GUI/UI/NPCTopics.cpp)
- [MM7 ring regressions](../test/Bin/GameTest/GameTests_MM7ArchitectRing.cpp),
  [MM7 snapshot extension](../src/Engine/Snapshots/EntitySnapshots.cpp)
- [Atlas page](../launcher/Atlas/index.html), [Mods and Atlas](mods-and-atlas.md)
- [MM7 championship coverage](../test/Bin/GameTest/GameTests_MM7ArcomageChampion.cpp)
- [Existing Arcomage](../src/Arcomage/Arcomage.cpp), [MM6 skill rules](mm6-characters-items-spells.md)
- [MM8 mod plan](mm8-mods-and-custom-characters.md)

See also: [Project overview](project-overview.md), [Mods and Atlas](mods-and-atlas.md), [MM7 audit](mm7-audit.md)
