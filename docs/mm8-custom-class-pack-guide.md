# MM8 custom class pack guide

Create a local MM8 class and recruit pack using native appearances and the supported Knight promotion quest binding.

## Choose the profile and runtime

Use the title-locked MM8 helper from the [current source build](build-and-dev-setup.md) with an explicit persistent
profile. The separately installed MM8 preview is older and unchanged. Registered forms enter through configured recruits,
the Adventurer's Inn or an explicit starting-class opt-in.

From the repository root, create a separate MM8 profile folder:

```sh
mkdir -p "$HOME/Library/Application Support/Enroth Continuum/Profiles/MM8-Custom/mods/mm8"
```

Save the three complete examples below at these paths inside that profile:

| File | Purpose |
|---|---|
| `mods/mm8/classes.json` | Class rules, identities and available promotion edges. |
| `mods/mm8/recruits.json` | Initial character definitions and independently retained instances. |
| `mods/mm8/promotions.json` | Explicit participation in the supported native quest contract. |

Then launch the source-built helper, replacing the data path with your own MM8 game-data folder:

```sh
build/src/Bin/OpenEnroth/MM8.app/Contents/MacOS/MM8 \
  --data-path "/absolute/path/to/MM8 game data" \
  --user-path "$HOME/Library/Application Support/Enroth Continuum/Profiles/MM8-Custom"
```

The profile and game-data folders must be separate. Use a dedicated MM8 profile, separate from MM6 and MM7. Without
`--user-path`, this helper uses its RAM-only preview. Close the helper before editing pack files and restart to load
the new immutable definitions. It creates the MM8 profile marker itself.

## Keep the identities distinct

| Identity | Example | Meaning |
|---|---|---|
| Class form | `test.pack:base`, version `11` | A rules definition, separate from the native class byte. |
| Recruit definition | `test.pack:adept`, version `1` | Defaults for creating a new character body. |
| Recruit instance | `test.pack:alpha` | One retained person in a campaign. Its `version` names its definition version. |
| File schema | Top-level `version: 1` | The JSON format, independent of the identities above. |

Use stable lowercase namespaced IDs. The `mm8` namespace is reserved. A form's `nativeShadow` is its existing MM8
storage class. `nativeTemplate` copies native rule defaults before applying overrides. Neither supplies the form's
identity or an automatic custom promotion.

Definitions supply defaults only when a new body is created. Loading or rehiring retains the saved character's name,
level, wounds, learned skills, inventory, class reference and hire receipt. Reordering the JSON or adding another
instance does not renumber saved characters. The native fifty remain intact, and the occupied party still holds at
most five members.

Keep every ID and version required by an existing campaign available. Treat a form ID/version as a compatibility
promise. Each catalog admits one version per ID, so adding two versions of the same ID is not a migration. To raise a
form's version without breaking old saves, list the earlier versions in `compatibleVersions`, for example
`"version": 12, "compatibleVersions": [11]`. Saved characters then load with their saved stats, skills and vitals
under the new rules, and the next save records version 12. Recruit definitions name the current version in their
`classForm`. A version you don't list refuses with a message naming
the form and both versions. For a breaking variant, create a new ID and keep the old definition installed for old
saves. Nothing replaces retained characters or rewrites their bodies.

## Complete example pack

These are independently authored, mechanically explicit examples used by the ordinary-file controls. Their generous
stats, skill points and class growth are fixtures for exercising the systems, not a balanced Dragoon design.
[MM7 Dragoon](mm7-dragoon.md) supplies a mechanics reference for designing your own class.

The base form allows Fire through Grandmaster with an effective rank ceiling of 60, disables Sword and permits Axe
through Grandmaster. Its promotion changes growth while preserving current HP/SP and learned skills. Only item 504
is enabled from the restricted-artifact allowlist. Other rule defaults come from the declared native templates.
Both recruits begin wounded, with Axe at Novice rank 1, no known spells and empty equipment.

### classes.json

```json
{
  "version": 1,
  "game": "mm8",
  "forms": [
    {
      "id": "test.pack:base",
      "version": 11,
      "nativeShadow": 4,
      "nativeTemplate": 4,
      "name": "Pack arcanist",
      "description": "An independently authored ordinary class-pack form.",
      "rules": {
        "hpBase": 123,
        "hpPerLevel": 7,
        "spBase": 31,
        "spPerLevel": 4,
        "manaAttribute": "intellect",
        "trainingFactor": 7,
        "allowedRestrictedArtifacts": [
          504
        ],
        "skills": [
          {
            "skill": 12,
            "starting": 0,
            "masteryCap": 4,
            "effectiveRankCap": 60
          },
          {
            "skill": 1,
            "starting": 0,
            "masteryCap": 0
          },
          {
            "skill": 3,
            "starting": 0,
            "masteryCap": 4
          }
        ]
      },
      "promotions": [
        {
          "nativeShadow": 5,
          "id": "test.pack:promoted",
          "version": 11,
          "vitals": "preserve-current"
        }
      ]
    },
    {
      "id": "test.pack:promoted",
      "version": 11,
      "nativeShadow": 5,
      "nativeTemplate": 5,
      "name": "Pack archon",
      "description": "An independently authored ordinary class-pack form.",
      "rules": {
        "hpBase": 140,
        "hpPerLevel": 8,
        "spBase": 40,
        "spPerLevel": 5,
        "manaAttribute": "intellect",
        "trainingFactor": 7,
        "allowedRestrictedArtifacts": [
          504
        ],
        "skills": [
          {
            "skill": 12,
            "starting": 0,
            "masteryCap": 4,
            "effectiveRankCap": 60
          },
          {
            "skill": 1,
            "starting": 0,
            "masteryCap": 0
          },
          {
            "skill": 3,
            "starting": 0,
            "masteryCap": 4
          }
        ]
      }
    }
  ]
}
```

### recruits.json

The two definitions share the base form but have separate versions and starting progression. Their two instance IDs
create independent people. `equipment: "none"` is the supported initial-equipment policy. The portrait and voice
references reuse existing MM8 assets.

```json
{
  "version": 1,
  "game": "mm8",
  "definitions": [
    {
      "id": "test.pack:adept",
      "version": 1,
      "name": "Alpha",
      "nativeClass": 4,
      "portrait": 0,
      "voice": 0,
      "equipment": "none",
      "level": 3,
      "birthYear": 1156,
      "experience": 6000,
      "skillPoints": 100,
      "stats": [
        30,
        30,
        30,
        30,
        30,
        30,
        30
      ],
      "skills": [
        {
          "skill": 3,
          "level": 1,
          "mastery": 1
        }
      ],
      "spells": [],
      "health": 19,
      "mana": 20,
      "hireCost": 50,
      "classForm": {
        "id": "test.pack:base",
        "version": 11
      }
    },
    {
      "id": "test.pack:companion",
      "version": 2,
      "name": "Beta",
      "nativeClass": 4,
      "portrait": 0,
      "voice": 0,
      "equipment": "none",
      "level": 4,
      "birthYear": 1156,
      "experience": 10000,
      "skillPoints": 100,
      "stats": [
        30,
        30,
        30,
        30,
        30,
        30,
        30
      ],
      "skills": [
        {
          "skill": 3,
          "level": 1,
          "mastery": 1
        }
      ],
      "spells": [],
      "health": 19,
      "mana": 20,
      "hireCost": 50,
      "classForm": {
        "id": "test.pack:base",
        "version": 11
      }
    }
  ],
  "instances": [
    {
      "id": "test.pack:alpha",
      "definition": "test.pack:adept",
      "version": 1
    },
    {
      "id": "test.pack:beta",
      "definition": "test.pack:companion",
      "version": 2
    }
  ]
}
```

### promotions.json

The Knight example below is independent of the Dark Elf rescue repair. A pack that declares Dark Elf participation
must match the selected original or repaired global program. With default-on `gameplay.fix_mm8_cauri_rescue`, the
`native-house-promotions-v1` contract requires all three exact sites below. Topic slots are zero-based.

| Event | NPC | Map | Loaded map ID | Surface | Surface house | NPC house | Topic slot |
|---|---|---|---|---|---|---|---|
| 25 | 55 | `out07.odm` | 7 | `street` | 0 | 304 | 1 |
| 25 | 55 | `out03.odm` | 3 | `house` | 304 | 304 | 1 |
| 733 | 52 | `out03.odm` | 3 | `house` | 304 | 304 | 2 |

An older authored two-site Dark Elf package must supply these selected canonical scopes or explicitly select
`gameplay.fix_mm8_cauri_rescue=false` before startup. Under that native policy, the initial site is only the street
route with NPC house 0, followed by the unchanged event 733 site. The loader refuses mismatched or incomplete
packages. It does not silently substitute another program, class provider or NPC site.

Builtin Minotaur and Dragoon bindings select the canonical program's sites without changing their saved class IDs
or versions. Promotion-program signatures are not stored as class-form identity. This does not migrate an old
rescued-but-unpromoted Cauri quest state with house 0 and the original completion bits. Required class and appearance
providers retain their separate fail-closed save admission checks.

Both routes declare independent participant policies. The base form takes its exact declared promotion edge. An
already promoted form participates as honorary and keeps its identity.

```json
{
  "version": 1,
  "game": "mm8",
  "contract": "native-knight-champion-house-v1",
  "bindings": [
    {
      "scope": {
        "source": "global",
        "eventId": 58,
        "nativeNpcId": 19,
        "surface": "house",
        "surfaceHouseId": 179,
        "npcHouseId": 179,
        "loadedMapId": 27,
        "topicSlot": 2,
        "mapFilename": "d16.blv"
      },
      "participants": [
        {
          "source": {
            "nativeShadow": 4,
            "id": "test.pack:base",
            "version": 11
          },
          "role": "promote",
          "target": {
            "nativeShadow": 5,
            "id": "test.pack:promoted",
            "version": 11
          }
        },
        {
          "source": {
            "nativeShadow": 5,
            "id": "test.pack:promoted",
            "version": 11
          },
          "role": "honorary"
        }
      ]
    },
    {
      "scope": {
        "source": "global",
        "eventId": 735,
        "nativeNpcId": 19,
        "surface": "house",
        "surfaceHouseId": 179,
        "npcHouseId": 179,
        "loadedMapId": 27,
        "topicSlot": 2,
        "mapFilename": "d16.blv"
      },
      "participants": [
        {
          "source": {
            "nativeShadow": 4,
            "id": "test.pack:base",
            "version": 11
          },
          "role": "promote",
          "target": {
            "nativeShadow": 5,
            "id": "test.pack:promoted",
            "version": 11
          }
        },
        {
          "source": {
            "nativeShadow": 5,
            "id": "test.pack:promoted",
            "version": 11
          },
          "role": "honorary"
        }
      ]
    }
  ]
}
```

## Add the recruits to a campaign

For an existing campaign:

1. Load its existing MM8 checkpoint with the pack installed. The saved roster stays authoritative, so loading alone
   does not append the new instances.
2. Visit an Adventurer's Inn and choose **New configured recruits**. Select the new instances after inspecting their
   class previews, then choose **Add to campaign**.
3. Choose a checkpoint in the ordinary Save menu. Admission creates the selected bodies inactive and unpaid while
   preserving existing characters. Canceling before that save leaves the campaign unchanged.
4. Select an admitted recruit from the Inn's retained offers and hire them. This example charges 50 gold on the first
   hire. Dismissal retains the character, and their first-hire receipt makes later rehire free. Make room first if
   all five occupied slots are filled.

A new game with this pack creates the configured additional bodies at reset, already inactive in the retained bank.
Use the Inn's ordinary offers to hire them. This example leaves the starting protagonist native.

Changing a name, level or other factory default affects future bodies. It does not reset an existing instance.
Adding a new instance to a loaded campaign uses the same explicit Inn admission and checkpoint flow.

## Offer a form at character creation

Add `"playerCreation": true` to an individual form object in `classes.json` to offer it alongside the native
appearance-linked choice. Omission or false keeps the form available for recruits and saved characters without
adding it to new-game choices. This field is a boolean, separate from class identity and file schema version.

An opted-in form must have exactly two given starting skills (`starting: 2`) and at least two optional skills
(`starting: 1`). Every offered skill needs positive mastery and effective-rank caps. Review the template's inherited
skills as well as your overrides. The recruitment example above deliberately disables skills and is not a complete
starting-class definition. Enabling the flag alone can therefore refuse that pack.

Each of the seven starting-stat bases must be at least two. The stat maxima and cost/gain exchanges must let the
player spend exactly the native 15 bonus points, including any allowed below-base refunds. Invalid skill or stat
choices refuse at startup, before a creation screen can offer an unfinishable character. Names must contain no
control characters.

In New Game, use the arrows beside Class to choose the form. Portrait changes retain that registered form and its
chosen stats/skills. Switching back to the native choice restores appearance-linked native classes. Class changes and Clear reset
stats, skills and vitals. Choose two optional skills, using the page arrows for longer lists, enter a name and spend
all bonus points. Create enters the first map with the resolved rules and skill-based starting equipment/spells.

Changing `playerCreation` or starting defaults later affects new characters. It does not reset a saved protagonist.
Keep its exact class ID, version and shadow installed for continuation, including declared promotion targets.
Appearance and voice remain native. Arbitrary model registration is a separate unfinished gate.

## Understand the promotion boundary

The complete example above uses the audited native Knight-to-Champion route pair: global events 58 and 735, native NPC 19,
house 179, `d16.blv` and zero-based topic slot 2. Keep those scopes unchanged. Another NPC, street conversation, map or
promotion family needs its own supported contract. Editing these numbers does not register an unaudited quest family.

The pack supplies participation rules. It does not supply native quest prerequisites or grant quest items and awards.
Complete the quest through its ordinary dialogue. Every potentially reached registered form needs an explicit role
on each route. A non-promoting form uses `honorary`. An omitted or incompatible participant refuses the whole adapted
quest before rewards, item cleanup or class changes. A matching native shadow alone never opts a form in.

The class file's `promotions` array declares available direct edges. The quest file chooses exact edges for this
specific action. Other native class-changing routes remain unsupported for registered participants.

### Use the Cleric promotion family

The same class and recruit files can opt into the audited Cleric-to-Priest route using contract
`native-house-promotions-v1`. Replace the example promotion file's two scopes as follows and keep its exact source,
target and participant roles:

| Scope field | Initial | Follow-up |
| --- | --- | --- |
| `eventId` | 81 | 737 |
| `nativeNpcId` | 72 | 72 |
| `surfaceHouseId` / `npcHouseId` | 390 / 390 | 390 / 390 |
| `loadedMapId` / `mapFilename` | 7 / `out07.odm` | 7 / `out07.odm` |
| `topicSlot` | 2 | 2 |

Both retain `source: "global"` and `surface: "house"`. This shared contract admits complete Knight, Cleric, Troll, Minotaur, Vampire, Dragon, Dark Elf and Lich
families independently or together. Every compiled site requires its own explicit binding. See the
[promotion contract](mm8-mods-and-custom-characters.md#ordinary-class-pack-admission) for family-specific surfaces
and behavior. The legacy Knight contract cannot admit Cleric scopes. The loader checks the
original offer bootstrap and selected topic/reply resources before publishing either family.

The original two-binding Knight example remains valid and authorizes only its original resident and scene.
To enable relocated Knight rewards, use `native-house-promotions-v1` and declare all seven bindings with explicit
participants. The compiled scenes are:

| NPC | House | Map | Topic slot | Events |
| --- | --- | --- | --- | --- |
| 19 | 179 | 27 / `d16.blv` | 2 | 58 and 735 |
| 65 | 175 | 20 / `d09.blv` | 2 | 58 and 735 |
| 65 | 179 | 27 / `d16.blv` | 2 | 58 and 735 |
| 64 | 179 | 27 / `d16.blv` | 0 | 735 only |

All use global house scopes with both house fields equal to the house above. The original definitions of NPC64
and NPC65 are unplaced, distinct from their current scenes. NPC64's follow-up column is independent of the two
promoter columns, and the initial reward never rewrites it. A partial relocation set refuses admission.

The Cleric offer bootstrap remains a separate native invocation. The initial reward route requires the native quest
item, consumes one per promoted recipient while supply lasts, clears its quest bit and advances its topic. A lost
item yields the native refusal reply. The follow-up gates on the first occupied member's promotion or honorary
award, promotes only slots two through five, and gives no further XP or item cleanup. Registered forms participate
through their explicit roles and edges regardless of their numeric native shadow. Quest rewards never reset wounds,
learning or appearance. Preflight atomicity covers the selected reward invocation, not earlier offer/acquisition steps.

### Use the Troll promotion family

The same class and recruit files can opt into Troll promotions under `native-house-promotions-v1`. Use the same
explicit participant policies, with these two different NPC/topic scopes:

| Scope field | Initial | Follow-up |
| --- | --- | --- |
| `eventId` | 36 | 734 |
| `nativeNpcId` | 56 | 80 |
| `surfaceHouseId` / `npcHouseId` | 339 / 339 | 339 / 339 |
| `loadedMapId` / `mapFilename` | 4 / `out04.odm` | 4 / `out04.odm` |
| `topicSlot` | 1 | 0 |

Both use `source: "global"` and `surface: "house"`. Preserve the distinct NPCs and zero-based topic columns.
Initial completion changes the first NPC's topic to the native recruit offer. It does not change that topic into
the second NPC's follow-up. Opening the offer and choosing whether to recruit remain separate player actions.

The Troll reward invocation has no item predicate or consumption. The custom adapter rechecks the quest's visible
offer condition before publication, and does not invent another active-quest prerequisite. The follow-up gates on
its first occupied member's promotion or honorary award, excludes that member from changes, and awards no further
XP. Exact custom roles and edges remain independent of native shadow. A compatible class save can load without
these quest bindings, but the unavailable registered reward invocation refuses before effects.

### Use the Minotaur promotion family

Use `native-house-promotions-v1` with the same explicit participant policies and these scopes:

| Scope field | Initial | Follow-up |
| --- | --- | --- |
| `eventId` | 71 | 740 |
| `nativeNpcId` | 71 | 71 |
| `surfaceHouseId` / `npcHouseId` | 418 / 418 | 418 / 418 |
| `loadedMapId` / `mapFilename` | 35 / `d24.blv` | 35 / `d24.blv` |
| `topicSlot` | 0 | 0 |

Both use `source: "global"` and `surface: "house"`. Startup seals the original offer topic and its bootstrap.
Reward visibility depends on the second quest item. Actual execution checks the first item, then the second, and
retains their distinct missing-item replies. The pair is checked once before rewards. Each promoted recipient then
removes one of each item if available. Later shortages do not block the remaining eligible recipients.

Completion also attempts one final removal of each item, including an all-honorary party. It clears the active quest,
sets the native completion flag and changes the topic to the follow-up. All terminal fields publish together before
feedback. The native completion row has no quest text, so setting that flag adds no quest-book flash or acquisition
cue. The follow-up uses the first occupied member's promotion or honorary award as its gate, changes only later
members, and gives no further XP, item cleanup or quest/topic changes.

Exact custom roles and declared edges determine participation independently of native shadow. Preserve current
wounds, learned state and appearance. This adapter does not grant access to the room or acquire either quest item.

### Use the Vampire promotion family

Use `native-house-promotions-v1` with the same explicit participant policies and these scopes:

| Scope field | Initial | Follow-up |
| --- | --- | --- |
| `eventId` | 90 | 739 |
| `nativeNpcId` | 75 | 75 |
| `surfaceHouseId` / `npcHouseId` | 360 / 360 | 360 / 360 |
| `loadedMapId` / `mapFilename` | 6 / `out06.odm` | 6 / `out06.odm` |
| `topicSlot` | 1 | 1 |

Both use `source: "global"` and `surface: "house"`. The same resident's zero-based column two belongs to a separate
promotion family. It is not a Vampire binding. Startup seals the original offer topic and its four-step bootstrap.

The reward retains three distinct missing-item replies: neither item, only the first item and only the second item.
Both items are required once before rewards. Each promoted recipient then removes one of each item if available,
and successful completion attempts one extra removal of each, including an all-honorary party. Later shortages do
not block remaining eligible recipients. Preserve held, active-member and occupied-party item selection order.

The offer's visibility and active quest use the same native flag. Successful completion clears it once and retires
the offer while changing the selected topic to the follow-up. The registered adapter rechecks visibility for stale
initial input. Native-only execution keeps its original item checks. The follow-up gates on the first occupied
member's promotion or honorary award, changes only later members and grants no further XP or item cleanup.

Exact registered roles and declared edges remain independent of native shadow. Wounds, learning and appearance
survive. This adapter does not acquire either quest item or complete the rest of the campaign.

## Startup and load refusals

The loader validates the complete selected pack before it becomes active. Malformed present files,
unknown keys, duplicate keys, invalid references, unsupported scopes, missing response resources or incompatible
recruit definitions refuse startup rather than silently disabling part of the pack.

If `promotions.json` is absent, bindings are inactive. A save with compatible class definitions can still load, but
the supported quest refuses when registered participants need the missing binding. Quest bindings are not currently
a separate required save capability.

A saved required class ID, version or native shadow that is missing or incompatible causes a typed compatibility
refusal (`SessionCompatibilityError`) before entering the saved world. The loader does not silently substitute an older native-only backup. Restore
the compatible pack for that campaign. Changed factory defaults cannot repair or replace its saved class identity.

## Appearance and future artwork

Class rules and appearance are independent. These examples use native MM8 portrait, voice and paperdoll resources
and need no new artwork. The source now loads a separate `mods/mm8/appearances.json` and PNG files under
`mods/mm8/appearances/` from the selected profile. See the [appearance contracts](mm8-mods-and-custom-characters.md#detached-appearance-provider-foundations).

With registered art present, creation's face arrows include registered appearances after the native faces, and the
Class arrows include explicit native starting classes alongside registered starting forms. A registered appearance
keeps the chosen class, stats, skills and native voice. Its body, creation background, portrait and Inn bust come
from the selected provider. Ordinary appearance files also pass separate-process creation, save, reload, equipment
input and resave. Saving and loading validate rendered body/detail fits for every retained registered model before
publication. Missing versions or unusable required fits refuse without falling back to an older native-only save.
Existing-character appearance changes, custom-recruit model selection and full per-item visual acceptance remain open.

The native creation layout keeps the full-size portrait on the left and the complete body in its right panel.
Portrait arrows select the appearance. The separate Voice arrows and Default control retain class and stat choices.
The native face shadow supplies the stored sex independently of the retained voice. Voice arrows select from the
matching native voices, and Default can restore an earlier voice without changing that stored sex.
Selected and available skills use two-column slots, with a centered final available slot and a separate page control
when a registered class has more options. Clear, Cancel and OK share the bottom button row.

For an original look, use the [custom character artwork guide](custom-character-art-guide.md). It describes the
portrait expressions, layered paperdoll, equipment fitting and optional world sprites needed for a custom appearance.
A custom class does not require a new 3D model.

## Source

- [Class manifest format](../src/Engine/MM8/MM8ClassFormManifest.h) and
  [promotion manifest format](../src/Engine/MM8/MM8PromotionManifest.h).
- [Aggregate pack admission](../src/Engine/MM8/MM8SessionPack.cpp) and
  [custom recruit definitions and factory](../src/Engine/MM8/MM8CustomRecruits.h).
- [Explicit campaign admission](../src/Engine/MM8/MM8RosterAdmission.h) and
  [Adventurer's Inn UI](../src/GUI/UI/Houses/MM8AdventurersInn.cpp).
- [Selected canonical quest profiles](../src/Engine/MM8/MM8PromotionBindings.cpp) and
  [Dark Elf profile fixture checks](../test/Bin/GameTest/GameTests_MM8DarkElfProfile.cpp).
- [Scoped quest bindings](../src/Engine/MM8/MM8PromotionBindings.h) and
  [required-content save-file refusal](../src/Engine/MM8/MM8SessionFile.cpp).
- [Ordinary class-pack profile controls](../test/Bin/GameTest/GameTests_MM8ClassPackProfile.cpp).

See also: [MM8 mods](mm8-mods-and-custom-characters.md), [artwork guide](custom-character-art-guide.md), [MM8 status](mm8-status.md)
