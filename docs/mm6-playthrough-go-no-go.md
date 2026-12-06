# MM6 playthrough go/no-go

Whether every MM6 game system is ready for an owner's end-to-end playthrough, from New Game to the ending, and what
still blocks it.

## Verdict

**NO-GO for an end-to-end owner playthrough, pending owner acceptance beyond the bounded release checks.** The current alpha
`7859346b0` is installed and passes its guarded source checks and actual helper startup with the SSD unmounted.
The `ECv0.2.0` tag was published on 2026-12-06 after the actual Atlas button and copied-profile load, quicksave,
normal quit and fresh-process reload passed with the SSD unmounted. That installed-app gate is closed. The
`f0349739d` results below are historical; full ordinary campaign acceptance remains open.

The owner has played an earlier build in New Sorpigal and identified defects. The installed replacement includes
the chest, preview, loading and icon repairs, plus a native enemy-AI audit covering all 173 variants. Owner
acceptance of the replacement remains open.

- **Conditions 1 and 2.** B1 to B9 are closed by input-driven game tests, and every *Required* system row is GO
  headless.
- **Condition 3.** The exact `f0349739d` runtime passes 656 default MM6 cases, 44 enabled AI/loot controls,
  unit/MM7 controls, all 44 first-map children, fresh C0–C9 and genuine C6-to-C9 resume. Expected optional skips
  are recorded on [campaign status](mm6-campaign-status.md#final-installed-candidate).
- **Condition 4.** The signed Atlas candidate built from `f0349739d` with the owned dependencies is installed.
  Exact bundle identity, deep strict signatures, current versions, bounded MM6 startup and wrong-title rejection
  pass. Protected saves and settings remain unchanged. Owner launch and retesting of this replacement remain open.

Headless results do not establish visible acceptance. The owner's visible play is the separate M5 row on
[campaign status](mm6-campaign-status.md#working-gate-rows).

The verdict flips to **GO** only when all of these hold, on one commit named here:
1. Every row under [Blockers](#blockers) is closed, each by a game test that does what the player does and checks that
   the game goes on.
2. Every row marked *Required* under [Systems](#systems) is GO.
3. The fresh-process campaign chain C0 to C9 and the first-map gate pass on that commit.
4. A Release MM6 helper built from that commit is installed and launches from the Atlas.

A blocker closes either by implementing the behaviour from MM6.exe, or by refusing it the way an unadmitted spellbook
cast does, with a status line and no throw. A refusal keeps the game alive but leaves the system row *Partial*.

## Blockers

Player-reachable paths that ended the game. *Seen* means the crash happened in play. *Code* means the path was read in
source and, where it says so, in the shipped MM6 data, but not run.

| # | Player action | Source state | Input coverage |
| --- | --- | --- | --- |
| B1 | Learn a spellbook | Closed | `MM6ItemUse.ClericLearnsFirstAidFromBackpack`, `GuildSpellbookIsLearnedOnce`, `KnightCantLearnSpellbook`, `AllSpellbooksAreLearnedInOneSession` |
| B2 | Use a scroll | Closed | `MM6ItemUse.BlessScrollBlessesTheParty`, `CureWoundsScrollAsksForItsTarget`, `RecoveringCharacterCantReadScroll` |
| B3 | Attack or pass with a wand | Closed | `MM6ItemUse.WandCastsItsSpellAndRunsDry`, `WandHolderPassesHisTurn` |
| B4 | Hit with a specially enchanted weapon or arrow | Closed | `MM6WeaponEnchants.*` |
| B5 | Hit through the stun channel | Closed | `MM6WeaponEnchants.OnlyForceStunsAndMagicResistsIt` |
| B6 | Use an Acolyte or Piper ability | Closed | `MM6ItemUse.HirelingBuffsTheParty` |
| B7 | Fight Paralyze or Toxic Cloud monsters | Closed | `MM6MonsterSpells.ParalyzeHoldsOneCharacter`, `ToxicCloudHurtsParty` |
| B8 | Pull Excalibur from the stone | Closed | `MM6EventRewards.ExcaliburComesOutOfTheStone` |
| B9 | Receive an item with full backpacks and an occupied cursor | Closed | `MM6EventRewards.HeldItemDropsWhenTheStoneGivesExcalibur`, `HeldItemDropsWhenBonesGiveAWeapon` |

The campaign chain does not replace these regressions. Its fixtures grant items and spells directly.

### B1 crash report

Historical report from the installed build. The source learning path and the abort at exit are fixed.

- **Build.** Installed Atlas, Release arm64 MM6 helper from `626f5f431`, reporting `ECv0.1.1-255-g626f5f431`.
- **Steps.** A Cleric reads the First Aid spellbook from the character screen. Body Magic is a Cleric school and the
  Cleric has the skill, so the prerequisite check passes.
- **What happened.** `Character::useItem` threw "MM6 spellbook learning rules are not implemented". The profile log
  `logs/openenroth_2026_11_23_13_50_34.log` ends with `[critical] Terminated with exception: MM6 spellbook learning
  rules are not implemented`, written by `GameStarter::run`, which rethrows.
- **Second failure.** `main` returned with the character screen still open in `pGUIWindow_CurrentMenu`. During static
  destruction `GUIWindow::~GUIWindow` logs a trace line, which went to the fallback logger after that logger had been
  destroyed. Locking its dead mutex threw out of the destructor, so `std::terminate` aborted with SIGABRT and macOS
  showed a crash report instead of a clean exit. The fallback logger is now never destroyed (`Logger.cpp`).

## Systems

*GO headless* means input-driven game tests against the owner's MM6 data pass on the lane that landed the work. It says
nothing about the installed helper or visible play.

| System | Required | State | Evidence or gap |
| --- | --- | --- | --- |
| Launch, New Game, party creation | Yes | GO headless | `MM6PartyCreationHeadless.*`, `MM6ZCreationHeadless.*`, `MM6NewGameHeadless.*` |
| Save, load, autosave, quick save | Yes | GO headless | `MM6InGameSave.*`, `MM6SaveAnywhereHeadless.*`, `MM6AutosaveHeadless.*`, `MM6SaveStates.*` (turn-based mode, an item in hand, a quick load during a rest), chain saves. The first-map gate is part of condition 3. |
| Save thumbnails | No | GO headless | `MM6SaveThumbnails.*`: v5 and v7 previews in the Save and Load menus, older slots without one, replacement backups |
| HUD, books, character screen | Yes | GO headless | `MM6Hud.*`, `MM6BooksHeadless.*`, `MM6CharacterScreenHeadless.*` |
| Portraits, overlays, fog, menus and credits | No | GO headless | `MM6PortraitOverlays.*`, `MM6ViewOverlays.*`, `MM6Trails.*`, `MM6Fog.*`, `MM6GameMenu.*`, `MM6MainMenu.*`, `MM6MonsterPopup.*` |
| Walking, map edges, dungeons, stables and boats | Yes | GO headless | `MM6MapTravel.*`, including `BorderTripForAPartyLandingOnTheEdge`, `MM6PartyFall.*` for outdoor landing and fall damage, `MM6Transport.*`, `MM6Dungeons.*`. The map sweep loads all 67 maps. |
| Houses, shops, guilds, temples, training, banks, taverns | Yes | GO headless | `MM6Houses.*`, including temple donation blessings, resident topics and news, and the already-known guild skill refusal |
| Street NPCs and hirelings | Yes | GO headless | B6 closed. `MM6StreetNpcs.*`, `MM6Hirelings.*`, `MM6NpcDialogue.*`, including `StreetNewsResetsOnMapLoad` |
| Melee and bows | Yes | GO headless | B4 and B5 closed. `MM6WeaponEnchants.*`, `MM6Melee.*`, `MM6Bow.*` |
| Monsters and encounters | Yes | GO headless | B7 closed. Monster and combat regressions pass, including native map-entry hostility. See [combat](mm6-combat-and-monsters.md). |
| Learning spells | Yes | GO headless | B1 closed. All 99 books are learned by input in one session. |
| Casting spells | Yes | GO headless | All 99 regular player spells are admitted, see [MM6SpellEffectGuard.h](../src/Engine/MM6/MM6SpellEffectGuard.h). `MM6ElementalSpells.*`, `MM6SpiritMindBodySpells.*`, `MM6LightDarkSpells.*`, `MM6TravelSpells.*`, `MM6Beacons.*`, `MM6PlayerSpells.*`. The debug all-magic switch casts at Master instead of throwing. |
| Scrolls and wands | Yes | GO headless | B2 and B3 closed |
| Potions | No | GO headless | `MM6Potion.*`, including native mixing |
| Event item rewards | Yes | GO headless | B8 and B9 closed. `MM6GiveItemEvent.*` routes a displaced held item to the member the event runs for. |
| Main quest | Yes | GO headless | Fresh C0 to C9 passes on `f0349739d` with the test-only C7 correction. Strength, positioning and no-damage fixtures remain. |
| Class promotions | Yes | GO headless | `MM6Promotions.*` covers both promotions of all six classes |
| Side quests | No | GO headless | Journal quests have chain or focused input coverage, as do circus games and collectible buyers. See [campaign status](mm6-campaign-status.md). |
| Party death and respawn | Yes | GO headless | `MM6PartyDeath.*` |
| Finale and win screen | Yes | GO headless | `MM6Finale.*`, chain C9 |
| Fortune's Turn, chest reroll, All Artifacts | No | GO headless | `MM6FortunesTurn.*`, `MM6ChestReroll.*`, `MM6AllArtifacts.*` |
| Installed Atlas MM6 helper | Yes | Partial | `f0349739d` installed 2026-11-29 and checked headless. Owner retesting of the replacement remains open. Condition 4. |

## Source

- [Character.cpp](../src/Engine/Objects/Character.cpp), `Character::useItem` and the wand paths
- [MM6CombatRules.h](../src/Engine/MM6/MM6CombatRules.h), [MM6MonsterDamage.h](../src/Engine/MM6/MM6MonsterDamage.h)
- [MM6SpellEffectGuard.h](../src/Engine/MM6/MM6SpellEffectGuard.h)
- [MM6ItemEventWrite.cpp](../src/Engine/Evt/MM6ItemEventWrite.cpp)
- [GameStarter.cpp](../src/Application/Startup/GameStarter.cpp), [GUIWindow.cpp](../src/GUI/GUIWindow.cpp),
  [Logger.cpp](../src/Library/Logger/Logger.cpp)

See also: [MM6 campaign status](mm6-campaign-status.md), [Open questions](open-questions.md), [MM6 characters, items and spells](mm6-characters-items-spells.md), [Testing](testing.md)
