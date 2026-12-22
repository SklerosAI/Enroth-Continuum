# The Three Rings of Arcomage

The trilogy artifact collection, its equipment effects, championship rewards and future portability.

## Integration status

All three championship rings are implemented natively. MM6 adds the inherited championship and its locked
New Sorpigal chest. MM7 and MM8 extend their existing reward chests. Matching sapphire, emerald and ruby art is
embedded. Shared equipment effects work with title-specific item identities and skill availability.

MM6 and MM7 have save ownership for championship claims. MM8's native session codec preserves ring claims through
GUI save/load in an explicitly selected source-helper profile, with separate-process continuation controls. The
installed and no-profile previews remain RAM-only. Cross-game transfers and full campaign acceptance remain open.
Source verification does not constitute ordinary owner play.

The equipment-only design below supersedes the earlier Architect training and class-cap override. The rings grant
no permanent skill ranks, skill points, trained mastery or class permissions. No ordinary training requirement changes.

Use the inherited OpenEnroth [Arcomage implementation](../src/Arcomage/Arcomage.cpp) for all three campaigns and the
future standalone Atlas game. Preserve its rules, cards, AI, credit and notices. Standalone Atlas matches do not count
toward campaign championships. The [ArcoMage HD opponent plan](mods-and-atlas.md) remains future work.

## Collection and acquisition

| Game | Artifact | Gemstone | Acquisition |
| --- | --- | --- | --- |
| MM6 | The Magister's Ring | Sapphire | Win at every native tavern, then claim the locked New Sorpigal reward chest. |
| MM7 | The Architect's Ring | Emerald | Complete Gina Barnes's championship and open her existing Erathia reward chest. |
| MM8 | The Warlord's Ring | Ruby | Complete the championship and open the existing MM8 reward chest. |

The MM6 integration uses all 21 native taverns, with a separate win recorded for each venue. Repeated wins at one
venue do not count for another. It adds Arcomage after the existing tavern services and reuses the inherited match
implementation. MM7's card-deck acquisition quest is not imposed on MM6. The initial MM6 matches use the inherited
Harmondale settings. Championship completion unlocks a unique reward chest accessed through A Lonely Knight in
New Sorpigal. The chest remains unavailable before completion. Claiming the ring is a separate one-time transaction.
The MM6 win ledger and claim are carried in the optional `ARCO` owner of the version 7 save container. Both championship state and equipped effects have fresh-process regression coverage.

MM6 borrows the required MM7 Arcomage graphics and sound by reference to the existing local installation. It does not
copy proprietary assets into the repository or create a second game-data installation.

MM7 and MM8 add their ring to the existing championship chest, preserving all original items, gold, experience and
quest unlock behavior. The original MM7 reward includes Forge Gauntlets. MM7 identifies the chest from its shipped
quest-lock and open-chest event. If a reward chest has no room, claiming the ring must remain retryable after space
is made. A completed championship must not require a second tournament to receive an unclaimed ring.

MM8's native championship is handed in to Tonk Blueswan in Ravenshore after winning at its 11 taverns. The reward
binding is Ravenshore outdoor event 99 and chest 18, gated by the original championship award. Tonk's original experience,
award and quest transitions remain native. The ring is inserted only in that existing reward chest,
with a full-chest retry and separate claim state. MM8 reward, skill and persistence regressions run through the
internal headless path. Native venue results and win/loss totals use their native Party owners. The separate
`ec8fork.bin` owner retains claims without modifying native bytes. Installed preview save/load remains closed.

## Native MM8 cards

MM8 reads its 102 card records from the recognized original executable, including native costs, conditional effects
and card-atlas slots. Its localized sprite atlas has four rows per resource. MM7's smaller three-row layout cannot
select MM8's cards correctly and can display unused white cells. MM8 uses its native 123-card deck and duplicate
positions. MM6 and MM7 retain the inherited 87 definitions and 108-card deck.

The native MM8 wall-exchange effect swaps the two walls. Its encoded value is a rule operation, not a numeric wall
bonus. Card definitions and atlas slots share one title-specific owner so a displayed card matches its played effect.

## Championship progress

MM7 and MM8 expose a Championship progress option in each Arcomage tavern, including before acquiring a deck.
The panel lists the native inns still to win and a distinct-venue count. MM7 reads its 13-inn ledger and MM8 reads
its separate 11-inn ledger. Losses and repeat wins do not remove another venue from the list.

The quest book adds a summary and one short reminder per missing inn, using its ordinary page controls. MM7's
reminders start with Gina Barnes's championship quest. MM8's start with Tonk Blueswan's quest or a recorded native
win. Once every inn is defeated, the summary directs the party back to the quest giver. The native championship
hand-in clears the reminders. MM8 uses its native full-screen parchment, page tabs and localized close button.
The display introduces no separate ledger, quest flag or save schema.

MM6 retains its existing 21-tavern progress display. These lists do not change championship rewards or ring claims.
MM7's native saves retain its venue results. MM8's persistence and public runtime limits remain title-specific and
are described on the [MM8 status page](mm8-status.md).

## Championship progress

MM7 and MM8 expose a Championship progress option in each Arcomage tavern, including before acquiring a deck.
The panel lists the native inns still to win and a distinct-venue count. MM7 reads its 13-inn ledger and MM8 reads
its separate 11-inn ledger. Losses and repeat wins do not remove another venue from the list.

The quest book adds a summary and one short reminder per missing inn, using its ordinary page controls. MM7's
reminders start with Gina Barnes's championship quest. MM8's start with Tonk Blueswan's quest or a recorded native
win. Once every inn is defeated, the summary directs the party back to the quest giver. The native championship
hand-in clears the reminders. MM8 uses its native full-screen parchment, page tabs and localized close button.
The display introduces no separate ledger, quest flag or save schema.

MM6 retains its existing 21-tavern progress display. These lists do not change championship rewards or ring claims.
MM7's native saves retain its venue results. MM8's persistence and public runtime limits remain title-specific and
are described on the [MM8 status page](mm8-status.md).

## Equipment effects

| Ring worn alone | Learned-skill category | Temporary special skill |
| --- | --- | --- |
| Magister | +5 effective ranks to learned magic skills | Meditation at least effective rank 10, Master |
| Architect | +5 effective ranks to learned utility skills | Alchemy at least effective rank 15, Grandmaster, where present |
| Warlord | +5 effective ranks to learned weapon, armor and martial skills | Armsmaster at least effective rank 15, Grandmaster, where present |

The special-skill grants work even when that skill is unlearned or the class cannot normally learn it. They are
equipment effects, with no purchase, trainer or skill-point requirement. Their base effective floor is rank 10.
Architect's utility bonus and Warlord's physical bonus each add 5 once to their own special skill, producing the rank
15 floors shown above. Magister's standalone Meditation floor stays 10 because Meditation is not a magic school.
Higher legitimate effective ranks remain higher. Standalone Magister grants Master Meditation in all three games.

Wearing all three distinct rings on one character grants Grandmaster Meditation, Alchemy and Armsmaster with the
same effective rank 10 floor before the set's +5. It also grants +5 once to every learned skill supported by the
current title. The three special skills therefore have an effective minimum of 15 with the full set. The set bonus
replaces overlapping category bonuses. It does not stack another +5 on top of them. Duplicate copies of one ring do
not substitute for a missing collection member or multiply an equipment effect.

MM6 stops at Master. Alchemy, Armsmaster and other absent skills remain inactive there. An equipped Architect or
Warlord still applies its compatible learned-skill category bonus in MM6. The full set grants Master Meditation and
+5 once to MM6's learned native skills. It does not introduce Grandmaster, Alchemy, Armsmaster or a replacement skill.

Bonuses use the normal effective-skill ceiling. Broken, unequipped or backpack rings grant no effect. Moving a ring
between party members recomputes both wearers' effective skills. Removing it restores ordinary effective mastery and
ranks without erasing or adding permanent character progression. The skills tab lists a granted skill as soon as its
ring goes on and drops it when the ring comes off, also while the tab is open. Ring effects do not modify native class
caps, trainer requirements, experience, skill-point costs, spell-point costs, potion recipes or ingredient
consumption. Permanent stat potions retain their native one-use-per-character-per-attribute restrictions.

### Categories

Magic covers the title's learned magic-school skills. Utility covers Identify Item, Merchant, Repair Item,
Bodybuilding, Meditation, Perception, Disarm Trap and Learning, plus the title's native Diplomacy, Identify Monster,
Stealing or Alchemy where present. Warlord's physical category covers native weapons, armor and martial skills,
including Bodybuilding and Armsmaster where present. Bodybuilding can belong to both utility and physical, but
receives +5 only once when those effects overlap. Do not invent a skill absent from the destination title.

## Identity, persistence and uniqueness

The stable collection identities are `enroth.arcomage.magister`, `enroth.arcomage.architect` and
`enroth.arcomage.warlord`. The native MM7 Architect uses item ID 799. These custom rings never enter random artifact
pools or replace a vanilla reward. Each title needs its own stable native item mapping. A matching numeric item ID
is not proof that two title-native items have the same collection identity.

Championship completion and ring claim are separate state. Regenerating a map, reopening a reward chest or repeating
a hand-in must not generate another claimable ring. A ring left in a reward chest remains unclaimed and must survive
ordinary saves. Acquisition records a durable claim where the title supports saving. MM8's explicit native-profile
session path preserves all three claim flags and per-character legacy Architect traits through an ID-keyed fork
owner, paired with its producer schema. Installed-preview save/load remains closed.

MM7's existing save extension preserves its claim independently of the optional random-artifact ledger. Earlier
Architect training-permission flags are legacy save data, not a new class permission. Regression coverage preserves its saved raw training without using those legacy flags to clamp skills or grant permissions.

## Visual design

All three rings use matching original 32 by 32 inventory artwork with a shared gold band, silhouette, scale and
faceted gemstone. The Magister has a sapphire with spell-star and open-book engravings. The Architect has an emerald
with tower and arch engravings. The Warlord has a ruby with crossed axes and chevrons. The engravings distinguish the
rings without relying only on gemstone color. SVG sources and embedded PNGs live in `resources/images/`.

Resource loading admits all three original ring icons in each title. Native inventory icon loading is covered; ordinary visible presentation remains owner acceptance. The same visual identity must survive any future title conversion.

## Deferred Atlas portability

Transfers are not implemented. The future Atlas interpreter must preserve identity, provenance, gemstone,
engraving and compatible effects between MM6, MM7 and MM8. It must preview inactive effects without silently replacing
or deleting an artifact.

A linked collection ledger and transfer receipts must prevent duplicate imports, retry duplication and
transfer-and-reward duplication. A failed transfer leaves the source, destination and ownership unchanged. Preserve
original saves and backups without turning those historical copies into extra claimable artifacts in the active
collection. Atlas collection completion, current ownership and safe transfer controls remain future work.

## Verification boundary

Focused regressions cover learned and unlearned skills, individual and full sets, overlapping categories, broken
rings, transfer and unequip. They check unchanged raw skills and class caps, native hireling bonuses, ordinary shop
refusals, black-potion mixing and permanent-stat potion limits. MM8 also checks actual Armsmaster damage/recovery
and native tooltip caps. MM8 input checks read its skills tab while a whole or broken ring goes on and comes off
there, and with overlapping and duplicate rings. An in-process MM8 save restore keeps a worn ring in its slot, with
its claim and skills. No MM8 attack, potion or spell breaks a ring above item 151, so its broken rings are declared
fixtures.

Reward tests cover championship completion, locked chest access, preserved vanilla rewards, full-chest retries,
repeat claims and regeneration. MM6 and MM7 include fresh-process save/load fixtures. MM6 retains a separate legacy
save fixture without the new championship owner. MM8's internal native session fixtures include ring claims across
separate indoor/outdoor save and reload processes. The championship durability scenario separately saves partial
results, eligibility, an unclaimed chest and an acquired ring. It uses actual NPC hand-in and pickup, verifies the
native fields and fork claim independently, and retains exact backup and final-verifier save bytes. Its match results
are declared fixtures. A refill of Ravenshore puts an untaken ring back in the reward chest once and never a taken one,
also after a fresh-process reload of an ordinary save. A taken ring the party put back into the reward chest stays in it
through the refill, in MM8 and for MM7's Architect's Ring in Erathia. Eleven played venue transactions, broader campaign and
installed-save acceptance remain open.
Headless checks do not establish physical input or heard audio.

## Source

- [Native MM8 card decoder and deck](../src/Engine/MM8/MM8ArcomageRules.cpp),
  [minigame card selection](../src/Arcomage/Arcomage.cpp)

- Owner's revised equipment-only collection specification, 2026-11-28.
- [Arcomage artifacts](../src/Engine/Mods/ArcomageArtifacts.cpp), [Character](../src/Engine/Objects/Character.cpp)
- [MM7 ring regressions](../test/Bin/GameTest/GameTests_MM7ArchitectRing.cpp)
- [MM7 snapshot extension](../src/Engine/Snapshots/EntitySnapshots.cpp)
- [MM8 fork claims](../src/Engine/Snapshots/MM8ForkState.h), [session controls](../test/Bin/GameTest/GameTests_MM8Saves.cpp)
- [Quest book](../src/GUI/UI/Books/QuestBook.cpp), [tavern progress](../src/GUI/UI/Houses/Tavern.cpp)
- [MM8 championship coverage](../test/Bin/GameTest/GameTests_MM8Arcomage.cpp)
- [MM8 ordinary-file championship durability](../test/Bin/GameTest/GameTests_MM8SessionPersistence.cpp)
- [MM7 championship coverage](../test/Bin/GameTest/GameTests_MM7ArcomageChampion.cpp)
- [Resource loading](../src/Engine/Resources/ResourceManager.cpp), [embedded images](../resources/CMakeLists.txt)
- [Atlas page](../launcher/Atlas/index.html), [existing Arcomage](../src/Arcomage/Arcomage.cpp)
- [MM6 skill rules](mm6-characters-items-spells.md), [MM8 mod plan](mm8-mods-and-custom-characters.md)

See also: [Project overview](project-overview.md), [Mods and Atlas](mods-and-atlas.md), [MM7 audit](mm7-audit.md)
