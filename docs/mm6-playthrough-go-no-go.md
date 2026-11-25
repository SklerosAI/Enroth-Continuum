# MM6 playthrough go/no-go

Whether every MM6 game system is ready for an owner's end-to-end playthrough, from New Game to the ending, and what
still blocks it.

## Verdict

**NO-GO for an end-to-end owner playthrough.** Source reviewed through `bbcd6ef02`, 2026-11-25.

The B1 to B9 crash paths below are fixed in source with input-driven coverage. The installed MM6 helper remains
`626f5f431`, which predates those fixes. The final combined checks, remaining player spells, fresh campaign chain and
Release packaging gates have not closed on one revision. Headless lane results do not establish visible acceptance.

The verdict flips to **GO** only when all of these hold, on one commit named here:
1. Every row under [Blockers](#blockers) is closed, each by a game test that does what the player does and checks that
   the game goes on.
2. Every row marked *Required* under [Systems](#systems) is GO.
3. The fresh-process campaign chain C0 to C9 passes on that commit.
4. A Release MM6 helper built from that commit is installed and launches from the Atlas.

A blocker closes either by implementing the behaviour from MM6.exe, or by refusing it the way an unadmitted spellbook
cast does, with a status line and no throw. A refusal keeps the game alive but leaves the system row *Partial*.

## Blockers

Player-reachable paths that end the game. *Seen* means the crash happened in play. *Code* means the path was read in
source and, where it says so, in the shipped MM6 data, but not run.

| # | Player action | Source state | Input coverage |
| --- | --- | --- | --- |
| B1 | Learn a spellbook | Closed in source | `MM6ItemUse` First Aid, guild purchase, all 99 books and missing-skill rejection |
| B2 | Use a scroll | Closed in source | `MM6ItemUse` Bless, Cure Wounds, recovering and unadmitted cases |
| B3 | Attack or pass with a wand | Closed in source | `MM6ItemUse` wand casting, depletion, Pass and refused charge retention |
| B4 | Hit with a specially enchanted weapon or arrow | Closed in source | `MM6WeaponEnchants.*` |
| B5 | Hit through the stun channel | Closed in source | `MM6WeaponEnchants.OnlyForceStunsAndMagicResistsIt` |
| B6 | Use an Acolyte or Piper ability | Closed in source | `MM6ItemUse.HirelingBuffsTheParty` |
| B7 | Fight Paralyze or Toxic Cloud monsters | Closed in source | `MM6MonsterSpells.*` |
| B8 | Pull Excalibur from the stone | Closed in source | `MM6EventRewards.ExcaliburComesOutOfTheStone` |
| B9 | Receive an item with full backpacks and an occupied cursor | Closed in source | `MM6EventRewards` Excalibur and bones drop cases |

The campaign chain does not replace these regressions. Its fixtures grant items and spells directly and its party
does not exercise every enchanted weapon.

### B1 crash report

Historical installed-build report. The source learning path is now covered, including every book in one session.

- **Build.** Installed Atlas, Release arm64 MM6 helper from `626f5f431`, reporting `ECv0.1.1-255-g626f5f431`.
- **Steps.** A Cleric reads the First Aid spellbook from the character screen. Body Magic is a Cleric school and the
  Cleric has the skill, so the prerequisite check passes.
- **What happens.** `Character::useItem` throws "MM6 spellbook learning rules are not implemented". The profile log
  `logs/openenroth_2026_11_23_13_50_34.log` ends with `[critical] Terminated with exception: MM6 spellbook learning
  rules are not implemented`, written by `GameStarter::run`, which rethrows.
- **Second failure.** `main` returns with the character screen still open in `pGUIWindow_CurrentMenu`. During static
  destruction `GUIWindow::~GUIWindow` lets an exception escape, so `std::terminate` aborts with SIGABRT and macOS
  shows a crash report instead of a clean exit. Which call inside the destructor throws is not traced. The candidates
  are `MM_TRACE`, which then goes to the fallback logger at trace level, and `lWindowList`, which is destroyed before
  the window that removes itself from it. The destructor carries an upstream TODO about `cxa_finalize`.
- **What a fix needs.** MM6.exe's spellbook learn rule (school, mastery and class gates, the already-known check,
  speech and sound), a game test that reads a guild-bought book by input and checks the spellbook page, and a clean
  exit when the game ends with a window open.

## Systems

| System | Required | State | Evidence or gap |
| --- | --- | --- | --- |
| Launch, New Game, party creation | Yes | GO | `MM6PartyCreationHeadless.*`, `MM6NewGameHeadless.*`, installed app 2026-11-23 |
| Save, load, autosave, quick save | Yes | GO | `MM6InGameSave.*`, `MM6SaveAnywhereHeadless.*`, first-map gate, chain saves |
| HUD, books, character screen | Yes | GO | `MM6Hud.*`, `MM6BooksHeadless.*`, `MM6CharacterScreenHeadless.*` |
| Walking, map edges, dungeons, stables and boats | Yes | GO | `MM6MapTravel.*`, `MM6Transport.*`, `MM6Dungeons.*`, the map sweep loads all 67 maps |
| Houses, shops, guilds, temples, training, banks, taverns | Yes | GO | `MM6Houses.*`. Temple blessings and resident topics and news are implemented. |
| Street NPCs and hirelings | Yes | GO in source | B6 closed. Combined and installed acceptance pending. |
| Melee and bows | Yes | GO in source | B4 and B5 closed. |
| Monsters and encounters | Yes | GO in source | B7 closed, plus combat, encounter and family tests. |
| Learning spells | Yes | GO in source | B1 closed. All 99 books learned by input in one session. |
| Casting spells | Yes | Partial | Town Portal and all Light spells merged. Beacon working branch and Dark casts pending. |
| Scrolls and wands | Yes | GO in source | B2 and B3 closed. Unadmitted effects are refused without consuming the item. |
| Potions | No | GO in source | Drinking and native mixing covered by `MM6Potion.*`. |
| Event item rewards | Yes | GO in source | B8 and B9 closed, including inactive-member routing. |
| Main quest | Yes | GO headless | Chain C0 to C9 in fresh processes, with the strength, positioning and no-damage fixtures |
| Class promotions | Yes | GO headless | `MM6Promotions.*` covers both promotions for all six starting classes. |
| Side quests | No | Unverified | Only those on the chain's route are covered |
| Party death and respawn | Yes | GO | `MM6PartyDeath.*` |
| Finale and win screen | Yes | GO headless | `MM6Finale.*`, chain C9 |
| Fortune's Turn, chest reroll, All Artifacts | No | GO headless | `MM6FortunesTurn.*`, `MM6ChestReroll.*`, `MM6AllArtifacts.*` |
| Installed Atlas MM6 helper | Yes | GO | `626f5f431` installed and launched 2026-11-23 |

The active completion work includes the remaining player spells. Refusal alone does not close that work.

## Source

- [Character.cpp](../src/Engine/Objects/Character.cpp), `Character::useItem` and the wand paths
- [MM6CombatRules.h](../src/Engine/MM6/MM6CombatRules.h), [MM6MonsterDamage.h](../src/Engine/MM6/MM6MonsterDamage.h)
- [MM6SpellEffectGuard.h](../src/Engine/MM6/MM6SpellEffectGuard.h)
- [MM6ItemEventWrite.cpp](../src/Engine/Evt/MM6ItemEventWrite.cpp)
- [GameStarter.cpp](../src/Application/Startup/GameStarter.cpp), [GUIWindow.cpp](../src/GUI/GUIWindow.cpp)

See also: [MM6 campaign status](mm6-campaign-status.md), [Open questions](open-questions.md), [MM6 characters, items and spells](mm6-characters-items-spells.md), [Testing](testing.md)
