# MM7 audit

The MM7 audit's methods, reviewed behavior, finite headless disposition and remaining acceptance boundary.

## Acceptance boundary

The November 24–25 audit passes its automated, component-build and installed-helper gates for the frozen
`abc24bdafc65` artifact. Independent completion review finds no further demonstrated runtime defect or mandatory
executable headless gate after the diagnostic follow-ups. The [status page](mm7-status.md) holds the dated results
and the complete 138-reference accounting.

The November 26 source-owned Release passes its recorded MM7 matrix and fresh-process save and campaign gates.
The historical `6e779e1dd` installation passes its recorded signatures and provenance checks. Its helper inputs are
byte-identical to the runtime that passes the later MM7 default repeat. The installed bundle matches staging,
copied-save helper snapshots agree, and original saves and settings are unchanged. The
[status page](mm7-status.md) preserves each gate's artifact identity.

The later frozen `0c6f95bab` runtime repeats the default/enabled MM7 matrix and established baseline durability and
ending chains. It includes the session panel and the later MM6 replay changes. Refreshed metadata and signed
installation checks pass. The installed bundle matches the accepted stage, copied-save helper states agree, and
protected originals remain unchanged with a fresh verified safety copy retained. MM6's subsequent C7 correction
changes only its input fixture, with fresh and resumed campaign validation and no production repair. Later validation revisions do not relabel the
frozen helpers.

The baseline durability gate and enabled complement are distinct. An extra all-mods Obelisk attempt includes hidden
random source markers in its expected-item oracle. That fixture mismatch does not establish runtime loot loss.

Full ordinary Mac, audible, recording and long graphical acceptance remain open. Representative tests do not prove
every entity, spell source, equipment combination, display scale or world state. Generic non-exhaustiveness does not
create an endless queue of tests. A new repair needs a reproduced defect or a concrete unresolved requirement.

The recorded installed helper and later source revisions have separate identities. The source-owned component route
passes. A fresh current end-to-end wrapper invocation and optional distribution review are separate checks.

## Custom Light party

The supported creation package is Human Thief, Elf Dragoon, Elf Sorcerer and Minotaur-Cleric.
Dragoon starts with Spear and Air and can select Water and Plate. Plate replaces Leather among the nine creation
choices, while Leather remains purchasable. Minotaur-Cleric starts with Axe and Body and can select Learning and Mind.
All four classes can buy Bow from the Emerald Island weapon shop and Learning from its elemental guilds.
Guild membership and gold remain required.

Both Dragoon final promotions reach Grandmaster Water as well as Air. Both Minotaur-Cleric final promotions reach
Grandmaster Armsmaster and Master Learning. These MM7 overrides supersede the inherited MM8 Master Armsmaster and
Basic Learning ceilings. Other requested martial and utility caps retain their existing values. Light and Dark
follow the selected final promotion. The hybrid has no elemental magic, and Dragoon has no Self magic.
Master Learning still needs 50 base Intellect. Master Merchant and Bodybuilding retain their native attribute
requirements. Creation attribute ceilings do not cap later permanent attribute improvements.

The Minotaur race is independent of class. Native race rules, class abilities, health and spell-point growth,
experience progression and ordinary skill-point costs are preserved. Minotaurs cannot equip helmets, boots or shields.
Dragoon uses Knight promotion quests, including Arena wins earned before accepting the final quest.

The custom-party regressions exercise creation, equipment, casting and reload, early skill purchases, existing
teacher records and ordinary mastery handlers, and skill and spellbook purchases at the appropriate guilds on both
paths. Existing promotion regressions cover the Knight and Cleric quest adapters. This is component evidence,
not a completed campaign with this party or acceptance of the remaining Minotaur portrait and weapon alignment work.

## Method

Source and test consumers are checked against locally retained original-game references. Parsing and inventory
checks establish framing and identity. Focused input cases establish behavior at the exercised boundary. Fresh
writer/reader processes establish selected durable state. Hidden rendering establishes the inspected frame.

Light, Dark and war-dark campaign chains execute through real saves. Promotion and regional quest tests exercise
objectives, refusals, rewards and duplicates. Setup teleports remain in the chains. Measured movement and combat
segments use real input. The [testing page](testing.md) describes the runners.

Command-line play and retrace bypass expected-state and RNG checks. Strict game-test playback retains them by
default. Installed-helper replay is smoke evidence.
Externally compared helper snapshots establish their exposed map, position, character and inventory fields. They do
not establish every serialized field or an unobserved production Save action.

## Reviewed repairs

The installed audit artifact includes repairs to retaliation targeting, indoor summons, cast admission and refunds,
canceled consumables, composite enchantment damage, artifact effects, sunlight caching, collision pressure plates
and Zombie appearance. Earlier combat and event repairs remain listed in [MM7 status](mm7-status.md).

MM7 Telekinesis supplies the caster for implicit active-character event recipients after picker recovery. Explicit
event targets, recovery and admission remain. Its chest and disarm paths are separate. Main-hand spear replacement
uses the actual destination while preserving offhand mastery restrictions and item conservation. Both changes
intentionally improve inherited quirks. Their claim is the tested behavior, not native parity.

Canceled item-, actor- and character-target scrolls return to the cursor. Queue rejection retains the scroll.
Attacking, passing and stealing have focused exit-path coverage. Lloyd's Beacon scrolls use the scroll's mastery
for their slot count, including readers without trained Water Magic.

The original event dispatcher advances past `OnTimer`, `OnLongTimer`, `OnMapReload` and `OnMapLeave` at
`0x448356`. The default-on `gameplay.fix_event_trigger_headers` enables the same behavior in the port.

## Native enemy aggression and fleeing

The MM7 enemy AI audit compares the owned, unmodified GOG 1.1 hotfix executable with the engine's aggression,
target selection, morale, Fear and pursuit consumers. This is a bounded static reference and headless engine
comparison, not an original-executable playthrough or proof of pristine-retail equivalence.

The native monster parser loads 264 variants. Twelve additional unused animal rows in the text file are engine
extensions and are excluded from native coverage claims. The hostility table's file orientation matches its native
loader and consumers. Natural faction affinity and provoked hostility are separate test fixtures.

The audit corrects six MM7 discrepancies:

- Berserk takes precedence over shared-group friendliness.
- Party-faction allies test the other actor's Enslave status or non-aggressor state when resolving friendliness.
- Retaliation checks the remembered attacker for petrification before retaining that target. MM7 does not normally
  apply this legacy actor buff, so this is a contract edge case rather than a common campaign encounter.
- Turn-based primary ranged selection does not fall through into a secondary attack. The existing flaming-arrow
  repair remains enabled, making the corrected routing relevant to ordinary project Archers.
- Flee duration truncates horizontal direction distance before scaling and integer speed division.
- Flee's near-party guard uses integer party distance even when the escape target is another actor.

MM7 Wimp creatures flee without an HP threshold. Normal and Aggressive creatures use their native morale
thresholds, with the prior-hit-while-fleeing flag suppressing ordinary morale flight. Fear remains independent
and works in both combat modes. Native stationary and Treant exceptions, cached pursuit directions, pain flags
and the existing actor-to-actor hostility-index repair remain intact. These changes do not alter MM6's approved
turn-based Fear enhancement or import MM6 aggression rules into MM7.

All native variants have provoked morale coverage in real-time frames and the turn-based movement decision.
The natural faction and party-acquisition test checks every native variant against original table cells through
the public selector. Focused cases cover the six repaired contracts. Original bytes, detailed inventories and
disassembly stay private.

One precision question remains open. The native real-time morale calculation uses single-precision constants,
while turn-based uses double-precision constants. Exact real-time percentage boundaries depend on native FPU
precision that has not been established. Production thresholds remain unchanged. Tests cover unambiguous HP
values on both sides and exact turn-based boundaries. See [open questions](open-questions.md).

The reviewed native display-setup paths do not request explicit FPU setup or preservation. Microsoft's
[DirectDraw SDK header](https://github.com/microsoft/win32metadata/blob/main/generation/WinSDK/RecompiledIdlHeaders/um/ddraw.h#L4030-L4043)
documents different default FPU policies in DirectX 6 and 7, checked on 2026-11-30. This reinforces the need for
native runtime measurement before changing exact real-time thresholds.

## Native and historical dispositions

| Question | Reviewed disposition and limit |
|---|---|
| Admitted wand failure | Preserve one charge per admitted attack. Queue rejection has its own repair |
| Monster Haste and Day of Protection | Reviewed native consumers support inherited Slow recovery and Hour of Power resistance. No new multiplier is justified |
| Missing-name SetSprite | Case-insensitive lookup and descriptor zero match the reviewed native assignment. Intended appearance remains separate |
| Invalid-house event | The reviewed script is dormant without a live binding. Custom invocation is outside that conclusion |
| Trainers and Disarm Trap caps | Reviewed native tables and consumers support the current gates and Archer/Warrior Mage caps. Description intent remains separate |
| Monster preference count | Preserve the metadata. Reviewed targeting consumers do not justify extra target fanout |
| Strange Temple exit | Native raw-coordinate handoff is corroborated. The first settled native outdoor position remains unobserved |
| Temple trap report | Natural timer-driven projectile, damage, walking and jump cases pass. The original reporter's exact location is unknown |
| Historical crash and inventory reports | A report identifier alone is not a reproduced current defect or proof that every malformed input is safe |

Static owner-native review does not establish live native execution, pristine-retail equivalence, whole-program
alias absence or all authorial intent. Original bytes, disassembly and detailed crosswalks remain private.

## Rendering and Atlas evidence

The final interface frames match their inspected references, and every shipped MM7 map has a reviewed bounded
reference. Normal Escape input dismisses the previously obstructing NPC dialogue before the world capture. Original
spawn and decoration-light positions explain the reviewed sector warnings. Encounter-spawn arithmetic reproduces
the fractional query. Caller attribution remains source-supported inference without a recorded dynamic stack.
No geometry or replacement-asset repair is established by those diagnostics.

Indoor captures prefer a valid shipped incoming placement when a named start is unsuitable. Exported frames are
opaque and include the normal house movie stage. Seasonal substitutions explain winter scenery. Disposable capture
configuration does not change owner preferences.

Hidden AppKit checks exercise real menu objects and lifecycle delegates. Hidden nonpersistent WebKit checks use
hash-matched installed HTML, synthetic state, real DOM navigation and an inert message bridge at default and minimum
logical sizes. Their inspected viewports are nonblank without horizontal overflow. They execute no production
launcher actions. See [Atlas controls](mods-and-atlas.md#native-mac-controls).

## Remaining ordinary acceptance

Follow [MM7-R1 through R5](remaining-work-plan.md#mm7-remaining-order) after an owner resume instruction.
Bounded native menu, horseshoe and copied-profile save/relaunch checks are complete on `ca9c4464a`.
Remaining full-audit work is broader Mac focus/window/display behavior, heard media, actual owner mod transactions,
ordinary long graphical play and declared campaign routes. A completed graphical Dragoon campaign remains open.
Passive rolling diagnostics require no Screen Recording or microphone permission and are not deterministic replay.
The current 2026-12-07 authorization is research and planning only, so none of these actions starts now.

Named native/reference questions retain the limits above. No extra runtime change follows solely from an old
upstream issue list or from the general fact that testing is finite.

## Source

- [GameTests_MM7Promotions.cpp](../test/Bin/GameTest/GameTests_MM7Promotions.cpp),
  [GameTests_MM7ChampionPromotion.cpp](../test/Bin/GameTest/GameTests_MM7ChampionPromotion.cpp),
  [GameTests_MM7PriestPromotion.cpp](../test/Bin/GameTest/GameTests_MM7PriestPromotion.cpp)
- [GameTests_MM7Combat.cpp](../test/Bin/GameTest/GameTests_MM7Combat.cpp),
  [GameTests_MM7Scrolls.cpp](../test/Bin/GameTest/GameTests_MM7Scrolls.cpp)
- [GameTests_MM7EnemyAI.cpp](../test/Bin/GameTest/GameTests_MM7EnemyAI.cpp),
  [GameTests_MM7ActorAudit.cpp](../test/Bin/GameTest/GameTests_MM7ActorAudit.cpp),
  [TurnEngine.cpp](../src/Engine/TurnEngine/TurnEngine.cpp)
- [Processor.cpp](../src/Engine/Evt/Processor.cpp), [Character.cpp](../src/Engine/Objects/Character.cpp),
  [Actor.cpp](../src/Engine/Objects/Actor.cpp), [Indoor.cpp](../src/Engine/Graphics/Indoor.cpp)
- [MM7SaveValidation.cpp](../src/Engine/MM7/MM7SaveValidation.cpp), [SaveLoad.cpp](../src/Engine/SaveLoad.cpp)
- [AtlasApp.swift](../launcher/AtlasApp.swift), [Atlas interface](../launcher/Atlas/index.html)
- [run_mm7_pretag_checkpoints.py](../tools/run_mm7_pretag_checkpoints.py),
  [run_mm7_campaign_chain.py](../tools/run_mm7_campaign_chain.py)

See also: [MM7 status](mm7-status.md), [Playthrough go/no-go](mm7-playthrough-go-no-go.md), [Testing](testing.md), [Source and privacy](source-and-privacy.md)
