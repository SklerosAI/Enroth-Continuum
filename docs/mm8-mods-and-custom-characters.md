# MM8 mods and custom characters plan

Required MM8 mod delivery, easy Adventurer's Inn character registration and the owner's enhanced Minotaur progression.

## Scope

The owner adds these requirements on 2026-11-27 to the [full MM8 plan](mm8-implementation-plan.md).
They are delivery requirements, with individual controls for play as specified below. This page records
requirements, not authorization to resume. Current implementation and acceptance belong to [MM8 status](mm8-status.md).
The vanilla campaign remains an independently tested baseline, and the existing MM6/MM7 options retain their behavior.

Design the extension connections into the roster, catalogs, reward services and save ownership from the start.
Implement the features after the corresponding vanilla mechanisms and durable saves work. Do not postpone the
connections until a later rewrite or describe the requested mod ports as outside the project's delivery scope.

## Custom characters in the Adventurer's Inn

The [illustrated artwork guide](custom-character-art-guide.md) uses MM7 Dragoon as a mechanics reference and shows
portrait, body, equipment and optional resource examples for an original appearance. A new player model is layered
2D art, separate from class rules. Arbitrary MM8 class/model registration remains a required later capability.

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

### Current native-compatible definition path

The MM8 provider reads an optional `mods/mm8/recruits.json` from the selected title's user filesystem during table
initialization. A missing file leaves the native roster unchanged. A present malformed or incompatible manifest
refuses provider construction before publishing any offers or additional bodies. Resource bundles copy the catalog,
class-compatible body templates and stable bindings. They do not borrow the manifest buffer or its loader's lifetime.

Schema version 1 uses `game: "mm8"`, a `definitions` array and an `instances` array. Each definition supplies `id`,
positive `version`, `name`, numeric native `nativeClass`, `portrait`, `voice` and `equipment`, which is either
`"none"` or an array of native item numbers. Optional fields are `biography`, `level`, `birthYear`, `experience`,
`skillPoints`, seven native-order `stats`, `skills`, `spells`, `health`, `mana`, `requiredQuestBit`, `placement`,
`appearance` and `compatibleVersions`. Skill rows use native skill number, learned level and mastery. Spell rows use
native spell numbers. Unknown properties refuse rather than becoming ignored mod settings. The one exception is
`hireCost`, which older files set. It loads with a warning and is ignored, because recruits join for free. The input
is bounded to 1 MiB.
A name is 1 to 31 printable ASCII characters, from space to tilde, as MM8 party creation takes. A biography is at
most 649 bytes. Experience below what training to the definition's level needs is raised to that amount, so level 5
starts with at least 10000. Each skill is listed once, at rank 1 to 63 and a mastery the class reaches. Each spell
needs its school among the skills, at the mastery its spellbook needs. A racial ability's spells need Novice to
Grandmaster in order, as racial training unlocks them.
The complete initial roster must also pass the actual durable extension encoder's size and identity checks before
the catalog publishes. A new game cannot admit a definition pack whose initial bodies already exceed that owner.

Each instance supplies its own stable `id`, a `definition` ID and matching `version`. Multiple instances may use
one definition without sharing mutable state. IDs use the existing lowercase namespaced identity grammar. The
`mm8` namespace and native fifty bindings remain reserved. New games assign additional storage after those fifty
records in stable instance-ID order. Storage indexes are not public identity keys or native recruitment topics.

The initial capability uses existing native classes, skill/mastery rules, spell schools and installed portrait and
voice assets. A starting kit lists item numbers, repeats allowed. Each item joins identified in the recruit's pack, in
the listed order, and the player equips it. The class is not checked, so an item the class can't use stays in the
pack. Each number must name an existing item, and the whole kit must fit the pack, or the file refuses. Items join
by number like party creation's own grants, with no enchantment rolled. New classes and assets need their own
validated capabilities. Omitted HP and SP derive a rested initial state from copied class, combat, calendar and
effective-skill-cap rules. Overrides may describe an initially wounded character within those maximums. The pure
factory uses no engine globals or random draws.

Every custom instance starts from explicit new-character backing with native receipt bit zero. Actual new-game
reset validates the complete batch and stages ordinary `Character` bodies before publishing one expanded
`PartyCharacters` owner. Native records are not reserved, overwritten or reused. Custom characters use the same
inventory, progression and occupied-party view as vanilla characters. The active limit remains five.

The ordinary Inn lists eligible inactive custom bodies beside native offers. It resolves delayed actions by copied
instance/definition/version keys and rechecks the current body before changing membership. Availability may require
one existing quest bit. Hiring is free, as it is for native recruits. The independent first-hire receipt preserves
availability after the first hire even if that initial quest predicate later clears. Dismissal preserves the
retained body, including inactive inventory and progression. Custom offers never write native roster quest receipts.

A `placement` of `{"house": <id>, "map": "<lowercase map file>"}` limits the first hire to one Inn. The map is part
of the key because MM8's Dagger Wound and Ravenshore scripts both open Inn house 185. Like the quest bit, the
placement stops applying after the first hire, so a dismissed recruit can be rehired at any Inn.

An `appearance` of `{"id": "<namespace:name>", "version": <n>}` names a look from `mods/mm8/appearances.json`
registered on the recruit's `portrait` face. The look is rebuilt from the selected providers whenever the body is
created or loaded, and it is never written to the save. When the appearance pack lacks that look, or registers it on
another face, the recruit keeps the native face's portraits and paper doll, and the save still loads. A look the
player chooses later always takes precedence. The derived look also stops applying if the body's face changes.

Imported storage and current manifest order are separate. An explicit saved binding context retains its existing
indexes and may omit newly registered instances. An absent or incompatible saved definition must refuse rather
than recreate or delete a retained character.

A save records each recruit's definition version. When a definition's `version` goes up, `compatibleVersions`
lists the earlier versions whose saves still load, for example `"version": 2, "compatibleVersions": [1]`. Each
entry is positive, smaller than `version` and listed once. Loading such a save treats its recruits as the current
version and keeps their saved bodies, as with any other changed default. The file on disk keeps the old version
until the player saves, and that save keeps the previous file as the slot's `.bak`. A version that isn't listed
refuses, and the refusal names the definition, the saved version and the loaded one. A slot whose primary is
refused is never loaded from its backup, even when the backup's version is accepted. A removed recruit pack refuses
the same way, naming the definition no loaded pack provides. Class forms, appearances and appearance models
declare `compatibleVersions` the same way, see their authoring sections. Native-only sessions remain native-only
when loaded with a provider that also contains custom definitions from `recruits.json`. The fresh factory is not a fallback for imported source bytes.

Complete additional-character persistence uses the required versioned `ec8chars.bin` owner beside the unchanged
native fifty-record bank. It retains bodies, stable bindings, first-hire receipts, occupied order, inline beacon
previews and audited party-buff source references. The producer schema requires this owner explicitly, so an older
reader cannot silently discard additional characters. Native-only packets keep their existing bytes and behavior.
Saved storage remains authoritative when the manifest reorders or adds instances. Newly configured instances do
not enter an existing saved session automatically. Builtins are the exception. Loading a campaign that lacks an
enabled built-in recruit appends her after the retained bodies, as a new game would have created her, before the
packet is staged. Nothing is written until the player saves, and a campaign that cannot take her loads unchanged.
The Inn's configured-recruit admission list never offers builtins. Retained capture preserves original body backing and refuses
missing or incompatible definitions before publication. The Load menu lists a save whose definitions are missing or
incompatible in gray. Selecting it shows the refusal where the preview goes, and it can't be loaded. The Save menu
doesn't list it. A save that would write over it is refused with a status line saying that the save in the slot needs mods
that are off or missing. The slot keeps its file, and putting the definitions back makes it load again. Current
runtime verification is tracked separately in
[MM8 status](mm8-status.md) and the [full checklist](mm8-full-implementation-todo.md).

The [MM7 Dragoon](mm7-dragoon.md) is the reference for the requested class-level extension: distinct skill ceilings,
HP/SP growth, promotion and save requirements, with optional independent artwork. Native-compatible recruits are
the first storage and Inn capability. They do not complete new-class registration or custom-model asset delivery.

### Class and appearance registration still required

A registered class form needs a stable namespaced ID and version, separate from the native class byte and the
appearance ID. Its copied definition must supply starting skills, all mastery ceilings, creation-stat exchanges,
HP/SP base and growth, mana attribute, training-price policy and explicit promotion edges. Equipment/artifact
eligibility, resistances, immunities and species attack traits must be explicit too. A native class alias may supply
verified defaults, but cannot substitute for the saved custom class's mechanics.

Character calculations, creation, skill purchases, trainer offers and transactions, spell eligibility, equipment,
tooltips, promotion rewards and training must query the same registered form. Native event class operands remain
the exact sixteen native IDs; custom promotion and quest aliases need explicit bindings. MM7's class-tier arithmetic
and its Dragoon numeric IDs are not an MM8 registration format. Preserve learned skills/spells separately from a
form's eligibility and ceilings when a character promotes.

Persist required class/form and appearance/provider identities with versions per retained character. The current
native-compatible body adapter does not admit arbitrary class or appearance IDs. New capabilities need checked
native shadows and complete compatibility preflight before world callbacks; missing rules or required assets
must refuse without changing the selected save. Native parity checks cover all sixteen classes. A Dragoon-style
acceptance route must additionally cover purchase, mastery, books, casting, level-up, equipment, promotion and
fresh-process continuation with the registered rules.

### Detached appearance-provider foundations

[AppearanceCatalog](../src/Engine/MM8/MM8AppearanceCatalog.h) defines distinct versioned appearance and model IDs,
independent of class and recruit identity. A custom appearance declares a native face shadow for wire compatibility
and an exact model dependency. A native identity explicitly selects the native backend. Missing or incompatible
custom IDs, versions or shadows refuse instead of selecting that backend.

The detached catalog copies all definitions, selected model requirements and decoded RGBA pixels. Catalog copies
share immutable owned state. Inputs may be mutated or released afterward. Each appearance binds all 56 native
portrait frame slots, a 63 by 73 Inn bust and a 172 by 378 creation background. Portrait frames use a 59 by 79 canvas.
Repeated frame images are explicit bindings, so a static source can reuse one image without inventing native mood
semantics. Native animation timing remains a separate consumer responsibility.

Models provide named poses with ordered image layers and an independent logical canvas. The caller supplies the
selected renderer and legal-equipment requirements separately from the author's definition. Validation requires
every exact pose and item/pose/part fit once. Equipment may use fitted layers or an explicit bounded inventory-icon
thumbnail rectangle. A thumbnail keeps the original item identity and footprint. Layer positions and alpha must
leave visible pixels inside the canvas. The same layer metadata preserves alpha versus rectangular hit policy.
A deliberately omitted equipment sublayer needs both an explicit `hidden` disposition and permission in the
selected contract. It cannot also supply art or a thumbnail. Contracts cannot make every fit for an item optional
to hide.

A missing image may use only a declared validated image fallback. Present invalid images refuse. Asset IDs are
stable namespaced keys, separate from filesystem paths. Images are bounded to 512 by 512 and the entire decoded
catalog to 64 MiB. Contracts and model recipes each have a 65,536-entry aggregate limit, including layers. Duplicate
IDs, unsupported references and ambiguous or incomplete contracts refuse before a provider is returned.

[The native recipe](../src/GUI/UI/MM8Paperdoll.cpp) derives template requirements from the selected MM8 item table,
its body equipment policy and the same semantic roles emitted by the live paperdoll. This includes alternate
armor sleeves, cloak layers, both weapon hands, stored bows, every ring position and the unavailable-body panel.
Class caps and artifact permissions cannot remove a body's required fits. The template face is an explicit input,
separate from the registered model ID and any future appearance wire shadow. Native conditional omissions become
checked sublayer permissions, rather than missing assets or implicit fallbacks.

[The detached appearance file loader](../src/Engine/MM8/MM8AppearanceManifest.h) reads a strict
`mods/mm8/appearances.json` document and PNG assets under `mods/mm8/appearances/`. It materializes the copied catalog
against caller-selected renderer requirements. The file declares asset IDs and relative paths separately. Missing
referenced files need explicit optional declarations and usable declared fallbacks. Present malformed images refuse.
Bounded streaming also rejects files that grow beyond their limits after the initial stat. Manifest size/depth,
encoded-image totals and decoded pixel totals are checked before their corresponding allocations.

The required `ec8looks.bin` owner retains current and previous appearance choices for every native/additional
instance, including inactive bodies. A custom choice pins both the appearance and model ID/version alongside its
native face shadow. Complete body/domain validation precedes selected-provider compatibility. Validated choices
attach after native body projection and before fork/map semantics. Raw native leaf capture refuses these choices.
Only a fully checked serialization view clears copied references, keeping the live character intact.

Appearances and models accept an optional `compatibleVersions` array of earlier versions, with the same rules as
recruit definitions and class forms. A saved choice loads when both its appearance and its model accept their saved
versions and the appearance still names that model. The choice then moves to the current versions in memory, and
the file changes only on the next save, which keeps the old file as `.bak`. An unlisted version, a removed pack or a
changed model refuses with the appearance or model ID, the saved and loaded versions and the character instance.

Whole-session capture and resave publish the appearance owner with its producer capability. Retained native choices
remain explicit, including after a deliberate conversion from registered art. Missing or changed required models
refuse before an older native backup can be substituted. Save/admission receipts fence both appearance choices and
face shadows through commit. Native Set-to-Lich retains the exact custom source as its previous appearance and
selects the native transformed current body. Explicit custom class promotions keep their separate appearance policy.

Exact registered selections now route character-record body/equipment layers and HUD portraits through the selected
provider. Logical canvases project into the native figure viewport, with shared drawn/picked pixels and explicit
thumbnail targets. Native choices retain the native art path. Input/rendering controls use copied test providers.

Ordinary equipment input now checks a copied final inventory against both rendered views before moving any item.
Registered model fits replace native-shadow body restrictions, while class artifact rules and learned skills remain
separate. Detail ring targets come from projected recipes or the exact displayed ring owner. Declared thumbnails
remain explicit author choices. Failed fitting preserves the original inventory and held item.

The selected-profile pack loader now reads appearance files with the same class/recruit resource candidate. The
production contract callback uses selected native paperdoll requirements. Missing files keep native-only behavior.
Invalid present files refuse before a bundle is returned.

Creation cycles registered appearances after the native starting faces and offers explicit native starting classes
when registered art is present. Registered choices preserve class, chosen stats/skills and the existing native voice.
Creation stages both equipment views and owned preview art before publishing a choice. This supports registered
art on the empty native face shadows without inventing voice rows. Clear and class changes retain the appearance
while resetting creation defaults. The cached native sex follows the face shadow, while a registered appearance can
retain its independent voice. Voice arrows match the face sex, and Default restores the retained voice without
changing the body cache. Ordinary-file persistence covers both a female human model with an earlier male voice
and the Minotaur model. Inn cards and selected previews resolve the retained registered bust.

Saving and saved-world admission validate body and detail projections for every retained registered model, including
inactive bodies. A required fit refusal stops before publication or file writes and cannot substitute an older
native-only backup. Ordinary appearance files pass creation, save, reload, item pickup/re-equip, quicksave and
retained reload in separate processes, with a hidden capture of the loaded inventory.

Existing-character model changes, custom-recruit model selection and complete per-item visual acceptance remain
unfinished. CUSTOM-44 stays open. The ordinary class pack example continues to use native appearances.

### Detached class-form foundations

`MM8ClassForms` provides a copied immutable catalog with stable form IDs and versions, a checked native storage
shadow and complete resolved rules. Native forms remain the sixteen original identities. Registered forms carry
explicit growth, skill ceilings, training factor, artifact policy, resistance getter/damage policies and attack mode.
Appearance restrictions remain separate. Promotion edges name exact native or registered targets and preserve current
vitals. Unknown policies, invalid references and cyclic promotion graphs refuse the whole catalog.

The `ec8forms.bin` codec distinguishes explicit native identity from a registered form sharing its storage
shadow. When required, its rows cover every retained instance, including inactive native and additional bodies.
Complete copied contexts validate identity, storage shadow and exact catalog version before replacing an output.
Missing optional state produces no inferred assignments. Bounded decoding, required-owner pairing and all-or-nothing
validation have pure controls.

The source session schema pairs required capability bit 8 with this complete class owner. Capture validates the
original party's identities before making a native serialization copy and retains provenance from the original
party. Staging checks saved-body coverage before provider compatibility and attaches saved forms before semantic
validation. Retained saves keep the owner even after every form converts explicitly to native identity. Missing
class content and future required schemas refuse compatibility rather than selecting an older native-only backup.
Periodic unit/MM8 checks and separate writer, reader/resaver and retained-reader processes cover this ownership.
Missing provider/form, version and shadow controls preserve the primary and its independently valid native backup.

The source resource bundle now deep-copies an explicitly selected native class catalog before gameplay. Both
recruit-loader paths preserve that owned catalog. Pure mastery evaluation also accepts exact class-form identities,
caps and direct promotion targets, with stale quoted-identity refusal and native parity controls.

Live source consumers resolve HP/SP, skill ceilings/ranks, resistance, artifact eligibility and primary attacks
through the selected catalog. Face/body equipment restrictions remain independent. A zero effective rank produces
no effective mastery while preserving learned state. The Three Rings apply their temporary equipment projection
after natural rank caps, including a class cap of zero. They preserve learned mastery when granting positive ranks.
Focused central checks cover native parity, registered counterexamples, zero ranks and temporary ring overrides.

The source UI adapters resolve a character's exact form for labels, descriptions, training factors and mastery
colors. Promotion guidance follows explicit catalog edges. Teacher quotes retain the form identity and immutable
resource generation, and refuse a purchase after either changes, including replacement at the same bundle address.
Input checks cover registered prices, mastery purchases and stale identity/provider refusal. Ordinary class-pack
admission is provided by the startup loader below.

Exact promotion preparation resolves a declared direct edge. Its queued identity transaction validates all selected
instances, provider/session generations and roster occupancy before changing any class identity. Current wounds,
learned skills, equipment and appearance survive publication. Native class assignments have a separate path.
Live transaction and fresh-process controls cover these class-only promotions. Whole-route quest preparation uses
the separate binding owner below.

The separate [promotion binding catalog](../src/Engine/MM8/MM8PromotionBindings.h) copies complete audited Knight, Cleric, Troll, Minotaur, Vampire,
Dragon, Dark Elf and Lich initial/follow-up quest pairs, exact NPC/surface/map/topic scopes and versioned participant forms. Promotion requires a
declared direct edge. Honorary participation must be explicit, and unknown forms or changed programs refuse.
The [quest value stage](../src/Engine/MM8/MM8PromotionQuestStage.h) prepares terminal identities, rewards, item
cleanup, topic changes and ordered feedback without live writes. Repeated legacy storage-zero selections read the
evolving staged identity. Missing prerequisites produce a reply-only stage. Native item cleanup is prepared on
copies before any result is returned. It takes a matching held item first, then searches the active member and
occupied party using owned backpack grid anchors and native equipment order. With no active member it uses a safe
occupied-party scan. It never interprets adjacent native memory as an inventory or party recipient.

Session resources can explicitly own those bindings, rebuilt against their copied class catalog and selected map
definitions. Caller buffers and program/form lifetimes are not borrowed. Default inputs leave this owner inactive.
An explicit NPC adapter now prepares the whole audited route before publishing terminal forms, XP, awards,
inventory/held cleanup, quest state, topics and reply together. Strict item-source fences include vacant physical
records and native backing. Presentation callbacks run afterward; changed conversation/modal ownership stops
remaining feedback. Actual native input controls cover mixed parties, all occupied counts, explicit honorary
participants, legacy repeated storage-zero selection and refusals before any quest reward is published.

Closing a new catchphrase modal over this house retires only its still-matching house/dialogue owner. Newer native
conversations and replacement modals remain intact. The reply wraps to the visible leather panel; the character
sheet resolves the promoted form while retaining appearance, wounds and learning.

The native creation reset stages the complete character, clears its form at that explicit reset boundary and
publishes only after all native defaults and vitals validate. It remains separate from promotion.
Native EVT Class Set/Add prepare every selected native assignment before identity publication and feedback.
Native Set to Lich also prepares its stored resistance and appearance transformation. Add remains identity-only.
An explicit custom promotion edge preserves current appearance and does not inherit a transformation from its shadow.
Unbound registered comparisons do not alias native shadows, and writes stop before changing this instruction's
participants. These instruction guards remain distinct from the audited whole-quest adapter.

The audited initial/follow-up quest now has separate writer, continuing-reader and retained-reader processes.
Saved forms cover the full native/additional roster, including inactive participants. A newly occupied additional
character receives the follow-up promotion after loading the earlier quest result. Definition insertion/reordering
and changed factory defaults preserve saved characters, learning, wounds, rewards, item backing and receipts.
Missing/incompatible required class providers refuse before older-backup substitution and preserve both files.
These controls use native-compatible startup manifests and explicitly selected copied test class providers.

Ordinary class/quest-pack startup constructs one checked candidate from the selected profile files before
publishing session resources. Ordinary-file Inn admission, services, actual promotion and fresh-process continuation
are verified. Additional promotion scopes and arbitrary model registration remain separate acceptance gates.
Recruit definitions with native appearances can now select registered class forms through ordinary profile files.
The [class pack guide](mm8-custom-class-pack-guide.md) supplies the complete verified files, installation steps and
identity/version compatibility rules. The [artwork guide](custom-character-art-guide.md) covers optional new visuals.

### Ordinary class-pack admission

Startup reads `mods/mm8/classes.json`, `recruits.json` and optional `promotions.json` into one detached resource
candidate. The same loaded class catalog supplies recruit factories and live rules. Present malformed files refuse
the candidate; absent class/recruit files retain native/empty defaults. Missing promotion bindings leave the audited
registered quest unavailable without preventing a compatible saved character from loading.

Promotion files use version 1, game `mm8` and a `bindings` array. Contract `native-house-promotions-v1` supports
complete audited Knight, Cleric, Troll, Minotaur, Vampire, Dragon, Dark Elf and/or Lich families. Legacy
`native-knight-champion-house-v1` remains Knight-only. Each binding has a complete `scope` and explicit `participants`. Scope specifies source, event ID, native NPC, surface,
house IDs, loaded map ID/name and topic slot. Both audited initial/follow-up routes and every compiled site require
explicit independent bindings when active. Original Knight packs can retain just their original pair, with no
authority at relocated sites. Opting into any relocated Knight scope requires all seven explicit Knight bindings.
The legacy Knight-only contract remains restricted to the original resident and scene.
Registered source identities include native shadow, form ID and version. `promote` requires an exact declared target;
`honorary` forbids a target. The selected program, map, authored NPC source, frozen topic domains and reply resources
validate before the candidate is returned. Cleric admission also seals its original offer bootstrap and both future
topics. Troll admission checks two different NPC/topic columns and a separate post-reward recruit definition.
Minotaur admission seals its original bootstrap and both ordered missing-item replies. Its terminal completion flag,
item cleanup and topic publish together before feedback. Item gates, per-promotion cleanup and terminal cleanup
are separate compiled rules, preserving the native single initial check even when later supplies run out.
Vampire admission seals all three missing-item responses and its four-step bootstrap. Its shared active/visibility
quest bit remains one owner when completion clears it. Adjacent topics for other promotion families are independent.
Observed topic sites and declared writes remain distinct, and a reply never fabricates another NPC's provenance.
Dragon requires all three exact room/map variants for both routes, including the initially unplaced promoter.
Its authored definition house is separate from its current scene. Both story flags are fenced, both topics publish
together, and its terminal Party selector always carries quest feedback through the first occupied character.
Live NPC edits do not admit new scope.
Dark Elf uses an original rescued street NPC for the initial reward and a different resident for house follow-up.
The original rescue consumes its item before the independent reward invocation. The reward publishes both
completion flags and replaces only the street topic with its ordinary reply. Refreshing that menu preserves the
reply, window and conversation epoch. Follow-up clears the active quest under the first-member award gate before
promoting later members, with no extra XP. The stable contract name also admits this exact compiled street scope,
with zero house IDs. It grants no generic street authority.
Lich admission seals its native offer bootstrap, party quest-item gate, selected-body/held jar predicates and distinct
initial/follow-up residents. Jar preflight retains the original fourth-member success branch that skips the fifth
selector. The initial honorary-fifth jump succeeds, while follow-up's corresponding jump reaches the missing-jar
reply. One shared held jar can satisfy several prechecks before later removals exhaust supplies. No reservation is
invented. Terminal quest-item cleanup precedes quest subtraction. Native recipients use the separately checked
native Set transformation, including stored resistances and appearance history. Registered promotion edges preserve
appearance even when their target uses native shadow1. Every native transformation scalar is fenced through feedback.

Unsupported class-writing event functions refuse before their first instruction when a registered character could
participate. The conservative domain includes occupied members, optional legacy storage zero and native recruits
the function could add. Owned continuations recheck before confirmation effects. Native-only potential recipients
and compare-only functions keep their existing behavior. New mod-authored promotion scopes require their own checked adapters.

Inn factories and the starting-protagonist picker support registered classes with native appearances. A form enters
creation only through explicit `playerCreation: true`. The native appearance-linked choice remains available.
Changing the chosen class resets starting stats, learned skills and vitals. Changing the portrait retains a chosen
registered class. Clear resets that same choice. Optional skills have nine rows per page, with page controls when
needed. Starting inventory and spell grants follow the chosen form's learned skills. Configured Inn previews show the resolved class name/description within bounded text areas before admission.

MM8 stats headers fit resolved class labels beside skill points. Long names shorten first, followed by class
labels only when necessary. Display text cannot inject font-position controls into that header.

### Class-file authoring contract

The strict parser recognizes `mods/mm8/classes.json` in the selected profile filesystem. A missing file creates a
native-only catalog. A present malformed, oversized or unsupported file refuses.
The parser accepts at most 1 MiB and depth 32, rejects duplicate and unknown JSON properties and checks numeric types
before narrowing them.

The root has `version: 1`, `game: "mm8"` and a `forms` array. Each form supplies a namespaced `id`, positive `version`,
`nativeShadow` in the native class range and a nonempty `name`. `description` is optional. `nativeTemplate` is an
optional explicit native rule template. Its rules materialize into the new definition once. The shadow supplies no
mechanical defaults, and a template supplies no identity or promotion edges.

`playerCreation` is an optional strict boolean, defaulting to false. Opted-in forms require exactly two given
starting skills (code 2), at least two optional skills (code 1), and positive mastery and effective-rank caps for
every offered skill. Their starting-stat bases must be at least two, and the native plus/minus exchanges must admit
an exact allocation of all 15 bonus points. Creation names reject control characters. Invalid opt-ins refuse the
whole catalog before publication. Eligibility is a new-body default, so removing the opt-in does not invalidate a
saved character whose exact class ID, version and shadow remain available.

`compatibleVersions` is an optional array of earlier form versions whose saved characters load as the current
version. Each entry is positive, smaller than `version` and listed once. Listing a version is the author's promise
that characters saved with it stay valid under the new rules. Their bodies, stats, skills and vitals load as saved,
and only the class reference moves to the current version. The file keeps the old version until the player saves,
and that save keeps the previous file as the slot's `.bak`. An unlisted version, a changed `nativeShadow` or a
removed form refuses before publication, and the refusal names the form, the saved and loaded versions and the
character instance. A refused primary is never replaced by its backup, even when the backup's version is listed.

With a template, `rules` contains checked sparse overrides. Without one, all rule groups are required. These cover
HP/SP bases and growth, mana attribute, seven starting-stat exchanges, all 39 native skill starting/mastery/rank
policies, training factor, restricted-artifact eligibility, seven resistance additions/getter sentinels, incoming
high-resistance behavior, primary attack mode and native learned-state spell access. Artifact/sentinel lists replace
their template lists. Unsupported new mechanics refuse rather than becoming ignored settings.

This independently authored format example keeps the native storage shadow separate from its rule template:

```json
{
  "version": 1,
  "game": "mm8",
  "forms": [{
    "id": "example:dragoon",
    "version": 1,
    "nativeShadow": 4,
    "nativeTemplate": 0,
    "name": "Example Dragoon",
    "rules": {
      "hpPerLevel": 9,
      "skills": [{"skill": 12, "masteryCap": 4}],
      "primaryAttack": "equipped-weapon"
    }
  }]
}
```

This demonstrates the parser, not a completed Dragoon balance or live class. Optional `promotions` defaults to empty.
Each explicit target supplies `nativeShadow` and `vitals: "preserve-current"`. Registered targets additionally supply
`id` and `version`. Exact references, duplicate targets and cycles validate across the complete catalog. Quest/action
bindings and promotion UI remain separate implementation work. See the source parser and its synthetic cases for the
complete field vocabulary.

### Explicit admission into an existing campaign

Loading a larger manifest does not append its new instances. At an Adventurer's Inn, **New configured recruits**
shows missing stable instance IDs. Select the instances, choose **Add to campaign**, and choose a checkpoint in the
ordinary Save menu. Canceling either surface leaves the saved bank unchanged. The RAM preview explains that a
save-enabled MM8 profile and an initial saved checkpoint are required.

The transaction validates the complete selected batch, creates only those bodies and appends them inactive, with no
first-hire receipt, after the saved storage bank. Existing bodies, raw backing, occupied order, first-hire receipts
and buff references remain unchanged. New vitals use the checked current campaign year and copied rules. No RNG is drawn
and the synchronous admission itself advances no game time. Definitions are structurally validated separately from
instantiation: a future-born definition can be available to an older campaign without being legal for a1172 new game.
An incompatible full new-game batch refuses before reset, with an in-app explanation; loading existing saves remains
available. New games continue to validate and admit their complete configured batch.

[`MM8RosterAdmission`](../src/Engine/MM8/MM8RosterAdmission.h) prepares a full validated checkpoint and a preallocated
next receipt. Only selected IDs cross the Inn/Save UI boundary; preparation occurs synchronously at Save. Before IO,
the plan checks resource identity, receipt generation, roster metadata and a complete recapture of the old state.
The actual extension encoder enforces the shared16MiB body/preview limit, including already retained characters.
Ordinary retained capture keeps its strict shape/provenance guards and never falls back to definition templates.

Pre-primary write failures preserve the live bank and old primary, and leave the Save menu available for retry or
cancel. A confirmed checkpoint publishes the expanded bank and receipt without allocation. A post-rename failure
has a typed uncertain outcome, with its original cause retained. An uncertain checkpoint or a failed post-write receipt
publication retires the world to Main Menu and clears capture authority: load the selected checkpoint to continue.
The system does not claim rollback or automatically overwrite the potentially new primary.

`MM8RosterAdmission.*` units cover source-byte preservation, current-year creation, stale state, capacity and durable
fault boundaries. `MM8RosterAdmissionProfile.DISABLED_*` is a separate disposable three-process, externally supplied
manifest gate for ordinary Inn selection, cancellation, checkpointing and fresh reload. The three-process gate
passes at the source integration checkpoint recorded on the title status page. This does not establish arbitrary
custom class/model registration or installed acceptance.

## Minotaur and Minotaur Lord

The owner also plans Minotaur and Dragoon for MM6/MM7/MM8 as the first transfer cohort. The
[cross-game character plan](cross-game-characters.md) owns that planning-only extension, including MM7's evil/Dark
Minotaur route. The MM8-specific progression below defines the chosen Light or Dark path.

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
ceiling. MM7's Minotaur Cleric implementation has priority over MM6's Cleric-with-Axe variant. MM8 has explicit
Light/Dark creation choices through its built-in provider. A procedural cross-game interpreter remains future work.

Trainer, guild, spellbook, casting and character-screen paths must all use the active definition. Test each school
before and after promotion, valid training to every rank, pre-promotion GM refusal and all original class controls.
Test both existing and freshly recruited Minotaurs, including inactive roster members and fresh-process reload.

The disabled option restores vanilla eligibility. A save containing otherwise-unrepresentable enhanced skill/spell
state requires the matching feature capability. Refuse incompatible loads before publication rather than erasing
chosen-school spells, lowering mastery or silently converting a character. Keep the current save and running game intact.

### Enhanced Minotaur source foundation

The opt-in `ENROTH_MM8_ENHANCED_MINOTAUR=1` startup foundation adds version-1 registered Light/Dark Minotaur and
Lord forms through the ordinary selected-profile class provider. The option defaults off. Authored classes coexist
with the built-ins. The exact `enroth:minotaur-light`, `enroth:minotaur-lord-light`, `enroth:minotaur-dark` and
`enroth:minotaur-lord-dark` identities are reserved, including when the option is disabled. Other authored names
retain their previous grammar and availability. The option checks the original promotion events in `global.evt` for
all eight promotion families. When an installed `global.evt` differs there, the game logs "Ignoring the enhanced
Minotaur mod" with the reason, starts with the native Minotaur classes, and the Session mods screen shows the option
as Refused while the option is enabled. The refusal belongs to the selected startup resource bundle. A successful
bind or a fresh launch without a refusal clears it. An enabled option with no startup bind attempt appears as On.

The forms preserve native Minotaur HP, attributes and species traits, use Cleric/Priest SP growth and Personality,
and retain independent chosen-school promotion edges. The ordinary creation picker exposes the two base forms.
The forms keep the native Minotaur and Minotaur Lord class names, so the stats page and other in-game text name no
path. The creation screen's class field and class help title name it, as Light Minotaur or Dark Minotaur. Neither fits
between the class arrows in the creation font, so a class label wider than that field uses the smaller help font.
Every non-combat skill ceiling is the higher of the Minotaur's and the Cleric's, and on the Lord the higher of the
Minotaur Lord's and the Priest of the Sun's. Weapon and armor ceilings, Dodging and Unarmed included, stay the
Minotaur's. Self magic, the chosen school, Meditation, Plate, Chain, Armsmaster, Shield and the Lord's Axe then take
the ceilings described above. With the MM8 class tables this gives both forms of both paths Master Merchant and Expert
Repair Item, Alchemy and Learning.
Only optional skill choices are added. No learned mastery, spell, book or promotion reward is granted by the package.
Saves retain exact form/version identities through the existing class-state owner. A disabled or missing required
provider refuses the selected enhanced save before publication, including when an older native-only backup is valid.

The selected provider freezes the native-family default path at startup. `ENROTH_MM8_MINOTAUR_DEFAULT_PATH`
accepts exactly `light` or `dark` and defaults to Light. Native base/Lord bodies without a registered identity adopt
that path during new-roster construction, existing-save staging and admission of additional configured bodies.
The pass includes inactive retained bodies. Existing built-in choices keep their saved path, and unrelated authored
forms remain independent. A new game's `roster.txt` bodies start with the full HP and SP of the form they adopt. A
`recruits.json` definition with the native Minotaur or Minotaur Lord class and no `classForm` names the default-path
form, so its validation, Inn preview and new bodies use that form. Complete fallible preflight precedes form-identity
publication. Current stats, items, learned state, membership and instance identities remain unchanged. Incompatible
stored magic or equipped items refuse rather than being removed or weakened. The original save remains unchanged
until an ordinary save succeeds.

Face-linked Minotaur creation uses the frozen default. The two explicit registered creation choices select Light
or Dark independently of that default. Native Minotaur quest input uses the existing sealed complete-transaction
adapter, with each base form mapped to its matching Lord. Built-ins have explicit honorary roles in the other
sealed promotion families. Authored participant policies cannot override those reserved identities. Other authored
classes still need their own explicit quest participation policies.

The built-in class forbids helmets, boots and shields independently of body appearance. Plate and Chain still use
ordinary learned-skill and mastery requirements. Save and restore preflight checks equipped owners across all
retained bodies, including inactive/additional characters, before durable publication or world replacement.

These source contracts have bounded accepted creation, adoption, promotion, equipment, guild/mastery and
fresh-process controls. Native quest prerequisites, body/item setup and invalid-equipment witnesses in those
controls are declared fixtures. Complete natural acquisition,
original-save compatibility, appearance/item combinations and installed delivery retain their separate gates.

## Existing mods required for MM8

Use [current mod behavior](mods-and-atlas.md) and its source as the porting checklist. These are delivery requirements,
not statements that the MM7 hooks already work for MM8.

| Feature | Required MM8 result |
| --- | --- |
| Fortune's Turn | Unified chest and non-chest rerolls, ordinary item previews, Reroll/Take behavior and an in-game dice switch. |
| All Artifacts | Lift the random-artifact cap and use collected uniqueness, with an honest generated ledger and unchanged native loot pools. |
| Storage | Durable item storage independent of map refill, with safe deposit/withdrawal and save/reload. |
| Horseshoe skill points | Default-enabled optional popup chooses 2–10 points on horseshoe use. Disabling it restores the native 2-point reward. |
| Fresh vendor stock | Refresh shop banks and guild stock once per eligible visit through MM8's own generator and deadlines. |
| Custom portraits | Validated portrait/mood assets with native fallbacks, bound to roster identity across every active slot and reordering. |
| Armor overrides | Validated MM8 armor AC overrides through MM8 item identities, without changing original archives. |
| Dragoon | MM8 class, promotion, creation/recruitment and save support through the same custom-class/recruit registration contract. |
| Enhanced Minotaur | Full Self and chosen Light/Dark progression, Cleric SP growth and the equipment rules above. |
| Atlas and session status | Separate MM8 launch choices, asset management and an accurate read-only session-mods view. |

Dragoon uses an audited MM8 progression and promotion route. Do not copy MM7's four class forms or native IDs into
MM8's two-tier model. Its Inn candidate and any conditional starting-class rule use the generic registration and
campaign receipts, rather than another hard-coded recruit path.

### MM8 Dragoon source package

The exact MM8 Dragoon opt-in supplies two version-1 registered forms: `enroth:dragoon` and `enroth:dragon-knight`.
Native Knight/Champion numbers are serialization shadows. The package uses its own rules and exact promotion edges.
Creation grants only Spear and Air. Water is an optional learned choice. Fire and Dark are unavailable, while the
promoted form has Expert Light eligibility without granting it. Native Knight stat exchanges, species/artifact
restrictions and native equipment rules remain in force.

MM8 has no middle rank, so the base Dragoon takes MM7's Lancer ceilings. Spear and Armsmaster reach Master. Air,
Water, Plate, Axe, Shield, Bodybuilding, Repair, Sword, Dagger, Bow, Chain, Monster ID, Learning, Meditation and
Perception reach Expert. Dragon Knight keeps MM7's Dragon Knight ceilings, with Grandmaster Spear, Armsmaster, Air,
Water and Plate.

The two-tier mapping uses the established MM7 Dragoon base/final values: HP base40 with growth4/8, Intelligence SP
base5 with growth2/5 and a five-point maximum-SP floor. This floor never refills a depleted saved current value.
The typed rule applies consistently to live derived stats and fresh generic recruit bodies, including explicit
zero-current-mana overrides. No separate current-mana codec or automatic migration is introduced.

Startup combines selected built-in Minotaur and Dragoon forms with independent authored definitions before copied
catalog validation. Exact compiled native Knight reward sites promote Dragoon to Dragon Knight. Other native
promotion families preserve honorary participation, with their original prerequisites, rewards and repeat behavior.
Arbitrary SetClass operations acquire no new permission. Missing form providers refuse required saves. A disabled
Dragoon option is turned on instead, as described below.
The generic recruit manifest may select either registered form, with the normal Inn identity/availability contract.
No new native ID, guessed quest condition or automatic starter loadout is introduced.

The option also registers one built-in recruit, Valkyrie (`enroth:valkyrie`, instance `enroth:valkyrie-ravenshore`).
She is a level 5 human Dragoon with Novice Spear, Air, Plate and Water, face and voice 3 and no starting items. The
Ravenshore Adventurer's Inn offers her for free from the start of a new campaign. An appearance pack that registers
`enroth:valkyrie` on face 3 gives her a custom paper doll. Without one she uses the native face 3 body. Built-in IDs use the reserved
`enroth` namespace, which `recruits.json` may not use, and they validate together with the file's definitions.

Loading a save that needs the Dragoon class while the option is off turns the option on for the rest of the process,
instead of refusing the save. Any saved Dragoon or Dragon Knight body counts, hired or not, so every save that
carries Valkyrie does. When the live resources refuse a slot, the Load menu reads it again against resources that
add the Dragoon class, built the first time a slot needs them, and lists it if those accept it. Loading such a slot
installs those resources before the restore begins, and a refusal before the restore publishes anything puts the
previous resources and the option back. A save that the Dragoon class alone doesn't make loadable, for example one
whose `recruits.json` is missing, stays refused and leaves the option off. A `recruits.json` definition whose class
form belongs to the Dragoon or enhanced Minotaur option is left out, with a warning, while that option is off, so
startup still succeeds and New Game doesn't offer it. The resources with the Dragoon class keep a Dragoon one, so a
save holding that recruit turns the option on like any other Dragoon save. The Atlas preference is not changed, so
the next launch starts with the option off again and the same save turns it back on. While the option is on, New
Game offers the Dragoon and adds Valkyrie, as it does when Atlas turns the option on.

Atlas stores the MM8 preference independently and clears it from sibling-title environments. Ordinary input and
fresh-process controls exercise the named source package. Natural campaign acquisition and installed delivery remain
separate. Executed boundaries live on the [status page](mm8-status.md).

### MM8 vendor-on-entry refresh

The December 12 source connects the independent `ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY=1` capability to native
shop/guild entry. MM7 flags cannot enable it. Each successful shop visit regenerates standard and special banks
once. Each guild visit regenerates all twelve native physical groups once. Buy-tab changes and purchases do not
regenerate stock during that visit. Disabling the option retains native stock/deadline behavior. MM8's original
no-membership guild policy is unchanged. Atlas stores the MM8 preference independently of MM6/MM7.

Round 1 passes regular native input and three fresh-process stock/deadline/purchase continuation phases.
No installed delivery or owner-profile change is claimed by this source acceptance.

<a id="planned-horseshoe-skill-point-choice"></a>

### Horseshoe skill-point choice

The December 12 source implementation binds MM8's native horseshoe to a default-enabled, title-owned choice.
Body or portrait use opens a 2–10-point popup on the native MM8 inventory canvas. Confirmation credits the retained
recipient and consumes the exact cursor item once. Cancel or Escape keeps both item and points. The original
immediate 2-point use remains available when the MM8 option is disabled. MM6/MM7 item identities and switches are separate.

The pending choice pins the native item record, session generation, map and retained character instance. Reordering
follows that character. Inactive or stale recipients, changed cursor ownership and retired sessions refuse without
consumption. Invalid amounts and skill-point overflow cannot spend the shoe. Save remains refused while the popup
is open. Closed-popup ordinary saves use existing native skill-point and cursor/item owners with no new save schema.

Round 1 passes native input, three fresh-process continuation phases and whole-frame hidden review. Installed
delivery, natural horseshoe acquisition and complete feature acceptance remain separate open gates.

### Fortune's Turn coverage

Fortune receipts have an explicit port-owned representation in
[MM8FortuneState](../src/Engine/MM8/MM8FortuneState.h). Nonempty receipts use version2 of `ec8fork.bin`;
neutral sessions retain version1, and existing version1 saves remain readable. The bounded receipt codec preserves
native random-marker bytes and pending/consumed offer state without interpreting native item padding. Runtime
input and hidden rendering controls pass. Native chest, corpse and bookshelf rewards pass bounded fresh-process
save continuation. The installed repair verifies independent session switches and opt-in startup. Native popup
observation, complete source-family/continuation coverage and combined-mod acceptance remain open.
Atlas stores an independent MM8 Fortune choice and passes only MM8 reroll flags to its helper. Chest generation
retains explicit original random-marker provenance; rerolls use MM8's native generator and preserve authored owners.
The first successful chest transfer or deposit ends eligibility. Session switches can leave retained receipts inert.
A chest that ships with MM8's identify flag (0x4) lays out its rerolled loot identified, as it did its first loot.
Every other chest leaves rerolled items that need identification unidentified. The chest receipt records the shipped
flag. Receipts holding such a chest use version2 of the receipt codec, and version1 receipts still load as chests
without it. A chest artifact stays through every later reroll and stays reserved, so repeated rerolls can only add
artifacts, and only taking it collects it.
The authored Arcomage championship reward chest is excluded, preserving its separately inserted unique quest reward.

| Reward source | Port requirement |
| --- | --- |
| Random chest loot | Keep original random-slot provenance. Preserve fixed items, flags, traps and eligibility. Taking loot closes reroll eligibility. |
| Random monster loot | Reroll the ordinary MM8 gold/drop/item result. Take pays once and retires the source once. |
| Clicked random event items | Reroll only the random item. The event's other effects execute once. Fixed or quest rewards keep their normal route. |
| Bookshelves with random rewards | Include random books and other eligible items through the shelf's native pool. Fixed books, quest items and lore-only shelves keep their native behavior. |
| Bounties | Use the MM8 eligible pool, current period and completion state. A killed or claimed bounty cannot be rerolled. |
| Reward trades/services | Bind MM8's actual equivalents of the existing reward-exchange hooks. Consume payment once and preserve the service's native item pool. |
| Weapon Enchant Item | Reroll only a successful eligible random weapon enchantment. Spend the original cast's mana and recovery once. |

The MM8 source adapters use separate exact launch flags (`ENROTH_MM8_MONSTER_LOOT_REROLL` and the chest-only
`ENROTH_MM8_CHEST_REROLL`) and independent MM8 monster/other-loot session checkboxes. Non-chest previews reuse the
shared popup with native MM8 gameplay draws, item records and artifact availability. Corpse and clicked-source
receipts include the native map respawn generation; pending transactions reopen without repeating native costs or
event effects. Consumed world transactions return to the native prerequisites so an authored reset can admit a
new reward. Ore trades use MM8's own complete payment/reward signatures. Bounties retain the current period and
native NPC versus town-hall pools; killed, claimed and NPC-progress refusals cannot reroll. An open MM8 bounty
popup retains its physical board key, complete native payload and session epoch. A changed board or session refuses
before RNG; only that popup's successful reroll refreshes its payload fence. Successful weapon
Enchant Item uses MM8's native weighted pool without repeating the cast's mana or recovery. Native by-ID shelf
books retain their authored identified initialization; viewing a preview changes no item flags.
Completed receipt metadata compacts only with native authority: current Removed corpses and proven retired map
generations can retire consumed rows. Repeated world and paid sources keep their latest numeric consumed serial
plus every pending offer. Unknown receipt keys remain intact but acquire no authority to resume a native event.
A pending ore offer is exempt from generation retirement, because the smith already holds the ore. It survives a
refill of the smith's map, the next topic click reopens it without a second payment, and Take hands it over once.
The Murmurwoods tree that takes a Topaz for a random level 3 weapon, armor, scroll, ring or misc item is MM8's other
paid trade. Its offer is a paid receipt too, so it survives a refill of Murmurwoods and the next click on the tree
reopens it without taking another Topaz. Rerolls keep the item type that the tree's own lottery chose. The tree's
other gems trade for fixed items and gold and stay native. The popup of both paid trades is titled "Trade result".

The paid-ore input controls use the original house doors, residents and displayed topics. Ore acquisition and
native roster/storage setup are explicit fixtures, not campaign claims. Regular controls distinguish six native
provider entries and six treasure tiers, held-versus-bag payment order, occupied-cursor refusal and a new paid serial.
The separate four-process `MM8FortunePaidProfile` checks one provider's pending, disabled, resumed and claimed state.
A second matching bag ore is retained as a sentinel against paying twice. Restore compares saved RNG before map
callbacks, and transaction RNG comparisons stay inside paused house input. No conversation lease is serialized.
These native-provider input and paid-file continuation controls have bounded source acceptance. Complete source
families, natural acquisition and final combinations retain their separate acceptance rows.

MM8's open weapon-enchantment popup retains the queued session, character-instance and native-item fence.
Each Reroll resolves that retained character, requires current active membership and the same physical record with
the expected native payload, and refreshes the payload fence after its own accepted change. Temporary enchantment
animation flags are excluded from this comparison. A changed same-ID record or session refuses before RNG.
An exactly identical native payload at the same record index has no separate lifetime serial in this format.

Enchantments and bounty rerolls are already applied to their native item or board. Keep and Escape retain that
result and do not refund the original spell cost. They do not create paid-ore-style pending receipts. The isolated
enchantment and bounty profile controls use those existing owners. Their declared skill/item/combat/RNG fixtures
are not trainer, loot or naturally acquired campaign evidence. Executed boundaries live on the [status page](mm8-status.md).

Ore's typed native item pool is 1–499 and does not enter the ANY-only artifact trial. Its first preview has no
artifact-ledger exclusion, while normal held-item delivery checks still apply. The provider/tier matrix takes the
first preview directly. Initial and rerolled previews preserve the native generated ledger.
An ANY producer's artifact preview invokes the native factory and rolls its temporary reservation back before
publishing the offer. Take reserves that native artifact once. The bit represents generated or reserved state,
including original new-game reservations, rather than a separate ledger of items collected by the player.

The artifact producer controls use native RNG inputs, physical corpse interaction and actual generated receipts.
The four-process artifact profile preserves two coincident pending previews, first claim, a fresh-process duplicate
refusal and a legal reroll excluding the reserved artifact. Acquisition/encounter/RNG setup is declared fixture
state. These controls introduce no collected/storage owner or save schema of their own. Executed results live on
the [status page](mm8-status.md).

The adapter census records an MM8 route or an evidence-backed absence for each source family. Do not copy MM7 ore
event IDs or MM6 Circus scripts into MM8, and do not silently omit an MM8 equivalent that exists.
MM7-specific diagnostic setup, such as its one-time dragon corpse, is not a portable MM8 world event.

Bookshelves are an explicit required source, even when their implementation shares the clicked-event adapter.
Audit native shelf prerequisites, reward type, treasure level, exclusions, costs, traps and consumption/reset rules.
Use the shared preview/Reroll/Take flow under Chests & other loot. Reroll only the eligible random reward, with other
event effects executed once. Preserve consumed-source and required pending-offer receipts across repeated clicks,
cancel/exit, failed delivery, dungeon exit/re-entry, fresh reload and mod toggles. A refill restocks the shelf and
clears its pending offer, as it clears a pending corpse offer. Receipts that nothing can claim again are pruned when
their map loads, so saves stay bounded. Full inventory or an occupied cursor cannot duplicate or silently discard the
reward. Previews neither identify nor collect the item.

Keep the launch switch distinct from the per-session non-chest dice checkbox, including chest-only compatibility
where the existing UI exposes it. Previewing does not collect an artifact or consume eligibility. Accepted rolls
follow the title's real RNG and generation rules. A Take/cancel/exit path cannot duplicate a reward, charge twice or
replay a quest. Item previews do not identify items as a side effect.

Persist collected-artifact state, chest provenance, consumed sources and any required pending-offer receipt through
the shared MM8 save service. Use an explicit versioned extension when necessary, not an unverified native pad byte.
Test travel away/back, respawn, save/reload, mod disable/re-enable and combinations with All Artifacts and Storage.

### MM8 artifact collection policy

The exact MM8 All Artifacts opt-in keeps the native random pool of 43 artifacts, IDs500–542. Native mode excludes
generated or reserved artifacts. Collection mode also excludes the independent collected history, so no roll makes a
second copy of an artifact. A timed refill keeps artifacts and relics left in chests or on the ground, and Wizard Eye
shows them as purple minimap dots and marks possible artifact loot in lilac with the default
`gameplay.fix_potential_artifact_minimap`. With the default `gameplay.fix_persistent_artifact_loot`, artifact-bearing
corpses and unlooted artifact-capable corpses survive refills and reloads in either mode. Artifact-capable corpse
loot is rolled at inspection, with rerolls available through Fortune's Turn. Artifacts placed in shipped maps are
excluded before the party visits those maps, alongside the twelve native starting reservations. The same setting
keeps the artifacts that the fourteen tier-seven floor spawn points of Dragon Cave, Castle of Fire, War Camp, Escaton's
Palace and Old Loeb's Cave roll on the first visit. Each stays through every refill until the party takes it, in
either mode, and its spot never rolls another. A chest artifact the party took, like the Snake from Dragon Hunter's
Camp, doesn't come back when its map refills.
Actual generation continues to set the native generated bit. Fortune previews restore temporary reservations.

[MM8ArtifactCollection](../src/Engine/MM8/MM8ArtifactCollection.h) owns the separate initialized collection state and
pure availability policy. Initial adoption uses physically owned item IDs, never generated bits or pending previews.
Later scans cannot reset that history. Acquisition records are monotonic: loss and transfers do not reopen a collected
artifact. Once initialized, physical acquisitions while the option is disabled must still be retained for re-enable.
The title runtime owns the complete retained-roster, cursor and storage scan and the persisted state.

Fortune Take uses the same selected policy as generation. An existing generated reservation refuses in both modes,
and in collection mode a collected artifact refuses as well. Preview, Reroll and refused Take do not record collection. The grouped generator and
genuine-corpse controls declare their encounter, native-ledger and RNG fixtures. Ground, supplied chest/shop and
storage transactions retain independent physical-owner checks. Broader reward families and natural acquisition
remain separate acceptance. Executed boundaries live on the [status page](mm8-status.md).

### Storage and other port-specific boundaries

The MM8 source uses an explicit mod-owned stash, separate from map chests and their refill generations.
`ENROTH_MM8_STORAGE=1` enables ordinary Session mods access. `ENROTH_MM8_ALL_ARTIFACTS=1` selects artifact policy
independently. Atlas saves the two choices separately and clears their variables from sibling-title launches.
Turning storage off hides its controls while preserving every stored item in subsequent saves.

[MM8Storage](../src/Engine/MM8/MM8Storage.h) retains up to 4096 concrete native item records. Backpack deposits pin
the retained character, physical record and exact raw item. Held deposits transfer the exact cursor owner, even
when recovery leaves no character selected. A selection change still invalidates the open screen.
Withdrawals require an empty cursor, an acting selected character and backpack space. Each operation stages item
checks and allocation before publication and fences the session and stash revision. Replayed or stale input refuses.
Deposit, withdrawal, loss and map refill never clear artifact collection history. Raw owner, padding, charges, flags
and expiration bytes remain item-owned through these transfers.

The native generated ledger stays in native Party storage. Collection and stash state use version3 of `ec8fork.bin`,
or version4 once the Seer's artifact history is nonempty.
The producer schema declares collection and nonempty storage as independent required capabilities, bits6 and7.
Older readers refuse those capabilities before publication. Neutral and Fortune-only owners retain versions1 and2.
Detached restore validates every stored item against copied MM8 definitions before replacing the running world.
Options may be disabled without discarding compatible state. Unsupported future capability readers refuse instead
of selecting an older backup that loses collection or storage. Ordinary-file controls include a disabled write and
fresh re-enabled continuation. No installed delivery is claimed.

With `gameplay.fix_mm8_seer_quest_item_ownership` enabled (the default), the Seer also checks dismissed recruits,
Storage and the party's map records for items on her native quest list. An item deposited in an opened chest
still has an owner. Some elemental planes have spare Hearts in unopened chests with no reachable interaction,
so unopened chests do not block recovery for the native quest list. Artifact and side-errand recovery count all chests.

Vendor refresh covers each MM8 shop/guild service and its relevant school inventories, once per visit. Tab switching
does not refresh again. Closed/banned houses remain refused. Normal deadlines apply again when the option is off.

Optional MM8 HUD portraits and armor overrides have independent Atlas controls and use `ENROTH_MM8_MOD_DIR`.
Their flags are `ENROTH_MM8_PRIVATE_PORTRAITS` and `ENROTH_MM8_ARMOR_OVERRIDES`; only literal `1` enables each.
The launcher clears foreign-title flags. These features add no required save capability; ordinary native profiles
load with optional art absent or disabled.

Portrait files use `portraits/<hex(namespace)>/<hex(key)>/face-<nativeFace>/<mood>.png`, keyed by retained instance
and current native face. Normal art is required before mood art can activate. PNGs are bounded to 4 MiB and 32–512
pixels per dimension, then sampled onto the native 59×79 HUD canvas. The cache is bounded to 64 identity/face pairs
and 64 MiB of decoded source images, with resource and session generations. It uploads textures only when rendered.
Native fallback handles absent or invalid art; missing death/eradication art preserves native condition presentation.
Required registered appearances take precedence even when cosmetics are disabled and still refuse missing providers.
All five occupied positions, inactive owners, reorder and fresh reload have bounded acceptance using synthetic art.
This supplies no new illustrated pack, voice or paperdoll.

Startup-only `armor.tsv` accepts at most 32 rows of native item ID, base AC and AC bonus separated by tabs. Each
value is 0–100, IDs are 1–802 and must name body armor. Every row validates before any override publishes; invalid
input leaves native templates intact. Original archives are unchanged. Status APIs expose disabled, missing,
loaded or ignored with counts, and startup logs summarize loading. The MM8 session panel displays effective counts
and native fallback status without changing items or launch options. Its actual-input and hidden-frame controls
have bounded source acceptance. Valid, disabled and invalid startup processes all pass native armor equip/AC
controls. Four MM7 portrait slots, raw MM7 item IDs and MM7 launch flags are not MM8 contracts.

**Session mods** names disabled class options that keep configured recruits out of the Inn, even when the catalog
has no other hires. Missing registered recruit art is shown as a native fallback. The Arena torches row reports
whether the session loaded the optional MM7 art, needs that art or has the fix turned off.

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

## Optional upscale artwork

The owner's 2026-12-16 selection uses plain upscaled original sprites for the optional MM8 game-use pack.
Generated reconstructions remain retained private experiments. Claude owns MM8 pack production.
The source scale adapter accepts independent bitmap and sprite resolution multiples 1, 2, 4 and 8 for a separate
data root. The sprite-only MM8 pack uses world bitmap scale 1 and sprite scale 4, retaining original world textures.
It keeps original map UV repetition and logical monster-portrait and trap-sprite sizes. Launch-only scales restore
the prior configuration values before writing settings. Original artwork uses both scales at 1. Legacy combined
packs specifying only world scale infer the same sprite scale. Existing MM8 session/profile and
provider admission remains in force.

The December 16 installed replacement delivers the compatible helper and validated optional plain pack. Hidden
native/upscale comparisons preserve world and UI geometry, monster portrait bounds, actual trap spawn position
and damage, and Perception highlight phases. Both native and upscaled natural dungeon journeys pass acquisition,
return, reward, paid training and fresh reload. Copied-profile captures verify active scales and restoration of
prior settings on normal exit. Atlas gates the independent sprite option against the actual helper capability.
Generated artwork remains preserved. UI framebuffer scaling, complete animation playback and broader campaign
acceptance remain separate.

## Source

- [Appearance provider](../src/Engine/MM8/MM8AppearanceCatalog.h),
  [appearance contract controls](../src/Engine/MM8/Tests/MM8AppearanceCatalog_ut.cpp)
- [MM8 architecture](mm8-architecture.md), [MM8 data and rules](mm8-data-and-rules.md)
- [Recruit identity catalog](../src/Engine/MM8/MM8RecruitCatalog.h), [Native offer integration](../src/GUI/UI/NPCTopics.cpp)
- [Custom definitions and factory](../src/Engine/MM8/MM8CustomRecruits.h),
  [shared roster transactions](../src/Engine/MM8/MM8RosterActions.cpp),
  [ordinary Inn controls](../test/Bin/GameTest/GameTests_MM8CustomRecruits.cpp)
- [Fork state](../src/Engine/Snapshots/MM8ForkState.h), [producer schema](../src/Engine/Snapshots/MM8SessionSchema.h)
- [Owned session resources](../src/Engine/MM8/MM8SessionResources.h), [session persistence](../src/Engine/MM8/MM8SessionPersistence.h)
- [Mods and Atlas](mods-and-atlas.md), [MM7 Dragoon](mm7-dragoon.md)
- [PrivateMods.h](../src/Engine/Mods/PrivateMods.h), [PrivateMods.cpp](../src/Engine/Mods/PrivateMods.cpp)
- [UIMonsterLoot.h](../src/GUI/UI/UIMonsterLoot.h), [MM6FortunesTurn.h](../src/GUI/UI/MM6FortunesTurn.h)
- [VendorRefreshMod.h](../src/GUI/UI/Houses/VendorRefreshMod.h), [MM7SessionMods.cpp](../src/GUI/UI/MM7SessionMods.cpp)
- [MM6ArtifactCollection.h](../src/Engine/MM6/MM6ArtifactCollection.h), [MM6ChestReroll.h](../src/Engine/MM6/MM6ChestReroll.h)
- [ItemTable.cpp](../src/Engine/Tables/ItemTable.cpp), [GameBuild.swift](../launcher/GameBuild.swift)

See also: [Implementation plan](mm8-implementation-plan.md), [MM8 status](mm8-status.md), [Mods and Atlas](mods-and-atlas.md)

## Custom recruit rows outside the MM8 checklist

The owner moved these rows off the MM8 acceptance list, which keeps only the enhanced Minotaur of the custom
character mods. Their recorded progress stays here for later work.

- **CUSTOM-06** Validate portrait/mood sequences, voice, body/paperdoll bindings and native fallback behavior.
- **CUSTOM-14** Keep delayed casts, actor/projectile sources, buffs, selection, portrait caches and beacons
  identity-safe through reorder.
- **CUSTOM-44** Register arbitrary appearance/model providers independently of class identity. Validate required
  artwork, equipment fitting, fallbacks, saved provider versions and mixed class/body combinations.
  A detached copied catalog now validates explicit appearance/model dependencies, decoded assets, exact selected
  pose/equipment contracts and declared fallbacks. Native template requirements now come from the selected item
  table, body policy and the live recipe's semantic roles, including explicit permitted sublayer omissions.
  A strict detached appearance-file loader now materializes PNG assets with bounded streaming, complete selected
  contracts and explicit fallback/refusal. Required current/previous appearance/model identities now survive complete
  retained capture/staging and ordinary-file resave, with provider refusal before native-backup substitution.
  Detached model scenes now select native semantic poses and fits independently of the wire shadow, with physical
  item ownership, logical-canvas picking and refusal when the current item has no active layer. Selected-data
  controls cover all 30 native template contracts. Exact registered selections now draw projected body/equipment
  layers and HUD portraits, with shared drawn/picked pixels and stale-cache refusal. Copied providers exercise
  fifth-member equipment removal, detail thumbnails and exact portrait frames without changing native face IDs.
  Ordinary equipment changes now validate final body/detail projections on copied inventories before mutation.
  Selected model fits replace native-shadow body restrictions, while class artifact rules remain separate. Detail
  ring input uses projected targets and exact physical owners. Profile startup now loads appearance files against
  selected renderer contracts into the same owned class/recruit bundle. Creation selects registered art with
  independent explicit starting classes, staged fitting/previews and preserved native voice. Inn cards/previews
  use registered busts across dismissal and rehire. Save/read/direct-restore admission now validates both rendered
  views for every retained registered model, including inactive bodies, before publication or backup selection.
  Ordinary appearance files pass separate-process creation, manual save, reload, equipment input, quicksave and
  retained reload with a hidden loaded-inventory capture. Missing/changed providers and clipped arm/detail fits
  refuse without mutating saves. Existing-character model changes, custom-recruit model selection and complete
  per-item visual acceptance remain open. Creation now uses the native panel/control layout, with the independent
  class selector inside its field. Installed and owner visual acceptance remain separate.
