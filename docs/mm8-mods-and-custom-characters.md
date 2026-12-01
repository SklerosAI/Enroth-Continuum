# MM8 mods and custom characters plan

Required MM8 mod delivery, easy Adventurer's Inn character registration and the owner's enhanced Minotaur progression.

## Scope

The owner adds these requirements on 2026-11-27 to the [full MM8 plan](mm8-implementation-plan.md).
They are required implementation work, with individual opt-in switches for play. Implementation is authorized,
but no mod is implemented by this page.
The vanilla campaign remains an independently tested baseline, and the existing MM6/MM7 options retain their behavior.

Design the extension connections into the roster, catalogs, reward services and save ownership from the start.
Implement the features after the corresponding vanilla mechanisms and durable saves work. Do not postpone the
connections until a later rewrite or describe the requested mod ports as outside the project's delivery scope.

## Custom characters in the Adventurer's Inn

Adding an ordinary custom recruit should require a local character definition and its assets, not another edit to
the event interpreter, inn screen, party arrays and save codec. Register custom recruits through the same offer,
hire, dismiss, inspect and rehire mechanisms used by vanilla characters.

The registration contract includes:

- A stable, namespaced recruit ID and definition version, separate from a native roster index or current party slot.
- Display name, description, class reference, level, initial stats/skills/spells and a legal starting-equipment policy.
- Portrait sequence, voice and body/paperdoll binding, using the shared title asset contract and safe fallbacks.
- Inn availability and hire rules, including one-time campaign conditions, cost and any class-feature dependency.
- Persistent offer/hire/dismissal receipts and the current character state, including inventory and progression.

Definitions live in an external MM8 mod directory and reference the owner's installed assets in place. Validate the
whole definition against the active class, skill, spell and item catalogs before publishing an offer. Adding a recruit
of an existing class needs no new engine code. A new class registers through the class catalog and ordinary rule queries.
Availability uses existing verified predicates or a small named extension hook, not a new general scripting language.

Reserve no native slot or numerical class ID in this plan. Resolve the 51 template IDs versus 50 live-record contract
first. When custom recruits exceed native storage, extend the title-owned roster and save representation explicitly,
without overwriting vanilla characters, changing the five-member active-party limit or creating a second roster system.

Store custom identity in saves independently of manifest order. Inserting another definition must not renumber an
existing character. A changed definition supplies defaults for a new recruit, not a reset of an already recruited one.
An absent or incompatible required class/recruit definition produces a clear preflight refusal, never deletion or
replacement of the character. Resolve delayed actions and portrait caches by stable identity when the party reorders.

Acceptance uses at least two synthetic custom definitions through the ordinary inn UI. Cover availability, full-party
refusal, cost paid once, one-time offers, hiring, dismissal, rehire, inactive inventory, reordering and fresh-process
save/load. Check that adding a definition leaves existing vanilla and custom identities intact.

### Current identity foundation

`mm8::RecruitCatalog` provides stable, namespaced recruit IDs and definition versions. Native roster and dialogue
bindings belong to the reserved `mm8` namespace. Custom metadata registration rejects native bindings and validates
the whole batch before publishing it. Lookup returns identity values, so a caller need not retain pointers into a
mutable registry. Manifest order and inserting another definition do not change existing identity keys.

Custom entries remain explicitly unbound. Every native roster record already belongs to a vanilla character,
including inactive characters, and none is reserved or overwritten for a custom recruit. The external definition
loader, complete class/asset validation, extended roster storage, custom Inn offers and full custom-character durable ownership remain open.
This identity foundation does not make custom characters playable. The internal native session codec now composes
its versioned fork owners alongside the native records.

The native party field projection captures all 50 native records, including inactive characters, against
original backing. It refuses a roster shape other than those 50 records. Extended custom instances require their
own verified persistence before native capture can support them. An inactive custom character must not be dropped
to produce a native-shaped output.

The supported native inventory graph uses the same `CharacterInventory` and item-owned backing for active and
inactive records. Explicit definition footprints and retained empty-slot metadata avoid a separate custom-character
inventory path. This does not implement extended character storage or a custom definition loader. The detached
party item-store bridge owns cursor and stock independently of roster identities. The outer native party projection
still refuses an extended roster, so future custom persistence must compose its own character owners without
silently discarding inactive instances or repurposing a vanilla record.

`MM8ForkState` provides an ID-keyed extension for ring claims and each retained character's legacy Architect trait.
Instance identity, definition identity and definition version are separate. The native binding factory ignores
metadata-only custom definitions. Explicit future custom bindings use storage beyond the original fifty records and
cannot replace a native binding. Records are variable-count and independent of active order or manifest insertion.
Every retained instance must resolve before application. Unknown versions, missing owners and incompatible
definitions refuse instead of losing state. `ec8fork.bin` and producer declaration `ec8session.bin` are a required
pair for the current schema. Older port packets with neither owner use an explicit neutral compatibility policy.
The Engine-owned resource bundle copies an optional caller-supplied fork context, so custom binding metadata does
not dangle or disappear when its provider is replaced. It does not infer live instances from catalog insertion.
This contract does not implement extended character encoding, custom Inn admission or a definition loader. The
legacy artifact collection ledger still refuses nonneutral MM8 state until its own title-correct owner exists.

Party-buff consumers resolve retained roster identities rather than occupied-slot indexes, with runtime bounds from
the actual roster. Native capture still limits its byte encoding to the fifty vanilla records. Personal buffs keep
literal native caster zero independently of either character's identity. Extended custom persistence must retain
its own identities and references rather than squeeze them into these native metadata fields.
Beacon metadata and preview policy are per-character owners keyed by a stable namespaced identity and slot. They
do not require a native roster number in the leaf API. Native party composition validates its fifty reserved
identities, while future extended instances must keep their own preview resources and persistence. Native beacon
map indexes also remain distinct from custom stable map filenames.

## Minotaur and Minotaur Lord

The owner also plans Minotaur and Dragoon for MM6/MM7/MM8 as the first transfer cohort. The
[cross-game character plan](cross-game-characters.md) owns that planning-only extension, including MM7's evil/Dark
Minotaur route. The MM8-specific progression below remains the required Light definition.

The enhancement is a separate MM8 option over the existing Minotaur family. Self Magic means all three schools:
**Body, Mind and Spirit**. Planned character creation offers **Light Minotaur** or **Dark Minotaur**, selecting
full progression in the chosen school to Grandmaster at Lord. This selector remains planned work.

| Class | Body | Mind | Spirit | Chosen Light or Dark school |
| --- | --- | --- | --- | --- |
| Minotaur | Novice through Master | Novice through Master | Novice through Master | Novice through Master |
| Minotaur Lord | Grandmaster ceiling | Grandmaster ceiling | Grandmaster ceiling | Grandmaster ceiling |

Minotaur Lord promotion unlocks the Grandmaster ceiling in every school above. Promotion does not grant mastery,
skill points, spells or books. Players still satisfy ordinary trainer prerequisites, pay training costs, spend skill
points and learn spells normally. The base Minotaur can learn the chosen school before promotion. This supersedes the earlier
local proposal that denied all Light until Lord. Both appearances are available to either magic path. The choice
selects progression and does not grant starting Grandmaster mastery.

Creation, existing saves and every vanilla or custom recruit using this class family consult the same enhanced
definition while the option is enabled. The original Minotaur promotion, quest conditions and rewards remain canonical.
Preserve the martial target: Grandmaster Axe, Master Plate and Master Armsmaster. The owner's equipment rule for
all three games allows plate, chain and other body armor, and prohibits helmets, boots and shields.
All three Minotaur variants use the destination game's Cleric SP base, per-level growth, Meditation scaling and
Personality. MM8 uses Cleric and promoted Cleric SP inputs and retains Grandmaster Meditation at Lord. Use verified
native formulas and do not alter HP growth to implement magic access.

MM7 supports either magic path through its native alignment and Cleric promotion route, reaching Grandmaster Light
or Dark at the corresponding Lord promotion. Future transfer preserves that path in MM8. MM6 retains its Master
ceiling. MM7's Minotaur Cleric implementation has priority over MM6's Cleric-with-Axe variant. The MM8 creation
selector and procedural cross-game interpreter are future implementation, not current capability claims.

Trainer, guild, spellbook, casting and character-screen paths must all use the active definition. Test each school
before and after promotion, valid training to every rank, pre-promotion GM refusal and all original class controls.
Test both existing and freshly recruited Minotaurs, including inactive roster members and fresh-process reload.

The disabled option restores vanilla eligibility. A save containing otherwise-unrepresentable enhanced skill/spell
state requires the matching feature capability. Refuse incompatible loads before publication rather than erasing
chosen-school spells, lowering mastery or silently converting a character. Keep the current save and running game intact.

## Existing mods required for MM8

Use [current mod behavior](mods-and-atlas.md) and its source as the porting checklist. These are delivery requirements,
not statements that the MM7 hooks already work for MM8.

| Feature | Required MM8 result |
| --- | --- |
| Fortune's Turn | Unified chest and non-chest rerolls, ordinary item previews, Reroll/Take behavior and an in-game dice switch. |
| All Artifacts | Lift the random-artifact cap and use collected uniqueness, with an honest generated ledger and unchanged native loot pools. |
| Storage | Durable item storage independent of map refill, with safe deposit/withdrawal and save/reload. |
| Fresh vendor stock | Refresh shop banks and guild stock once per eligible visit through MM8's own generator and deadlines. |
| Custom portraits | Validated portrait/mood assets with native fallbacks, bound to roster identity across every active slot and reordering. |
| Armor overrides | Validated MM8 armor AC overrides through MM8 item identities, without changing original archives. |
| Dragoon | MM8 class, promotion, creation/recruitment and save support through the same custom-class/recruit registration contract. |
| Enhanced Minotaur | Full Self and chosen Light/Dark progression, Cleric SP growth and the equipment rules above. |
| Atlas and session status | Separate MM8 launch choices, asset management and an accurate read-only session-mods view. |

Dragoon uses an audited MM8 progression and promotion route. Do not copy MM7's four class forms or native IDs into
MM8's two-tier model. Its Inn candidate and any conditional starting-class rule use the generic registration and
campaign receipts, rather than another hard-coded recruit path.

### Fortune's Turn coverage

| Reward source | Port requirement |
| --- | --- |
| Random chest loot | Keep original random-slot provenance. Preserve fixed items, flags, traps and eligibility. Taking loot closes reroll eligibility. |
| Random monster loot | Reroll the ordinary MM8 gold/drop/item result. Take pays once and retires the source once. |
| Clicked random event items | Reroll only the random item. The event's other effects execute once. Fixed or quest rewards keep their normal route. |
| Bookshelves with random rewards | Include random books and other eligible items through the shelf's native pool. Fixed books, quest items and lore-only shelves keep their native behavior. |
| Bounties | Use the MM8 eligible pool, current period and completion state. A killed or claimed bounty cannot be rerolled. |
| Reward trades/services | Bind MM8's actual equivalents of the existing reward-exchange hooks. Consume payment once and preserve the service's native item pool. |
| Weapon Enchant Item | Reroll only a successful eligible random weapon enchantment. Spend the original cast's mana and recovery once. |

The adapter census records an MM8 route or an evidence-backed absence for each source family. Do not copy MM7 ore
event IDs or MM6 Circus scripts into MM8, and do not silently omit an MM8 equivalent that exists.
MM7-specific diagnostic setup, such as its one-time dragon corpse, is not a portable MM8 world event.

Bookshelves are an explicit required source, even when their implementation shares the clicked-event adapter.
Audit native shelf prerequisites, reward type, treasure level, exclusions, costs, traps and consumption/reset rules.
Use the shared preview/Reroll/Take flow under Chests & other loot. Reroll only the eligible random reward, with other
event effects executed once. Preserve consumed-source and required pending-offer receipts across repeated clicks,
cancel/exit, failed delivery, dungeon exit/re-entry, refill, fresh reload and mod toggles. Full inventory or an
occupied cursor cannot duplicate or silently discard the reward. Previews neither identify nor collect the item.

Keep the launch switch distinct from the per-session non-chest dice checkbox, including chest-only compatibility
where the existing UI exposes it. Previewing does not collect an artifact or consume eligibility. Accepted rolls
follow the title's real RNG and generation rules. A Take/cancel/exit path cannot duplicate a reward, charge twice or
replay a quest. Item previews do not identify items as a side effect.

Persist collected-artifact state, chest provenance, consumed sources and any required pending-offer receipt through
the shared MM8 save service. Use an explicit versioned extension when necessary, not an unverified native pad byte.
Test travel away/back, respawn, save/reload, mod disable/re-enable and combinations with All Artifacts and Storage.

### Storage and other port-specific boundaries

Do not assume MM8 has Harmondale-style storage. Verify a suitable native owner with durable chest/inventory behavior.
If none exists, implement a mod-owned stash using the same item records and save transaction. Map refill must not
delete stored items. Deposit and withdrawal update collection state without clearing a collected-artifact receipt.

Vendor refresh covers each MM8 shop/guild service and its relevant school inventories, once per visit. Tab switching
does not refresh again. Closed/banned houses remain refused. Normal deadlines apply again when the option is off.

Portrait and armor loaders reuse validation and fallback mechanisms with MM8 metadata. Four MM7 portrait slots,
MM7 mood assumptions, raw MM7 item IDs and default MM7 launch flags are not valid MM8 contracts.
Missing art falls back safely. Invalid override data leaves native templates intact and produces a useful status.

## Shared implementation and save compatibility

The owner also plans an [adjustable creation-point mod](mods-and-atlas.md#planned-character-creation-bonus-point-mod)
for all three titles. MM8's native protagonist pool is 15 points. A future title-specific Atlas setting may raise or
lower it without changing native stat exchange rules, recruited characters or existing saves. This is planning only.

Reuse the existing popup, transaction and validation mechanisms, with providers for MM8 reward pools, IDs, RNG,
inventory and persistence. Extract shared behavior only where its semantics match. Do not clone a full reroll engine,
and do not enable MM8 by removing a title check from an MM7-only function.

Use MM8-owned launch settings and an external MM8 mod root. Clear foreign title variables at every launch. Keep
each feature independently selectable, with dependency validation for a custom recruit's class or assets.
The session panel reports effective settings and missing capabilities, not only Atlas's requested settings.

The native-first save choice still applies. Version mod-owned state and required capabilities explicitly. Native
re-saving may drop unknown entries, so test that path and refuse incompatible continuation when required state is
lost. Disabled compatible ledgers can remain inert. Custom characters, enhanced mastery/spells and stored items
must never be silently discarded to make a save appear vanilla-compatible.

## Order and acceptance

1. During P3/P5, provide class/recruit registration, stable roster identity and versioned mod-state ownership.
2. After the matching vanilla reward/service works, add the MM8 adapter and its focused ordinary-action tests.
3. Add the Minotaur definition, custom Inn offers and Dragoon through those shared connections.
4. Complete P9 in the [main roadmap](mm8-implementation-plan.md), including all feature combinations that share state.

P9 requires every feature above, vanilla controls, launch/session UI, fresh-process durability and installed Mac
acceptance. Include full/empty party, fifth-slot targets, dismissed recruits, unavailable definitions, corrupt state,
failed writes, preview cancellation, repeat Take and map refill. Test combined Fortune's Turn, All Artifacts and
Storage, plus enhanced Minotaurs/custom recruits. A successful mod-off campaign does not close the mod suite.

## Source

- [MM8 architecture](mm8-architecture.md), [MM8 data and rules](mm8-data-and-rules.md)
- [Recruit identity catalog](../src/Engine/MM8/MM8RecruitCatalog.h), [Native offer integration](../src/GUI/UI/NPCTopics.cpp)
- [Fork state](../src/Engine/Snapshots/MM8ForkState.h), [producer schema](../src/Engine/Snapshots/MM8SessionSchema.h)
- [Owned session resources](../src/Engine/MM8/MM8SessionResources.h), [session persistence](../src/Engine/MM8/MM8SessionPersistence.h)
- [Mods and Atlas](mods-and-atlas.md), [MM7 Dragoon](mm7-dragoon.md)
- [PrivateMods.h](../src/Engine/Mods/PrivateMods.h), [PrivateMods.cpp](../src/Engine/Mods/PrivateMods.cpp)
- [UIMonsterLoot.h](../src/GUI/UI/UIMonsterLoot.h), [MM6FortunesTurn.h](../src/GUI/UI/MM6FortunesTurn.h)
- [VendorRefreshMod.h](../src/GUI/UI/Houses/VendorRefreshMod.h), [MM7SessionMods.cpp](../src/GUI/UI/MM7SessionMods.cpp)
- [MM6ArtifactCollection.h](../src/Engine/MM6/MM6ArtifactCollection.h), [MM6ChestReroll.h](../src/Engine/MM6/MM6ChestReroll.h)
- [ItemTable.cpp](../src/Engine/Tables/ItemTable.cpp), [GameBuild.swift](../launcher/GameBuild.swift)

See also: [Implementation plan](mm8-implementation-plan.md), [MM8 status](mm8-status.md), [Mods and Atlas](mods-and-atlas.md)
