# Minotaur Cleric

The optional class mod connects MM6 Cleric-with-Axe rules and MM7 Minotaur martial training with Cleric magic.

## Scope and priority

MM7 has priority. One Atlas choice enables the variants for MM6 and Private mods MM7 launches, off by default.
Original class IDs remain intact. Both games keep four party members and separate profiles. Cross-game transfer,
procedural character translation and Dragoon support across the trilogy remain separate future work.

## MM6

Minotaur, Minotaur Priest and Minotaur Lord use local IDs 18, 19 and 20. They use Cleric starting attributes,
Personality-based spell points and native Cleric health and spell-point growth. Axe replaces Mace at creation,
Body remains mandatory, and Plate replaces Shield among the nine optional choices. Mace can still be learned later.
Chain is also available. Other skill availability follows Cleric, including Self, Light and Dark. MM6 retains its Master ceiling and normal
teacher requirements. Native creation keeps the shared 50-point pool, lower-bound refunds and class-specific colors.

Anthony Stone's Cleric promotion quests promote the family without replacing its custom class identity. Only those
global quest events translate it to a Cleric tier. Generic class comparisons remain exact.

## MM7

| Class | ID | Magic reference | Martial reference |
|---|---|---|---|
| Minotaur | 56 | Cleric | MM8 Minotaur |
| Minotaur Priest | 57 | Priest | MM8 Minotaur |
| Minotaur Lord | 58 | Priest of Light | MM8 Minotaur Lord |
| Dark Minotaur Lord | 59 | Priest of Dark | MM8 Minotaur Lord |

MM8 has two class tiers. MM7's first promotion retains base martial ceilings until Lord, while magic follows MM7's
three Cleric tiers. Self magic reaches Grandmaster at Lord, with Grandmaster Light on the Light path or Grandmaster
Dark on the evil path. Meditation and MM7 Blaster progression follow Cleric. Health, martial and remaining utility ceilings are decoded from
the owner's GOG 1.0 MM8 executable at runtime. MM8-only skills are absent. Helmets, boots and shields are unavailable, matching the owner's rule for all three games.

Axe and Body are mandatory at creation. Optional choices are Bow, Mace, Leather, Chain, Spirit, Mind, Bodybuilding,
Meditation and Learning. Attributes use MM8's Minotaur creation profile. Spell points use MM7 Cleric growth and
Personality. The two MM8 Minotaur appearances use native MM7 masculine voice fallbacks.

The family uses the Cleric map quest and the Light or Dark altar quests. Only those global quest events translate
class comparisons and promotions. Ordinary training still needs skill investment, prior mastery, gold and the
other prerequisites of the destination game. Generic class comparisons retain exact identity.

## Planned MM7 follow-ups

Owner review on 2026-11-27 accepts the current armor appearance but rejects weapon placement and dual-wield
presentation. The owner also reports that the MM6 version looks better. These items are recorded for future work
only, with no implementation or app replacement now.

- **Weapon placement:** revise weapon positions and grips across weapon types on both Minotaur bodies.
- **Dual wielding:** treat the current paperdoll presentation as broken. Review both hands, weapon anchors and
  layering together, and require a separate visual acceptance pass.
- **Possible body scaling:** evaluate shrinking the Minotaur paperdoll by a consistent percentage to improve
  equipment fit. No percentage is chosen. Preserve the armor appearance the owner accepts when evaluating changes.
- **Gameplay portrait:** the portrait still looks wrong during play. Review its framing, cropping and alignment
  separately from the character-creation portrait trim.

The equipment captures establish coverage of the tested combinations, not visual acceptance of weapon placement
or dual wielding. The future pass needs owner review of both bodies with single weapons and dual-wield combinations.

## Planned MM6 and MM7 class bonuses

- **Starting Endurance:** add +2 starting Endurance to Minotaurs in both MM6 and MM7, for either appearance.
  This extends the earlier MM7-only request to MM6. MM8 receives no Endurance change from this request.
- **Merchant:** allow the Minotaur Cleric family to train Merchant through Master in both MM6 and MM7, completing
  the Cleric hybrid's utility progression. Learning, skill investment and normal teacher requirements still apply.
  This is access to Master training, not an automatic starting Master skill.

Both changes remain planned. They do not alter the installed build yet.

## Trilogy spell points and MM8 creation plan

All three variants use their destination game's Cleric spell-point base, per-level growth, Meditation scaling and
Personality. The MM6 and MM7 adapters use those native Cleric rules. MM8's Minotaur and Lord target the corresponding
native Cleric and promoted Cleric SP tiers.

Planned MM8 character creation offers **Light Minotaur** and **Dark Minotaur**. This selects the magic progression,
not free starting Grandmaster mastery. Both have full Self progression to Grandmaster at Lord, plus the selected
Light or Dark school to Grandmaster at Lord. Learning still needs normal skill investment and training.
Both vanilla MM8 Minotaur appearances remain available to either choice. Do not implement this selector yet.

MM7 Minotaurs can pursue either Light or Dark. Its native alignment and Cleric promotion path choose the final
school, with Grandmaster Light for the Light Lord and Grandmaster Dark for the Dark Lord. This does not grant both
opposed schools simultaneously. A future transfer preserves the MM7 path as the matching MM8 creation variant.
The procedural character interpreter remains future work. MM6 retains its Master ceiling.

Plate, chain and other body armor are allowed, while helmets, boots and shields are prohibited across all three
games. Native MM8 spell-point and magic changes remain owned by the MM8 implementation work.

## Assets and saves

Atlas passes the selected MM8 data directory and icon archive to the helper. The adapter reads the installation
in place without copying or modifying it. Qualified borrowed image names cannot resolve against the other game's
icons. Both titles frame borrowed portraits in memory with their own oval borders. MM7 keeps its native special faces
and adds two Minotaur face IDs.

Bodies, hands and fitted armor use vanilla MM8 art. MM7 also fits borrowed cloaks and belts. Artifact armor uses a
compatible silhouette while retaining its own identity, statistics and inventory icon. Slots without a fitted
native layer retain a removable icon alongside the body. MM7 underwater suits retain the original suit rendering.
Native MM8 voices, generated replacement sprites and trilogy transfers are outside this implementation.

Saves retain class and appearance IDs. Structural decoding accepts custom IDs without the mod enabled, but runtime
loading refuses missing class support or required art before changing the live party. The primary save remains
intact. These custom classes use Enroth Continuum saves and are not promised to load in the original executables.

## Source

- [MinotaurCleric.cpp](../src/Engine/Mods/MinotaurCleric.cpp), [MM6CreationRules.h](../src/Engine/MM6/MM6CreationRules.h)
- [Character.cpp](../src/Engine/Objects/Character.cpp), [EvtVariables.cpp](../src/Engine/Evt/EvtVariables.cpp)
- [UIPartyCreation.cpp](../src/GUI/UI/UIPartyCreation.cpp), [UICharacter.cpp](../src/GUI/UI/UICharacter.cpp)
- [GameBuild.swift](../launcher/GameBuild.swift), [AtlasApp.swift](../launcher/AtlasApp.swift)
- [MM7 promotion tests](../test/Bin/GameTest/GameTests_MM7Promotions.cpp),
  [Cleric quest tests](../test/Bin/GameTest/GameTests_MM7PriestPromotion.cpp),
  [MM6 creation tests](../test/Bin/GameTest/GameTests_MM6PartyCreation.cpp)

See also: [Mods and Atlas](mods-and-atlas.md), [MM7 Dragoon](mm7-dragoon.md),
[MM6 characters, items and spells](mm6-characters-items-spells.md)
