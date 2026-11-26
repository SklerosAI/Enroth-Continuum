# Open questions

Open questions and known bugs across MM6 and MM7, grouped by title and area.

Each item names a source file or test where one exists. Remove an item when its fix or answer lands, and say where.
The open GrayFace MM6 backlog is tracked in [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md) and
summarised in [MM6 campaign status](mm6-campaign-status.md), so it is not repeated here.

## MM6: high priority

- **Install the candidate.** The staged Atlas candidate from `6e779e1dd` passed every automated gate. Installing it,
  and the owner's visible play on it, are the owner's call. The installed helper, `626f5f431`, predates every fix of
  round six. See [playthrough go/no-go](mm6-playthrough-go-no-go.md).

## MM6: campaign and gates

- **Owner sessions.** The working gate needs visible owner play beyond New Sorpigal: travel, a later dungeon, chain
  checkpoints and the ending.
- **Consolidated spell casting.** No casting suite shares one session the way
  `MM6ItemUse.AllSpellbooksAreLearnedInOneSession` does for learning. Group compatible cases without losing focused
  regressions. See [testing](testing.md#consolidated-coverage).
- **Side quests without a test.** The circus games and prizes and the collectible buyers have no input-driven test.
  `MM6FortunesTurn.CircusPrizeTrade*` covers only the mod's prize popup.
- **Cell plates.** The cell plates of Sharry in `d03` and Sherell in `t3` can't be walked onto in a test, so
  `MM6SideQuestsNewSorpigal` and `MM6SideQuestsFreeHaven` teleport onto them. Why isn't known.
- **Seer counter in saves.** The Seer's pilgrimage keeps its next month in day counter slot 6 (`MM6Seer.h`). No test
  carries it through a save and a load.
- **Save-path refusals.** The MM6 save path refuses, with a throw, state its sections can't represent. Nobody has read
  every refusal for one a player can reach, and no test saves with a projectile in flight.

## MM6: rules and combat

- **Starburst range limit.** `gameplay.fix_starburst` (GrayFace C19) has no game test that casts at a monster beyond
  5120 units. `MM6ElementalSpells.MeteorShowerAndStarburst` casts at 2500.
- **Stun knockback.** Stun throws a monster back that fails its save. `MM6ElementalSpells.StunAndTurnToStone` checks
  the recovery it adds, and no test watches the monster move.
- **Feeblemind and armor halving.** Both shared to-hit routines skip MM7's armor halving on actor buff 8 under MM6,
  the slot Feeblemind uses. `MM6SpiritMindBodySpells.Feeblemind` checks only that the monster stops casting, no test
  hits a feebleminded monster.
- **Raised below minus maximum hit points.** Raise Dead and Resurrection leave hit points unchanged, as MM6.exe's cases
  do, and the MM6 per-frame check in `Engine.cpp` follows MM6.exe's time update (0x488787), which sets a character at
  or below minus its maximum hit points dead. Read together, a character raised at that low dies again on the next
  frame. No test raises such a character, and the outcome isn't checked in MM6.exe.
- **Telekinesis picker.** Telekinesis uses the shared object picker, and MM6.exe's isn't traced. MM6.exe adds a picked
  item to the party even while the party holds one, where the shared `ItemInteraction` leaves it on the ground.
- **Oracle's wall.** On every entry the Oracle's script sends the wall in front of her (door 2) back into place, and it
  slides slowly, so Space reaches her only while it is still open. Which trigger runs that event, and whether MM6.exe
  keeps a moving door's progress across visits, are not traced. The chain steps on her plate first.
- **Event item removal.** A retried event that skips its `ForPartyMember` step takes items from the active member
  only, as MM6.exe's default target does (0x43C87C). MM6.exe's subtraction routine itself was not traced, the port
  relies on `planEventItemRemoval`.

## MM6: media and UI

- **Native keyboard selection.** The well's visible-water selection is fixed. The broader shared NPC and door policy
  differs from MM6.exe's first-sample-per-PID central-strip collector and depth/PID ordering at 0x45B8A0. No specific
  wrong NPC interaction is established. Audit that ordering separately before claiming full native input fidelity.

## MM6: static differences without a seen symptom

Each was found by reading source or test logs, and no player has seen a symptom. None is scheduled until one shows.

- **Event casts of spells 4, 18, 34 and 94.** These still throw (`mm6::isVerifiedEventSpell`). The combat lane found
  them only in the scripts of `lwspiral` and `zdwj2`, which no map loads. Left refused until a loaded script casts one.
- **Landing flag after a jump or flight.** MM6.exe sets flag 0x100 when the Jump spell is cast (0x42497E) or a
  flight ends (0x465B00), and only a fall of more than 512 clears it, so it can spare a later long fall. The port
  clears it on any landing. Indoors the port keeps the shared landing, MM6.exe's indoor move isn't traced beyond its
  damage loop (0x463BEC), which matches.
- **Indoor floor lookup.** `BLV_GetFloorLevel`'s -29000 for a floor portal and -30000 for no face match MM6.exe
  (0x45DD10, 0x45E21A). MM6.exe collects up to 50 faces and doesn't skip ethereal floors, the port stops at 5 and skips
  them. Sector floor lists in `d02.blv` (32), `cd1.blv` (1) and `pyramid.blv` (3) hold ethereal floors.
- **Quick-cast target pick.** MM6.exe's pick 0x42A430, called from 0x422700 with depth 5120 and flag 1, walks the
  screen's object buffer, skips monsters in AI states 4, 5 and 11, and with the flag keeps only monsters whose own
  hostility byte (actor offset 62) is set. It has no undead filter. The port's flag tests MM7's relation instead. A
  throwaway test that quick-cast Static Charge with a peaceful peasant (monster 121) nearer than a hostile monster hit
  the peasant, also with the pick reading the byte, so the cause lies elsewhere and is untraced.
- **Enchant Item strength.** Enchant Item's bonus strength assumes the strength table is indexed from treasure level 1,
  as the item generator (0x448790) indexes it.
- **Guild learn speech.** Ordinary guild learning follows MM6.exe's spell-guild (0x49B790) and skill-guild (0x49C420)
  routines. The generic client-click learn branch at 0x4A4D09, with speech 78, has no known player route. See
  [houses and services](mm6-houses-and-services.md).
- **Event variable 18.** A `d17` script command adds to event variable 18, which the port logs as unsupported. The
  side-quests lane read MM6.exe as ignoring it.

## MM7

- **Ordinary Mac acceptance.** The finite November 24–25 headless audit and recorded source-owned component/install
  gates pass. Current physical keyboard/mouse/focus/window/fullscreen and display behavior, heard media, visible mod
  enable/disable/relaunch, owner recording with permission, and long graphical play with installed save/reload and
  title succession remain open. See [MM7 audit](mm7-audit.md) and [playthrough verdict](mm7-playthrough-go-no-go.md).
- **Candidate provenance.** The recorded installed `abc24bdafc65` helper predates the later Dragoon revisions and
  shared rest-overlay lifetime repair. The combined MM7 gates pass on the consolidated source, and a signed candidate
  from `6e779e1dd` is staged. Replacing the installed app waits for the owner. See [MM7 status](mm7-status.md).
- **Strange Temple exit.** Static owner-native review corroborates raw-coordinate handoff. The first settled native
  outdoor position remains unobserved. Keep the bounded current landing until that reference exists.
- **Native intent limits.** Reviewed trainer gates and Archer/Warrior Mage Disarm caps have native table/consumer
  support. Reviewed monster recovery/resistance and preference-count consumers support the preserved behavior.
  Description intent, unreviewed dynamic interactions and whole-program equivalence remain separate questions.
  These dispositions do not justify new eligibility rules, buff multipliers or target fanout.
- **Unmatched historical reports.** Inventory report #2068 is not exactly reproduced. Haunted Mansion's prior crash
  and malformed/localized texture data have distinct scopes. Temple of the Moon walking, jump and natural trap cases
  pass, while the reporter's exact location remains unknown. Old issue identifiers alone are not confirmed defects.
- **In-game mod panel.** A read-only panel of Atlas launch options remains an unimplemented owner backlog item.
- **Owner mod and class play.** An actual owner All Artifacts/Storage transaction and a graphical Dragoon campaign
  remain unestablished. Headless and hidden coverage retain their recorded scope.

Sunlight, wall-pressure-plate, scroll-exit, Zombie appearance and item-effect repairs are described in
[MM7 audit](mm7-audit.md). Source-owned personal Mac component acceptance is
complete. A fresh wrapper invocation and optional public-distribution review are separate activities, not new
mandatory headless acceptance gates.

## Platform and release

- **Screen Recording permission.** Atlas is ad-hoc signed, so macOS may ask for Screen Recording again after each
  install before rolling video works.
- **Lint.** `check_tidy` needs clang-tidy 22, which is not installed on the owner's Mac.

## Source

- [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp), [MM6Shop.cpp](../src/GUI/UI/Houses/MM6Shop.cpp)
- [MM6ConsumableRules.h](../src/Engine/MM6/MM6ConsumableRules.h)
- [Actor.cpp](../src/Engine/Objects/Actor.cpp), [Character.cpp](../src/Engine/Objects/Character.cpp)
- [GUIWindow.cpp](../src/GUI/GUIWindow.cpp)
- [MM6CampaignChain.cpp](../test/Bin/GameTest/MM6CampaignChain.cpp)
- [GameTests_MM7Scrolls.cpp](../test/Bin/GameTest/GameTests_MM7Scrolls.cpp)
- [run_mm7_gameplay_harness.py](../tools/run_mm7_gameplay_harness.py)

See also: [MM6 campaign status](mm6-campaign-status.md), [MM7 status](mm7-status.md), [MM6 GrayFace patch reference](mm6-grayface-patch-reference.md), [Releases](releases.md)
