# MM8 architecture plan

Proposed shared-engine boundaries for a complete MM8 campaign with minimal duplicated code and unchanged MM6/MM7 behavior.

## Evidence and status

The foundation design below records baseline `4d1e9c714`, with the local checks in [MM8 assets](mm8-assets.md).
Its opening foundation sections describe missing readers, roster ownership and saves at that historical baseline.
Later named runtime/rule sections carry their own newer evidence. The historical gaps are not the current backlog. Names such as `TitleSpec` describe responsibilities, not required new interfaces.
Current implementation lives on `master`. Read [MM8 status](mm8-status.md) and the
[validation plan](mm8-validation-plan.md) before changing an owner. The
[implementation plan](mm8-implementation-plan.md) retains the original design scope.

The inspected planning baseline establishes a two-title engine. Initial implementation adds explicit MM8 startup
identity while refusing its unavailable runtime. MM6 extends common services through title-specific helpers and
branches. MM7 remains the default in many `else` paths. Adding an enum value alone silently selects MM7 behavior
in startup, resources, tables, saves, presentation and tests.

The public MMExtension reference describes a persistent MM8 character roster and a separate active-party mapping.
Its capacities are 50 character records and five active slots. These are reference-reported native structures,
not a runtime contract already verified in this fork. The executable research identifies the owned GOG 1.0 game
image and locates its tables separately from the public reference's 1.1 relink. There is no constant address offset
between those builds. See [data and rules](mm8-data-and-rules.md).

## Shared engine, title-owned meaning

Keep one renderer, platform layer, audio decoder, filesystem layer, frame loop, input/message infrastructure,
inventory mechanics and common effect primitives. Add MM8 data decoders, rule catalogs and genuinely new behavior.
Do not fork `Game.cpp`, `Character.cpp`, `Actor.cpp`, the renderer or the complete GUI tree.

The useful boundary is between a mechanism and its title-specific meaning:

| Responsibility | Shared mechanism to retain | Title-owned input or policy |
| --- | --- | --- |
| Startup | Process, filesystem, config and platform construction | Paths, title lock, calendar, startup resources and profile identity |
| Assets | LOD indexing, decompression, image/sprite/font decoding and cache | Archive roles, filename/header widths, palettes and resource names |
| Characters | Inventory, conditions, timed effects and action plumbing | Class, skill, equipment, stat, recovery, resistance and species rules |
| Party | Active-member traversal, selection, target resolution | Capacity, recruitment, protagonist and dismissal rules |
| Spells | Target selection, cost transaction, projectile and effect execution | Native spell identity, school, effect, costs, mastery and visuals |
| World | Geometry, movement, collision, doors, actors and visibility | Wire layouts, map identity, travel, encounters, weather and respawn rules |
| Events | Scheduling, flow control, dialogue and transaction primitives | Opcode/operand dialect, variable identities and special operations |
| Saves | Bounded I/O, staging, atomic replacement and fault injection | Container, state owners, validators, slot names and compatibility |
| Presentation | Rendering, widgets, buttons and hit maps | Layout, frames, portraits, paperdolls, books and title-specific screens |

A policy belongs in a descriptor when it is data, in a narrow function when it is a rule, and in a dedicated module
when it owns state. Avoid a universal plugin interface with one virtual method for every legacy engine operation.

## Centralization seams

### Startup specification

A small immutable `TitleSpec`, selected once, supplies explicit startup choices. It contains the title identity,
supported CLI actions, data-path resolver and validator, config/log names, calendar start, profile defaults and
resource-role specification. It is not a mutable bag of gameplay flags.

Replace two-title defaults at the boundaries in `GameStarter`, `PathResolver`, `OpenEnrothOptions` and test options
with explicit title cases. Reject an unsupported title or action before mounting data or touching profiles.
Keep MM6/MM7 path precedence and default values exactly as they are until an independently justified change.

The Atlas needs the same explicit model in Swift: helper identity, data title, arguments, profile, environment and
capabilities. A small authoritative metadata manifest can feed launcher/build validation, but introducing code
generation is worthwhile only if it removes real drift. Do not build a new configuration framework for three titles.

### Logical resource roles

`GameResources` resolves logical roles such as tables, scripts, icons, bitmaps, sprites, maps, sound and movies.
Consumers request a role or semantic resource, not a title-dependent archive filename.

`ResourceManager::open` currently selects MM6 icons or MM7 events for tables/scripts. MM8 needs localized table and
sound archives. `AudioPlayer` always opens an SND, so it needs a small sound-source provider capable of reading
SND or LOD entries. Keep the OpenAL and FFmpeg paths after that provider unchanged.

The current `LodFileEntry_MM8` reads only 16 filename bytes where the language format stores 64. The resulting
truncation creates apparent collisions. Full-width names are unique in the owned archives. `LodTool` hides the
problem by allowing duplicates and keeping the first truncated key. Repair the directory layout and reader/writer
round trip, retain strict duplicate rejection, and test distinct names with the same first sixteen bytes.

Language-entry payload headers also contain a 64-byte name, followed by the familiar 32-byte image/pseudoimage
fields. Their header is 96 bytes, not the existing 48-byte form. Local in-memory inspection decodes those payloads
with the same zlib primitive, including representative WAVs. Add an archive-aware entry decoder rather than assuming
that `decodeMaybeCompressed` already recognizes language records. Preserve raw native names and never rewrite
the owner's archives to make the old decoder accept them.
Choose the decoder by archive format/role, not just `GameTitle::MM8`: the same MM8 installation also uses the older
LOD forms for graphics and maps. Share the common 32-byte metadata body and compression implementation.

The MM7 sound-table loader applies MM7 sound-ID corrections. An MM8 parser must not inherit them just because it
uses the same record shape. Keep decoding, semantic reconstruction and title-specific corrections separate.

### Native IDs and semantic catalogs

Keep the engine's typed semantic enums and extend them only for genuinely new MM8 meanings. Use explicit forward
and reverse maps between native IDs and those semantic IDs at table, event and save boundaries. Existing MM6/MM7
wire encodings remain unchanged. A native number has meaning only with its title and namespace. Never cast an
MM8 integer directly to the same-numbered MM7 enum member.

This is smaller than adding title-bearing ID types to every shared consumer. A per-title valid-ID set constrains
iteration, creation, training and UI. Extending a shared enum's end marker must not expose MM8 skills/classes to
MM6/MM7 or make their fixed wire snapshots larger. Test both directions, absent IDs, out-of-range values and round trips.
No new numerical enum assignments are reserved by this plan.

Large item/map/NPC tables use title catalog indexes and metadata, not a generated source enum for every private
asset. Sharing an equipment category does not make two titles' same-numbered items identical. Audit MM7 artifact,
quest-item and map special cases separately. Reuse generic typed access without copying a proprietary mapping
catalogue into source or routing MM8 data through MM7-specific switches.

Examples of queries that need one authoritative answer:

- Class family, promotion successor, selectable starting class and maximum skill mastery.
- Skill identity, learned value encoding, visibility and its contribution to a rule.
- Equipment eligibility, body model, resource anchor and allowed inventory operation.
- Spell school/page, targeting kind, effect, cost, recovery, sound and projectile identity.
- House service, guild inventory school and trainer eligibility.

Current `getTier1Class` uses MM7 four-class arithmetic. Current MM7 skill IDs overlap MM8 racial skills and shift
later ordinary skills. Current spell IDs 100–102 represent MM7 projectiles and overlap MM8 abilities. These must
be catalog/dialect boundaries, not new ranges bolted onto MM7 loops.

### Class and combat rules

A title rule service supplies class ceilings, base/growth values, stat dispatch, equipment capabilities, recovery,
resistance and damage/condition rules. Store executable-derived arrays in runtime catalogs loaded from owned files,
not in public source. Validate the executable variant and each table's bounds before loading any of them.

Extract the existing `mm6::Executable` PE mapper's small, generic byte/address reader and retain title-owned image
recognition and table decoders around it. Avoid a second PE implementation. MM6's accepted image and behavior stay
unchanged. MM8 initially accepts the owned GOG 1.0 `MM8-Rel.exe`, using private recognition evidence and the
per-table addresses established in planning. The launcher stub, protected retail image and unmatched relinks are
not rule sources. Reject them with a clear variant message rather than reading plausible bytes at the wrong address.

Keep formulas as readable functions. Do not invent a formula interpreter. Share a primitive only when its inputs,
rounding, signedness, caps, RNG draws and effect ordering match. A title-specific wrapper can call the same primitive
with different verified policy. Complex MM8 species behavior belongs in MM8-owned functions.

At each two-title branch, record whether MM8 is verified-same, different or unknown. A descriptor may select the
existing MM7 implementation when the evidence supports it. Explicit selection need not create another helper.
Unknown player-reachable behavior blocks admission of that operation rather than inheriting a silent `else` default.

Trainer, guild, spellbook, inventory and promotion code must consult the same catalog as character calculations.
Otherwise a correct mastery table can coexist with a UI that refuses learning or equips an illegal item.

Native MM8 mastery teachers use their own topic decoder, copied class ceilings and instruction-derived fees and
prerequisites in [MM8MasteryTraining](../src/Engine/MM8/MM8MasteryTraining.h). Their two-form promotion guidance does
not use MM7 class arithmetic or Light/Dark quest requirements. Confirmation rechecks the retained instance, NPC,
topic, window, map, session epoch, rules, learned state and carried gold before publishing the staged change.
Racial mastery purchases also unlock the corresponding native learned spell. Ordinary teacher input and native
record roundtrip controls are in [MM8 mastery tests](../test/Bin/GameTest/GameTests_MM8MasteryTraining.cpp).
Central runtime verification of this source change remains pending.

## Character roster and active party

### Ownership

The implemented [PartyCharacters](../src/Engine/PartyCharacters.h) owns each party's records and exposes an ordered
active-member range. MM6/MM7 retain four records and four occupied slots. MM8 has fifty native roster records and
optional additional retained bodies, initially one occupied slot and a maximum of five. An active slot resolves to its roster record, even when the records are not
adjacent. Invalid or duplicate mappings fail before replacing the active mapping.

Copies own independent active and inactive records. Moving a staged party into an equal-sized live roster retains
existing character addresses. The range deliberately has no contiguous `data()` interface. The MM7 snapshot adapter
continues to encode exactly four characters and rejects an MM8 roster, including one with four active members.
[Ownership tests](../src/Engine/Tests/PartyCharacters_ut.cpp) cover these boundaries and detached Party copies.
The protagonist creation path, native recruitment, basic Inn dismissal/rehire and five-slot input have ordinary
input controls. Retained Inn inspection uses a separate read-only character copy. Broader inspection and complete
native session save/load acceptance remain open.

One roster owns persistent character records. Active party slots are an ordered, bounded mapping to those records.
MM6/MM7 expose four permanent members through the same traversal surface. MM8 exposes only occupied slots, up to
the verified capacity. An empty slot is not a zero-initialized character who receives damage, experience or buffs.

Preserve the `pCharacters` access surface as a small active-member view with indexing, occupied size and iterators
that yield `Character` references. Most range-for and size-based consumers can then remain intact. Explicitly
migrate uses of `data()`, pointer subtraction, owning-array assignment and fixed snapshot shapes. A view over roster
handles is not contiguous character storage and must not pretend to be.

Preserve detached-copy semantics too. MM6 border-travel staging and save staging copy a `Party` and mutate its
characters. A copied view must rebind to the copied roster, not retain handles into the live original. Define
copy/move/rebind or explicit clone behavior and test it before changing `Party` storage or publication.

Roster storage must keep references stable or replace stored pointers with handles. Recruitment and reordering
must not relocate live objects while GUI windows, spell casts, audio or turn queues still refer to them.
Keep recruitment receipts, availability, dismissed characters and the original protagonist identity with roster state.
Do not treat recruitable characters as MM6/MM7 profession hirelings.
The shipped table has 51 numbered templates, but native loading consumes records 0 through 49 and ignores the
trailing record. Record 0 is the protagonist placeholder. The fifty retained identities, occupied slots and template
rows remain separate. Receipt bit 400+n and offer topic 600+n bind native record n through the explicit catalog.
See [roster rules](mm8-data-and-rules.md) and [boundary controls](../src/Engine/MM8/Tests/MM8Roster_ut.cpp).

### Four different identities

| Identity | Lifetime | Uses |
| --- | --- | --- |
| Roster character ID | Stable across hire, dismissal, reordering and saves | Character state, inventory, progression, conditions and recruit history |
| Active party slot | Current party composition only | HUD placement, hotkeys, current target and turn ordering |
| Event player selector | One script dialect and event context | Individual, active, random or whole-party event target |
| NPC/dialogue ID | Native NPC namespace | Topics, houses, quest state and the mapping to a recruit offer |

Conversions are explicit and checked. A UI slot becomes a roster handle at action submission. A delayed operation
either retains that identity safely or is cancelled before a roster transaction changes membership. It must never
retarget the replacement occupant of the same slot.

`Pid::character` currently mixes player IDs with old hireling values 4 and 5. Audit every producer and consumer.
Preserve MM6/MM7 behavior, but give MM8 party targets a checked active-slot interpretation and distinguish any
legacy NPC target path. Do not broaden an assertion and assume identity is solved.

### Consumer migration list

The initial migration covers all of these together:

- Party selection, next-can-act logic, experience/gold sharing, rest, food, death and respawn.
- Actor target preference, random victim choice, area damage, traps, party buffs and timed effects.
- Turn-engine temporary arrays, queue membership, recovery state and pending actions.
- Caster/target indices, healing and cure targets, inventory enchantment, scrolls and wands.
- Event player iteration, random fallback, current-player fallback and script input continuations.
- HUD portraits, vital bars, buff animations, alert/selection frames, mouse areas and fifth-member hotkeys.
- Character/inventory/equipment windows, quick-cast state, reaction/voice state and open dialogue selection.
- Creation, hire/dismiss/reorder UI, recruit inventories and Adventure Inn inspection of inactive characters.
- Save capture, load staging, trace state and test tapes.

Use occupied-member iteration for party effects and explicit roster traversal only when native behavior calls for it.
Do not mechanically replace every literal four with five. Inventory dimensions, class families and projectile counts
also contain unrelated fours.

### Recruitment transaction

Validate the offer, availability, capacity, protagonist restrictions and current UI/action state before changing
membership. Commit roster membership and active mapping as one operation, then rebuild dependent caches and selection.
Native MM8 dialogue confirmation records the NPC's hired flag and the roster quest receipt for Join and explicit
Decline, including when capacity or turn-based mode prevents joining. Escaping the offer records neither receipt.
These receipts are separate from occupied membership. Refusal preserves the character record, items and party mapping.
Rehiring restores the same character, not a fresh template. Inn inspection keeps occupied selection unchanged.
Item transfers involving characters outside the active party remain separate work.

Event, dialogue and Inn actions share `MM8RosterActions`. The Inn lists receipt-enabled inactive native records
1 through 49 in eight-card views that scroll one two-character row at a time, and protects the first occupied slot
from dismissal. Its row and confirmation messages carry a generation token so a queued click cannot acquire another
character after scrolling or reopening.
Membership publication remaps recovery, selection history, selected character, runtime party-buff casters, delayed
reactions, portrait effects and queued casts before publishing the new occupied order. Canceled pending scrolls
return to the party cursor. Retained offers open a read-only record through Inspect or a card double click. Stats,
skills, inventory, equipment, awards, conditions and their hints resolve the copied character. Biography text scrolls
inside the native panel. The inspection spellbook shows learned schools and any school containing known spells,
including racial pages. A known spell without a learned school shows an unavailable mana cost.

Inspection validates the retained offer, roster identity, Inn, session and resource generation. Unavailable or
replaced owners refuse further navigation. Generation-tagged controls reject messages from an earlier view.
Inventory movement, item use, skill purchases, casting, quick-spell changes, saves and party selection are blocked
before ordinary action dispatch. Escape closes the book to the record, then returns to the same paused Inn and
clears trailing actions. The original records and held item remain unchanged. All-family, custom, imported-save
and platform acceptance remain open.

Spell hints use the displayed MM8 school, including racial skills, rather than the inherited MM7 page field.
The native spell-popup width is 460 pixels independently of the world viewport, verified against the owned
executable. These shared renderers retain ordinary active-character behavior outside inspection.

The active MM8 spellbook has twelve pages and shows tabs for learned schools. Creation chooses the first learned
school in native order. Later reopening preserves a valid remembered page, including one whose school is no longer
learned. Ordinary page changes require an available tab. Unsupported numeric, unavailable-school and stale-window
requests refuse atomically as a port policy, without copying native undefined state or rejected-message residue.
TAB and Shift+TAB cycle available pages as supported port shortcuts. Single clicks select, the quick-spell button
sets or clears the stored choice without closing the book, and the quick key uses the checked learned-spell accessor.

A retained learned spell can have zero effective school rank under a registered class rule. MM8 quick admission
uses its ordinary Attack fallback in that state. Book admission, target confirmation and final execution refuse
unknown or unavailable learned casts before mana/recovery lookup. This applies to both the quick key and Shift-click.
A pending targeted cast cancels if its school becomes
ineffective. Stored knowledge and quick choices remain intact, and effective item overrides can restore casting.
Spell help uses MM8's effective mastery and shows an unavailable mana cost when no effective school remains.
Explicit scroll, wand and NPC skill overrides, AllMagic and ranged pseudo-spells keep their separate rules.

Native dismissal visits only the 20 party buffs. Personal and racial buff caster metadata stays unchanged;
native/runtime producer conventions are not uniform, and dismissal must not relabel it as an external source.

`MM8WorldSource` distinguishes persistent world owners from occupied UI/target slots. MM8 projectiles and summoned
creatures retain native roster identity, including after their caster leaves the active party. Damage resolves the
retained record; HUD feedback resolves its current occupied slot, if any. MM6/MM7 world sources keep their existing
slot meaning. This role-specific adapter does not redefine all character PIDs or put custom identities in native slots.

`mm8::spellAimOrigin` accepts an occupied zero-based slot only at the MM8 actor-targeted caster boundary.
Its native five-position direction table is independent of `SpriteObject::Create` launch offsets and retained
projectile ownership. Generic Actor PID callers, actor-to-party targets and sibling-title PID semantics remain
unchanged. The caller supplies its selected third/half-height policy before the native integer division.

The save contract must cover this before the first public recruit feature is accepted. A five-character test party
constructed by direct assignment is not evidence that recruitment works.

### Custom recruit and class connections

The owner requires easy additions to the Adventurer's Inn. Build a validated external-definition registration path
into the roster/offer contract from the beginning. Stable namespaced identity, class/asset references, starting-state
policy, availability and hire/dismissal receipts all flow through the same catalogs and save service. Adding a
character of an existing class requires a definition, not edits across event/UI/save code.

Native offer lookup uses `mm8::RecruitCatalog`, which gives each native record a stable identity in the reserved
`mm8` namespace. Custom identity metadata has its own namespace and definition version. Registration validates a
whole batch before publication, and custom entries have no native roster index or dialogue topic binding. All 50
native records remain vanilla-owned. Additional characters require extended title-owned storage and save ownership,
with the five-member active-party limit unchanged. Identity metadata alone does not publish a playable custom offer.

Custom classes and enabled class overlays feed the same trainer, guild, spellbook and promotion queries.
The requested Minotaur option permits Novice through Master Body/Mind/Spirit/Light before promotion, then GM
ceilings at Minotaur Lord. This is mod policy, not native behavior. The
[owning mod specification](mm8-mods-and-custom-characters.md) also requires Fortune's Turn and the other mod ports.

## Spells and abilities

Use a title spell catalog with separate native IDs and semantic effect dispatch. Reuse an MM7 effect only after
checking MM8 targeting, cost/recovery, mastery, resistance, damage and duration behavior. MM8 abilities need the same
ordinary cast transaction as spells, with their own school/page/learnability rules.

Remove the assumption that every castable ability belongs to nine contiguous groups of eleven ordinary spells.
`SpellEnumFunctions`, `Character::bHaveSpell`, spellbook layout, cast queues, projectile IDs and save codecs all
participate. Unused ability slots remain unavailable rather than becoming invented spells.

A single transaction validates caster, target, equipment, learned ability, SP and world restrictions, then spends
resources exactly once and schedules the effect. Cancellation, invalid targets and declined dialogs have no cost.
Retain damage/source provenance so species immunity, reflection, draining and condition rules can be applied at
the correct point without blanket immunity or duplicated hits.

### Event-only cannon projectile

The implemented cannon source path keeps native event spell 136 separate from spellbook dispatch. Its signed32
sprite codec translates native 136 to semantic `SPELL_MM8_CANNONBALL` 118 and reverses that mapping on capture.
Native 118 remains an unused racial slot with opaque sprite provenance. It cannot alias the new semantic identity.
Learned, quick-spell and racial/book range limits remain unchanged.

[MM8CannonRules](../src/Engine/MM8/MM8CannonRules.h) validates copied event inputs without touching the world.
[MM8Cannon](../src/Engine/Spells/MM8Cannon.cpp) validates the selected MM8 world, native-backed empty item and
first matching object descriptor before publishing a shot. Its damage consumers use owned dice and the explicit
`SelectedGog` Fire/sound policy instead of indexing a missing `SpellInfo` row. The
[native rules](mm8-data-and-rules.md#native-event-cannon) distinguish that policy from player-bow behavior.

The script caster PID Sprite 1000 is a sentinel. The deferred area-damage request instead references the actual
projectile slot. When missing object 561 removes the visible projectile, `SpriteObject::Create` skips that slot
while its cannon damage request remains in `attackList`. Queue consumption releases the pin. This retains the
source packet until damage completes without inventing a live object for the caster sentinel or a new save owner.

Active cannon save admission checks the event source, empty target, packet flags, empty item, level byte, effective
mastery, caster ability and first selected 560/561 descriptor. A live 560 also requires a collision consumer.
Descriptor-zero dormant payloads keep their existing lossless retention rules and do not authorize a live effect.
The ordinary session boundary refuses pending attacks before changing save files or backing receipts. A validated
in-flight packet can use the existing retained sprite codec. A pending area-damage queue cannot be serialized.
Actual face input, hidden native-sprite rendering and three-process in-flight continuation pass the
[bounded cannon checkpoint](mm8-status.md#native-event-cannonballs). Original imports and campaign acceptance remain open.

## World and event adaptation

Keep geometry, rendering, pathfinding, actor scheduling and common interaction mechanisms. Decode title wire records
into common runtime objects through explicit title overloads. A matching struct size is only a candidate for reuse.
Validate fields, ranges, references, flags, full byte consumption and the behavior of every field a consumer reads.

An MM8 event dialect owns framing, operands, player selectors, variables and opcode availability. Parse into a common
instruction model only after interpreting that dialect. Add MM8 operations to explicit dispatch, with original-game
behavior and tests. Do not feed unsupported operations into the MM7 default case or silently skip a loaded quest.

The MM8 handler uses the native piecewise decoration-state mapping. NPC-party queries, item-count/removal commands,
special jumps, date timers and animation operations also use explicit title-owned handlers. Their source presence
and executed controls are distinct from complete authored-content coverage. InputString has the owned dialogue path below.

Variable translation owns storage identity. MM8's hundred event-variable IDs address a block of 75 map bytes and
25 decoration bytes. Its final 25 IDs intentionally share decoration storage. The runtime keeps that alias instead
of adding a competing map-variable owner.

### Event and dialogue ownership

MM8 native NPC selection builds a copied event context from the actual NPC, selected topic and current street or
house window. Map, topic slot/event, NPC house and resource/session/conversation generations form the execution
boundary. A detached NPC copy, stale window or arbitrary later step cannot enter the ordinary dispatch path.

Only an active validated dispatch can mint a native NPC continuation receipt. The selected provenance remains
immutable, while the receipt independently records the live state at the yield. Authored topic or house changes
before a prompt therefore remain valid. The concrete branchless-dialogue and indoor entry/exit windows claim their
own private receipts. A claim can be consumed once and is retired on cancellation. Confirmation validates the
receipt before any continuation, destination, placement or map effects. Chained prompts create fresh receipts.
MM8 InputString claims both answer receipts before opening input. Submission retires the unused alternative and
consumes the chosen receipt before resuming. Question text, answers and map/provider/session fences are owned values.
The actual retained NPC body is hidden while the question draws, without clearing its authored reply. Only the same
concrete conversation can receive the resumed reply and updated menu. Chained prompts keep that return scope, while
new conversations, transition windows and map changes retain their new ownership. An older street window cannot
clear a newer window's speaker, portrait or screen. This mechanism does not persist an open dialogue or admit custom
quest bindings.

World persistence owns active and parked map deltas. Map departure, return, respawn, autosave and fresh load must all
use the same captured state. Include faces, decorations, doors, chests, actors, ground items, generated NPC links,
event variables, visit/respawn times and timer state. Keep map names canonical and bound to the title's map catalog.
MM8 map notes need their own decoded/persisted section and automap editing path. Structural inspection accounts for
the additional tail, and the public reference describes note records. It must not be discarded as unused weather data.

## Save architecture

MM8's default-on `gameplay.fix_mm8_remember_save_slots` remembers the highlighted filename separately for Save
and Load during the session. Reopening either menu scrolls its selection into view. A completed save or load
replaces the remembered selections with the active filename. A new game clears the selections.

### Design decision before the first writable slot

Prefer a single native-MM8 snapshot/LOD codec for both reading and writing, following MM7's existing save model.
Decode into detached runtime state, preserve native identities and opaque fields, and serialize the same staged
model back through explicit MM8 wire structs. Do not assume that extending `Party_MM7` in memory is a native MM8 codec.
The roster and active-slot map must be represented in their own verified native layout.

Autonote capacity is another title-owned boundary. Party keeps the legacy 208 bits for the MM7 snapshot's 26-byte
field and the MM6 durable-field adapter. Separate MM8 storage covers note IDs through 300. Event mutations and book
queries dispatch through the roster's title, so detached parties retain their own capacity. MM8 serialization remains
an open owner. Runtime mutation and detached copies do not establish a save round trip.

Turn recovery storage covers five runtime slots. MM7 snapshots still encode exactly four recovery values, and legacy
reconstruction clears the unused fifth slot. MM6 keeps its existing four-member recovery fields.

The port-owned `MM8RosterExtrasSnapshot` is a detached companion for an independently staged base roster. It covers
extended character identity, racial skills and spells, buffs, spellbook state, beacon map filenames and occupied
order. It does not encode the base character records, party globals or a whole session. Applying it validates a
copied roster before publication and leaves the destination unchanged on refusal. It is not a native `party.bin`
and does not choose an EC8 session format or open save admission.

`MM8SaveEnvelope` inspects the native LOD structure while retaining every original byte, including undocumented
party/schedule records, unknown entries and reserved metadata. It checks the fixed entry sizes against the native
writer and refuses duplicate names, overlapping payloads and invalid bounds. Variable replacements, insertion and
explicit optional removal stage a complete archive before publication. Existing metadata, directory/physical order,
unselected payloads, gaps and suffix bytes survive relocation. No-op and equal-size edits retain their exact byte
preservation path. Empty-entry anchors relocate explicitly when a rebuild changes their surrounding payload.
The fresh builder requires all seven real core payloads, sorts new names with ASCII case folding and uses native
32-byte entries with the proven working root name `current`. Its unspecified metadata has a deterministic port-zero
policy. It does not assert that native uninitialized bytes were zero. Default output enforces the original reader's
300-entry limit. Port-session producers explicitly select the 16-bit directory-count bound instead, retaining name,
region, overlap and fixed-owner validation. The session/file layer retains its 64 MiB cap. Structural imports remain
lossless without silently opting into a different output policy. Larger port sessions do not establish native-reader
compatibility. These controls establish container behavior.
Actual MM8 new-game reset now mints an instance-bound native Party backing receipt. Its factory follows the
native suffix clear and initial occupied indexes, retaining the configured header dimensions. Live reset seeds
all vacant inventories and stock leaves, clears discarded maximum-charge/padding bytes, and clears buff handles
without releasing old overlays. Ordinary item and buff resets retain their separate native contracts.
Imported backing and detached constructors cannot mint or replace that new-game receipt.

`MM8FreshSessionCapture` captures the covered first-session state over that receipt. It composes all seven native
owners, all supplied current/parked deltas, current beacon PCXs and an explicit port RNG extension. Capture copies
coordinates and current map state without changing live pose, visit times, map caches, sprite lists or RNG. It
reparses the archive and inspects detached covered owners, required PCX pixels, header/Party calendar agreement,
every original map delta, current-map timestamp and supported actor NPC links. Detached map inspection also stages
actor/sprite/chest item owners and checks raw-base shapes, every indoor door segment and bounded door links.
`MM8StagedSession` owns the validated original packet, all fifty decoded Party records, NPCs, overlays, paused clock,
RNG and map cache, plus the selected raw base/delta. It keeps copied resource bindings and encoded PCX ownership.
Current port-schema coverage checks reject unrepresented nonneutral Party/NPC bytes before returning the stage.
They compare a temporary reset baseline, retaining the original packet without replacing imported bytes.
Name and biography rewrites retain native bytes after their terminating NUL. Coverage preserves only those bounded
text tails after the independently projected prefixes match exactly. Every other unrepresented byte still refuses.
Full live map construction and fresh-process continuation remain separate gates. These functions read explicit
resource providers and perform no save-file IO or live publication.

Imported-origin recapture requires the same Party instance and complete original packet receipt. A Party-only
projection receipt cannot authorize whole-session retention, and an unrelated same-Party envelope is refused.
Current fields, map values, RNG and PCXs update explicit owners while unknown entries and metadata survive.
Only absent previews in the reserved native fifty-by-five filename domain are removed. Pure recapture does not
advance provenance. The outer durable transaction must install a new receipt only after successful publication.

Save previews are an optional native `image.pcx` owner. The live save boundary redraws the current world
viewport at MM8's native 260×160 size before capturing gameplay state. It supplies the same image to ordinary and
recruit-admission checkpoints. Detached fresh capture inserts it, retained capture refreshes it when supplied, and
an absent image input preserves an imported preview. The menu bounds the encoded image and checks native dimensions
before decoding pixels or allocating a texture. Missing, corrupt or unsupported preview images leave an otherwise
valid gameplay slot loadable and never select an older backup merely for its picture. Existing image-free saves
remain compatible and acquire a preview only when ordinarily saved again. Native presentation draws the image at
1:1 scale at (324, 200), ending at y=360 above the action buttons. The native date rectangle (339, 310, 229, 30)
intentionally overlays the image's lower portion. The accepted original executable's save path at
0x45E4F0–0x45E53D and menu routine 0x45F19B establish those dimensions and composition.

Map decode enforces a 64 MiB per-entry source/output policy before allocation. Fixed-capacity inflation checks the
actual output and exact stream consumption, rather than trusting the declared output size and allowing growth.
Raw base and delta count walks bound every vector and nested outdoor model by remaining wire bytes before decode.
The staged session has a separate 64 MiB slot policy. These are port resource limits, not native format maxima.
Copied entity contexts validate populated monster rows, spell consumers, animation roots and role-specific PIDs
before runtime constructors. Character sources use retained identities, while targets use occupied slots.
Current structural/item validation remains separate from broader live geometry, event and resource admission.

Native actor spell bytes translate once into semantic carriers and invert at native serialization. For example,
native Mind Blast 59 is semantic 57. Sprite spell storage is a separate signed32 field. It includes the native
bow/fire-arrow/blaster/cannon/Dragon pseudo-IDs 133 through 137, outside the learned-spell/racial domain.
Unknown dormant sprite IDs retain an explicit raw owner and invalid semantic marker through copies, removal,
map parking and recapture. They cannot alias a valid engine spell, and active unknown spell effects refuse.
MM8 capture retains sprite pool slots and parallel provenance, preserving packed reference identities.
Legacy save formats retain their existing compaction and refuse MM8 opaque spell ownership.

Fresh NPC capture freezes the authored baseline before observing live rows. Domains come from copied authored
records and independently validated additions, never from current values. Canonical names retain their copied
authored bindings. The three native payload words have exact signed runtime owners, independently of group news.
Generated/custom NPC banks and legacy hirelings have no selected MM8 producer and retain explicit neutral-state
refusal. A new generated or custom NPC namespace requires its own declared owner.

The header retains its 100 bytes, with two 20-byte terminated text fields and signed Party time. New unspecified
bytes use an explicit port-zero policy. The independent 40-byte clock retains ten DWORDs. Its runtime bridge
restores simulation time paused and discards prior-process timing. Capture rebases OS/frame fields explicitly.
The 324-byte schedule is a ten-record date-trigger bank plus count, independently of ordinary map timers. Fresh
records retain the native minus-one identity/year defaults over explicit port-zero unspecified bytes. Current
packet capture owns the live bank, including disabled and dormant records and padding. `MM8DateRuntime` supplies
checked registration, first-match enable and one-row-at-a-time due evaluation. MM8 map loading interleaves date
registration with reload callbacks in source order. The bank persists across map changes and saved-session reloads.
Actual new-game reset initializes it separately from detached Party staging. The owned campaign census finds no
date instructions, so live date coverage uses explicit synthetic scripts.

Enabled rows require native callback widths and supported signed32 calendar seconds for both saved timestamps and
current playing time. Disabled raw metadata stays lossless. Restore installs the validated bank before map callbacks.
Native opcode 62 retains the recognized executable's shifted operand reads. MM6/MM7 keep their existing timer paths.

Periodic calendar timers have a separate per-map owner. The existing native MapExtra tail occupies the 24 bytes
carried in `MapWeather_MM7::field_2F4`. Its first eight bytes remain opaque Bits/Ceiling fields. Four little-endian
unsigned low-word firing markers follow at offsets 8, 12, 16 and 20 for year, month, week and day. MM8 indoor and
outdoor locations retain the complete tail. Detached reconstruction stages it before publication, and capture
overlays it after shared weather conversion or indoor weather zeroing. Release clears the inactive owner while
parked native deltas retain their own bytes. No new archive entry or fork schema stores these fields.

Default-on `fix_map_timers` validates markers against last visit with native unsigned-age and strict epoch rules.
Long timers derive their deadline from the retained firing marker. Ordinary daily timers use the next authored
clock time. An advanced long deadline exactly equal to now remains due for the next poll. MM8 registers periodic,
date and reload operations in source order. It publishes a periodic alarm and firing marker before dispatch, and
uses a map lifecycle epoch to stop an old bank after a callback starts leaving or loading a map. No reference to a
bank element survives the callback. The policy is selected when the map bank is registered.

Ordinary year/month/week setup bypasses the daily hook and uses the unborrowed clock. Its first alarm and every
non-daily rearm convert the period through whole seconds, as the original does, at the native C runtime's 53-bit
precision rather than every ambient DirectX precision mode (GF-S24). Validation and the long first setup keep their
integer periods. The opening map's authored daily greeting occurs at 10:00 after ordinary 09:00 creation.

Alternate half-minute countdowns remain a rebuilt RAM bank rather than newly persisted pending alarms. The
correction-disabled branch retains its previous scheduling and still conserves the raw native tail. The global
date bank above remains independent. See [native rules](../src/Engine/MM8/MM8MapTimerRules.cpp),
[dispatch](../src/Engine/Evt/Processor.cpp) and [snapshots](../src/Engine/Snapshots/CompositeSnapshots.cpp).

`ec8rng.bin` is a versioned port extension with explicit MM8 and engine tags, bounded exact-EOF decoding and local
endpoint validation. It holds the fork gameplay generator state, not a native CRT seed. The internal restore
coordinator restores it after map preparation and before callbacks. The title-owned atomic file layer retains the
complete packet receipt. An otherwise framed MM8 RNG owner with a future version refuses compatibility. The Load
menu keeps that slot visible with the required reader, even when an older readable backup exists.

An original `.dod` import initializes the selected gameplay generator to its default state. The native file has
no serialized generator endpoint. The Party clock supplies the calendar and the native clock's elapsed word
supplies the paused simulation time. Prior-process platform timestamps and frame durations are discarded. The
current map's native last-visit time may precede the Party calendar. The first ordinary `.mm8` save writes the live
generator state and captures the current map at the Party calendar. Reloading that slot requires its RNG owner
and restores its saved endpoint before map callbacks.

`ec8session.bin` declares the port producer schema and required extension owners. Version 1 requires the paired
`ec8fork.bin` owner. A packet containing only one of the pair, an unknown schema or unknown required features
refuses staging. Earlier port packets containing neither owner decode with explicitly neutral fork state.
They still require the port RNG entry and full native-owner validation. The next ordinary save writes the
current schema and paired owner. Overwriting that slot keeps the previous bytes as its backup.
Required flag `0x8` pairs the complete `ec8forms.bin` class owner with every retained native/additional identity.
Body coverage precedes class-provider compatibility, and saved refs attach before semantic validation. Retained
capture keeps this owner even after explicit conversion to native forms. Future producer schemas and missing class
content refuse compatibility before an older native-only backup can replace the selected candidate.
Required flag `0x10` pairs `ec8looks.bin` with the complete retained appearance domain. Each current and previous
choice has an exact native face shadow and either explicit native selection or separate versioned appearance/model
references. Both saved body shadows and every retained instance validate before selected art providers are consulted.
The owner attaches after native projection and before semantic owners. Missing or changed required art refuses
compatibility without older-backup substitution. Retained native conversion keeps the owner explicit. Prepared
save/admission receipts also fence these choices and shadows before publication.
Required flag `0x20` declares a port-session envelope with more than 300 directory entries. Its presence must match
the final count, including retained unknown entries. Fresh capture, continuation and roster admission maintain the
declaration. Older readers reject this unknown required capability before loading the session or substituting an
older backup. Packets at or below 300 entries retain their earlier schema bytes.
`ec8fork.bin` stores the three ring claims and per-character legacy Architect trait. Its records bind separate
namespaced instance and definition identities plus a definition version. Copied bindings require every retained
character and reject missing, duplicate or incompatible identities before mutation. Native bindings retain all fifty
original records. Custom bindings cannot replace them, and metadata registration alone creates no live instance.
The native Party capture result includes its fork owner, so standalone capture cannot silently drop these fields.
Version 4 adds the Seer's history of artifacts the party held and sold. It is written only when that history is
nonempty, older readers refuse it as an unknown version, and a native save without the entry loads with no history.
The unported artifact collection ledger, initialization/version fields and legacy generation ledger still require
neutral values. Unknown archive entries remain preserved through retained recapture.

`MM8CharacterRecord` preserves each native 7,464-byte character record, with audited typed access to names,
biography, classes, skills, learned spells, spellbook state and the signed roster receipt. Typed access refuses
unsupported encodings while raw decoding and encoding preserve them. Text edits preserve unused field tails.
`MM8PartyRecord` requires the original 598,132-byte backing and retains all 50 records and unknown party bytes.
Character replacements and active-index updates copy the backing before publication. Raw active indexes/count stay
inspectable even when malformed; semantic access requires compact, unique native indexes and matching count.
Neither record reconstructs a runtime party or initializes a native new game from sparse known offsets.
`MM8PartyHeader` owns the nine current/default scalar fields in the first 44 bytes, retaining its two opaque words.
Current height and eye level are distinct from their native defaults. Detached apply does not change configuration
or claim that arbitrary signed header values are safe for live physics.
The audited scalar fields retain native signedness: experience is signed 64-bit, HP/SP are signed 32-bit, skill
points are unsigned 32-bit and base/bonus levels are signed 16-bit. Wider setter arguments are range-checked before
writing. Recovery is unsigned 16-bit in native consumers. Negative or wider runtime durations refuse capture.

`MM8CharacterResistances` preserves all unsigned16 words and projects ten named storage pairs without signed
narrowing. MM8 EVT writes and runtime getters retain the full 0..65535 range. Magic, Light and Dark bindings establish
storage identity without adding combat behavior. The unnamed native pair stays raw-backed, and native Physical EVT
selectors remain no-ops. Other titles keep their existing signed storage semantics.

The detached `MM8CharacterSnapshot` field groups project progression, biography/receipt, attributes, conditions,
appearance and recovery over the original character backing. Appearance requires explicit MM8 portrait rules rather
than live global title dispatch. Unsupported condition slots, portrait/voice bindings and foreign learned skills or
spells refuse conversion. A separate flag group maps all 512 numeric award bits and 512 player-event bits without
award notification side effects. Checked native bit access preserves adjacent bytes and uses one-based, MSB-first
numbering. Each field group changes only its own bytes.

`MM8CharacterPresentation` owns unsigned expression, elapsed/duration and cached-face fields, plus signed talking
elapsed time and the native frame-table index. Opaque neighboring bytes stay intact. An exact `TalkAnimation` value
seam restores state without init, emotion playback or RNG. Copied bindings connect expressions and native talk heads
to the actual MM8 table. Stable talking states require a nonnegative elapsed value below the head duration.
Dormant frame zero is accepted for non-talking expressions. Unknown or overdue states remain raw-preserved and
refuse runtime projection. Cached face indexes must fit the 56-frame bank.

`MM8CharacterBeacons` owns five 28-byte records and keeps dormant slot bytes with the Character. Map identity uses
the original zero-based Games LOD directory position, resolved through copied, unambiguous MapStats filenames.
It never uses the sorted archive listing or MM7 map-index tables. Native cleanup clears the entire expired slot,
including dormant payload. Set preserves the old opaque word. Preview pixels are separate resources. Explicit
detached mode allows metadata staging, while live policy requires decoded 92 by 68 images bound to a stable character
identity and slot. The resource-taking party projection composes these groups across all fifty records. Pixel archive
read/write and complete live session admission remain separate owners.

Checked coordinate preparation copies the Party before rounding positions halfway away from zero and truncating
all three velocity components toward zero. It includes present beacons of inactive characters, checks finite signed32
range before conversion and leaves live fractional pose, images, selection and RNG unchanged. This is the port's
integer save-boundary policy. The original MM8 writer copies already-integer memory. Standing-facet validation
against the prepared pose remains required before whole-session publication.

MM8's water/lava deadline is signed32 at party offset 0x70C, despite the inherited runtime field name containing
`6FC`. Water advances by 64 ticks and lava by 128, storing the low 32 bits before signed comparison. Negative
rollover deadlines remain valid. MM6/MM7 retain their existing 128-tick intervals. Native indoor standing-face IDs
are plain indexes, while outdoor IDs pack a model/local face reference. Runtime outdoor flattened face indexes need
an explicit map correspondence and cannot be copied directly into that native field.

`MM8CharacterResistances` retains eleven unsigned base words and eleven unsigned bonus words. The runtime bridge
maps only the seven proven Fire, Air, Water, Earth, Spirit, Mind and Body pairs. The other four positions remain
opaque native storage. Values above 32767 refuse projection into the current signed runtime fields, and negative
runtime values refuse capture. This storage adapter does not repair resistance getters or establish racial bonuses.

`MM8CharacterBuffs` retains all 27 native personal buffs. Explicit mapping includes Water Breathing at native slot
23 and the three racial slots, without borrowing party-buff caster identities. Runtime projection requires
nonnegative expiry, mastery 0 through 4 and literal caster zero with zero flags. Hammerhands retains its complete
unsigned overlay word, which its producer uses for spell level. The other 26 slots require zero overlay metadata.
Raw access retains every other encoding. Capture maps only the exact cleared runtime Reset signature to native zero
and the exact cleared expiry sentinel to native expiry zero. Dormant native time-zero payload stays intact. Capture
does not change live expiry or consume the Haste weakness notification. Unknown metadata and partial negative-time
signatures still refuse. The outer session owner controls capture and live admission.

MM8 personal spell and potion producers use a separate native Set helper. It accepts mastery None, writes literal
caster zero and preserves flags. Equality accepts. Earlier expiry refuses in native comparison mode; the default-on
`gameplay.fix_stronger_shorter_buff` also accepts strictly stronger power for MM8 personal and shared party buffs.
MM6 keeps its existing use of that switch, and MM7 keeps its existing comparison behavior. Fifteen buff potions use
mastery None and three times potion strength. The five Haste, Heroism, Bless, Stoneskin and Water Breathing potions
use Master and power five. Shared spell, racial and potion producers retain their separate payloads. Neither a
source nor a target roster identity is encoded into personal caster zero.

MM8 Sparks uses each ray's spread yaw for both launch and physical muzzle translation. MM6/MM7 retain their
centered shared-facing policy. Death Blossom creates seven MM8 fragments and removes the parent, while sibling
titles retain eight. Native actor Haste and Pain Reflection use MM8-specific duration arithmetic, preserving
external caster metadata and stored flags through actual AI windup and completion.

`MM8CharacterUsage` retains seven 32-bit black-potion receipts in native Luck, Speed, Intelligence, Endurance,
Personality, Accuracy and Might order, plus unsigned daily Divine Intervention and Armageddon counters. Runtime
projection requires canonical receipt booleans and counters within the platform's `char` capacity. It does not impose
spell eligibility caps while decoding. Noncanonical receipts and wider counters remain lossless in raw backing.
The Fire Spike counter, neighboring reset-tail bytes and other fields stay untouched. Applying this group neither
consumes a potion nor performs the native active-party daily reset.

`MM8PartyServices` owns five native bounty boards with signed deadlines, catalog-bound targets, killed receipts
and unsigned16 progress words, the arena selection and four victory counters, and the Armageddon timer/skill.
Actor death updates all five matching boards. Native reload clears arena selection and the active Armageddon timer
before callbacks, retaining victory counts and skill. The fork impulse budget is derived and resets to zero.
These reload effects do not discard the
retained original packet.

`MM8BountyRules` decodes the original NPC topic, target exclusions, reward, award and town-hall operands.
The NPC topic shares the first board. The five town-hall services address their own physical rows and draw from
the populated selected monster table. Town-hall generation draws progress before its target. NPC generation
preserves progress. Matching deaths set killed receipts without decrementing that word.
Expiry is strict, so a claim at the exact deadline remains valid. Replacement deadlines
use the next native month. Claims clear the target and killed receipt once, preserve progress, award occupied
characters and retain unsigned32 wrap for both gold and the party's bounty reward total.

The supplied town-hall house commands have no direct face or decoration bindings in the original base maps.
Their functions contain no timer/map callback headers. There are no local `ChangeEvent` instructions targeting
those functions or NPC relocations to those houses. Scripted NPC topics use the separate global bank, which contains no
town-hall house command. These are base-content binding facts. The five board owners and compatibility service
code remain independent of those bindings.

The MM8 Arena uses its authored transport and Arena Master topic, independently of MM7's NPC topic numbers and
monster catalog. `MM8ArenaRules` reads native candidate exclusions, placement and tier operands from the selected
executable. Fight preparation checks all candidate resources and actor capacity before drawing on a copied gameplay
random endpoint. The completed actor bank and random state publish together. Victory settles once per visit, wraps
the native byte counter and awards only occupied retained characters, including additional character instances.
Inactive bodies and native roster identities are preserved. Native prize multiplication and gold addition retain
unsigned 32-bit wrap without hireling modifiers. Durable saves remain refused inside the Arena.

Required recruit definitions have a distinct session compatibility refusal. A structurally decoded additional-body
owner whose provider, instance or definition version is unavailable cannot silently fall back to an older native-only
backup. Malformed wire and cross-owner corruption retain read-only valid-backup recovery. Neither refusal nor
recovery rewrites the selected files or publishes a partial live session.

The detached class-form catalog owns selected native rules and registered definitions independently of character
storage. Engine initialization supplies selected native class/combat/cap rules and loaded class text explicitly. The
session resource bundle deep-copies that catalog, including across empty and populated recruit-manifest paths. Native
shadow bytes remain exact native class IDs, while registered identity is a separate namespaced value.
Class artifact eligibility, appearance shape, resistance getter sentinels, incoming high-resistance behavior and primary
attack mode are distinct policies. Native getter sentinel65000 does not universally imply damage immunity.

`MM8ClassFormState` supplies an independent bounded class-binding codec with complete retained-instance coverage
when present. The native/custom identity distinction and exact form version survive manifest order changes.
Whole-session capture/staging pairs its required producer feature with complete class attachment before semantic
publication. The shared checked character serialization view validates both class and appearance owners before
clearing their copied references for native leaf capture.

`MM8Currency` interprets carried and bank balances as native unsigned 32-bit words while preserving the shared
signed storage layout. Native setters retain all bits, addition wraps and generic TakeGold saturates to zero.
EVT Compare instead compares signed word interpretations; EVT Subtract uses unsigned affordability and leaves
insufficient balances unchanged. Bank decimal input accumulates modulo 2^32, rejects only zero and transfers the
unsigned minimum with a wrapping destination. Native gold items, funds text, service affordability and detached
session projection use the same complete word domain. The gold HUD shifts its text anchor left only when needed
to fit before the compass. Funds hover uses the native viewport boundary and wide decimal formatting without
changing localization or legacy title formatting. MM8 registration flags do not enable legacy follower fees.
MM6 and MM7 retain their signed parameter conversion and clamp policy.

MM8 RandomGold takes one 15-bit sample from the selected portable gameplay random endpoint, then applies the native
signed-divisor remainder rule. Compare uses signed -1 without drawing; Add treats a zero divisor as one. Set and
Subtract refuse the native divide-by-zero edge before drawing. These instructions are covered by synthetic fixtures;
the original campaign event census contains none. The saved portable RNG endpoint remains the source of randomness.

`MM8PartyGlobals` covers the audited clock, position, economy/counters, quest bits, 300 autonotes and 11 venue results.
Raw access retains native signedness, unused venue bytes and autonote padding. The runtime bridge checks exact
representation before applying the group and derives calendar caches with MM8's epoch. Its strict integer-position
policy is a partial-projection constraint. The outer capture preparation applies the explicit copied-coordinate policy.

`MM8PartyFieldProjection` composes these groups into an owned, detached party containing all 50 records and the
occupied order. Capture visits inactive records too, updates copied original backing and publishes no partial output
on refusal. Native capture requires exactly the original 50 records. Future custom records need explicit extended
ownership and persistence. The field-group composition remains separate from the outer session codec, provenance
and atomic file transaction.
It neither fabricates native new-game backing nor selects a profile or grants preview save/load admission.

Native character inventory stores 138 item records, but the ordinary MM8 allocator scans 126. Raw access retains
all records, the 126 grid cells and 16 equipment links. The extra records cannot be declared unused or zeroed.
`MM8ItemSnapshot` projects only audited scalar fields for nonempty items using an explicit MM8 definition binding.
Potion/gold union meanings follow the supplied item type. The MM7 numeric item ranges are not an MM8 contract.
Item-owned native backing follows copies and retains body, owner and padding bytes without assigning them MM7
lich-jar or reroll meanings. Legacy MM7 item snapshots refuse this backing rather than discard it.

The item field bridge preserves signed charges and expiration, checks standard/special enchantment encodings and
requires matching native/runtime definition IDs. Inventory placement and removal belong to the graph adapter.
Explicit world-leaf dispatch also preserves raw null records and signed random markers without positive definition
lookup. Their non-ID/MAX bytes remain opaque. A separate default-null role accepts only a completely neutral,
raw-absent item. Unbacked positive items refuse capture.

Pure generated-item finalization has its own zero-initialized native backing, matching the native generator's full
36-byte initialization. Generated-ID overrides encode the old union meaning before changing the native ID and
decoding the new definition. This preserves union bits across gold/potion/template changes. Each producer supplies
its audited initialization policy. Live generation finalizes native backing at one return point without extra
random draws. Artifact selection overlays its current seed and leaves an unavailable result unchanged. Native
by-ID insertion writes into the first vacant physical owner's retained seed, without InitSpecial. Existing-value
roster grid insertion applies the separate, nonrandom InitSpecial operation before placement.

`MM8InventorySnapshot` stages all 138 physical records using owned MM8 definition types and footprints. The
14-by-9 grid and sixteen equipment links can refer to validated extra records. A positive unlinked extra has an
explicit retained reserve owner without an invented visible cell. Ordinary nonempty orphans and conflicting links
still refuse. Empty backing, current reset metadata and raw bytes follow ordinary and extra items through mutation,
transfer and capture. The allocator remains limited to records 0–125, independently of retained capacity. Native
GOG 1.0 allocates at `0x492BEF` with bound 126 and scans 138 records at `0x448597` and `0x48EDD0`. This does not
establish complete original-save import acceptance.

Native grid insertion and simple unequip preserve the previous body byte. Equipment assigns its slot, while a
paperdoll swap clears the departing item's body byte. The graph adapter retains grid body bytes verbatim and checks
equipped slots. Existing equipment is not filtered by class eligibility.

The generic `Inventory` accepts matching explicit item geometry and caches placed footprints for later geometry and
removal. Detached MM8 placement supports its complete native table range without borrowing a global MM7 table or
adding a second inventory store. Legacy restore wrappers retain their title assumptions and table-free equipment path.
Item-owned native backing follows source-backed moves and transfers. Empty runtime records also retain native backing,
so vacating preserves the current maximum charges and padding even after an intervening charge change.

Native reset retains bytes 25 and 27. Ordinary removal applies that reset to the vacated record. Explicit inventory
clear preflights every represented record, then resets its backing, including already-empty slots. Unchanged capture
preserves empty opaque bytes verbatim. Inventory clear resets all 138 represented physical records, including
unlinked extra items, while preserving the native maximum-charge and padding bytes. It does not reset other
character fields. Item reset also retains those current bytes on cursor,
actor and stock owners carrying MM8 backing. Raw-absent items retain their inherited value-reset behavior.

The party field projection applies and captures these supported inventories for every native record, including
inactive characters. A late inactive inventory refusal prevents publication of the entire captured party.

`MM8ChestSnapshot` owns all 140 physical chest records, including unplaced concrete items, random markers and raw
null seeds. It preserves physical indexes, body/owner/padding bytes and the unused matrix tail. Linked grid cells
must regenerate exactly. Explicit chest geometry is supplied by the MM8 caller. All eight native chest types use
9 by 9 item grids, while records beyond those cells remain meaningful stash owners. Unsupported graph states
refuse before publication instead of invoking legacy repair or generation.

The original chest screen draws its 460 by 344 chest image at `(8,23)`, with unscaled 32-pixel inventory cells.
MM8-Rel.exe's draw routine at `0x4205AF` adds the top bar, left strip and 172 by 368 right panel, then places the
framed chest icon at `(521,38)`. The constructor at `0x4D33EB` places the localized Close button at `(514,310)`.
The ordinary party portraits and status bar remain below the panel. Cursor images and item input use native pixels.
The optional Fortune reroll button occupies spare space in the right panel and leaves the native inventory grid unchanged.

Explicit MM8 actor and sprite snapshots use the same leaf dispatcher. Context-taking indoor/outdoor delta overloads
stage their actor, sprite and chest owners together, retaining MM8 extra actor buffs and wire sprite identifiers.
Late item, geometry or extra-buff refusals leave the current owners untouched. This is item-owner preflight, not
whole-map rollback or session admission. Live MM8 indoor/outdoor loading and RAM map parking use these explicit
contexts. The native indoor caller then resolves item sprite and object-description IDs, skipping missile and
removed records. Pure entity codecs retain supplied wire IDs and do not perform this live graphics fixup.

Live item producers use distinct operations for generated overrides, source NUMBER-only transforms, reset-and-ID
writes and retained null destinations. Hero skill grants and reagents, roster items, script rewards, guild/shop
stock, actor loot and alchemy use those owners. Native artifact generation uses MM8's own ledger. Alchemy stages
inventory and cursor changes before publication. A full backpack discards the returned bottle from an MM8 mix, as the
native by-ID insertion failure does, without inventing a cursor fallback.

New empty local owners use the explicit default-null representation. This is a fork initialization policy, not proof
that native stack-local reset initializes every byte. Backed storage retains its actual null seed. No operation
admits an arbitrary unbacked positive item. Native reset, gold generation, artifact overlay, generated zeroing and
InitSpecial retain their distinct byte-write contracts.

MM8 post-generation also follows its source owner. Maps fill unset potion power, then apply InitSpecial, without
initializing wands. Chests apply InitSpecial before initializing zero-charge wands. Carried monster loot fills potion
or wand state first, then applies InitSpecial. Scripted Add initializes wand charges without a potion roll or
InitSpecial. Monster potion power uses one random draw with results 2, 4, 6 or 8. Native wand producers retain full 32-bit
charges and store their low byte as the maximum. InitSpecial sign-extends its signed-byte template strength.

The detached party continuation group owns audited motion fields, the 43-byte artifact ledger, regeneration time,
shop bans and event timestamps over original native backing. The remaining 25 bytes after the artifact ledger stay
opaque. Ban row zero retains its native backing. Saved standing-facet bits remain inert because the original world
builder discards that contact history after loading. Runtime contact seeds are rebuilt for the map kind before
callbacks and never dereference the saved geometry index.
Runtime velocity projection requires exact signed-integer coordinates. Time guards use MM8 epoch 1172 and check the
fork's rounded five-minute regeneration count before narrowing it. Unsupported runtime fields refuse atomically.

Native Arcomage match totals occupy signed32 words at Party offsets `0x890` and `0x894`, separately from the
venue-win bytes. Native win/loss handlers increment and cap them at one million, and awards 36/37 display them.
The raw scalar owner retains every signed32 bit pattern. The runtime bridge admits the ordinary zero-to-one-million
domain, with both totals captured and restored alongside the existing venue ledger.

The detached NPC owner retains all 551 native 76-byte records and 51 unsigned group words. Loading rows 1 through
550 binds names from copied MM8 canonical data regardless of the saved pointer words. Those words remain intact
on capture. Explicit native ID catalogs bind portraits, houses, professions, greetings, event topics and news groups.
Selected nonempty news rows also bind future group values before any group uses them. Those definitions are copied
at startup; later live group or table edits never enlarge the frozen domain.
Reputation and the daily-reset ability-use field retain signed 32-bit values. Sex and joining fields require the
supported boolean encodings. The ability-use field in row zero also participates in the native daily reset.
The payload words at offsets 0x0C, 0x24 and 0x48 have independent signed runtime storage and retain every native
bit pattern through capture. They do not borrow MM6 fame/news behavior or alias the separate group bank.
Exact restored values are checked before native map callbacks, whose authored group-news changes remain valid.
This complete fixed-NPC projection does not establish original-save import compatibility or convert through the
MM7 501-row owner. See [NPC fields](../src/Engine/Snapshots/MM8NpcState.cpp).

All twenty party-buff fields now have explicit native key bindings. Their caster byte uses the retained native
roster record plus one, with zero external. MM8 runtime party buffs use the corresponding zero-based retained
roster identity and keep external sources separate. Compaction does not retarget surviving sources. Dismissal
resets the departing caster's active effects and retains inactive metadata. Personal-buff conventions stay separate.
Native capture refuses custom sources without their own extended persistence rather than reusing a native byte.

The overlay owner retains all 50 records and both tail words in the native 1,008-byte payload. Record Reset keeps
the leading opaque word and both list tails, while allocation clears the chosen leading word and sets redraw.
Explicit buff release also sets redraw. Expiry clears only the buff's overlay word, without releasing a record.
Overlay PIDs remain packed target metadata, independently of character world-source identity. Active record table
indexes use explicit MM8 catalog bounds, while inactive payloads remain opaque. Staging never calls Reset on a
copied native handle. Complete session publication must validate the surrounding resource and reference owners.

Travel visibility changes bit zero of the referenced record's control word at offset 0x0E. It does not change
script decoration variables. An absent handle performs no write, and typed party/travel references require the
owned native bank. Generic buff words have role-specific meanings. Hammerhands stores spell level there, so high
metadata words remain representable and reset without following an out-of-bank reference. This avoids copying the
native out-of-bounds release into unrelated memory. The personal-buff bridge retains Hammerhands metadata directly.

Ordinary native casts also retain their metadata classes. Wizard Eye, Feather Fall and Detect Life store the
caster's roster index plus one in POWER, with external caster metadata and zero overlay. Fourteen other ordinary
party effects store that value in OVERLAY, keeping their effect power and external caster metadata. These are
separate from Fly, Immolation and Water Walk's member-source caster field. Composite spell producers have their
own contracts and do not inherit this ordinary-cast classification automatically.

Hour of Power's composite producer independently writes the retained native caster index plus one into Heroism,
Shield, Stoneskin and Haste's overlay words. Their separate caster byte remains native zero (runtime absent source).
Bless remains personal with zero overlay/caster/flags. Bless, Heroism, Stoneskin and Haste store queued rank plus
five as power; Shield stores zero. Weakness on any occupied member suppresses the entire Haste application while
the other four effects still apply. The existing expiry replacement rules remain in force on reapplication.
The owned native contract is `MM8-Rel.exe` `0x42C664..0x42C83E`, with the separate buff writer at `0x4571F2`.
Actual-book and fresh-process controls pass for noncontiguous retained casters, Weakness and paid weaker reapplication.

Boon of the Elves independently writes the caster's retained identity plus one into Feather Fall, Wizard Eye
and Torchlight's overlay words. Feather Fall and Wizard Eye therefore use a typed overlay source for this
producer despite their ordinary power-source role. Their positive-expiry, zero-power Expert records retain
external caster metadata and either supported boolean flag. Additional-character saves carry the existing stable
identity receipt in `ec8chars.bin`, with no schema change. Restore validates that receipt before publishing the
party and refuses ambiguous power and overlay sources. This exception does not widen physical overlay handles
beyond the existing fifty-record bank.

Day of Protection retains its source word on all eight produced party effects, independently of the external
caster byte. Its Master and Grandmaster forms use the same retained source mapping as other composite producers.
The shared unused-power-zero policy for Feather Fall and Wizard Eye remains explicit, differing from the original
rank-plus-five auxiliary power. Those two auxiliary Master/Grandmaster records use validated extended source
receipts in additional-character saves. Ordinary power-source casts and physical overlay bounds stay separate.

Native Fly and Dragon Flight share their flag-preserving cast path. Their power is zero at Grandmaster and one
below it. MM8 mana drain multiplies the full unsigned power word by the interval count and retains the low 32 bits
before subtraction. Only a negative result clears flight. A Grandmaster cast does not manufacture the separate
flag that bypasses the caster's mana check for lift. Water Walk sets that flag at Grandmaster and retains it on a
later lower-mastery cast, including when buff replacement is refused. MM6/MM7 keep their existing behavior.

The native guild bank has twelve physical rows of twelve items for each guild house. Native restocking generates
all 144 records in row order, while ordinary school selection exposes only the first nine rows. The remaining rows
are generated storage, not empty padding or three additional semantic schools. The runtime owns all twelve physical
rows and generates 144 records with the native per-house limit. Ordinary school selection still exposes nine rows.
The detached party field projection owns the cursor, normal and special stock for houses 1 through 52, all guild
records for houses 139 through 172 and their refresh deadlines. Loading this group never refreshes it. Native shop
row zero and its clock remain in original backing, and no independent house 53 owner is invented over native aliases.
All captured stock and cursor values require current item-owned backing, including null records.
Runtime deadline conversion checks both the timestamp and its difference from staged playing time before arithmetic.
Raw inspection retains all signed 64-bit clock values. Unsupported runtime values refuse before publication.

Fork-only state such as gameplay RNG belongs in versioned extra LOD entries only after validating that the native
reader tolerates them and the fork restores them at the right admission point. Prove behavior when a native game
re-saves and drops those extensions. Required fork-only state must never disappear silently.

This one-codec approach avoids building both an importer and a parallel custom session format. Choose a separate
EC8 container only if whole-session native representation or extension compatibility cannot be made reliable.
Record the evidence for that fallback before committing to it. Native compatibility is unproven until real private
fixtures decode, round-trip and continue. Never overwrite an owner's original native save during import or testing.

Before coding the writer, document owners, versions, optional extensions, unknown-field retention, migration/refusal
policy and ordinary-save restrictions. Avoid MM6's succession of first-map-only save versions by designing whole-session
ownership from the start. Unsupported gameplay states remain unavailable before they can produce incomplete saves.

### State ownership ledger

| Owner | Required capture and restore invariant |
| --- | --- |
| Character roster | Every character's progression, items, conditions, buffs, beacons, identity, biography and roster receipt survive inactive periods. |
| Party mapping | Occupied order, active selection, protagonist, recruitment and availability agree with roster records. |
| Party globals | Economy, quest/award/autonote state, clocks, buffs, travel, deaths, bounties and relevant counters agree. |
| World | Current map plus all changed parked maps, timers and persistent interactions restore together. |
| NPCs and shops | Authored/generated identities, topics, stock, bans, refresh times and guild inventories remain consistent. |
| Random state | Gameplay RNG resumes at a defined admission point after native map setup and before gameplay scripts. |
| Pending effects | A save either represents projectiles/effects fully or refuses the operation before modifying a slot. |
| Presentation state | Necessary identity and previews persist. Transient windows are rebuilt under an explicit policy. |

Stage a load into detached ownership, validate cross-references and allocate required resources before publication.
A rejected load leaves the running game unchanged. Normal map reconstruction currently publishes shared world owners and can fall back to authored deltas on failure.
It is not a detached load validator. Bounded decoding and consumed entity-reference checks precede staging.
The internal MM8 restore path constructs the selected saved indoor or outdoor base/delta directly, without loader
fallback, respawn, chest generation, item rearrangement or actor reinitialization. Detached geometry checks cover
consumed links and the current outdoor tile bank. The current map's saved actor animation roots and EVT chest
references validate before Party publication. Matching local/global date-opcode absence remains required.
Derived door geometry, decoration bindings, graphics and audio are rebuilt while saved entity payloads and flags
remain authoritative. Gameplay RNG restores immediately before reload/timer callbacks, with the clock paused.
Imported whole-packet backing arms only after world preparation and callbacks succeed.

The title-locked source helper uses this route with an explicitly selected native profile. No-profile and installed
previews retain RAM-only save/load refusal.
A detached refusal preserves live owners. A failure after publication abandons to Main Menu with timers paused,
input queues and world windows cleared, and no imported capture receipt. This is quarantine, with no rollback to a previous live world.
Complete native imports, broader resource/physics admission and full campaign compatibility remain separate gates.
Round-trip tests include unrecognized native bytes where the importer retains them.

### Reuse disk transactions without merging title policies

`Engine/AtomicSaveFile` now supplies the shared bounded byte transaction, with explicit suffix/size policy and a
complete content validator. MM7's wrapper keeps its startup profile guard, `.mm7` policy, backup selection, fault
seams and uncertain-commit behavior. MM6 retains its separate wrapper and policy. MM8's title wrapper owns profile
admission, schema, recovery and user messages.

MM8's internal `SessionFile` wrapper uses explicit MM8 title, `.mm8`/64MiB policy and complete detached session
validation for proposed, prior and readback bytes. Read-only primary/backup selection returns a session that owns
its bytes independently of the file buffer and resource arguments. Content refusals preserve files. Allocation,
process and IO errors propagate. Separate-process indoor/outdoor controls exercise this wrapper and live restore,
including pre-rename preservation, backup selection and publication failure quarantine. Explicit source profiles
route manual, quick and transition autosaves through `MM8SessionPersistence`. The no-profile preview remains RAM-only.

MM6 and MM7 currently differ in backup admission and load fallback. Preserve both through tests. Do not replace them
with a common recovery policy just to share the writer. Read/list operations never silently repair an original save.
Use the existing fault-injection pattern for partial writes, readback failure, rename and directory synchronization.

An Engine-owned, immovable `MM8SessionResourceBundle` freezes authored contexts after table initialization. Its
view retains copied archive bytes, inventory definitions, NPC baseline/domains, entity and presentation bindings.
An optional copied fork context pins supported native-compatible additional-character definitions and body bindings.
Capture never re-derives an NPC baseline from live edits. Named definitions from the selected MM8 house provider,
including residences without a service type or an initial occupant, join the copied NPC location domain. Nonempty
selected static greeting and event-label rows supply additional explicit IDs before play, including quest assignments
unused by the initial NPC table. Event labels use raw topic indices. Question/message text alone does not define a
topic. Empty/default provider tables refuse. Later live NPC, static-text or caller-domain edits cannot expand the
frozen copied context, and unbound names, portraits, professions and unsupported fields still refuse.

The source helper enables disk persistence only with explicit `--user-path`. Startup validates the MM8 title marker,
configuration/log paths and save directory before configuration writes, rejects foreign-title state and requires
profile and game-data directories to be disjoint. A missing, unreadable or wrong-type profile folder, configuration
file, logs folder or saves folder refuses startup with a message naming the path and the platform error, and so does
a configuration file that doesn't parse. Save, load and the configuration write at exit check the same endpoints
again. An endpoint removed, replaced or made unreadable during a session refuses saving and loading with a status
line naming it, or a Main Menu refusal for Load, and leaves the configuration unsaved. No refusal deletes, moves or
rewrites the player's files. Save/Load uses the native ten-row layout. A save requires a settled
action boundary and refuses the native MM8 Arena in every mode, including autosave. Leaving the Arena writes no
autosave and shows no message, as `0x45E447` in the original returns before writing anything. RAM map parking remains
independent of durable-save success.

A save allocates its staged packet and next instance-bound receipt before atomic IO. Receipt publication performs
no allocation and follows confirmed writes. A missing or incomplete imported receipt refuses rather than using new
game backing. Restore retires all world windows before replacing Party/NPC owners and updates selected-slot
metadata only after callbacks and restore completion.
The restored MM8 world retires its one-map loading-policy flag after geometry and carried-sprite validation,
before callbacks. Failed preflight retains the prior flags and pending operations. A post-publication failure
clears transaction/UI authority and returns to Main Menu rather than exposing a partial playable world.

Manual, quick and transition autosaves share the MM8 capture/validate/commit route.
`gameplay.fix_mm8_original_save_import` defaults on and admits original `.dod` files from the MM8 profile's
`saves` folder through the Load menu. The import uses Party playing time, permits an earlier valid current-map
visit stamp, and starts the selected gameplay RNG from its default state. NPC names resolve through the authored
table. Import metadata records the native origin of retained transient bytes. The original slot is read-only
and appears only in Load. Continuation writes a separately named `.mm8` slot through Save. A recovery from a
valid backup can also be saved to a new slot while the backup and quarantined original remain available for review.

Original Party records preserve the standing-facet word at offset `0x704` through continuation saves. The live contact
is rebuilt for the loaded map, matching the native reset at `0x4641FB`.

Original map import clears out-of-width spell caster and target words on ordinary ground items. It retains all
other decoded delta bytes and still validates every consumed PID, including projectiles and actor attachments.

A migrated `.mm8` slot with native import metadata still requires its producer schema. If an external re-save
drops every port entry, the resulting native-shaped file cannot resume as a `.mm8` slot. A compatible `.dod`
can enter through native import with default gameplay RNG and neutral fork state. Native bytes cannot restore
the lost fork state. Keep the complete port slot when opening a separate copy in the original game.
Profile isolation is enforced at startup and slot admission, not only by using a different extension.

## Presentation and media

MM8's default-on `gameplay.fix_mm8_minimap_centering` shifts the world minimap and party arrow six pixels left
to center them in the frame. The click region already straddles the frame center. With
`gameplay.fix_mm8_minimap_hint_center` enabled, building hints use the current drawing center.

Share widget/input behavior, rendering and equipment hit maps. Use a title layout descriptor for geometry, resources,
slot positions and navigation. MM8-specific screens such as recruitment and the inn can be dedicated views over the
same services. Do not squeeze five portraits into the MM7 positions without auditing all related controls.

Portrait/voice identity belongs to the character. Slot-dependent image arrays are caches that must be invalidated on
membership changes. Paperdolls need species/body bindings, equipment anchors and restrictions. Existing MM6 human and
MM7 human/dwarf art paths are not proof of MM8 Dragon, Minotaur, Troll, Vampire or Lich behavior.

The native MM8 paperdoll path reads its face/image bindings and body positions from the owned executable. Equipment
layers use native picture identities, model fits, free and occupied arm poses, finger layers and weapon grip anchors.
Offhand weapons rotate counterclockwise with the same transformed image used for hit testing. Jewelry uses native
rectangular hit areas. The renderer reads the selected character directly rather than indexing a four-member cache.
MM8 character tabs use its localized artwork and geometry.

The native archives supply body layers for 28 of the 30 accepted face IDs. The remaining rows keep their identities
and inventory, show an explicit unavailable-paperdoll label, and expose equipped items as bounded thumbnails in
32-pixel clickable cells on a neutral panel. Decorative room weapons cannot be mistaken for those owned items.
They do not borrow an earlier face; missing portrait images retain an explicit missing-art indicator. The MM8
magnifier uses palette-index-zero transparency. The missing-art indicator uses its cyan color key. Native choices
retain this backend. Exact registered choices use their selected model's projected layers.

Layer roles and fitting coordinates are independently implemented against GrayFace's pinned public
[MM8 PaperDol table](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Misc/Paper%20Doll/mm8/PaperDol.txt)
and [PaperDoll module reference](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Scripts/Modules/PaperDoll.lua).
No original images or private asset inventory are included in source.

Registered-model scenes share semantic equipment roles with the native renderer and contract producer. A scene
resolves exact appearance/model versions against a copied immutable catalog, independently of the native wire face
shadow. It selects arm poses, preserves draw order and retains the physical inventory owner on every fitted image
or explicitly declared thumbnail. Missing fits, unsupported roles, duplicate owners and impossible hands refuse.
Every displayed equipped owner needs an active layer in the selected pose. A visible fit in another pose cannot
authorize hiding the current item. Jewelry fits validate in the body view and acquire their displayed layers in the
detail view.

Scene picking uses logical canvas coordinates and the same decoded images and declared fallbacks as its recipe.
It clips to that canvas, selects topmost equipped alpha above zero, and honors explicit rectangular or thumbnail
targets. Decorative body layers acquire no item ownership. Scene validation governs renderability. Class and
artifact eligibility remain gameplay-owned.

Registered scenes project uniformly into the native figure canvas, with rounded pixel bounds and nearest pixel-center
sampling. Projection clips before allocation and retains visible required poses and equipped owners inside the figure
viewport. Explicit inventory thumbnails preserve proportions and their declared rectangular targets. Live drawing
and picking borrow the same owned projected pixels. Stale selections, equipment or provider generations refuse
picking until preparation publishes a matching frame. Registered pixels never enter the global native equipment hit map.

The graphics cache keys exact provider generation, appearance/model versions, native shadow, equipment owners and
detail state. Texture release retains owned CPU pixels for renderer recreation. Shutdown resets the cache before
renderer teardown. HUD portraits resolve the selected registered frame with native animation timing, while native
slot caches and death markers keep their existing ownership.

Registered equipment eligibility follows the selected model's exact semantic fits rather than the native face
shadow. Class artifact restrictions and learned-skill requirements remain separate. Ordinary paperdoll equip, swap
and removal first stage a copied inventory and validate the final body and detail projections. A clipped free-arm
pose or hidden jewelry fit can refuse the change before any live item moves. The existing hand placement and
displacement rules remain in force. Registered detail rings use the clicked equipped owner or a proposed ring's
projected target in an empty slot, rather than the native fixed ring rectangles. Both drawing and admission use the
same mandatory native-icon callback for explicit thumbnails.

The selected-profile pack loader reads appearance files alongside classes, promotions and recruits. It requests
contracts from the selected native renderer and returns one fully owned candidate before live publication. Missing
appearance files keep native-only behavior. Invalid present files or competing supplied providers refuse the pack.

Creation's face arrows cycle native starting faces followed by registered appearances in stable identity order.
Profiles with registered art also offer explicit native starting classes alongside opted-in registered forms.
Registered art pins an explicit class, preserves chosen stats/skills when the appearance changes, and retains the
existing native voice. This permits the two empty native face shadows without looking up nonexistent voice rows.
The linked native class choice remains available for native appearances. On a native appearance the class arrows
step through every native starting class in face order, each followed by the forms that share its native class, and
a class of another race moves to that race's first native face. Class changes and Clear reset creation defaults. A candidate character, both equipment views and owned portrait/background/body images stage before a
creation appearance is published. Window, resource and session fences reject stale queued choices.

Creation uses the native creation font, full-size left portrait slot, separate portrait/voice rows, two-column skill
slots and grouped Clear/Cancel/OK buttons. Stat values and bonus points center in their native fields, beside
matching clickable image buttons. Skill names wrap and center each line within their 100-pixel columns, preserving
complete labels such as Body Building in both available and selected slots. The independent class selector stays
inside the class field. Native constructor
rectangles come from `MM8-Rel.exe` `0x4C7A10..0x4C9095`, corroborated by the original
[reference card](https://mocagh.org/nwc/mm8-refcard.pdf#page=2). Voice arrows cycle the 24 starting voices matching
the selected face sex. Default restores the voice retained when that appearance was selected. Voice input previews
the native selection reaction without changing the class, body, attributes or learned skills.

Creation temporarily selects a native 640×480 render canvas. Artwork, text, clipping and mouse conversion use that
same canvas, independently of configured internal resolution or disabled filtering. The renderer scales it into
the window with its aspect ratio preserved. A scope guard restores the previous render override on cancellation,
completion or unwinding, without changing video settings. This applies to MM8 creation rather than gameplay.

Creation owns its right-click help. Stat labels and values resolve attributes on the single protagonist, the class
field describes the selected native or registered form, and skill descriptions follow the current page and selected
slots. Empty skill slots and stale window resources produce no help. Popup drawing flushes the creation text before
changing the clip and flushes the bounded description before restoring it.

The cached native sex follows the selected face shadow, independently of a registered appearance's retained voice.
The two empty native shadows use the native male fallback without indexing a missing voice row. This agrees with
native save admission and staged reload. A registered female face can retain an earlier male voice, choose a
female voice through either arrow and restore the earlier voice through Default without changing its body cache.

Creation fits the registered bare pose and free arms into its full-height body panel, using the declared creation
background and first portrait frame. Its drawing clip extends through the complete figure canvas, while inventory
picking retains the shorter native viewport. Inn cards use the retained registered bust. Its selected preview draws
the equipped paperdoll from a read-only character copy, independent of the last inspection's jewelry tab.
Native Inn resource names are one-based even though stored face IDs are zero-based, matching the original face
increment at `MM8-Rel.exe` `0x4CAC8B..0x4CAC99`.

The native Inn roster panel starts at `(0,23)`. Its 63-by-73 portraits occupy two columns at x32 and x97, with
75-pixel row spacing from y46. Native animated selection frames surround the selected card. The equipped figure
uses the character-screen viewport on the right, with Hire and Exit at their native lower anchors. The abbreviated
summary starts at `(192,47)`, pairs combat and resource fields in two columns and places biography text beneath it.
Inspect, dismissal and configured-recruit admission remain bounded extensions below the summary, using the same
stable roster identities as the native actions.

Saved-world admission validates both rendered equipment views for every retained registered body, including inactive
roster members. The selected live catalog and native item meanings must match. Save checks run before capture or
file writes. Read admission runs after structural staging and outside corruption recovery, so an unusable required
model raises a compatibility refusal instead of selecting an older native-only backup. Direct restore repeats the
check before publishing any live world state.

Ordinary appearance files now pass separate-process creation, manual save, reload, equipment pickup/re-equip,
quicksave and retained reload. Exact identities, wounds and opaque item bytes survive. Missing or changed providers,
a clipped holding arm and an offscreen detail-ring fit refuse without changing saves or publishing the candidate.
A hidden OpenGL process captures the retained inventory without replacing its loaded model. Existing-character
model changes, custom-recruit model selection and complete per-item visual acceptance remain open.

The MM8 skill screen decodes its four ordered groups from the selected native executable. They cover 38 visible
skills from the 39-skill catalog. The three racial abilities belong to Magic and Regeneration belongs to Miscellaneous.
Stealing remains absent from the native screen groups. MM6 and MM7 retain their existing group lists.

Rank purchases use the native cap of 60, charge the next stored rank and preserve mastery. Skill messages validate
their full unsigned parameter and current displayed row before converting to an engine skill. Display, permanent
hover status and right-click descriptions use the same title-specific boundaries. Native save owners still preserve
six-bit stored ranks through 63. The independent effective-rank boundary is native `0x490C95..0x490CAF`:
`Character::actualSkillLevel` also caps the four extra skills' effective ranks at 60 for MM8, while their stored
six-bit ranks through 63 remain unchanged. Fresh custom-character rules use the same native effective cap.
Ordinary equipment clicks route through MM8's selected native body or registered model and class-specific wear
rules, including artifact restrictions, before reaching the legacy MM7 item-number checks. Focused input tests cover fifth-member selection, native body
restrictions, all accepted face IDs, hidden jewelry state, complete fallback item hit cells and ordinary rank purchases.

Resource discovery covers creation, HUD, inventory, stats, skills, awards, spellbooks, shops, dialogue, travel, books,
menus, load/save, death and ending screens. Test clipping, target highlights and input areas against the same layout.
Retina/scaling, focus, keyboard shortcuts and held-item behavior remain part of Mac acceptance.

Stats help keeps the 26 translated native stat rows and a separate class-header rectangle. The extra native table
record at `MM8-Rel.exe` `0x4F58F0` supplies that header's bounds. Blank space outside those targets does not open a
class description. The fifth selected character supplies the descriptions in the same way as other occupied slots.

Reuse media decoders through title-aware source lookup and trigger routing. Check dialogue pauses, room movies,
music selection, voices, combat sounds and movie skip/return behavior. Successful decoding in a hidden run cannot
establish heard playback or owner-visible correctness.

## Refactor boundaries and regression discipline

Each shared extraction first proves unchanged MM6/MM7 behavior, then gains an MM8 consumer in a separate reviewable
change. Start with small data/resource/startup seams, then the active-party traversal and identity contract.
Do not migrate every subsystem before the first MM8 vertical slice.

Branch work from `master` and consolidate temporary lanes. Split concurrent work by files and stable
interfaces, not by assigning two people to `Character.cpp`. Reuse the single canonical data installation and existing
dependency builds. The [implementation plan](mm8-implementation-plan.md) defines checkpoint gates and test cadence.

### Resource and definition reload policy

MM8 freezes selected resource meanings, class/recruit/appearance definitions and correction settings during process
initialization. Changing those files or settings requires a full relaunch. New Game, save/load, map travel and menu
refresh reuse the selected generation. They do not infer new domains from incoming or live values.

A relaunch constructs and validates a complete new bundle before publication. Saved required-provider identities
and versions must pass that bundle's admission before a load can publish. Missing or incompatible required
providers refuse without substituting an older native-only backup. Optional inactive definitions retain their
separate compatibility policy. Production has no live reload command. Deliberate test replacement constructs a
new generation, and stale UI, event, inspection and class-choice contexts refuse rather than borrowing it.

Source: [startup publisher](../src/Engine/Engine.cpp),
[owned bundle](../src/Engine/MM8/MM8SessionResources.h),
[pack preflight](../src/Engine/MM8/MM8SessionPack.cpp).

## Source

- [Composite spell producer](../src/Engine/Spells/CastSpellInfo.cpp),
  [Hour of Power input controls](../test/Bin/GameTest/GameTests_MM8HourOfPower.cpp),
  [fresh-process continuation](../test/Bin/GameTest/GameTests_MM8HourOfPowerProfile.cpp)
- [Bounty rules](../src/Engine/MM8/MM8BountyRules.cpp), [bounty transactions](../src/Engine/MM8/MM8Bounty.cpp),
  [input and capture controls](../test/Bin/GameTest/GameTests_MM8Bounties.cpp)
- [Registered graphics cache](../src/Engine/Graphics/MM8AppearanceGraphics.h),
  [projected pixels and picking](../src/Engine/MM8/MM8AppearanceRaster.h),
  [projection controls](../src/Engine/MM8/Tests/MM8AppearanceRaster_ut.cpp)
- [Registered-model scenes](../src/Engine/MM8/MM8AppearanceScene.h),
  [scene controls](../src/Engine/MM8/Tests/MM8AppearanceScene_ut.cpp)
- [MM8Paperdoll.h](../src/GUI/UI/MM8Paperdoll.h), [MM8 paperdoll input tests](../test/Bin/GameTest/GameTests_MM8Paperdoll.cpp)
- [MM8SkillScreen.h](../src/GUI/UI/MM8SkillScreen.h), [Skill purchase and hover tests](../test/Bin/GameTest/GameTests_MM8Paperdoll.cpp)

- [Native services](../src/Engine/Snapshots/MM8PartyServices.h), [fork owner](../src/Engine/Snapshots/MM8ForkState.h),
  [producer schema](../src/Engine/Snapshots/MM8SessionSchema.h) and [resistance storage](../src/Engine/Snapshots/MM8CharacterResistances.h)

- [GameStarter.cpp](../src/Application/Startup/GameStarter.cpp), [PathResolver.cpp](../src/Application/Startup/PathResolver.cpp)
- [ResourceManager.cpp](../src/Engine/Resources/ResourceManager.cpp), [LodReader.cpp](../src/Library/Lod/LodReader.cpp)
- [ArchiveReader.cpp](../src/Bin/LodTool/ArchiveReader.cpp), [LodFormats.cpp](../src/Library/LodFormats/LodFormats.cpp)
- [AudioPlayer.cpp](../src/Media/Audio/AudioPlayer.cpp), [TableSerialization.cpp](../src/Engine/Snapshots/TableSerialization.cpp)
- [Party.h](../src/Engine/Party.h), [Pid.h](../src/Engine/Pid.h), [NPC.h](../src/Engine/Objects/NPC.h)
- [TurnEngine.cpp](../src/Engine/TurnEngine/TurnEngine.cpp), [CharacterEnumFunctions.h](../src/Engine/Objects/CharacterEnumFunctions.h)
- [SpellEnums.h](../src/Engine/Spells/SpellEnums.h), [SpellEnumFunctions.h](../src/Engine/Spells/SpellEnumFunctions.h)
- [Cannon packet and dice rules](../src/Engine/MM8/MM8CannonRules.h), [Cannon runtime](../src/Engine/Spells/MM8Cannon.h),
  [Cannon input controls](../test/Bin/GameTest/GameTests_MM8Cannons.cpp),
  [Cannon profile controls](../test/Bin/GameTest/GameTests_MM8CannonProfile.cpp)
- [EvtInterpreter.cpp](../src/Engine/Evt/EvtInterpreter.cpp), [EntitySnapshots.h](../src/Engine/Snapshots/EntitySnapshots.h)
- [MM8RosterExtrasSnapshot.h](../src/Engine/Snapshots/MM8RosterExtrasSnapshot.h), [MM8SaveEnvelope.h](../src/Engine/Snapshots/MM8SaveEnvelope.h)
- [MM8CharacterRecord.h](../src/Engine/Snapshots/MM8CharacterRecord.h), [MM8PartyRecord.h](../src/Engine/Snapshots/MM8PartyRecord.h)
- [MM8CharacterSnapshot.h](../src/Engine/Snapshots/MM8CharacterSnapshot.h), [MM8PartyGlobals.h](../src/Engine/Snapshots/MM8PartyGlobals.h)
- [MM8StagedSession.h](../src/Engine/Snapshots/MM8StagedSession.h), [MM8MapDecode.h](../src/Engine/Snapshots/MM8MapDecode.h)
- [MM8SessionResources.h](../src/Engine/MM8/MM8SessionResources.h), [MM8SessionPersistence.h](../src/Engine/MM8/MM8SessionPersistence.h)
- [MM8SessionProfile.h](../src/Engine/MM8/MM8SessionProfile.h), [MM8DateRuntime.h](../src/Engine/MM8/MM8DateRuntime.h)
- [MM8SessionFile.h](../src/Engine/MM8/MM8SessionFile.h), [MM8SessionRestore.h](../src/Engine/MM8/MM8SessionRestore.h),
[Indoor geometry](../src/Engine/Snapshots/MM8IndoorGeometry.h), [Outdoor
geometry](../src/Engine/Graphics/MM8OutdoorGeometry.h)
- [MM8MapEntityReferences.h](../src/Engine/Snapshots/MM8MapEntityReferences.h), [Sprite wire tests](../src/Engine/Snapshots/Tests/MM8SpriteSpellWire_ut.cpp)
- [Actor wire tests](../src/Engine/Snapshots/Tests/MM8ActorSpellWire_ut.cpp), [Bounded decode tests](../src/Engine/Snapshots/Tests/MM8MapDecode_ut.cpp)
- [MM8FreshSessionCapture.h](../src/Engine/Snapshots/MM8FreshSessionCapture.h), [MM8SessionBacking.h](../src/Engine/Snapshots/MM8SessionBacking.h)
- [MM8NewSessionBacking.h](../src/Engine/Snapshots/MM8NewSessionBacking.h), [MM8BeaconResources.h](../src/Engine/Snapshots/MM8BeaconResources.h)
- [MM8NpcResources.h](../src/Engine/Snapshots/MM8NpcResources.h), [MM8SessionRng.h](../src/Engine/Snapshots/MM8SessionRng.h)
- [MM8SessionHeader.h](../src/Engine/Snapshots/MM8SessionHeader.h), [MM8SessionClock.h](../src/Engine/Snapshots/MM8SessionClock.h)
- [MM8DateSchedule.h](../src/Engine/Snapshots/MM8DateSchedule.h), [MM8 capture tests](../test/Bin/GameTest/GameTests_MM8Saves.cpp)
- [MM8PartyFieldProjection.h](../src/Engine/Snapshots/MM8PartyFieldProjection.h), [MM8PartyItemStores.h](../src/Engine/Snapshots/MM8PartyItemStores.h)
- [MM8PartyContinuation.h](../src/Engine/Snapshots/MM8PartyContinuation.h), [MM8NpcState.h](../src/Engine/Snapshots/MM8NpcState.h)
- [MM8PartyBuffs.h](../src/Engine/Snapshots/MM8PartyBuffs.h), [MM8OverlaySnapshot.h](../src/Engine/Snapshots/MM8OverlaySnapshot.h)
- [MM8CharacterBuffs.h](../src/Engine/Snapshots/MM8CharacterBuffs.h), [MM8PersonalBuffs.h](../src/Engine/MM8/MM8PersonalBuffs.h)
- [MM8PartyHeader.h](../src/Engine/Snapshots/MM8PartyHeader.h), [MM8CapturePreparation.h](../src/Engine/Snapshots/MM8CapturePreparation.h)
- [MM8CharacterPresentation.h](../src/Engine/Snapshots/MM8CharacterPresentation.h), [MM8CharacterBeacons.h](../src/Engine/Snapshots/MM8CharacterBeacons.h)
- [MM8CharacterResources.h](../src/Engine/Snapshots/MM8CharacterResources.h), [MM8HazardRules.h](../src/Engine/MM8/MM8HazardRules.h)
- [MM8ItemRecord.h](../src/Engine/MM8/MM8ItemRecord.h), [MM8ItemSnapshot.h](../src/Engine/Snapshots/MM8ItemSnapshot.h)
- [MM8InventorySnapshot.h](../src/Engine/Snapshots/MM8InventorySnapshot.h), [Inventory.h](../src/Engine/Objects/Inventory.h)
- [MM8LiveItems.h](../src/Engine/Snapshots/MM8LiveItems.h), [MM8ChestSnapshot.h](../src/Engine/Snapshots/MM8ChestSnapshot.h)
- [MM8 recruitment topics](../src/GUI/UI/NPCTopics.cpp), [Recruitment tests](../test/Bin/GameTest/GameTests_MM8Recruitment.cpp)
- [MM8RosterActions.h](../src/Engine/MM8/MM8RosterActions.h), [MM8WorldSource.h](../src/Engine/MM8/MM8WorldSource.h)
- [MM8AdventurersInn.cpp](../src/GUI/UI/Houses/MM8AdventurersInn.cpp), [Inn tests](../test/Bin/GameTest/GameTests_MM8Inn.cpp)
- [AtomicSaveFile.h](../src/Engine/AtomicSaveFile.h), [Atomic transaction tests](../src/Engine/Tests/AtomicSaveFile_ut.cpp)
- [MM6SessionSave.h](../src/Engine/MM6/MM6SessionSave.h), [MM7AtomicSaveFile.cpp](../src/Engine/MM7/MM7AtomicSaveFile.cpp)
- [GUIWindow.cpp](../src/GUI/GUIWindow.cpp), [UIGame.cpp](../src/GUI/UI/UIGame.cpp), [UICharacter.cpp](../src/GUI/UI/UICharacter.cpp)
- [GameBuild.swift](../launcher/GameBuild.swift), [assemble.py](../launcher/assemble.py)
- [MMExtension structures](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Scripts/Structs/00%20structs.lua)
- [MMExtension constants](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Scripts/Core/ConstAndBits.lua)
- [MMExtension language LOD structures](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Scripts/Structs/01%20common%20structs.lua)
- [RSLod format reader](https://github.com/GrayFace/MMExtension/blob/9d73c0ff0482bd231ea522f752f4fe9b26640925/Src/RSPak/Extra/RSLod.pas)

See also: [Implementation plan](mm8-implementation-plan.md), [Data and rules](mm8-data-and-rules.md), [MM8 status](mm8-status.md), [MM6 port](mm6-port-architecture.md)
