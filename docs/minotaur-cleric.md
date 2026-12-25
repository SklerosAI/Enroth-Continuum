# Minotaur Cleric

The optional mod connects MM6 Cleric-with-Axe rules with an MM7 Minotaur race and Minotaur-Cleric hybrid class.

## Scope and priority

MM7 has priority. One Atlas choice enables the variants for MM6 and Private mods MM7 launches, off by default.
Original class IDs remain intact. Both games keep four party members and separate profiles. Cross-game transfer,
procedural character translation and Dragoon support across the trilogy remain separate future work.

## MM6

Minotaur, Minotaur Priest and Minotaur Lord use local IDs 18, 19 and 20. They use Cleric starting attributes,
Personality-based spell points and native Cleric health and spell-point growth. Axe replaces Mace at creation,
Body remains mandatory, and Plate replaces Shield among the nine optional choices. Mace, Sword and Dagger can be
learned later through ordinary skill vendors, without granting extra starting skills. All three promotion tiers can
train those weapons to Master. Chain is also available. Other skill availability follows Cleric, including Self,
Light and Dark. MM6 retains its Master ceiling and normal
teacher requirements. Native creation keeps the shared 50-point pool, lower-bound refunds and class-specific colors.

Anthony Stone's Cleric promotion quests promote the family without replacing its custom class identity. Only those
global quest events translate it to a Cleric tier. Generic class comparisons remain exact.

## MM7

| Class | ID | Magic reference | Martial reference |
|---|---|---|---|
| Minotaur Cleric | 56 | Cleric | MM8 Minotaur |
| Minotaur Priest | 57 | Priest | MM8 Minotaur |
| Minotaur Lord | 58 | Priest of Light | MM8 Minotaur Lord |
| Dark Minotaur Lord | 59 | Priest of Dark | MM8 Minotaur Lord |

MM8 has two class tiers. MM7's first promotion retains base martial ceilings until Lord, while magic follows MM7's
three Cleric tiers. Self magic reaches Grandmaster at Lord, with Grandmaster Light on the Light path or Grandmaster
Dark on the evil path. Meditation and MM7 Blaster progression follow Cleric. Both final paths reach Grandmaster Armsmaster and Master Learning.
Merchant and Repair can train through Master
with ordinary skill and teacher requirements. Other health, martial and utility ceilings are decoded from
the owner's GOG 1.0 MM8 executable at runtime. MM8-only skills are absent. Helmets, boots and shields are unavailable, matching the owner's rule for all three games.

Axe and Body are mandatory at creation. Optional choices are Bow, Mace, Leather, Chain, Spirit, Mind, Bodybuilding,
Meditation and Learning. Spell points use MM7 Cleric growth and Personality. The two MM8 Minotaur appearances
use native MM7 masculine voice fallbacks.

The family uses the Cleric map quest and the Light or Dark altar quests. Only those global quest events translate
class comparisons and promotions. Ordinary training still needs skill investment, prior mastery, gold and the
other prerequisites of the destination game. Generic class comparisons retain exact identity.

## MM7 race and creation attributes

Minotaur is a selectable race alongside the existing races. Its two appearances are available through the portrait
arrows for native classes. The separate Minotaur-Cleric class initially selects a Minotaur appearance, and the
portrait arrows can then choose another race without replacing the class. Native classes retain their own skills,
health, spell points and promotion quests. The hybrid retains its martial/Cleric rules above.

The race uses the owner's custom creation profile, independent of class. Minimums are starting value minus 2.
The defaults total 73. Intellect and Speed cost two creation points per attribute increase.

| Attribute | Minimum | Default | Ceiling | Increase per point |
|---|---|---|---|---|
| Might | 11 | 13 | 31 | 2 |
| Intellect | 5 | 7 | 15 | 0.5 |
| Personality | 9 | 11 | 25 | 1 |
| Endurance | 15 | 17 | 30 | 2 |
| Accuracy | 7 | 9 | 25 | 1 |
| Speed | 5 | 7 | 15 | 0.5 |
| Luck | 7 | 9 | 20 | 1 |

Native step and refund rules remain. From the odd Endurance start, exact +2 steps reach 29 under the ceiling of 30.
This profile replaces the earlier MM7 +2 Endurance proposal. Existing saved attributes are not rewritten.
Helmets, boots and shields are prohibited by Minotaur race, including when using native classes. Minotaurs also
qualify for Dwarf- and Goblin-restricted equipment, including Forge Gauntlets and Elfbane. Learned skills, slot,
alignment and other ordinary restrictions still apply. The hybrid covers at least the corresponding Cleric tier's
weapon and body-armor skill access. Body armor remains subject to ordinary class skill requirements. Race, class and both appearances survive native save/load.

## MM6 and MM7 equipment fitting

The off-hand weapon uses the native MM8 counterclockwise rotation and transformed grip anchor. The closed fingers
draw over the weapon, and the rotated image also supplies the equipment click target. This corrects the upright
weapon placed under the hanging palm. Both titles borrow compatible MM8 weapon models and their native grip
anchors. The body, hands and equipped layers use a fixed 80 percent scale about the same scene origin. Equipment
changes never resize the body. The scaled texture also supplies its click target. Backpack icons and grid
footprints retain the original campaign artwork.

## Planned MM7 follow-ups

Owner review on 2026-11-27 accepts the current armor appearance but rejects weapon placement and dual-wield
presentation. The owner also reports that the MM6 version looks better. The shared model substitution and scale
target the reported fitting defects. Remaining owner visual acceptance and refinements stay open.

- **Weapon placement:** the installed compatible-model and fixed-fit pass has reviewed hidden captures across
  weapon types on both bodies. Owner acceptance and any further fitting refinements remain open.
- **Dual wielding:** the reported upright off-hand presentation has a source correction. Review the revised grips
  and layering on both bodies before closing visual acceptance.
- **Body scaling:** review the fixed 80 percent body and equipment fit on both appearances.
- **Gameplay portrait:** the portrait still looks wrong during play. Review its framing, cropping and alignment
  separately from the character-creation portrait trim.

The reviewed hidden equipment captures establish coverage of the finite catalogue and tested combinations.
They found no blocking issue; owner review of single weapons, dual wielding and portraits remains open.

## MM6 and MM7 class bonuses

- **MM6 starting Endurance:** new Minotaurs start two points above the native Cleric baseline. The normal
  starting-minus-two floor, one-point spending/refunds and shared 50-point budget use that Minotaur baseline.
  Existing saved attributes remain unchanged. MM7 uses its revised racial profile above; MM8 is unchanged.
- **Merchant and Repair:** MM7's hybrid has explicit Master Merchant and Master Repair access throughout its
  promotion family. MM6 retains native Cleric availability for both skills and ordinary Master training rules. The request grants no automatic starting Master skill.

The revised MM7 race, class and attributes are installed in `c17764f79`. Bounded checks and remaining owner
acceptance are recorded on the title status page.

## Trilogy spell points and MM8 creation plan

All three variants use their destination game's Cleric spell-point base, per-level growth, Meditation scaling and
Personality. The MM6 and MM7 adapters use those native Cleric rules. MM8's Minotaur and Lord target the corresponding
native Cleric and promoted Cleric SP tiers.

With the enhanced Minotaur option on, MM8 character creation offers **Light Minotaur** and **Dark Minotaur**. This
selects the magic progression, not free starting Grandmaster mastery. Both have full Self progression to Grandmaster
at Lord, plus the selected Light or Dark school to Grandmaster at Lord. Learning still needs normal skill investment
and training. Both vanilla MM8 Minotaur appearances remain available to either choice. In play the class keeps the
native Minotaur and Minotaur Lord names. The [MM8 mods page](mm8-mods-and-custom-characters.md) has the full rules.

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

Bodies, hands, weapons, fitted armor, cloaks and belts use vanilla MM8 art in both titles. Models match the original
equipment type, weapon handedness and skill family. Compatible unique MM8 models are allocated first to artifacts.
Where MM8 has fewer unique shapes, a dedicated runtime color variant distinguishes each remaining artifact.
These substitutions preserve source identities, statistics, enchantments and inventory icons. Rings, amulets and
gauntlets appear in the equipment detail view rather than as floating body icons. MM8 has no Blaster family, so
Blasters retain an explicit original-image fallback. MM7 underwater suits retain the original suit rendering.
Native MM8 voices, generated replacement sprites and trilogy transfers are outside this implementation.

Saves retain class and appearance IDs. Structural decoding accepts custom IDs without the mod enabled, but runtime
loading refuses missing class support or required art before changing the live party. The primary save remains
intact. These custom races and classes use Enroth Continuum saves and are not promised to load in the original executables.

## Source

- [MinotaurCleric.cpp](../src/Engine/Mods/MinotaurCleric.cpp), [MM6CreationRules.h](../src/Engine/MM6/MM6CreationRules.h)
- [Character.cpp](../src/Engine/Objects/Character.cpp), [EvtVariables.cpp](../src/Engine/Evt/EvtVariables.cpp)
- [UIPartyCreation.cpp](../src/GUI/UI/UIPartyCreation.cpp), [UICharacter.cpp](../src/GUI/UI/UICharacter.cpp)
- [MinotaurItemArt.cpp](../src/Engine/Mods/MinotaurItemArt.cpp),
  [MM6 equipment audit](../test/Bin/GameTest/GameTests_MM6MinotaurEquipment.cpp),
  [MM7 equipment audit](../test/Bin/GameTest/GameTests_MM7MinotaurEquipmentAudit.cpp)
- [Pinned public MMExtension MM8 paperdoll positions](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Misc/Paper%20Doll/mm8/PaperDol.txt)
- [GameBuild.swift](../launcher/GameBuild.swift), [AtlasApp.swift](../launcher/AtlasApp.swift)
- [MM7 promotion tests](../test/Bin/GameTest/GameTests_MM7Promotions.cpp),
  [Cleric quest tests](../test/Bin/GameTest/GameTests_MM7PriestPromotion.cpp),
  [MM6 creation tests](../test/Bin/GameTest/GameTests_MM6PartyCreation.cpp)

See also: [Mods and Atlas](mods-and-atlas.md), [MM7 Dragoon](mm7-dragoon.md),
[MM6 characters, items and spells](mm6-characters-items-spells.md)
