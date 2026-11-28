# MM7 Dragoon

The optional MM7 Dragoon class family's skills, progression, promotions and save boundary.

## Toggle and class family

The Atlas offers Dragoon for MM7 Private mods launches, off by default. Only the exact environment value
`ENROTH_MM7_DRAGOON_CLASS=1` enables it. MM6 and upstream launches do not inherit the option. The family uses the
original portraits, voices and paperdolls, with a supplied Atlas icon staged into the private mod folder.

| Class | ID | Tier |
|---|---|---|
| Dragoon | 36 | Initial |
| Lancer | 37 | First promotion |
| Dragon Knight | 38 | Light final promotion |
| Dread Lancer | 39 | Dark final promotion |

Original class IDs and their data remain intact. Dragoon and [Minotaur Cleric](minotaur-cleric.md) are optional MM7 class families. Alchemist and MM8 class
proposals remain separate design material.

The owner also requests future Dragoon support in MM6/MM8 and a Minotaur family across all three games. This is a
[planning-only extension](cross-game-characters.md), with Dragoon and Minotaur as the first Atlas transfer cohort.
It does not change the implemented MM7 definition below.

## Creation and progression

Spear and Air are mandatory starting skills. Optional choices are Bow, Plate, Water, Repair, Meditation,
Perception, Disarm Trap, Armsmaster and Learning. Every choice is trainable by the class. Fire is excluded.
Air and Water reach Grandmaster after the final promotion. Shield reaches Master. Leather remains learnable from shops. Blaster ceilings derive from Knight, while creation does not
grant Blaster.

The family has base HP 40 and tier HP growth 4/6/8. Spell points use Intelligence and tier growth 2/3/5, with at
least a five-SP pool at low Intelligence. A depleted saved character keeps its current SP on load and refills through
normal rest or recovery.

The Knight promotion adapter is limited to global events 71–76, including topic eligibility and class changes.
Other class comparisons retain exact equality. The final promotions have no class-specific Air or Water melee
bonus and no Aegis or other final ability. Their class growth and mastery ceilings still apply.

## Saves

Custom class IDs are structurally valid regardless of the toggle. Loading them with Dragoon disabled refuses before
party reconstruction and leaves the selected primary intact instead of choosing an older backup. Main-menu loading
refuses before preparing a world. Existing original-class saves remain usable with the option off.

## Verification boundary

The headless checks cover creation draws and skill choices, starting a party through the actual creation screen,
mastery and vital progression, promotion eligibility, exact generic class comparisons and refused loads from the
game and main menu. Existing private-image checks cover the icon loader. Launcher contracts cover option and
profile isolation. These checks do not establish a completed graphical Dragoon campaign.

The owner revision at `3fe32deb4` removes the elemental packets and help-text claims. `5a018ce4f` deletes the entire
retired damage regression. Creation, progression and save checks remain. The historical installed `abc24bdafc65`
helper predates those revisions. The November 26 installed `6e779e1dd` replacement includes them, so the Dragoon
class adds neither of the removed elemental damage packets.

The consolidated source includes this local runner:

```sh
python3 scripts/run_mm7_dragoon_tests.py --data-path "$MM7_DATA_PATH"
```

It exercises disabled, enabled and existing-mod coexistence selections in disposable test filesystems.

## Source

- [PrivateMods.cpp](../src/Engine/Mods/PrivateMods.cpp), [PrivateMods.h](../src/Engine/Mods/PrivateMods.h)
- [CharacterEnums.h](../src/Engine/Objects/CharacterEnums.h), [mm7_data.cpp](../src/Engine/mm7_data.cpp),
  [Character.cpp](../src/Engine/Objects/Character.cpp)
- [GameTests_MM7Combat.cpp](../test/Bin/GameTest/GameTests_MM7Combat.cpp)
- [Localization.cpp](../src/Engine/Localization.cpp), [GameBuild.swift](../launcher/GameBuild.swift)

See also: [Mods and Atlas](mods-and-atlas.md), [MM7 status](mm7-status.md), [Playthrough go/no-go](mm7-playthrough-go-no-go.md)
