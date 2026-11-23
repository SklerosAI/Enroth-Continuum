# MM7 optional classes: Dragoon, Alchemist, Samurai, Berserker, and Sage — implementation plan

> **Status, 2026-11-23.** Only the Dragoon family shipped, in `264d8d800`
> (2026-11-22). It uses class IDs 36 to 39, HP 4/6/8 and SP 2/3/5 per level with
> a five-SP floor, mandatory Spear and Air skills (Air to Grandmaster, Shield to
> Master), no Dragon's Aegis (final promotions add 10 Air and 10 Water damage to
> melee hits instead), the `ENROTH_MM7_DRAGOON_CLASS` flag behind the Atlas
> *Dragoon class · MM7* switch, and a load refusal by class ID range with no
> save marker. Only the Knight promotion route is bridged. The class registry
> refactor of checkpoint A was skipped. Current source and
> [MM7 Dragoon Mod](../../.llm-wiki/MM7-Dragoon-Mod.md) supersede the entire
> numbered proposal below, which is preserved as historical design. Alchemist,
> Samurai, Berserker and Sage are not implemented. This reviewed MM7 plan is
> tracked; preserving it does not authorize or begin the remaining class work.

## 1. Executive summary

Add Dragoon/Lancer/Dragon Knight/Dread Lancer,
Alchemist/Transmuter/Philosopher/Occultist,
Samurai/Retainer/Shogun/Ronin, and
Berserker/Ravager/War Chief/Bloodreaver, and
Sage/Magus/Archsage/Shadow Sage as one **MM7-only, opt-in class expansion**.
The feature must be absent from class creation, rules, and saved
state unless the new Atlas *Custom classes* switch is enabled for an MM7 launch.
It must not alter the nine original starting classes or MM6/MM8 behavior.

The engine already has useful four-rank family semantics: a family occupies four
consecutive IDs and tier helpers derive `base + 0/1/2/3`.  It does *not* have a
runtime class registry.  Classes, names, HP/SP arrays, skill availability,
masteries, snapshot reconstruction, save validation, and party-creation layout
are all bounded by the original 36 classes.  Therefore this is a bounded
refactor, not a data-file-only mod.

Two gates precede gameplay work.  First, land a **vanilla-only registry
refactor** for IDs 0–35 and demonstrate no behavior/data regression before
registering IDs 36–55. Second, prove all five reused promotion families are
reachable by parties lacking their original class (Knight, Druid, Paladin, Monk,
or Sorcerer). A post-reward callback is not enough until that is established: original
MM7 EVT compares class IDs by exact equality.

**Key compatibility decision:** reserve IDs 36–55 (five contiguous families) in
this fork's modded MM7 save format.  A custom-class save carries a small,
versioned mod marker in a reserved extension owned by this feature and is
rejected before reconstruction when the mod is disabled or unavailable.  Never
silently remap such a class to an original class and never claim that vanilla MM7 or
unmodified OpenEnroth can load it.  Vanilla IDs 0–35 and unmodified saves keep
their existing byte representation and paths.

No original game data, scripts, dialogue text, portraits, or assets need be
copied into source control.  The first release should use existing portrait and
class-icon presentation; bespoke art is an optional local/private enhancement.

The ten final classes also receive one distinctive, class-derived ability each.
These are not promotion-time stat grants: eligibility must be computed from the
current final class (and, where applicable, current condition), so a repeated
dialogue, reload, or recovery cannot duplicate a permanent benefit.  The
selected Light Dragoon ability is **Dragon's Aegis**: while a conscious Dragon
Knight is in the party, each party member receives +25 Fire, Air, Water, and
Earth resistance and the Dragon Knight is immune to elemental status effects.

## 2. Existing engine architecture

| Concern | Current authority / seam | What this means |
| --- | --- | --- |
| IDs and promotion tiers | `src/Engine/Objects/CharacterEnums.h:260-301`; `CharacterEnumFunctions.h:133-174` | IDs are `uint8_t`, in four consecutive ranks. Append five complete groups; preserve the low two-bit tier contract. |
| Skill availability | `src/Engine/mm7_data.h:57-58`, `mm7_data.cpp:392+` | A 9-family affinity table is indexed by `classId / 4`; refactor to an MM7 class-definition registry before adding five families. |
| Mastery ceilings | `src/Engine/mm7_data.cpp:763+` | A fixed `CLASS_FIRST..CLASS_LAST` table drives guild and trainer eligibility. |
| New-character skills | `Character::ChangeClass`, `src/Engine/Objects/Character.cpp:3186-3224` | Every primary affinity starts novice; available skills are selectable through `GetSkillIdxByOrder` (lines 3227-3276). |
| HP/SP and attributes | `Character.cpp:216-369`, `1982-2104`, `3129-3145` | HP/SP bases and factors are per-class; MM7 initial stats are race-only.  Mana's intelligence/personality dispatch is a hard-coded class switch. |
| Localization | `src/Engine/Localization.cpp:360-407` | The 36 names are explicitly assigned from `global.txt` localization IDs.  Mod-only English names/descriptions need an overlay, not new original-game string IDs. |
| Creation UI | `src/GUI/UI/UIPartyCreation.cpp:210-220`, `391-594`, especially `495-572` | The nine choices and their screen coordinates are hard coded; keyboard/mouse messages carry a `Class` ID. |
| Trainers / equipment | `src/GUI/UI/NPCTopics.cpp:438-457`, `src/GUI/UI/UIHouses.cpp:1033-1063`, `Character.cpp:1280-1325`, `1869-1930`, `2820-3000` | The tables determine learnability; generic weapon/armor calculations consume skills. Samurai needs no new mechanics. Berserker needs one class-scoped dual-two-handed exception. |
| Equipment slots / Berserker exception | `ItemEnumFunctions.h:242-243`; `UICharacter.cpp:1880-2100`; `Character.cpp:1013-1045,1843-1950`; `UICharacter.cpp:1038-1185` | Two-handed items normally target only main hand; UI code enforces that assumption. Melee already totals a functional non-shield off hand, and recovery chooses the slower weapon. A Berserker-only legal-slot policy, UI transaction, and paperdoll rendering path are required. |
| Sage spell/lich seams | `GUI/UI/Houses/MagicGuild.cpp:131`; `GUI/UI/NPCTopics.cpp:438-457,515`; `EvtVariables.cpp:523-535`; `Character.cpp:2039-2094`; `SaveLoad.cpp:171-180` | Tables can express Sage mastery, but spell vendors/trainers and Dark Sorcerer promotion need a hardcoded-class audit. `CLASS_LICH` assignment also fills jars and drives Lich-only state; Shadow Sage must not inherit it. |
| Final-promotion effects | `Character.cpp:585-630,1013-1045,2117-2235,4780-4810`; `Spells/CastSpellInfo.cpp:315-330`; `GUI/UI/UIPopup.cpp:2088-2205`; `GUI/UI/UIGame.cpp:1349+` | Resistance, conditions, weapon damage, regeneration, spell cost, potion mixing, and portrait rendering each have distinct authority. Add a title-scoped derived-effect service; do not encode effects as repeated promotions or global class exceptions. |
| Quest/promotion event behavior | `src/Engine/Evt/EvtVariables.cpp:50-51,91-116,485-535,1100-1140`; `EvtInterpreter.cpp:1452-1455`; `test/Bin/GameTest/GameTests_MM7*Promotion.cpp` | `VAR_Class` operands are range-validated and compared by exact numeric equality; original EVT can both gate and assign a class. A post-reward hook is inadequate unless no-custom-class route tests prove it is reachable. |
| MM7 save wire format | `src/Engine/Snapshots/EntitySnapshots.h:328`, `EntitySnapshots.cpp:856,984-1095`, `src/Engine/MM7/MM7SaveValidation.cpp:310` | Class type is one byte, but validation permits only `<=35` and reconstruction has a 36-case switch. Both need controlled extension. |
| Existing opt-in model | `src/Engine/Mods/PrivateMods.{h,cpp}:58-81`; `launcher/GameBuild.swift:74-113`; `launcher/AtlasApp.swift:900-980` | Atlas passes exact `ENROTH_MM7_* = 1` flags only for a Private-mods fork launch and clears them for MM6/upstream. Reuse this contract. |

### Existing quest evidence

The checked-in game tests already decode and exercise the relevant public event
contracts rather than relying on a class-map guess:

* Knight → Cavalier uses Frederick (NPC 43), offer event 73 and return event 74.
  The Dark continuation uses events 75/76 and awards Chevalier (16/17) before
  Black Knight (20/21); see `GameTests_MM7BlackKnightPromotion.cpp:35-42,
  265-404` and `AwardEnums.h:20-25`.
* The Light Knight continuation is Leda (NPC 42), events 71/72; its test checks
  Chevalier prerequisite, Light alignment, repeat refusal, qualifying and
  honorary outcomes in `GameTests_MM7ChampionPromotion.cpp:32-40,267-315`.
* Druid → Great Druid and its Light/Dark continuations are exercised using
  Green, the Stonehenge/Nighon/Zokarr chain, event 100 after first completion,
  and awards 68/69, 70/71, and 72/73.  See
  `GameTests_MM7BarrowTraversal.cpp:628-887` and `AwardEnums.h:72-77`.
* Paladin → Crusader and the Hero/Villain continuations use Charles (NPC 17),
  William (NPC 18), Alice (NPC 54), and events 51–57. Their Light/Dark quest
  bits and reward contracts are asserted in
  `GameTests_MM7PaladinPathPromotions.cpp:37-75,435-470`.
* Monk → Initiate starts with Hume (NPC 38), event 58; Initiate → Master uses
  events 61/62, while Initiate → Ninja uses Sand (NPC 39), events 63/64. The
  Master return contains an exact `VAR_Class == Initiate` comparison and set to
  Master (`GameTests_MM7MasterPromotion.cpp:338-390`); Ninja's source contract
  is in `GameTests_MM7NinjaPromotion.cpp:38-47,329-380`.
* Sorcerer → Wizard, Wizard → Archmage, and Wizard → Lich use the existing
  Wizard/Archmage/Lich suites. Thomas (NPC 48) uses events 92/93 for the
  Wizard golem route and 94/95 for Archmage; Wynac (NPC 49) uses events 96/97 for Lich
  (`GameTests_MM7ArchmagePromotion.cpp:39-42,214-362`;
  `GameTests_MM7LichPromotion.cpp:48-50,247-453`).

Those original event IDs and awards must remain the quest's canonical state.
The current checked-in tests prove successful routes containing the original
eligible class, but do **not** prove offer/return reachability for a party
without Knight, Druid, Paladin, Monk, or Sorcerer. This is a release-blocking discovery gap, not an
assumption the implementation may make.  `validateVariableValue` presently
also accepts `VAR_Class` only in the 0–35 range, while `compareEvtVariable`
uses exact equality.  The adapter therefore must cover eligibility and the
successful class assignment for precisely identified promotion-event contracts,
not just observe their reward.

## 3. Final proposed class specifications

### Identifiers and titles

| Family | Tier 1 | Tier 2 | Light tier 3 | Dark tier 3 |
| --- | --- | --- | --- | --- |
| Dragoon | 36 Dragoon | 37 Lancer | 38 Dragon Knight | 39 Dread Lancer |
| Alchemist | 40 Alchemist | 41 Transmuter | 42 Philosopher | 43 Occultist |
| Samurai | 44 Samurai | 45 Retainer | 46 Shogun | 47 Ronin |
| Berserker | 48 Berserker | 49 Ravager | 50 War Chief | 51 Bloodreaver |
| Sage | 52 Sage | 53 Magus | 54 Archsage | 55 Shadow Sage |

IDs are stable, append-only, and deliberately retain `id / 4` and `id & 3`
semantics.  They are valid only for a modded-MM7 session; they are invalid in
MM6 and MM8.

### Final-tier ceilings (requested design retained)

* **Dragoon:** Spear GM; Axe M; Staff B; Sword/Dagger/Bow E; Mace/Unarmed B;
  Plate GM; Chain E; Leather B; Armsmaster GM; Body Building M; Air/Water M;
  path Light or Dark E; Repair M; Identify Monster/Learning/Meditation/
  Perception E; Disarm/Identify Item/Alchemy/Merchant B.  Shield, Dodge,
  Stealing, and every unlisted school are denied.
* **Alchemist:** Staff M; Bow E; Leather M; Dodge E; Armsmaster M; Body
  Building E; Body M; path Light or Dark GM; Alchemy/Disarm/Meditation/
  Perception GM; Identify Item/Monster, Learning, Merchant, Repair M.  All
  other weapons/armor/shield, elemental/Mind/Spirit magic, and Stealing are
  denied.
* **Samurai:** Sword/Bow/Plate/Armsmaster GM; Body Building/Perception/Merchant
  M. All other weapons, Leather/Chain/Shield/Dodge, magic, Alchemy, Disarm,
  Identify Item/Monster, Repair, and Stealing are denied. Conservative omitted
  skills: Learning B and Meditation denied—enough to avoid an artificial XP
  penalty, without adding meaningful utility.
* **Berserker:** Axe/Mace/Armsmaster/Body Building/Dodge GM; Leather M;
  Sword/Spear/Dagger/Staff/Bow/Unarmed E; Perception B; Learning E. Chain,
  Plate, Shield, every magic school, Alchemy, Disarm, Identify Item/Monster,
  Repair, Merchant, Stealing, and Meditation are denied. This supplies every
  requested conventional martial weapon and no additional utility.
* **Sage:** Fire/Air/Water/Earth/Spirit/Mind/Body/Meditation GM; Light GM only
  for Archsage and Dark GM only for Shadow Sage; Dagger/Leather E; Bow,
  Body Building, Alchemy, Identify Item/Monster, Perception, Merchant B;
  Learning M. All other weapons/armor/shield/Dodge/Armsmaster, Disarm, Repair,
  Stealing, and the opposite alignment school are denied. This is deliberately
  a pure spellcaster, not an Alchemist substitute.

`SKILL_BLASTER` is **not** a requested ordinary ceiling.  Preserve the vanilla
rule by deriving it from the established family that grants Blaster after the
Tolberti reward, and test each class before and after that reward.  Do not add
it merely because a new enum can represent it.

## 4. Skill progression by promotion tier

Availability means it can be selected/trained at Novice; primary means it is
one of the two automatic novice skills at creation.  The following progression
delays every requested final capability until its stated tier.

| Class | Primary / starting | Tier-1 ceiling | Tier-2 ceiling | Light / Dark tier-3 change |
| --- | --- | --- | --- | --- |
| Dragoon | Spear, Plate | primary Spear/Plate; Air/Water B; Axe/Staff/Sword/Dagger/Bow/Mace/Unarmed/Chain/Leather/Armsmaster/Body Building/Repair/ID Monster/Learning/Meditation/Perception/Disarm/ID Item/Alchemy/Merchant as requested-but-not-yet-max | Spear M, Plate M, Armsmaster M, Air/Water E, Body Building/Repair E; other final skills below their endpoint | both: Spear/Plate/Armsmaster GM; Air/Water M; Light **E** only on Dragon Knight; Dark **E** only on Dread Lancer; raise the remaining listed skills to final ceiling |
| Alchemist | Staff, Alchemy | primary Staff/Alchemy; Body B; Bow/Leather/Dodge/Armsmaster/Body Building/ID/utility skills at B as applicable | Staff E, Alchemy M, Disarm M, Meditation/Perception M, Body E, Leather/Dodge/Armsmaster/other utilities progressing but below final | Philosopher: Light GM, Dark denied; Occultist: Dark GM, Light denied; both receive Staff/Alchemy/Disarm/Meditation/Perception GM and other requested finals |

The following grouped tables are the explicit proposal for all five families.
Each named skill is available at Novice at the first tier unless marked denied;
`P` marks the automatic creation skill. All skills not named in a row are
denied. This compact representation remains a complete four-tier table because
every visible skill is either named or denied.

### Dragoon progression

| Skills | Dragoon (36) | Lancer (37) | Dragon Knight (38, Light) | Dread Lancer (39, Dark) |
| --- | --- | --- | --- | --- |
| Spear | P / E | M | GM | GM |
| Plate | P / B | E | GM | GM |
| Axe, Body Building, Repair | B | E | M | M |
| Sword, Dagger, Bow, Chain, Identify Monster, Learning, Meditation, Perception | B | E | E | E |
| Staff, Mace, Unarmed, Leather, Disarm, Identify Item, Alchemy, Merchant | B | B | B | B |
| Armsmaster | B | M | GM | GM |
| Air, Water | denied | E | M | M |
| Light | denied | denied | E | denied |
| Dark | denied | denied | denied | E |
| Shield, Dodge, Fire/Earth/Spirit/Mind/Body, Stealing, Blaster pending vanilla rule | denied | denied | denied | denied |

### Alchemist progression

| Skills | Alchemist (40) | Transmuter (41) | Philosopher (42, Light) | Occultist (43, Dark) |
| --- | --- | --- | --- | --- |
| Staff | P / E | E | M | M |
| Alchemy | P / E | M | GM | GM |
| Disarm, Meditation, Perception | B | M | GM | GM |
| Body | B | E | M | M |
| Leather | B | E | M | M |
| Dodging | B | E | E | E |
| Armsmaster | B | E | M | M |
| Body Building | B | E | E | E |
| Identify Item, Identify Monster, Learning, Merchant, Repair | B | E | M | M |
| Bow | B | E | E | E |
| Light | denied | denied | GM | denied |
| Dark | denied | denied | denied | GM |
| all other weapons/armor/shield, Fire/Air/Water/Earth/Spirit/Mind, Stealing, Blaster pending vanilla rule | denied | denied | denied | denied |

### Samurai progression

| Skills | Samurai (44) | Retainer (45) | Shogun (46, Light) | Ronin (47, Dark) |
| --- | --- | --- | --- | --- |
| Sword | P / E | M | GM | GM |
| Bow | P / E | M | GM | GM |
| Plate | B | E | GM | GM |
| Armsmaster | B | E | GM | GM |
| Body Building | B | E | M | M |
| Perception, Merchant | B | E | M | M |
| Learning | B | B | B | B |
| all other visible skills, including Blaster pending vanilla rule | denied | denied | denied | denied |

### Berserker progression

| Skills | Berserker (48) | Ravager (49) | War Chief (50, Light) | Bloodreaver (51, Dark) |
| --- | --- | --- | --- | --- |
| Axe | P / E | M | GM | GM |
| Mace | B | M | GM | GM |
| Dodging | P / E | M | GM | GM |
| Armsmaster | B | E | GM | GM |
| Body Building | E | M | GM | GM |
| Leather | B | E | M | M |
| Sword, Spear, Dagger, Staff, Bow, Unarmed | B | E | E | E |
| Perception | B | B | B | B |
| Learning | B | E | E | E |
| Chain, Plate, Shield, all magic, Alchemy, Disarm, Identify Item/Monster, Repair, Merchant, Stealing, Meditation, Blaster pending vanilla rule | denied | denied | denied | denied |

These tables intentionally give each Light/Dark pair the same skill ceiling.
Their final-class identity and the distinct final-promotion mechanics in section
9—not an unplanned change to skill access—differentiate the branches.

### Sage progression

| Skills | Sage (52) | Magus (53) | Archsage (54, Light) | Shadow Sage (55, Dark) |
| --- | --- | --- | --- | --- |
| Air, Body | P / B | M | GM | GM |
| Fire, Water, Earth, Spirit, Mind | B | M | GM | GM |
| Meditation | B | M | GM | GM |
| Light | denied | denied | GM | denied |
| Dark | denied | denied | denied | GM |
| Dagger, Leather | B | E | E | E |
| Bow, Body Building, Alchemy, Identify Item, Identify Monster, Perception, Merchant | B | B | B | B |
| Learning | B | M | M | M |
| Sword, Axe, Spear, Mace, Staff, Unarmed, Chain, Plate, Shield, Dodging, Armsmaster, Disarm, Repair, Stealing, Blaster pending vanilla rule | denied | denied | denied | denied |

The skill affinity table can represent this exactly: availability is separate
from the per-class mastery ceiling, and existing trainer messages already use
the current/future tier ceiling. The Sage test matrix must nevertheless verify
guild inventory, spellbook acquisition, and casting separately; GM skill access
does not prove that every spell purchase/use path lacks a hard-coded class gate.

Implementation must spell this out as a complete 39-skill table per one of the
twenty IDs. `available`, `primary`, and a numeric mastery ceiling are separate
fields. The implementation review gate rejects any table that exposes Light or
Dark before its corresponding final class, promotes an unavailable skill through
an event, or grants a non-Berserker the two-handed off-hand exception.

## 5. HP/SP progression

The requested level factors exactly match existing Knight-style HP factors
(5/7/9) and form a valid `int` table.  They are compatible with the formula,
but bases and mana attribute must be selected explicitly:

| Family | Proposed HP base | HP / level (base, tier 2, tier 3) | SP base | SP / level | mana attribute |
| --- | ---: | --- | ---: | --- | --- |
| Dragoon | 40 | **4 / 5 / 7 recommended** (requested 5 / 7 / 9 retained as an alternative) | 5 | 1 / 2 / 3 | Intelligence, matching Air/Water spellcaster handling |
| Alchemist | 20 | 2 / 3 / 4 | 10 | 3 / 4 / 5 | Intelligence (Body and Light/Dark design should not make it a mixed caster) |
| Samurai | 40 | 5 / 7 / 9 | 0 | 0 / 0 / 0 | none |
| Berserker | 40 | **6 / 8 / 10 recommended** | 0 | 0 / 0 / 0 | none |
| Sage | 20 | **2 / 3 / 4 decided** | 15 | **5 / 8 / 10 decided** | Intelligence |

For reference, the engine's current per-level values are Knight 5/7/9 HP and
0 SP; Archer 3/4/6 HP and 1/2/3 SP; Druid 2/3/4 HP and 3/4/5 SP; Cleric
2/3/4 HP and 3/4/5 SP; Sorcerer 2/3/3 HP and 3/4/6 SP
(`Character.cpp:293-369`).  HP uses Endurance's parameter bonus, while SP uses
the class-selected casting stat(s), then base, equipment, and skill bonuses
(`Character.cpp:1982-2104`).  Both requested and recommended values need no
formula change; extend the data/registry and make the mana-stat selection
data-driven.  The recommendation is 4/5/7 rather than 5/7/9: it retains a
heavily armored front-line identity while giving Knight a durable HP advantage
in exchange for Dragoon's Air/Water utility.  Final implementation must obtain
an owner decision between these two HP tables; do not silently substitute it.

Samurai deliberately uses the Knight's 40 base and 5/7/9 progression: it is a
nonmagical plate specialist and has no off-hand Shield, utility, or alternative
weapon breadth. Berserker receives the proposed 40 base and 6/8/10 progression,
one step above Knight, to compensate for no Chain/Plate/Shield while embracing
the requested deliberately extreme offense. This is a recommendation, not a
quiet balance reduction. Both need a registry `ManaAttribute::None` so they
cannot obtain SP from any attribute or promotion.

Sage's decided 2/3/4 HP and 5/8/10 SP fit the existing formula with no new
advancement representation: use a Sorcerer-like 20 HP base, 15 SP base, and
Intelligence policy. This is the lowest custom HP profile (tied with Alchemist
only at tier one) and the highest SP profile. Do not replace these values with
Sorcerer's 3/4/6 progression.

## 6. Class IDs, registration, and data refactor

**Mandatory standalone milestone — vanilla registry refactor (no custom class
definitions or UI exposure)**

1. Introduce `MM7ClassDefinition` (ID, family, four rank titles, base HP/SP,
   factors, mana-stat policy, all skill affinities/ceilings, creation-visible
   flag, and optional description key) in a new `src/Engine/MM7/` class module.
   Populate **only the original 36 IDs** from existing source tables.
2. Replace direct `classId / 4` access and fixed `IndexedArray` accesses in the
   MM7 path with registry lookup.  Preserve `getTier*Class` only for valid
   registered four-rank families.  Audit the hard-coded Lich conditions in
   `Character.cpp`, `SaveLoad.cpp`, `UICharacter.cpp`, `Temple.cpp`, and
   `NPCTopics.cpp` so they remain Lich-specific, not "last class" behavior.
3. Move the four HP/SP arrays and the `GetMaxMana` switch into definition data.
   Keep the original values byte-for-byte/equivalent for IDs 0–35.
4. Establish the checkpoint: source-derived tests assert every original
   definition, serialized class byte, creation skill order, name/description,
   trainer result, HP/SP result, and promotion-tier helper is unchanged; then
   run the full default MM7 suite, native unit suite, launcher tests, and style
   gate.  **Do not add IDs 36–55 until this checkpoint passes and is reviewed.**

**Required for minimum viable implementation after the checkpoint**

5. Add the five gated families and tests that the enabled registry has 14
   families while the disabled registry contains exactly the original 9; no
   disabled lookup can return 36–55.

**Required for full vanilla-compatible functionality**

6. Add localization overlay keys for all twenty titles and five descriptions;
   `Localization::className`/`classDescription` must safely query the registry
   for custom IDs instead of indexing original text tables (`Localization.cpp`).
7. Regenerate Lua definitions (`resources/scripts/_definitions/def_game.lua`) so
   debug/scripting has names for the twenty new IDs but does not expose them in a
   vanilla session.

## 7. Character creation and UI changes

The current MM7 creation screen is a fixed three-column, nine-class display and
hard-codes each title and button rectangle (`UIPartyCreation.cpp:495-572`).
`ui_partycreation_class_icons` is also a fixed nine-image array
(`UIPartyCreation.cpp:54`). Do not squeeze five new labels into that legacy grid.

**MVP:** when the class-expansion flag is enabled, replace that MM7-only block
with a registry-driven **14-entry paginated selector**: retain the original nine
at their unchanged positions on page one and use a second, clearly labelled
five-class page for Dragoon, Alchemist, Samurai, Berserker, and Sage. Pagination is
preferred over a scroll list because it keeps fixed keyboard order and large
Retina/mouse hit rectangles without clipping. Use existing font, button treatment, portrait
silhouettes, and generic class icon for the first version.  The vanilla flag
must keep the existing draw and hit-test path exactly unchanged.

The button dispatcher already carries a `Class` value through
`UIMSG_PlayerCreationSelectClass` (`UIPartyCreation.cpp:210-220`).  Make its
acceptance predicate `isCreationClassForActiveMM7Registry(param)`, not merely a
cast.  Render the registry's two primary skills and the selectable available
skills through the existing `GetSkillIdxByOrder` contract; retain its four-skill
selection limit.  Verify scaled/windowed/full-screen macOS input using the
actual installed Atlas build, keyboard focus/arrow/page navigation, mouse hit
regions, Escape/reset, and controller-equivalent input if supported.  New art,
portraits, or a custom paperdoll are optional only after the generic path works.

## 8. Berserker two-handed dual wielding

Titan's Grip is a staged custom mechanical exception. A Berserker uses normal
two-handed rules. A Ravager may combine one two-handed Axe or Mace with one
one-handed Axe or Mace. A War Chief or Bloodreaver may equip qualifying
two-handed Axe/Mace weapons in either hand, including Axe/Axe, Mace/Mace,
Axe/Mace, and stated one-/two-handed combinations. No other class, item skill,
slot, weapon type, or game title gains this permission.

### Verified seams and proposal

* `itemSlotsForItemType` maps a two-handed item to main hand only
  (`ItemEnumFunctions.h:242-243`), so a class-aware equipment-target resolver
  is needed; do not change that global helper's vanilla result.
* `UICharacter.cpp:1880-2100` performs UI-side two-handed/shield swaps and
  assumes two-handed means main-hand-only. Route only the qualifying Berserker
  item/character transaction to an atomic two-slot helper. It must preserve or
  return displaced items without inventory loss; direct `Inventory::equip` is
  not an authorization bypass.
* `CalculateMeleeDamageTo` already adds any functional non-shield off-hand
  weapon (`Character.cpp:1013-1045`), with its ordinary item damage,
  enchantment, and skill contribution. This is an extension point, not a reason
  to duplicate or amplify damage.
* `GetAttackRecoveryTime` chooses the larger base recovery of main/off hand,
  then applies existing skill/Armsmaster/speed/haste reductions
  (`Character.cpp:1843-1950`). Preserve that exact slower-weapon behavior; add
  no automatic penalty and add one explicit test proving it for mixed weapons.
* The paperdoll identifies any main-hand two-handed weapon as a two-handed grip
  and suppresses normal off-hand drawing (`UICharacter.cpp:1038-1185`). Add a
  Berserker-specific two-weapon layout/hit-test that draws both existing item
  art assets without requiring new art. This is a required UI correctness path,
  not an optional cosmetic change.

The helper must revalidate the tier-specific loadout on item swap, class change,
promotion, save reconstruction, and mod-disable preflight. If a character is
no longer a Berserker-family character, the loader must not silently retain an
illegal two-handed off hand: refuse the custom save with the same mod/schema
diagnostic rather than mutate equipment. Normal vanilla loadouts retain their
existing validation unchanged.

## 9. Unique Final-Promotion Mechanics

These mechanics apply only while the MM7 class expansion is enabled and only
to the stated final class.  They must be queried, not permanently written into
base stats, items, or party buffs.  The shared implementation boundary should
be a narrow `MM7ClassExpansionEffects` service called by the existing authority
for each calculation; it must return no contribution for MM6, MM8, disabled
sessions, original IDs, and pre-final custom IDs.  No ability may run from a
promotion dialogue or save-load callback.

### Dragoon final abilities

**Dragon Knight — Dragon's Aegis (selected Light ability).** While at least one
Dragon Knight is conscious, every party member gains **+25 Fire, Air, Water,
and Earth resistance**. The Dragon Knight personally ignores elemental status
effects. The effect costs no SP, requires no activation or equipment, and is
not represented as a timed `PartyBuff`.

* The active predicate is exactly Dragon Knight plus not unconscious, dead, or
  eradicated. It is a boolean party query—not a count—so two Dragon Knights do
  not stack. The bonus disappears immediately when none qualifies and returns
  immediately upon recovery.
* Add the +25 at `Character::GetActualResistance` (`Character.cpp:2187-2235`),
  after the normal base/item/magical/buff components, so it composes with
  existing resistance magic without overwriting duration, power, or UI state.
  Do not alter `GetBaseResistance`, use a fake item, or add a permanent stat.
* `SetCondition` (`Character.cpp:585+`) receives only a condition and a
  blockability flag, not elemental-source provenance. Before implementation,
  trace every elemental-status producer and define a source-aware predicate.
  It may suppress only a condition caused by Fire/Air/Water/Earth damage or
  spell payload; it must not suppress unrelated poison, disease, mind/body,
  scripted, or pre-existing conditions. If the source cannot be made explicit
  without a broad engine change, this immunity remains a release blocker rather
  than becoming a blanket condition immunity.

**Dread Lancer — Elemental Lance.** Each successful physical *melee* weapon
hit adds +5 Fire, +5 Air, +5 Water, and +5 Earth raw damage (four independent
resistance calculations; +20 before resistance). It never triggers from spells,
ranged attacks, reflected/periodic damage, or its own elemental packets, and
must preserve existing weapon enchantment/artifact processing. Add it at the
post-hit physical-melee transaction, not `CalculateMeleeDamageTo`
(`Character.cpp:1013-1045`), so it cannot double count off-hand or miss events.
The test/balance sheet should retain a disabled-by-default experimental +10 per
element tuning value only as a future option, not an MVP setting.

### Alchemist final abilities

**Philosopher and Occultist — Philosopher's Stone.** Both final Alchemist
classes give potions they create, modify, combine, or enhance **50% greater
effective potency**; this includes Black Potions and purchased Gray-and-higher
potions when the final Alchemist performs the operation. Philosopher favors
healing/restorative/resistance/buff outcomes; Occultist favors
harmful/offensive/transformative outcomes. The multiplier is shared; the
specialization is presentation and future balancing classification, not a
second multiplier.

`UIPopup.cpp:2088-2205` currently mixes potions and computes a resulting
`potionPower`; snapshot serialization already preserves that field in
`EntitySnapshots.{h,cpp}`. Audit all drinking, Black Potion, catalyst,
recharge, harden, and enhancement paths before choosing the hook. Potency must
be calculated once with checked arithmetic and a documented rounding rule,
bounded before storage, and preserved exactly by save/load. A result made by a
final Alchemist needs explicit provenance only if it can later be further
modified; otherwise derive at the transaction boundary. Do not amplify a
previously enhanced potion again merely because it is loaded, moved, or mixed.

### Samurai final abilities

**Shogun — Battle Hardened.** Reduce incoming physical damage by 10% after the
normal armor/resistance calculation. It excludes elemental, magical, status,
and non-damage condition effects. Identify the final common physical-damage
application point and define integer rounding and a minimum-damage rule there;
do not patch every attack producer.

**Ronin — Armor-Piercing Discipline.** Apply 25% penetration only to the
target's magical AC bonus when resolving a physical attack's hit chance. Natural
AC, equipment AC, and nonmagical bonuses remain untouched; this is not generic
damage, accuracy, or defense penetration. `Character::GetActualAC`
(`Character.cpp:2117+`) presently combines these sources, so implementation
requires an audited separable magical-AC component. If that provenance cannot
be separated without changing vanilla AC semantics, stop for an owner-approved
alternative rather than approximating it against total AC.

### Berserker final abilities

Titan's Grip follows the tier rules in section 8 and is available before final
promotion only to the limited Ravager extent. The final abilities are separate:

* **War Chief — Relentless Vitality:** restore 1% of maximum HP every ten
  seconds while alive, without SP cost and never above maximum. Extend or
  parameterize `Character::tickRegeneration` (`Character.cpp:4780-4810`) so it
  has a clear policy with spell/item regeneration, the existing stacking
  configuration, unconscious/dead transitions, and time-jump/save-load ticks.
* **Bloodreaver — Blood Feast:** heal for 15% of actual physical melee damage
  dealt, after target mitigation. It works with legal Titan's Grip hits but not
  spells, ranged/DoT/reflect damage, misses, or recursive healing damage.
  `ITEM_ENCHANTMENT_VAMPIRIC` already marks weapon drain (`Item.cpp:121+` and
  `ItemEnums.h:60`); trace its final healing transaction and explicitly choose
  additive versus strongest-only stacking. The default safety recommendation is
  strongest-only, calculated once per valid hit, until balance testing supports
  additive behavior.

### Sage final abilities

**Archsage and Shadow Sage — Perfected Economy.** Every normally-costed spell
cast by the final Sage costs 50% SP, rounded up with a minimum of 1. Apply this
after existing normal cost selection, including mastery and free-cast rules, in
the MM7 regular-spell branch of `CastSpellInfo.cpp:315-330`; do not change spell
data, recovery, mastery, damage, duration, or costs for scroll/NPC/debug/event
overrides unless the audit confirms they are normal character casts. Spellbook
tooltips (`UIPopup.cpp:1325-1445`) must show the same effective cost.

Both final Sages also take -5 to every applicable resistance category. Use a
single documented derived-resistance adjustment and clamp/negative-value policy
consistent with the existing resistance consumers. This is not a new physical
resistance stat. Confirm whether Fire/Air/Water/Earth/Mind/Body/Spirit are all
represented independently enough for the intended penalty before coding.

### Final-class portrait indicators

When the expansion is enabled, draw a small non-interactive overlay at the
bottom-right of a final-class party portrait only. `GameUI_DrawPortraits`
(`GUI/UI/UIGame.cpp:1349+`) is the MM7 rendering seam; preserve existing face,
condition, invisibility, turn-order, and buff overlays. No art is created in
this phase. The future local assets are: Dragon Knight dragon-scale/shield;
Dread Lancer four-element spear; Philosopher gold stone; Occultist violet stone;
Shogun armored crest; Ronin piercing blade; War Chief regeneration emblem;
Bloodreaver blood-drop/axe; Archsage radiant sigil; Shadow Sage dark sigil.
Missing art must simply omit the overlay, never replace a portrait or affect
gameplay.

### Persistence and invariants

Dragon's Aegis, combat reductions, spell cost, regeneration, vampirism, and
portrait selection derive from current class/condition and need no separate
save state. Potion provenance is the only candidate for mod-extension state;
add it only after the potion audit proves it cannot be reconstructed from the
operation. Repeated promotion, reload, class transition, equipment change, or
disabled-mod preflight must neither duplicate nor retain an ability.

## 10. Promotion and quest integration

**Mandatory discovery gate before implementation:** add read-only/source-contract
tests that run Knight→Cavalier, Druid→Great Druid, Paladin→Crusader,
Monk→Initiate, and Sorcerer→Wizard offer/return paths with (a) their original
eligible member and (b) a party lacking all five original associated classes. Record whether the
offer appears, each quest bit is armed, the return topic appears, and the
original class assignment is reached. Run equivalent controls for all ten
Light/Dark continuations. The feature cannot advance without these results.

**Required for minimum viable implementation:** introduce a narrowly scoped
`MM7ClassExpansionPromotionBridge` at the event-interpreter boundary.  It
receives the parsed, validated event context and applies only after verifying
the expected source, event ID, and instruction shape for one of the fifteen routes.
It must translate both eligibility and assignment—not merely post-process a
reward:

| Custom route | Observe original route | Qualifying source class | Target | Required path |
| --- | --- | --- | --- | --- |
| Dragoon → Lancer | Knight → Cavalier | Dragoon | Lancer | none |
| Lancer → Dragon Knight | Cavalier → Champion | Lancer | Dragon Knight | Light |
| Lancer → Dread Lancer | Cavalier → Black Knight | Lancer | Dread Lancer | Dark |
| Alchemist → Transmuter | Druid → Great Druid | Alchemist | Transmuter | none |
| Transmuter → Philosopher | Great Druid → Arch Druid | Transmuter | Philosopher | Light |
| Transmuter → Occultist | Great Druid → Warlock | Transmuter | Occultist | Dark |
| Samurai → Retainer | Paladin → Crusader | Samurai | Retainer | none |
| Retainer → Shogun | Crusader → Hero | Retainer | Shogun | Light |
| Retainer → Ronin | Crusader → Villain | Retainer | Ronin | Dark |
| Berserker → Ravager | Monk → Initiate | Berserker | Ravager | none |
| Ravager → War Chief | Initiate → Master | Ravager | War Chief | Light |
| Ravager → Bloodreaver | Initiate → Ninja | Ravager | Bloodreaver | Dark |
| Sage → Magus | Sorcerer → Wizard | Sage | Magus | none |
| Magus → Archsage | Wizard → Archmage | Magus | Archsage | Light |
| Magus → Shadow Sage | Wizard → Lich | Magus | Shadow Sage | Dark |

For a verified contract, a comparison to the source class treats only its
matching custom pre-promotion class as eligible (Dragoon as Knight, Alchemist
as Druid, Samurai as Paladin, Berserker as Monk, Sage as Sorcerer; and their
tier-two classes as Cavalier, Great Druid, Crusader, Initiate, and Magus as
Wizard). A resulting
`VAR_Class` set to the original destination writes the mapped custom destination
for that same eligible character.  All other characters, events, operands, and
mod-disabled sessions use the existing interpreter unchanged.  Original NPC
topic, dialogue, quest bit, event routing, rewards, and outcomes remain intact
for original classes.  Custom per-character promotion receipts record the
qualifying result and prevent a party-wide original award/bit from promoting a
later-created custom character.

**Shadow Sage rule:** the verified Lich `VAR_Class = CLASS_LICH` assignment has
side effects in `EvtVariables.cpp:523-535`: it fills empty Lich jars, records
their character owner, and raises elemental base resistances. Real Lich-only
paths then affect zombie-face recovery, temple behavior, resistance UI, and
Dark guild learning (`SaveLoad.cpp:171-180`, `UI/NPCTopics.cpp:381-394,515`,
`UICharacter.cpp:1720-1726`). For the exact Sage bridge contract, translate the
class assignment to Shadow Sage **before** that Lich branch. Shadow Sage receives
the title, requested ceilings, quest completion, normal reward/XP/award, and
custom receipt—but no jar conversion, race/portrait/body mutation, resistance
floor, Lich immunity, or Lich-only dialogue/guild privilege. Real Wizard→Lich
behavior remains byte-for-byte unchanged.

Do not broaden `compareEvtVariable`, loosen `VAR_Class` globally, patch binary
or source event data, or use a generic base-family equivalence.  The bridge
must fail closed if the event source signature changes; then the normal original
event executes unchanged and a focused test reports the unsupported contract.

For each route test: a party of Samurai–Berserker–Dragoon–Alchemist with **no
Knight, Druid, Paladin, Monk, or Sorcerer**; offer visibility before/after prerequisite;
wrong alignment;
partially complete task; qualifying custom character; non-qualifying custom
character; original-class control; honorary award; repeated return; already
completed quest before a custom character joins; and two eligible members.
Original awards/quest bits remain party-visible history; the custom receipt
prevents a later completed quest from auto-promoting a newly created class.
Save that receipt with the mod manifest.  This also handles save/load and
multiple eligible characters deterministically.

## 11. Mod configuration and compatibility

Add `ENROTH_MM7_CLASS_EXPANSION=1` in `mm7::mods`, following the exact title
and value checks in `PrivateMods.cpp`.  Atlas stores the checkbox preference
alongside its other MM7 Private-mod preferences, but `GameBuild.environment`
must set the variable to `0` by default and to `1` only for the fork MM7 helper
when *both* Private mods and this toggle are on.  Remove it for MM6 and upstream
launches, and add Swift and Atlas-page contract tests.

The engine must snapshot the enabled feature set when creating a new custom
party and validate it on every load.  Loading:

| Save / launch state | Required result |
| --- | --- |
| vanilla 0–35 save / mod off or on | Load normally; no class behavior changes. |
| custom save / expansion on and matching schema | Load normally. |
| custom save / expansion off, old engine, MM6, or MM8 | Refuse preflight before state mutation, explaining that the class-expansion mod is required. |
| custom save / different future class-registry schema | Refuse with schema/version message; offer no lossy migration. |

This is stricter but safer than an environment-only toggle: a process cannot
misinterpret active custom IDs because of a launcher setting.  Existing mod
flags remain independent.

## 12. Save/load implications

The byte can physically hold 36–55, but current `MM7SaveValidation.cpp:310`
rejects values above 35 and `EntitySnapshots.cpp:984-1095` asserts for unknown
values.  Required changes:

1. Define a mod-owned MM7 extension header with magic, schema, class-registry
   revision, enabled-feature bit, and per-character custom promotion receipts.
2. Make validation accept 36–55 only if that header validates and the registry
   is enabled; preserve `<=35` validation unchanged otherwise.
3. Replace the reconstruction `switch` with checked registry conversion.  The
   snapshot remains a one-byte class ID, so the vanilla physical character
   layout is not expanded.
4. Ensure autosave, manual save, backup/recovery, fresh-process load, and
   atomic staging use the same preflight.  A failure must preserve the currently
   running party and existing primary/backup files.

## 13. Balance assessment

**Dragoon:** GM Spear + Plate + Armsmaster is Knight-level offense/defense, and
Master Air/Water gives powerful travel and combat utility.  Requested 5/7/9 HP
equals Knight and risks replacing it in a broad party if no Shield is the only
cost.  The recommended 4/5/7 HP is the cleaner balance lever: it preserves all
requested mastery ceilings and makes Knight the clear endurance specialist.
Obtain the owner choice before implementation.  In either case, Air and Water
remain unavailable until Lancer (recommended), Master only at final rank, and
SP remains 1/2/3 with Intelligence—not a mixed caster bonus.
Dragon's Aegis compounds party durability with a nonstacking +25 to four
resistances; evaluate it against timed resistance spells, multiple Dragon
Knights, unconscious transitions, and elemental-status source coverage. Dread
Lancer's four independent packets require damage/order testing rather than an
automatic balance reduction.

**Alchemist:** its GM Alchemy/Disarm/Perception/Meditation plus final GM
Light/Dark creates a very broad utility role.  Low 2/3/4 HP and Leather-only
defense are meaningful costs, but Master Staff/Armsmaster and Master Body can
overlap Druid/Cleric.  Retain requested ceilings; recommended guardrails are
no Light/Dark availability before final promotion, no elemental schools, and
test the guild/trainer route rather than granting spells directly.  Do not
change requested mastery ceilings solely for balance; publish balance outcomes
separately after the campaign playtest.
Philosopher's Stone is especially sensitive to Black Potion permanent effects
and to purchased high-power potions being reprocessed: its bounds, rounding,
and single-application provenance model are mandatory before balance tuning.

**Samurai:** GM Sword/Bow/Plate/Armsmaster has a powerful but narrow ranged and
melee identity. Compared with Knight, it lacks Shield, Axe/Spear/Mace breadth,
magic, repair/ID/trap utility, and meaningful magic/utility skills. Knight can
remain attractive as the flexible physical party member; do not weaken the
requested Samurai ceilings automatically.
Shogun's reduction must be tested after GM Plate, while Ronin's effect is valid
only if magical AC is separable at the hit calculation; it must not quietly
become total-AC penetration.

**Berserker:** GM Axe/Mace/Armsmaster/Body Building/Dodge plus legal
dual-two-handed weapons is intentionally far above conventional melee output.
It has no magic, plate, chain, shield, or useful dungeon skills. The 6/8/10 HP
recommendation reinforces the stated high-risk/high-output fantasy, not a claim
of vanilla parity. The requested exception is accepted as deliberately
overpowered; correctness, class scoping, and regression isolation are the
balance gate.
War Chief regeneration and Bloodreaver's actual-damage drain need explicit
interaction tests with existing regeneration and vampiric-enchantment behavior,
especially under final-tier Titan's Grip.

**Sage:** intentionally exceeds Cleric, Sorcerer, and Druid as a pure caster:
seven GM conventional schools plus one GM alignment school compress essential
healing, travel, restoration, and buffs into one fragile slot. Its purposeful
costs are 2/3/4 HP, weak Dagger/Leather/Bow, no Armsmaster or Dodge, and only
Basic nonmagical utility. Do not reduce requested GM schools to force parity.
The reference party Dragoon–Samurai–Sage–Alchemist gains two armored martial
members, Sage's complete spell coverage, and Alchemist's dungeon utility;
Berserker–Samurai–Sage–Alchemist, Dragoon–Berserker–Sage–Alchemist, and
Samurai–Berserker–Dragoon–Sage are deliberate alternative stress cases.
The 50%-rounded-up spell cost has strong interaction with GM Meditation and low
normal costs; test every boundary. The -5 resistance penalty must remain a
resistance adjustment, not an unrelated physical-defense statistic.

Beyond Berserker's staged equipment rule, final abilities add narrowly scoped
calculation hooks only. Generic skill-based checks still cover ordinary weapon,
armor, recovery, spells, traps, identification, alchemy, and merchant behavior.

## 14. Testing and validation plan

| Layer | Coverage |
| --- | --- |
| Vanilla registry checkpoint | Exhaustive 0–35 registry equality fixture against existing tables; class-ID/snapshot byte equality; all existing creation skill orders, tier helpers, name/description, HP/SP, trainer/mastery, and promotion controls; then complete default MM7, unit, launcher, and style gates. |
| Class families | Creation and every ceiling across all twenty custom IDs; Samurai no-magic/equipment denial; Berserker Expert martial weapons and GM Dodge with/without Leather; Sage's seven schools, Light/Dark exclusivity, weak physical/utility ceilings, spellbooks/vendors/casting, and Blaster controls for all five families. |
| Berserker equipment | Base Berserker normal two-handed denial; Ravager one-two-handed-plus-one-handed legal and illegal combinations; final Axe/Axe, Mace/Mace, Axe/Mace, each inverse order, and stated one-/two-handed mixes; slot legality, atomic swap/overflow rollback, enchantment and mastery damage contribution, slower-hand recovery, paperdoll/hit testing, class change/promotion/load rejection, and vanilla controls. |
| Final abilities | All ten final promotions; no ability before final tier; Light/Dark exclusivity; Dragon's Aegis nonstacking, conscious/dead/unconscious/eradicated transitions, four resistance calculations, and elemental-condition source controls; Dread Lancer valid-hit packets; potion/Black/Gray/catalyst/recharge/harden potency and persistence; Shogun physical-only reduction; Ronin magical-AC-only penetration; War Chief ten-second ticks; Bloodreaver actual-damage drain with enchantment interaction; Sage cost rounding/minimum and resistance penalty; and missing/visible portrait overlays. |
| Promotion discovery / integration | Before custom code: no-Knight/no-Druid/no-Paladin/no-Monk/no-Sorcerer offer-and-return controls for all fifteen routes. Afterwards: exact bridge-signature tests, no broad event effect, original/custom/mixed party awards, honorary/repeat/alignment cases, Shadow Sage no-Lich-transform checks, normal save, backup, autosave and fresh-process reload. |
| Mod boundary | Four load-state cases in section 11; disabled UI has exactly nine original choices; enabled UI has fourteen; existing 0–35 saves have byte-identical class fields; IDs 36–55 round trip; MM6 and MM8 reject/no-op the feature; existing private mods compose without enabling classes. |
| Manual macOS | Installed signed Atlas: toggle state, vanilla launch, mod launch, windowed/fullscreen/Retina hit targets, keyboard/mouse selection, localized fallback labels, save/reload refusal message, and no duplicate game surface. |
| Campaign | Dragoon–Samurai–Sage–Alchemist completes first promotions, both path branches in separate disposable profiles, Fly/Lloyd's Beacon/Invisibility/Town Portal/Power Cure/Protection from Magic, artifact/Blaster access checks, save/load after every promotion, and an MM7 C0–C7 chain. Add the three Sage alternative parties from section 13 as focused balance/stress campaigns. |

Add focused `GameTests_MM7ClassExpansion*.cpp` files and run the relevant new
tests plus the default MM7 suite, native unit suite, launcher Swift/page tests,
and repository style gate at each transaction milestone.  Never use a private
save or proprietary data as a tracked test fixture.

## 15. Step-by-step implementation roadmap

1. **Mandatory checkpoint A — vanilla registry only:** write source-derived
   equivalence tests; refactor only the original 36 class definitions; review
   the vanilla-only diff; pass the full regression gate.  Do not introduce an
   expansion feature flag, custom ID, or UI change in this milestone.
2. **Mandatory checkpoint B — promotion discovery only:** prove the fifteen
   original offer/return routes with no-Knight/no-Druid/no-Paladin/no-Monk/no-Sorcerer control parties and
   record their exact event contracts.  Choose the narrow bridge contracts or
   stop for a new quest-design decision if any route cannot be safely bridged.
3. **Core five-class implementation:** add all IDs 36–55, registry data,
   localization overlay, HP/SP/mana policy, creation UI, ordinary
   trainer/spell/Blaster controls, and class-family tests. Sage's school and
   Lich audit must complete before its registration.
4. **Promotion and quest integration:** implement the fail-closed, event-bound
   bridge only after checkpoint B; finish all custom/no-original-class/mixed
   party routes and the Shadow Sage pre-Lich translation.
5. **Class-specific combat hooks:** add Dragon's Aegis, Elemental Lance,
   Shogun reduction, Ronin magical-AC penetration, and Bloodreaver drain at
   their audited calculation boundaries with original-class controls.
6. **Alchemy/potion enhancements:** complete the transaction and provenance
   audit, then implement Philosopher's Stone with bounded single application
   and Black/Gray/catalyst/enhancement round trips.
7. **Titan's Grip progression:** implement Base/Ravager/final-tier legality,
   atomic equipment UI, paperdoll, recovery, and lifecycle validation. Do not
   merge this lane before its complete mixed-weapon and vanilla controls pass.
8. **Passive effects and spell-cost modifications:** add War Chief regeneration
   and the two Sage derived effects, including condition/time, rounding, UI
   tooltip, and resistance-boundary coverage.
9. **Portrait indicators:** add optional local overlay assets and the
   bottom-right final-class rendering path, with missing-asset and disabled-mod
   fallbacks; do not create symbols before this implementation phase.
10. **Persistence and regression testing:** add the save manifest, atomic
    preflight/rejection, writer/reader pairs, any proven-necessary potion
    provenance, Atlas wiring, Swift/page tests, and installed macOS validation.
11. **Required final gate:** run the combined custom-class, default-MM7, unit,
    launcher, style, installed-Atlas, and all five-family campaign controls
    before a release decision.
12. **Optional enhancements:** richer class descriptions, accessibility polish,
    recorded-playtest balance tuning, and external data-file loading only after
    the compiled registry is stable.

## 16. Risks, unresolved questions, and design decisions

* **Save contract risk (high):** custom IDs cannot be honestly compatible with
  vanilla loaders.  The chosen explicit refusal is non-negotiable.
* **Promotion reachability risk (high):** original `VAR_Class` comparison is
  exact and original scripts may gate their offer or successful return on a
  Knight/Druid/Paladin/Monk/Sorcerer. The no-original-class discovery controls and a source/event
  signature-bound bridge are mandatory; a post-reward adapter is rejected.
* **Registry regression risk (high):** changing shared class lookups can affect
  every original party.  The vanilla-only registry milestone and exhaustive
  data/behavior equality gate are mandatory before custom IDs exist.
* **Quest attribution risk (high):** original quest bits/awards are party-wide;
  only a custom receipt tied to a successful qualifying transaction avoids late
  auto-promotion and preserves honorary behavior.
* **Dragoon HP decision (open):** recommend 4/5/7 as the balance default;
  requested 5/7/9 remains a supported alternative pending owner decision.
* **Berserker equipment risk (high):** the normal item-slot function and UI
  assume two-handed means main-hand-only, while paperdoll rendering hides an
  off hand in that pose. The exception must be family-, skill-, slot-, and
  title-scoped, transactional, and exhaustively tested; a global slot-map edit
  is rejected.
* **Berserker durability decision (open):** recommend 40 base HP and 6/8/10
  factors. Confirm this intentionally exceeds Knight before implementation.
* **Derived-effect attribution risk (high):** Dragon's Aegis condition immunity,
  Dread Lancer packets, Shogun reduction, and Bloodreaver drain require a
  source-aware damage/condition transaction. Do not approximate them by global
  `SetCondition`, base-stat, or generic-damage changes.
* **Potion provenance risk (high):** current item snapshots persist potion
  power but not an obvious author/effect marker. The potion audit must prove
  whether mod-owned metadata is necessary and reject overflow, recursive
  enhancement, and load-time reapplication.
* **Ronin AC risk (high):** `GetActualAC` combines sources. Magical-AC-only
  penetration is blocked unless the hit path can consume a separately derived
  magical component without changing vanilla AC calculation.
* **Final-effect persistence risk (high):** all abilities except any proven
  potion provenance must derive from current class and condition; promotions,
  saves, recoveries, equipment changes, and repeated dialogue must not write
  cumulative character state.
* **Sage spell-surface risk (high):** GM ceiling data alone may not authorize
  spellbooks, guild services, casting, or UI for every school. Audit these paths
  before Sage registration and preserve real Cleric/Sorcerer/Druid behavior.
* **Shadow Sage identity risk (high):** Dark Sorcerer promotion deliberately
  invokes Lich-only state mutation. The source/event signature bridge must map
  only Sage's path before that mutation and prove normal living-state save/load;
  it must never dilute real Lich behavior.
* **UI risk (medium):** the legacy MM7 layout has no spare slots.  A page or
  scrolling selector is required; do not alter the vanilla grid. Final-class
  portrait overlays need an independent z-order/missing-asset audit so they do
  not obscure face, condition, invisibility, or turn-order state.
* **Data-driven scope risk (medium):** registry refactor is warranted for class
  facts, but raw external class files are deferred. They would broaden save,
  validation, localization, and security surface without helping the first
  built-in expansion.
* **Blaster question (open):** implement the rule only after tracing the exact
  vanilla reward/class predicate in the existing MM7 campaign tests.  Until
  then, custom classes receive no inferred Blaster access.
* **Promotion dialogue question (open):** reusing an original NPC's existing
  prose may be mechanically correct but can name the original title.  MVP may
  reuse it with a short mod-owned confirmation/status message; replacement
  dialogue must be newly authored and not copied from proprietary data.
