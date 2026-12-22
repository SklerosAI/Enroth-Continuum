# MM6 characters, items and spells

The MM6 rules for the party, characters, items, potions, spells and awards: what the port implements, where each
rule lives in source, and which parts are still refused.

The MM6 port runs on the inherited MM7 engine types (`Party`, `Character`, `Item`, `SpellBuff`) and branches on
`engine->gameTitle() == GameTitle::MM6` where MM6 differs. MM6-only rules live in `src/Engine/MM6`,
`src/Engine/Spells/MM6*` and `src/Engine/Tables/MM6*`. A rule that isn't checked against the original executable is
refused with an exception or an error sound instead of falling back to MM7 behaviour. That fail-closed habit runs
through this whole page.

Rule tables read from `MM6.exe` are on [Rules from MM6.exe](mm6-executable-rules.md). Teaching skills, training,
selling spells and temples are on [Houses and services](mm6-houses-and-services.md).

## Classes

MM6 has 18 native classes in six families of three tiers. A class id is `family * 3 + tier`, and only tier 0 can be picked at
creation (`mm6::isStartingClass`). The ids are stored in the shared `Character::classType`, whose MM7 enum names
don't apply: every MM6 branch converts it with `std::to_underlying` and uses the helpers in `MM6CreationRules.h`.

| Ids | Family |
|---|---|
| 0 to 2 | Knight, Cavalier, Champion |
| 3 to 5 | Cleric, Priest, High Priest |
| 6 to 8 | Sorcerer, Wizard, Arch Mage |
| 9 to 11 | Paladin, Crusader, Hero |
| 12 to 14 | Archer, Battle Mage, Warrior Mage |
| 15 to 17 | Druid, Great Druid, Arch Druid |

The optional [Minotaur Cleric](minotaur-cleric.md) family uses IDs 18 to 20, with Cleric rules and Axe at creation.

Spell points come from a class-dependent stat, as the original's `GetFullSP` dispatch has it (`mm6::manaAttribute`).
Knights have none, Clerics and Paladins use Personality, Sorcerers and Archers Intellect, Druids both.

Maximum HP is `hpBase[family] + hpFactor[class] × (level + Endurance bonus)` plus skill, item and full-health bonuses.
Maximum SP is the same shape with the SP arrays and the mana stat bonus. Both arrays come from the executable. The
combination with bonuses is marked provisional in `Character::GetMaxHealth` and `GetMaxMana`. Bodybuilding and
Meditation add `hpFactor` or `spFactor` times their skill bonus.

## Party creation

The creation screen (`UIPartyCreation.cpp` with MM6 branches in `Character.cpp`) follows the executable's creation
arrays:

- Picking a class (`Character::ChangeClass`) sets level 1, a random starting experience of 251 to 350, a birth year up
  to five years before `mm6::characterBirthYearBase` (1144), clears all skills and grants the family's two code-1
  skills at Novice. Stats reset to the family's starting stats.
- Native families start with 73 stat points; the optional Minotaur starts with 75 after its +2 Endurance.
  The party shares a pool of 50 bonus points. A stat can go up to 25 and down
  to two below its starting value. The original remaining-points routine at `0x4848D0` starts at 50 and refunds
  points for stats below their class baseline. Stat colors compare against that same MM6 class baseline, white at
  the baseline, green above it and red below it. MM7 race baselines do not apply.
- Each family has nine code-2 skills, of which the player picks two (`Character::GetSkillIdxByOrder`).
- HP and SP are filled after the starting items are handed out (`MM6CreationVitals.h`), the original's order.
- The game starts in 1165 (`mm6::calendarStartingYear`) on `oute3.odm`, New Sorpigal.

Starting items get native 28-byte records through `seedMM6CreationItems` (`MM6CreationItemSeed.h`), so the first save
can hold them. The original's Quick Start party is not implemented, the fixture was never extracted.

## Skills

MM6 has 31 skills and three masteries, Normal, Expert and Master. There is no Grandmaster, `mm6::masteryRank` throws
on it. The shared `Skill` enum agrees with MM6's order through id 29. MM6 skill 30, Learning, maps to the shared
`SKILL_LEARNING`.

| MM6 ids | Skills |
|---|---|
| 0 to 7 | Staff, Sword, Dagger, Axe, Spear, Bow, Mace, Blaster |
| 8 to 11 | Shield, Leather, Chain, Plate |
| 12 to 20 | Fire, Air, Water, Earth, Spirit, Mind, Body, Light, Dark |
| 21 to 30 | Identify, Merchant, Repair, Bodybuilding, Meditation, Perception, Diplomacy, Thievery, Disarm Traps, Learning |

A character who has learned a school skill can read every spellbook of that school. `mm6::readSpellbook` in
`MM6SpellLearning.h` has no additional class or mastery gate. Guild skill learning uses the family's availability
codes through `mm6::classLearnsSkill` in the engine creation rules. An empty or broken hand swings with the mace sound, as
`MM6.exe` plays it.

MM6 has class-specific skill availability, but no class-specific mastery ceilings. Every native skill a class can
learn can ultimately reach Master, subject to its original teacher prerequisites. The skill screen uses those native
availability rules and omits Grandmaster; already learned native skills also remain Master-capable. This differs
from MM7 and MM8's class/promotion mastery caps. Expert normally requires invested rank 4; Master requirements vary
by skill and may require a party honorary promotion, attribute, reputation or other native condition.

The [official manual](https://files.replacementdocs.com/Might_and_Magic_VI_-_Manual_-_PC.pdf) and
[GrayFace's reverse-engineered class-skill access](https://github.com/GrayFace/MMExtension/blob/master/Scripts/Structs/After/Functions.lua#L314-L337)
corroborate the three-tier model (checked 2026-11-28). The native teacher implementation remains authoritative.
For example Sword/Spear Master uses Cavalier/Champion or the corresponding party honorary award; an older guide's
Crusader claim for Sword conflicts with inspected native executable behavior and is not adopted. See
[houses and services](mm6-houses-and-services.md) for the trainer implementation.

### Skill bonuses

`Character::GetSkillBonus` hands every MM6 call to `mm6::skillBonus` (`MM6SkillBonus.h`), MM6.exe's skill bonus
routine 0x483930. In the table L is the skill level, W the weapon points of hired Arms Masters, Weapons Masters and
Squires (`mm6::weaponSkillHirelingBonus`) and A the Squire's armor points (`mm6::armorSkillHirelingBonus`).

| Bonus | Skill | Normal | Expert | Master |
|---|---|---|---|---|
| Attack | Staff, Sword, Dagger, Axe, Spear, Mace | L + W | L + W | L + W |
| Attack | Blaster | L + W | 2 × (L + W) with the fix, L + W without | 3 × (L + W) |
| Melee damage | Axe, Spear | 0 | 0 | L + W |
| Melee damage | Mace | 0 | L + W | L + W |
| Shooting | Bow | L + W | L + W | L + W |
| Shooting | Blaster | L + W | 2 × L + W with the fix, L + W without | 3 × L + W |
| Armor class | Staff, Spear | 0 | L + A | L + A |
| Armor class | Shield | L + A | 2 × (L + A) | 3 × (L + A) |
| Armor class | Leather, Chain, Plate | L + A | L + A | L + A |
| HP | Bodybuilding | `hpFactor` × L | `hpFactor` × 2L | `hpFactor` × 3L |
| SP | Meditation | `spFactor` × L | `spFactor` × 2L | `spFactor` × 3L |

- Attack (attribute 15) reads the first unbroken melee weapon in slot order, the off hand first, passing over a club,
  whose skill is none of these. Melee damage (16, and 17 and 18, which nothing calls) passes over every weapon but an
  axe, spear or mace and stops at the first of those, even when its mastery adds nothing. A Master axe in the main hand
  keeps its bonus next to an Expert dagger in the off hand.
- Shooting (19) reads the first bow or blaster in any slot. The shooting routine 0x47E810 sends a blaster in the main
  hand, items 64 and 65, to the attack formula instead, so the stats screen's Shoot row repeats Attack.
- Armor class (9) sums every worn item. There is no Dodge.
- Every other attribute gets nothing, the ranged damage bonus (20) included.
- `skilldes.txt` promises Expert blasters double effect, MM6.exe multiplies by 1 (0x483AC0 for attack, 0x483C3A for
  shooting). With `gameplay.fix_expert_blaster`, default on and beyond GrayFace, Expert multiplies by 2. Off, the port
  keeps 1. Damage is untouched, the description promises accuracy only and the routine has no blaster damage term.

Game tests `MM6SkillBonus.*` check the stats screen for the spear, shield, leather and blaster rows and the off hand
dagger.

## Conditions and recovery

- The 19 runtime condition clocks are kept as they are. Stats are evaluated against the first active condition in
  MM6's own priority order (`kActualStatConditionPriority` in `MM6ActualStatCondition.h`). MM6 has no Zombie entry
  there. The portraits and the quick reference show the most severe condition instead, and the stats screen shows the
  stat-setting one with `gameplay.fix_stats_screen_condition`.
- A new day starts at 3 am (`mm6::isNewDay`, `MM6NewDay.h`). `mm6::startNewDay` decays reputation by 1%, counts the
  days without rest, and from the second day without rest makes everyone Weak, eats food or cuts HP. From the fourth
  day it can kill or drive characters insane. Conditions set there skip speech and item protection, as in the
  original. `gameplay.fix_new_day_at_month_start` also starts a day on a time jump across a month end.
- A cast's recovery comes from the executable's spell table. The "Increases rate of
  Recovery" enchantment (special 17) speeds real-time recovery by 50% in the original. With
  `gameplay.fix_recovery_enchant` it shortens every recovery by 10%, in real time and turn-based, as the GrayFace
  patch does.
- A turn-based round advances the clock by 50 game seconds with `gameplay.fix_turn_based_turn_time`, the original
  takes 100.

## Items

### Item records and ids

The MM6 item table holds ids 1 to 580 (`items.txt`, loaded by `ItemTable` with `MM6ItemTable.cpp`). Notable ranges:

| Ids | What |
|---|---|
| 1 to 399 | Regular items the random generator can pick |
| 64, 65 | Blaster and Blaster Rifle, value 0 |
| 135 to 159 | Wands. They equip with no skill check and cast the spell MM6.exe's table at 0x4BE0CC gives them, see below |
| 160 to 162 | Herbs |
| 163 | Empty bottle |
| 164 to 188 | Potions, the `useitems.txt` axis covers 160 to 188 |
| 189 to 196 | Further bottle templates, normalized to empty bottle 163 when mixing |
| 197 to 199 | Gold piles |
| 200 to 298 | Spell scrolls, one per spell in spell order (`MM6SpellItems.h`) |
| 300 to 398 | Spellbooks, one per spell in spell order |
| 400 to 429 | Artifacts and relics the generator can roll, tracked by 30 generated flags, see below |

These ranges overlap MM7's reagent and potion ids. Code that tests raw ids with MM7 predicates must check the title
first, see `MM6ConsumableRules.h`.

Every MM6 item carries its original 28-byte record in `Item::mm6RawRecord` (`mm6::ItemRecord28`): item number at +0,
standard bonus at +4, its strength at +8, special bonus or gold amount at +12, charges at +16, condition flags at +20,
body location at +24, max charges at +25, and two bytes the original keeps but the port doesn't interpret. The record
is the authority: the save writes it back, and the shop price reads it. An item that arrives without a record, or with
fields the bounded projections don't cover, can't be saved, see [Save format](mm6-save-format.md#what-is-and-isnt-saved).
Event item gifts (`MM6ItemEventWrite.cpp`) and monster carried items (`mm6CarriedItem` in `Actor.cpp`) build their
record the way the original does. So does every item the random generator rolls outside a chest, through
`generatedItemRecord` (`MM6ItemGenerator.h`): random ground treasure, `GiveItem` rolls, corpse loot and shop stock.
MM6.exe's generator (0x448790) zeroes the 28 bytes and writes only the item number, both bonuses, the charges and the
condition. A `GiveItem` with a fixed item puts its number over the rolled one, and a tier-7 ground treasure artifact
(0x44A6B0) gets nothing but its number. Items a map's delta puts on the ground take theirs from bytes 36 to 63 of their
100-byte ground record (`reconstructMM6GroundItems` in `MM6OutdoorDeltaSnapshot.h`), outdoors and indoors.

### Generation

`mm6::generateItem` (`MM6ItemGenerator.h`) is the original random item generator. It draws from the MM6 gameplay LCG,
the MSVC `rand` recurrence `state * 214013 + 2531011` returning bits 16 to 30 (`nextChestRandom15`). That state and
the generated-artifact flags live in `mm6::ChestTitleState` and are saved in `CHST`. Chests, shop stock, event item
gifts, monster loot and random ground treasure all draw from it. MM7's `ItemTable::generateItem` must not roll MM6
loot, its artifact branch gives MM7's ids 500 to 528, which are message scrolls in MM6.

- A request for any item first draws an artifact candidate at every treasure level. At level 6 it becomes that
  artifact with a 5% chance, when it wasn't generated before and fewer than 13 artifacts were. With the All Artifacts
  mod it only needs not to be collected, see [Mods and the Atlas](mods-and-atlas.md#all-artifacts-for-mm6).
- Otherwise the base item is a weighted pick over items 1 to 399 by treasure level. MM6.exe (0x448AFA) rolls
  `rand() % total` and takes item 1 on a roll of exactly 0, whatever its weight, so item 1 gets one chance more than
  its weight and the last weighted item one less. The port adds 1 to the roll and every item gets its weight, with no
  config flag, an owner decision of 2026-11-22 (`pickChestBaseItemId` in `MM6ChestBaseItemPicker.h`). Chests and
  `GiveItem` kind 0 use this roll.
- A request for a kind (20 to 43) filters by the original's type or skill codes. Other kinds are an item type plus 1.
  MM6.exe rolls `rand() % total` over the kind's candidates and takes the first one whose cumulative weight reaches
  it, so the first candidate gets one chance more than its weight, even at weight 0, and the last one one less. With
  `fix_item_generation`, on by default, the roll is one higher, as the GrayFace patch has it, and every candidate gets
  its weight.
- A looted corpse's random item (MM6.exe 0x4218E0) asks for the monster's `monsters.txt` treasure level and kind
  (`mm6::generateTitleItem`), so the Great Wyrm, the Red, Blue and Gold Dragons, the Efreet and the Supreme Titan can
  drop artifacts. The gold dice, the drop chance and the 10% chance that the corpse stays to be looted again still
  draw from the shared RNG.
- Random ground treasure (MM6.exe 0x455ED0, `mm6::spawnRandomTreasure`) draws everything from the LCG: 20% nothing,
  40% gold and 40% an item of a random kind 20 to 43, both at the marker's own level. The map remap only decides
  whether the marker reaches tier 7, which goes to the direct artifact picker the chests use. No shipped marker is
  level 7, all 67 maps checked, and kinds 20 to 43 never roll an artifact, so ground treasure gives none in practice.
- The finalizer can give a weapon a special bonus, and armor to amulets a standard or a special bonus, with chances
  and strengths by treasure level from `stditems.txt` and `spcitems.txt`. MM6's second equipment chance row is a
  separate chance, not MM7's cumulative one.

### Standard and special bonuses

The record's standard bonus word is one-based into 14 MM6 attributes: the seven stats, HP, SP, AC and the Fire,
Electricity, Cold and Poison resistances (`kStandardBonusAttributes` in `MM6StandardBonusMap.h`). The shared runtime
stores Electricity, Cold and Poison as Air, Water and Body. Bonuses 1 to 13 have the same numbers as the shared
`Item_MM7` word, but its 14 is Earth. A chest record goes to and from a live chest only through `mm6::reconstructChest`
and `mm6::snapshotChest` (`MM6ChestRuntimeProjection.h`), which swap 14 and Body's 16 on armor to amulets.

Special bonuses are one-based ids into `spcitems.txt`. Id 58, Antique, multiplies the item's value by 10 and does
nothing else. The other specials appear on generated items and save with them (`MM6SpecialItemProjection.h`). What a
weapon's special does when it hits a monster follows MM6.exe: the elemental ones, Vampiric, "of Darkness", "of the
Dragon", the two slayings, Carnage and Force are on
[combat and monsters](mm6-combat-and-monsters.md#party-attacks). Special 17, Recovery, is traced above.

### Artifacts and relics

Items 400 to 414 are MM6's 15 artifacts and 415 to 429 its 15 relics. Their bonuses aren't in the item records,
MM6.exe hardcodes them. Its item bonus routine (0x482E80) skips the standard and special bonus for any item above 399
and switches on items 401 to 429 instead. Other effects sit in the routines that need them. The port's table is
`mm6::kArtifactAttributeBonuses` (`MM6ArtifactBonus.h`), which `Character::GetItemsBonus` reads for MM6 in place of
MM7's artifact map, so the stats tab, hit points, spell points, armor class and resistances all see it. "Resistances"
are the four that items raise, Fire, Electricity, Cold and Poison, not Magic. A broken item gives nothing.

| Id | Attribute bonuses (0x482E80) | Other effects in MM6.exe | Port |
|---|---|---|---|
| 400 | none | Melee hit heals the wielder by a fifth of the hit while the monster still stands (0x430FEB) | Done |
| 401 | Might +20 | none, its "Force" isn't in the executable | Done |
| 402 | Might +20 | Doubles its damage roll against monsters 25 to 42, the devils, lizards, drakes, wyrms and dragons (0x47E4B0, 0x47E5CE) | Done |
| 403 | Might +30 | none | Done |
| 404 | Spell points +40 | Swift, recovery -20 (0x481E61) | Done |
| 405 | none | Swift (0x481E69), carnage arrows (0x45CD5D) | Done |
| 406 | Hit points +25, resistances +10 | none | Done |
| 407 | Endurance +30 | A hit point per regeneration step (0x487BB5) | Done |
| 408 | Accuracy +30 | Halves arrows, but only from the armour slot (0x431F7E), where a shield can't go | Done, from either hand with `fix_valeria_shield` |
| 409 | Seven stats +10, spell points +25 | none | Done |
| 410 | Luck +30 | Wards off a monster's poison from the cloak slot (0x481250, 0x481318, 0x4813C3), double disarm skill (0x485409) | Done |
| 411 | Speed +30 | none | Done |
| 412 | Spell points +30 | Light and Dark spell skill x1.5 on a ring finger (0x422A9A, 0x422B12) | Done, applies to admitted Light and Dark spells |
| 413 | Spell points +25 | Spirit, Mind and Body spell skill x1.5 on a ring finger (0x422932, 0x4229AA, 0x422A22) | Done |
| 414 | Spell points +20 | Fire, Air, Water and Earth spell skill x1.5 as the amulet (0x422829) | Done |
| 415 | Luck +20 | Melee hit takes 20 more hit points (0x430FDA), disarm bonus (0x48543A), drains a hit point per regeneration step (0x487BC4) | Done |
| 416 | Fire resistance +25 | Melee hit takes 30 more hit points (0x430FC9) | Done |
| 417 | Might, Endurance, Accuracy +20, Speed -10, armor class -10 | none | Done |
| 418 | Hit points +100, Luck -50 | none | Done |
| 419 | Might +50, Endurance +20, Intellect -30 | none | Done |
| 420 | Resistances -10 | Arrow hit takes 20 more hit points (0x431615) | Done |
| 421 | Resistances +20, Luck +20, Endurance -30 | none | Done |
| 422 | Hit points, spell points, Luck +50, Intellect -50 | none | Done |
| 423 | Luck +20, Speed -20 | Wards off a monster's stone gaze in either hand (0x481632), halves arrows (0x431FAA) | Done |
| 424 | Resistances +50, Speed -40 | none | Done |
| 425 | Might +100, Speed -40 | none | Done |
| 426 | Speed +100, Accuracy -40 | none | Done |
| 427 | Personality +100, Luck -40 | none | Done |
| 428 | Intellect +100, Might -40 | none | Done |
| 429 | Hit points, spell points, Luck +50, Personality -50 | none | Done |

The item texts mostly agree. Thor and Conan carry a Might bonus their texts don't mention, Thor's "Force" and
Pellinore's "Hit Recovery" have no code behind them, MM6.exe compares against neither item number outside the
bonus routine. Galahad's "Protection" is the resistance bonus. Swift
artifacts shorten recovery through `mm6::isSwiftArtifact`, next to the Swift enchantment in
`Character::GetAttackRecoveryTime`. A Swift weapon still throws when it hits, see the special bonuses above.

What the other addresses do, and where the port has it:

- **Hits** (`MM6ArtifactEffects.h`, called from `Actor::DamageMonsterFromParty`). The melee hit routine walks the off
  hand, then the main hand. Mordred (0x430FEB) adds a fifth of the hit, after the monster's resistance, to the
  wielder's hit points, capped at the maximum, when the monster still has hit points after the hit and any relic
  damage before it. Hades (0x430FDA) and Ares (0x430FC9) take 20 and 30 hit points off the monster, and the arrow hit
  routine (0x431615) does the same for 20 when the bow is Artemis. MM6.exe subtracts these straight from the monster's
  hit points. The GrayFace patch sends them through the monster damage routine (0x421DC0) as Poison, Fire and
  Electricity, and gives a stoned monster none, which `gameplay.fix_bonus_damage_resistance` (default on) does. The
  status line counts them in the damage.
- **Slaying** (`mm6::weaponSlays`, `Character::CalculateMeleeDmgToEnemyWithWeapon`). The melee damage routine doubles a
  weapon's dice and modifier, before the dagger triple, when the weapon is Conan and the monster is 25 to 42, or when it
  has Demon Slaying and the monster is 25 to 30, or Dragon Slaying and 31 to 42. Conan skips its enchantment check.
  The bow damage routine (0x47EAD0) has the same two enchantment checks and no Conan check.
- **Regeneration** (`RegeneratePartyHealthMana`). The routine at 0x4879F0 runs once five game minutes have passed since
  its last run. Pellinore (0x487BB5) adds a hit point up to the maximum. Hades (0x487BC4) takes one, knocks the wielder
  out below 0, not at 0, and kills once hit points plus Endurance drop below 1 (`mm6::drainHadesWielder`). Neither works
  on a dead or eradicated wielder. The port steps once per five-minute mark passed, as for every other regeneration
  source.
- **Spell skill** (`mm6::artifactSpellSkillLevel`, called where a spellbook cast reads its skill). The cast routine
  (0x4227E1 on) adds half the skill for a school enchantment, then half of that result again for Morgan in the amulet
  slot, or Igraine or Guinevere on any ring finger. Only the level grows, the mastery, cost and recovery don't.
  MM6.exe uses the boosted level as it is, Heroism's power and duration too (0x426C21), so the spell rules accept
  levels up to `mm6::kMaxCastSkillLevel`, 141, which a skill of 63 reaches with both boosts.
- **Warding** (`mm6::receiveSpecialAttack`, `MM6MonsterAttack.h`). The monster special attack routine checks the cloak
  slot for Pendragon before it poisons (0x481250, 0x481318, 0x4813C3), and both hands for Aegis before it petrifies
  (0x481632). The checks jump on the item number before they test it for breakage, so a broken Pendragon or Aegis still
  wards. The jump on breakage goes the same way, so in MM6.exe any broken cloak wards off poison and any broken item
  in hand wards off stone. The port deliberately differs, by the owner's decision of 2026-11-21: a broken item wards
  off nothing, so only an unbroken Pendragon or Aegis wards.
- **Shielding** (`mm6::arrowHalvings`, `MM6MonsterAttack.h`). The routine for an object that hits a character halves an
  arrow once for an unbroken Aegis in either hand (0x431FAA), and once for an unbroken Valeria in the armour slot
  (0x431F7E). A shield can't go there, so Valeria never halves anything in MM6.exe. With `gameplay.fix_valeria_shield`,
  default on and beyond GrayFace, an unbroken Valeria halves an arrow from either hand instead. Off, the port keeps the
  armour slot check.

### Shops and value

Selling an item with value 0, the blasters, is refused with `gameplay.fix_shops_buying_blasters`. Prices and stock are
on [Houses and services](mm6-houses-and-services.md).

## Potions and herbs

Drinking or eating is `mm6::drinkPotion` (`MM6Potion.h`), the original's use-item dispatch. MM6 potions have no power,
every amount is fixed. Herbs heal HP or SP a little or poison. Bottles heal, restore SP, set stat, AC or resistance
bonuses, cure conditions, apply a six-hour buff (Heroism, Haste, Stone Skin, Bless at power 5), or change age.
Essences raise one stat by 15 once per character and lower one or more others. Rejuvenation lowers every stat by 1 and
resets the age modifier.

- Stat and resistance potions assign their bonus, they don't add. A weaker potion after a stronger one lowers it.
- No empty bottle comes back.
- A repeated Essence is used up for nothing in the original. `gameplay.fix_wasted_black_potion` keeps it in the hand
  with an error sound.
- The empty bottle 163 and bottles 189 to 196 can't be drunk.

Right-clicking a backpack item with an herb or bottle in hand mixes by `useitems.txt`
(`mm6::mixPotions`, MM6.exe 0x410A40). Bottle variants 189 to 196 count as the empty bottle 163. An empty bottle in
hand or an unsupported pair only shows the clicked item's description. A product replaces the clicked item, records
the autonote, and consumes the held item. Two potions also return an empty bottle if the backpack has room.
Both products retain a native item record for saving. The transformation clears bytes 0 to 24 of the clicked record,
keeps bytes 25 to 27 and writes the product ID and identification flag, as `MM6.exe` does at `0x410FC7`.
The returned bottle receives a new plain record. Bottle-variant normalization updates the carried native ID too.

The table's E1 to E4 outcomes consume both ingredients and explode. E1 deals 10 to 20 Fire damage. E2 deals 30 to 100
and tries to break one backpack item. E3 deals 50 to 250 and tries five. E4 eradicates the character, zeros HP and SP
(0x410E9C), and breaks every backpack item. There is no Alchemy skill requirement.

## Spells

### Schools, ids and items

Spell ids are 1 to 99, eleven per school in skill order: Fire 1 to 11, Air 12 to 22, Water 23 to 33, Earth 34 to 44,
Spirit 45 to 55, Mind 56 to 66, Body 67 to 77, Light 78 to 88, Dark 89 to 99. The school skill is `12 + (id - 1) / 11`.
MM6 reuses the shared `SpellId` numbers, which name MM7 spells. `MM6PlayerSpell.h` gives MM6 names to the ids where
the shared name is wrong.

### Cost and recovery

Spell points and recovery by mastery come through `mm6::spellManaRecovery`. Recovery is the executable's spell table.
The cost is `spells.txt`'s while `gameplay.fix_spells_cost` is on, as the GrayFace patch has it, and the executable's
otherwise. They differ only for Static Charge at Expert, 1 against 2. The cast path and the quick-spell key use it.
The spellbook popup always shows `spells.txt`'s cost, as `MM6.exe`'s does. A cast that brings its own skill, a scroll
or a wand, costs no spell points and takes the spell table's recovery at that skill's mastery (MM6.exe 0x422BE0). A
cursed caster fails half of these casts too (0x422C56). Temple donations apply the native Master blessings, see [houses and services](mm6-houses-and-services.md). The debug all-magic
switch casts at Master with skill 10 and no spell points, since MM6 has no Grandmaster row.

### What can be cast

The player can cast all 99 regular spells from the spellbook, the quick spell, scrolls and wands. The cast queue throws
on anything else that isn't a bow or blaster shot (`requireVerifiedSpellEffect` in `MM6SpellEffectGuard.h`).

| Kind | Spells (ids) |
|---|---|
| Attack | Flame Arrow 2, Fire Bolt 4, Static Charge 13, Sparks 15, Lightning Bolt 18, Ice Bolt 28, Magic Arrow 35, Spirit Arrow 45 |
| Elemental attack | Fireball 6, Ring of Fire 7, Fire Blast 8, Meteor Shower 9, Inferno 10, Incinerate 11, Implosion 20, Starburst 22, Cold Beam 24, Poison Spray 26, Acid Burst 30, Ice Blast 32, Stun 34, Deadly Swarm 37, Blades 39, Rock Blast 41, Turn to Stone 42, Death Blossom 43, Mass Distortion 44, Mind Blast 58, Charm 61, Mass Fear 62, Feeblemind 63, Psychic Shock 65, Harm 70, Flying Fist 76 |
| Travel | Feather Fall 16, Jump 19, Fly 21, Water Walk 27, Town Portal 31, Lloyd's Beacon 33 |
| Support | Torch Light 1, Fire 3, Wizard Eye 12, Electricity 14, Cold 25, Poison 69 and Magic 36 protections, Haste 5, Shield 17, Enchant Item 29, Stone Skin 38, Bless 46, Healing Touch 47, Lucky Day 48, Guardian Angel 50, Heroism 51, Turn Undead 52, Shared Life 54, Meditation 56, Precision 59, Telekinesis 66, Speed 73, Power 75 |
| Healing | Awaken 23, Stone to Flesh 40, Remove Curse 49, Raise Dead 53, Resurrection 55, Remove Fear 57, Cure Paralysis 60, Cure Insanity 64, Cure Weakness 67, First Aid 68, Cure Wounds 71, Cure Poison 72, Cure Disease 74, Power Cure 77 |
| Light | All eleven spells, 78 to 88, covered below |
| Dark | All eleven spells, 89 to 99, covered below |

Attack spell damage is `mm6::playerSpellDamage` (MM6.exe 0x47F0A0). Flame Arrow, Magic Arrow, Spirit Arrow and Blades
roll to hit against armor class like arrows, the others always hit. Monster resistance uses MM6's own columns. Spells
cast by events and by monsters have their own verified lists (`isVerifiedEventSpell`, `isVerifiedMonsterSpell`),
covered on [Events](mm6-events.md) and [Combat and monsters](mm6-combat-and-monsters.md).

Town Portal and Lloyd's Beacon use MM6's own travel and book paths, see
[Travel and maps](mm6-travel-and-maps.md#town-portal).

### Elemental spells

The Fire, Air, Water and Earth spells of `mm6::isElementalCast` run in `MM6ElementalSpells.h`, one `case` per spell
in `castElementalSpell`, with three hooks in shared code: the cast queue (`castMM6PlayerSpell`), the object collision
(`processSpellImpact`) and the party's own explosions (`DamageCharacterFromMonster`). A spell of another school that
MM6.exe casts the same way goes into the same three places: its `case`, its object in `isElementalObject` and its
damage in `playerSpellDamage`. `elementalTarget` holds what each spell asks the player to pick, from the target table
of MM6.exe's queue push (0x422000).

| Spell | MM6.exe case | Rule |
|---|---|---|
| Haste 5 | 0x42379F | Character buff, 64 minutes plus 1 per skill point, 3 at Master. One character below Expert, the party from Expert on. A weak character is passed by. |
| Shield 17, Stone Skin 38 | 0x42472A, 0x426151 | Same targets and the Bless durations. Stone Skin's power is skill + 5. |
| Fireball 6 | 0x4230E1 | One object at the target. It explodes over 512 units (0x45D4DD), 1d6 per skill point, and burns the party too. |
| Ring of Fire 7 | 0x42398E | Every monster within 512 units, 1024 from Expert on, takes skill + 6. |
| Fire Blast 8 | 0x423B4F | 3, 5 or 7 objects over 60 degrees around the party's facing, 4 plus 1d3 per point. |
| Meteor Shower 9, Starburst 22 | 0x423D39, 0x424AB3 | Outdoors only. 8, 12 or 16 objects fall from 2500 units above the target, or above a point 2048 units ahead. They pass through monsters and explode over 512 units for skill + 8 and skill + 20. |
| Inferno 10 | 0x424142 | Indoors only. Every monster in view within 4096 units takes skill + 12. |
| Incinerate 11, Implosion 20, Cold Beam 24, Acid Burst 30, Deadly Swarm 37, Blades 39, Mass Distortion 44 | 0x4230E1, 0x42322D | One object at the target that hits and turns into its impact object (0x45D91B). 15 plus 1d15 per point, 10 plus 1d10, 2d3, 9 plus 0 to 8 per point, 5 plus 1d3, 1d5, and 25 percent plus 2 per point of the monster's hit points. |
| Poison Spray 26 | 0x425063 | 1, 3 or 5 objects over 60 degrees around the way to the target, 2 plus 1d2 per point. |
| Ice Blast 32 | 0x4230E1 | The ball bursts into seven shards 45 degrees apart where it lands (0x45CAA6). A shard deals 12 plus 1d2 per point. |
| Stun 34 | 0x4230E1, 0x4319A7 | No damage. A monster that fails a magic save (0x421E90) loses 2 recovery ticks per point plus 10, 4 per point from Expert on, and is thrown back. |
| Rock Blast 41 | 0x426405 | Rolls off the way the party faces, bounces off walls and explodes over 512 units on a creature or when its time is up, 1d8 per point. |
| Turn to Stone 42 | 0x423492, 0x45D747 | A monster that fails a magic save is stone for 5, 10 or 20 minutes per point. |
| Death Blossom 43 | 0x426575 | Outdoors only. Lobbed 45 degrees up, explodes over 512 units for skill + 20 at every mastery. |
| Awaken 23, Stone to Flesh 40 | 0x424EBC, 0x426355 | Timed cures, see below. Awaken tries every character. |

A cast in the wrong place (0x4297CC) shows its reason, "Spell failed" for Death Blossom, and costs neither spell
points nor recovery. The party's own explosion deals the spell's monster damage to each character (0x4320CD), resisted
by the spell's element. Acid Burst and Blades launch from a third of the party's height like the other bolts, where
MM6.exe uses half, see C20 in the [GrayFace reference](mm6-grayface-patch-reference.md).
`gameplay.fix_starburst` drops a Meteor Shower or Starburst target farther than 5120 units, as the GrayFace patch
does. Test `MM6ElementalSpells.StarburstRangeLimit`.

Stun's throw sets the monster's speed (0x431A3E), and MM6.exe's outdoor movement sets a walking monster's speed from
its stride every frame (0x4616C9), so only a monster that isn't walking slides back. Test
`MM6ElementalSpells.StunThrowsMonsterBack`.

Not ported: the portrait overlays of the buff and cure spells, and the 5020 unit range at which MM6.exe deletes a
flying object.

### Light spells

All eleven Light spells use MM6's own cast, target and impact paths. The normal cost and recovery come from the
same native table as the earlier schools.

| Spell | MM6.exe entry | Effect |
|---|---|---|
| Create Food 78 | 0x4285F8 | Sets food to 1 plus mastery rank times skill divided by 10, when that exceeds the current supply. Recovery is shortened by the skill level. |
| Golden Touch 79 | 0x4286BC | Converts a backpack item below 400 into 40, 60 or 80 percent of its value. A roll below ten times skill succeeds. A failed roll breaks the item. |
| Dispel Magic 80 | 0x4287FD | Removes native actor buffs from monsters in view within 4096 when they fail a Magic save. Recovery is shortened by the skill level. |
| Slow 81 | 0x423492, 0x45D747 | Object 8030 applies actor buff 7 for three minutes per skill point after a Magic save fails. Movement is halved and attacks recover twice as slowly. |
| Destroy Undead 82 | 0x45CF5C, 0x47F45B | Object 8040 damages only MM6's undead families, for 16 plus 1d16 per skill point, as Magic. |
| Day of the Gods 83 | 0x428A43 | All seven attributes of all four members gain 10 plus 2, 3 or 4 per skill point for 2, 3 or 4 hours per point. Temples reuse `applyDayOfGods`. |
| Prismatic Light 84 | 0x428C23, 0x47F485 | Indoors only, every visible monster within 4096 takes skill plus 25 Magic damage. |
| Hour of Power 85 | 0x428DA4 | Bless, Heroism and Stone Skin gain skill plus 5 power, alongside Shield and Haste. Duration skill is multiplied by 2, 3 or 12. The first four last 64 plus five times that many minutes, Haste 64 plus that many. Weak blocks only Haste. Temples reuse `applyHourOfPower`. |
| Paralyze 86 | 0x423492, 0x45D747 | Object 8080 applies actor buff 6 for three minutes per skill point after a failed Magic save. Its impact uses the base cast sound. |
| Sun Ray 87 | 0x423323, 0x47F493 | Outdoors from hour 5 through 20, deals 20 plus 1d20 per skill point as Fire. |
| Divine Intervention 88 | 0x428FDC | At hour 5 or 20, clears all seventeen native conditions and restores every member's HP and SP. Limited to 1, 2 or 3 casts per day. The caster ages ten years up to a modifier of 120, and recovery is reduced by five ticks per skill point. |

Create Food consumes its cost even when the current food supply is already high enough. Golden Touch consumes its
cost even for an artifact or an already broken item, which remain unchanged. Successful conversions use the normal
found-gold handling, including hireling shares. Freshly mixed potions have plain item values and carry native records
through save and load. MM6 potions have no power field.

The original Destroy Undead DSFT frame names contain an extra `e`. `MM6SpriteArt.h` supplies a fallback only when
the requested frame is absent and its corrected name exists, preserving supplied artwork under the original name.
Slow, Charm, Feeblemind and Turn to Stone use their cast sound on a successful impact (0x45D747), without the usual
impact increment. Destroy Undead requests its native incremented sound, absent from the owned GOG sound table,
so that impact remains silent.

Prismatic Light's native invisible marker has no object record. Its MM6 cast still creates the transient descriptor-zero
marker accepted by native Create (0x42A730), keeping its normal damage and experience handling without invented art.

Divine Intervention spends its mana before restoring SP, including the caster. Its native condition range ends at
Eradicated. MM6 has no Zombie condition and the cast has no MM7 Zombie exclusion.

### Dark spells

The Dark casts keep their native target, cost and recovery routes. Player projectiles use the seven MM6 damage
channels rather than the shared spell names at the same numbers.

| Spell | MM6.exe entry | Effect |
|---|---|---|
| Reanimate 89 | 0x429104, 0x45BF20, 0x4034F0 | Chooses the nearest visible corpse within 4096. Maximum HP must not exceed 10, 20 or 30 per skill point. Restores full HP and the monster table's hostility, clears ordinary loot, and preserves groups and other buffs. It does not target party members. |
| Toxic Cloud 90 | 0x42322D, 0x47F4B9 | Projectile 9010 deals 25 plus 1d10 per skill point as Poison. It flies along walls and decorations until hitting a creature. |
| Mass Curse 91 | 0x42928B | Visible monsters within 4096 that fail a Magic save receive actor buff 2 for 2, 3 or 4 minutes per skill point. Cursed melee and weapon missiles have a separate fifty-percent miss roll. Expiry clears Curse, without MM7's summoned-creature removal. |
| Shrapmetal 92 | 0x429445, 0x47F4DF | Fires 3, 5 or 7 projectiles across 60 degrees. Each deals 6 plus 1d6 per skill point as Physical. |
| Shrinking Ray 93 | 0x423492, 0x45D747 | A failed Magic save applies actor buff 3 for five minutes per point. Its power is 2, 3 or 4, used by monster damage and vertical drawing scale. |
| Day of Protection 94 | 0x4295FE | Five protections, Wizard Eye and Feather Fall receive 2, 3 or 4 power per skill point for skill plus four hours. Temples share `applyDayOfProtection`. |
| Finger of Death 95 | 0x423492, 0x45D60D | A roll below 3, 4 or 5 times skill is followed by a separate Magic save. A successful hit starts normal death and corpse handling. |
| Moon Ray 96 | 0x4297A1 | Outdoors before hour 5 or from hour 21. One roll of skill d4 is subtracted directly from each visible monster's HP without resistance, and heals every living party member by the same amount. Stoned living members can heal. Native monster kills give no XP. |
| Dragon Breath 97 | 0x4230E1, 0x47F52D | Explodes over 512 units for 1d25 per skill point as Poison, including the caster's party when caught in the blast. |
| Armageddon 98 | 0x4299E1, 0x4017A0 | Outdoors only, 1, 2 or 3 casts per day. The 256-tick timer shakes the view and applies skill plus 50 Magic damage at expiry. Stoned and paralyzed monsters are protected, as are dead, stoned and eradicated party members. Fifty decorative rocks use the native square spread. |
| Dark Containment 99 | 0x4230E1, 0x47F55E | One projectile deals skill plus 50 as Magic. |

An empty Reanimate cast pays its mana but has no recovery. A corpse over its HP cap still receives the visual effect
and full recovery, without the successful cast sound. It keeps the native corpse selector, not MM7's party or
monster-level reanimation paths.

`gameplay.fix_finger_death_bug`, default on, implements GrayFace C9 at the native kill point. It awards the monster
table's XP before death even when the actor's copied XP field is zero. With the flag off, native Finger of Death
awards none. Loot remains an ordinary corpse interaction in both modes.

Armageddon's native monster predicate excludes Dying, Dead and Summoned plus active Stone and Paralysis. Its panic
uses the same predicate and runs while the timer is active, without MM7's force counter. Moon Ray's raw shared roll
and absence of kill XP are separate native behavior, not the Finger of Death fix.

The stats screen's Magic row includes the active protection, using the same MM6 resistance calculation as damage.

The native Dragon Breath impact name disagrees with its existing sound archive entry. The MM6 sound loader uses an
exact missing-name fallback to that sample, preserving a supplied original name. The corrected entry decodes to
playable mono PCM through the normal audio decoder. Native sounds with no matching sample remain silent.

### Spirit, Mind and Body spells

These schools run through the same `castElementalSpell` and `elementalTarget`. Their cases, from MM6.exe's cast
routine (0x422580, jump table 0x429C74):

| Spell | MM6.exe case | Rule |
|---|---|---|
| Lucky Day 48, Meditation 56, Precision 59, Speed 73, Power 75 | 0x42698D, 0x427359, 0x4275CD, 0x428114, 0x4283B8 | Stat buffs for an hour per point: Luck, Intellect and Personality, Accuracy, Speed, Might and Endurance (`CHARACTER_BUFF_LUCK`, `_INTELLIGENCE`, `_PERSONALITY`, `_ACCURACY`, `_SPEED`, `_STRENGTH`, `_ENDURANCE`). 10 plus 2 per point at Normal, 3 at Expert and Master, though the Expert descriptions say 2 (`statBuffPower`). One character below Master, the party at Master. |
| Remove Curse 49 | 0x426B01 | Timed cure, 3 minutes, 1 hour or 1 day per point. |
| Guardian Angel 50 | 0x426B97 | Party buff slot 8 for an hour per point, power 0, read by the party death (`MM6PartyDeath.cpp`). The shared code reads that slot as MM7's party Haste, its recovery cut and the weakness when it ends are skipped for MM6. |
| Turn Undead 52 | 0x426E16 | Every Ghost, Lich and Skeleton in view within 4096 units is afraid (actor buff 4) for 3 minutes per point and 3 seconds, at every mastery, with no save. The families come from `mm6::isUndead` (`MM6MonsterFamily.h`), the monster ID's family `(id - 1) / 3` being 24, 31 or 51. |
| Raise Dead 53, Resurrection 55 | 0x427009, 0x427275 | Timed cures of Dead and Eradicated that leave the character weak, see below. |
| Remove Fear 57, Cure Paralysis 60 | 0x427534, 0x427741 | Timed cures. |
| Cure Insanity 64 | 0x4279FC | Timed cure that leaves the character weak, as Raise Dead does. A weak and insane character's portrait shows the weakness. |
| Mind Blast 58, Psychic Shock 65 | 0x4230E1 | Bolts (objects 6020 and 6090) that hit for 5 plus 1d2 per point and 12 plus 1d12 per point, as Magic. |
| Charm 61, Feeblemind 63 | 0x423492, 0x45D747 | An object that puts a buff on a monster that fails its magic save (0x421E90), as Turn to Stone does. Charm (actor buff 1) makes it friendly for 3, 6 or 12 minutes per point by mastery. Feeblemind (actor buff 8, `kFeeblemindBuff`) lasts 5 minutes per point, and a monster under it pursues instead of casting (0x4041E4, `AI_SpellAttack1` and `AI_SpellAttack2`). The shared code reads actor buff 8 as MM7's armor halving, which is skipped for MM6. |
| Cure Poison 72, Cure Disease 74 | 0x42800D, 0x428288 | Timed cures that try all three stages of the condition, each against its own age. |
| Harm 70, Flying Fist 76 | 0x4230E1, 0x42322D | Bolts (objects 7030 and 7090) that hit for 8 plus 1d2 per point and 30 plus 1d5 per point, as Magic. |
| Power Cure 77 | 0x428591 | Heals every character by 10 plus 2 per point (`MM6PowerCureRules.cpp`). |
| Telekinesis 66 | 0x427B38 | The shared object picker (`ON_CAST_TargetedTelekinesis`, `ELEMENTAL_TARGET_OBJECT`) takes an item on the ground, a corpse, a decoration with an event or a wall with an event. An item or gold pile goes to the party as a click would (`ItemInteraction`, with MM6's quest bits 184 and 185 for items 506 and 455), a corpse is looted, a decoration or wall runs its event. The skill doesn't matter. |
| Mass Fear 62 | 0x427819 | Every monster in view within 4096 units that isn't undead and fails its magic save is afraid for 3 minutes per point. |
| Shared Life 54 | 0x4270EA | Pools the hit points of every character who isn't asleep, paralyzed, unconscious, dead, stone or eradicated, adds 1, 2 or 3 per point by mastery, and gives each the pool divided by their count, capped at the maximum. The descriptions say 1 at Expert and 2 at Master. |

Raise Dead and Resurrection do nothing to a character who isn't dead or eradicated. Otherwise the character says the
weak line if not weak yet, the condition is cured inside the window, and the character is left weak even when the spell
came too late (0x427ADB). Raise Dead's window is 3 minutes, 1 hour or 1 day per point, Resurrection's 3 minutes, 3
hours or 3 days. Hit points don't change, so a character below 0 is unconscious once raised. MM6.exe's time update
(0x488787) sets a character at or below minus his maximum hit points dead on its next run, so one raised that low dies
again at once, and a character eradicated that low stays dead after Resurrection. Damage (0x47FEE0) kills at minus the
character's Endurance, so only a blow that went further leaves a character that low. Tests
`MM6SpiritMindBodySpells.RaiseDeadAtMinusMaxHitPoints` and `ResurrectionAtMinusMaxHitPoints`.

A feebleminded monster keeps its whole armor class against the party's to-hit roll and the monster-on-monster one,
tests `MM6SpiritMindBodySpells.FeeblemindKeepsArmorAgainstTheParty` and `FeeblemindKeepsArmorAgainstMonsters`.

Charm's descriptions say 3 minutes per point at Expert and 6 at Master. MM6.exe multiplies Normal's 3 by 2 at
Expert and by 4 at Master. GrayFace's `FixCharm` (C11) hooks the Master branch at 0x4235B7, but its doubled value
goes through the Expert doubling right after, so on the GOG executable it gives the same 12 minutes. The port keeps
MM6.exe's durations and has no flag for C11.

None of these casts has a target that can turn it down, so each takes its spell points and recovery once cast. The
portrait sparkles come from MM6.exe's per-spell table (`MM6ScreenOverlays.cpp`). Turn Undead's sprite on each monster
is not ported. Telekinesis's picker is the shared one. MM6.exe's object case (0x427B92, dispatched through the table at
0x429E0C) adds a picked item to the party without looking at the cursor, where the click pickup (0x45BB97) and the
shared `ItemInteraction` skip an item while the party holds one. The difference can't be reached. MM6.exe's cast push
(0x422000) gives spell 66 its picker flag 64 and stows a held item into a backpack, or drops it, before the picker
opens (0x422302, calling 0x41FE70). The port's `pushSpellOrRangedAttack` stows it the same way. Test
`MM6SpiritMindBodySpells.TelekinesisWhileHoldingAnItem`.

### Spells that pick an item

MM6.exe's cast routine (0x422000) sends two spells to an item in the caster's backpack: Enchant Item 29 and Golden
Touch 79 (`mm6::isItemTargetSpell`). Both open the item screen and run on the item the player clicks, Enchant Item
through `mm6::enchantItem` and Golden Touch as the Light spells table describes.

Enchant Item's case is 0x4254C3. The spell points are spent first. The item must be a regular item (id up to 134)
with no bonus that isn't broken, and at Normal and Expert not a weapon. A weapon worth less than 250 gold or
anything else worth less than 450 is "not of high enough quality". The chance is 10 percent per skill point. A failed
roll or a low value breaks the item. On success Normal gives a standard bonus with the strength range of treasure
level 2. Expert and Master give a standard bonus with the range of level 3 four times in five, and otherwise a
special bonus of level code 0 or 1. A Master's weapon always gets the special bonus. The standard bonus pick gives
each bonus its chance for the item type. MM6.exe's compare at 0x425704 also stops at a running sum equal to the roll,
so its lowest roll could give the first bonus with no chance at all, a shield Might. The special pick reads only the
first 58 rows of `spcitems.txt`, as MM6.exe's pickers do (0x449ECB). The 59th row is loaded but never handed out,
and no save takes it. Every failure keeps the spell
points and the recovery. The treasure levels assume the strength table is indexed from level 1, as the item generator
(0x448790) indexes it. The portrait reaction on a failure is not ported. The item screen pauses the game, as
GrayFace's W10 fix does, through the shared `GetCastSpellInInventoryWindow`, with no flag. MM7's item spells, Fire
Aura 4, Recharge Item 28, Enchant Item 30 and Vampiric Weapon 91, share their numbers with MM6's Fire Bolt, Ice Bolt,
Acid Burst and Mass Curse. The MM6 cast push clears MM7's item flag and sets it only for MM6's two.

The item screen is MM6.exe's window 0x1F: `leather` at (8, 8), `fr_inven` and the backpack, `border5` and `border6`,
and Cancel at (392, 318), 74 by 32, drawn with `buttesc1` and `buttesc2` when pressed. There is no paperdoll. The
cursor is `MICON2` and the status line says "Select Target". A click on the backpack (0x420370) picks the item. Cancel
uses the shared cancel path, which is not traced against MM6.exe.

### Spellbooks, scrolls and wands

- **Spellbooks** (`mm6::readSpellbook`, MM6.exe 0x4598DA). Checked in this order: a known spell gives "You already
  know" and the error sound, a reader who can't act gives the condition line, a reader without the school's skill
  gives "You don't have the skill" and speech 20. Otherwise the spell is learned, speech 21 plays and the book is
  gone. There is no class gate and no mastery gate, no recovery, and the character screen stays open.
- **Scrolls** (`mm6::useHeldScroll`, `MM6ItemUse.cpp`, MM6.exe 0x4596E8). The character the scroll is used on must be
  able to act and is the caster. The cast uses skill 133, Master with skill 5. The character screen closes and the
  cast runs on the next frame. Enchant Item and Golden Touch scrolls free the cursor and open the item screen first.
- **`gameplay.fix_infinite_scrolls`** (default on, GrayFace `FixInfiniteScrolls`). The scroll is used up when it is
  read, also when the target choice is cancelled. A recovering character, or in turn-based mode anyone but the active
  one, gets "That player is not active". A scroll used on a portrait asks for its target. With the flag off, as in
  vanilla, a scroll whose spell asks for a target goes back into the backpack (the cast routine at 0x422000 stores
  the held item when it opens a picker), recovering characters read, and a portrait click casts on that character.
- **Wands** (`mm6::wandSpell`, MM6.exe attack routine 0x429EC0). A wand in the main hand with charges casts its spell
  with skill 8 at Normal, for no spell points, at the spell's Normal recovery, and loses a charge whatever the
  outcome. It picks its own target and plays no swing sound. With `gameplay.destroy_discharged_wands` on, as in
  vanilla, the wand vanishes with its last charge. With it off (default, GrayFace `KeepEmptyWands`) the empty wand
  stays and is marked broken on the next attack, which is then an unarmed swing. For the attack recovery shown on the
  stats screen and used by Pass and turn-based mode a wand is a Misc item with no recovery of its own (0x481B45).
- Tests: `MM6ItemUse.*` (`GameTests_MM6ItemUse.cpp`).

### Durations and cure windows

- Fly, Water Walk and Feather Fall last 5 minutes per skill point at Normal, 10 at Expert, an hour at Master
  (`travelBuffDuration`).
- A Fly scroll supplies flight without requiring the reader to have Air magic or spell points. It consumes one
  scroll and does not drain the reader's mana. Learned Fly retains its ordinary mana requirement and drain. Fly Up
  and Fly Down use the [remappable controls](build-and-dev-setup.md#remapping-look-and-flight-keys).
- A Water Walk scroll follows the same rule. MM6.exe checks only the spell's cost for Fly and Water Walk, and a scroll
  costs nothing, so a reader without spell points can read either.
- A Fly or Water Walk that would end before the one already up is refused, and the flight or walk keeps its caster
  and its drain. A scroll read over a longer cast leaves the caster paying, a shorter cast over a scroll leaves it
  free.
- Bless, Heroism, Shield and Stone Skin last 64 minutes plus 5 minutes per point, 15 at Master
  (`blessAndHeroismDuration`). Heroism's and Stone Skin's power is skill + 5.
- Healing Touch heals 2d3 plus 1, 3 or 5 by mastery. First Aid heals 5, 7 or 10.
- Water Walk's mana drain follows the shared upstream flag `gameplay.fix_water_walk_mana_drain`, every 20 minutes
  with it and every 5 without.
- The condition cures accept a condition up to a skill-scaled age. MM6.exe gives Awaken, Resurrection, Remove Fear,
  Cure Paralysis, Cure Insanity, Cure Weakness, Cure Poison and Cure Disease 3 hours per point at Expert and 3 days at
  Master. `gameplay.fix_condition_spells` (default on, GrayFace C10) cuts them to 1 hour and 1 day, the windows of
  Stone to Flesh, Remove Curse and Raise Dead. See
  [Rules from MM6.exe](mm6-executable-rules.md#rules-kept-as-source-constants).

### Buffs

MM6 buffs use the shared `PartyBuff` and `CharacterBuff` slots, not MM6's own slot numbers. Every writer, the HUD,
the stat getters and the save's `BUFF` section agree on that. The exception is Guardian Angel, which MM6 keeps in
persisted party slot 8, the slot the shared enum calls `PARTY_BUFF_HASTE` (`mm6::guardianAngelBuff`). Under MM6 that
slot has its own semantics: the party Haste recovery cut doesn't apply, its expiry doesn't weaken the party, and the
buff popup names it Guardian Angel (`MM6Houses.GuardianAngelExpiryDoesNotWeakenParty`). MM6 Haste is a character
buff, `CHARACTER_BUFF_HASTE`. A monster's Dispel Magic resets every shared slot, as the original clears every buff it
has. Arrow halving reads the shared Shield slot.

`SpellBuff::Apply` refuses a buff that would end sooner than the one in place, as the original does.
`gameplay.fix_stronger_shorter_buff` lets a strictly stronger buff replace it anyway. Power alone is compared.
`gameplay.fix_buff_duration_text` shows the two largest units of the remaining time.

## Awards

`awards.txt` has 100 numbered rows and no priority column values. `AwardTable.cpp` loads them for MM6 with all
priorities at 0, refusing a missing or duplicate row. Arena rows 84 to 87 show the native rank win counters. Other
rows whose text holds a `%` counter (bounties, deaths and prison terms) are not shown, their MM6 counters aren't mapped.
Guild membership is award `64 + guild`
(`MM6House.cpp`), and the Knight promotion awards gate some teacher prices.

## Source

- [MM6CreationRules.h](../src/Engine/MM6/MM6CreationRules.h), [MM6CreationVitals.h](../src/Engine/MM6/MM6CreationVitals.h),
  [MM6CreationItemSeed.h](../src/Engine/MM6/MM6CreationItemSeed.h), [MM6Calendar.h](../src/Engine/MM6/MM6Calendar.h)
- [Character.cpp](../src/Engine/Objects/Character.cpp) MM6 branches of creation, HP, SP and item use
- [MM6ActualStatCondition.h](../src/Engine/MM6/MM6ActualStatCondition.h), [MM6NewDay.h](../src/Engine/MM6/MM6NewDay.h)
- [MM6ItemGenerator.h](../src/Engine/MM6/MM6ItemGenerator.h), [MM6ChestBaseItemPicker.h](../src/Engine/MM6/MM6ChestBaseItemPicker.h),
  [MM6ItemRecord28.h](../src/Engine/MM6/MM6ItemRecord28.h), [MM6StandardBonusMap.h](../src/Engine/MM6/MM6StandardBonusMap.h),
  [MM6CombatRules.h](../src/Engine/MM6/MM6CombatRules.h), [MM6BoundedItemProjection.h](../src/Engine/MM6/MM6BoundedItemProjection.h),
  [MM6ArtifactBonus.h](../src/Engine/MM6/MM6ArtifactBonus.h), [MM6SkillBonus.h](../src/Engine/MM6/MM6SkillBonus.h)
- [MM6Potion.h](../src/Engine/MM6/MM6Potion.h), [MM6ConsumableRules.h](../src/Engine/MM6/MM6ConsumableRules.h),
  [MM6PotionCombinations.h](../src/Engine/Tables/MM6PotionCombinations.h)
- [MM6PlayerSpell.h](../src/Engine/MM6/MM6PlayerSpell.h), [MM6ElementalSpells.h](../src/Engine/MM6/MM6ElementalSpells.h),
  [MM6SpellEffectGuard.h](../src/Engine/MM6/MM6SpellEffectGuard.h),
  [MM6SpellLearning.h](../src/Engine/MM6/MM6SpellLearning.h), [MM6SpellItems.h](../src/Engine/MM6/MM6SpellItems.h)
- [MM6SpellRules.h](../src/Engine/Spells/MM6SpellRules.h), [MM6TimedCureRules.h](../src/Engine/Spells/MM6TimedCureRules.h),
  [MM6FirstAidRules.h](../src/Engine/Spells/MM6FirstAidRules.h), [MM6PowerCureRules.h](../src/Engine/Spells/MM6PowerCureRules.h),
  [MM6CombatBuffRules.h](../src/Engine/Spells/MM6CombatBuffRules.h), [CastSpellInfo.cpp](../src/Engine/Spells/CastSpellInfo.cpp)
- [AwardTable.cpp](../src/Engine/Tables/AwardTable.cpp)
- [GameConfig.h](../src/Application/GameConfig.h) for the `gameplay.fix_*` flags
- Unit tests in [src/Engine/MM6/Tests](../src/Engine/MM6/Tests) and [src/Engine/Spells/Tests](../src/Engine/Spells/Tests).
  Game tests `MM6PlayerSpells.*`, `MM6ElementalSpells.*`, `MM6Potion.*`, `MM6ArtifactBonus.*` and the other `GameTests_MM6*.cpp` files in
  [test/Bin/GameTest](../test/Bin/GameTest)

See also: [Rules from MM6.exe](mm6-executable-rules.md), [MM6 save format](mm6-save-format.md),
[MM6 houses and services](mm6-houses-and-services.md), [MM6 combat and monsters](mm6-combat-and-monsters.md),
[MM6 events](mm6-events.md), [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md), [Open questions](open-questions.md)
