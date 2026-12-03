# Custom character artwork guide

An artist-facing checklist for a Dragoon-like class, an individual recruit, or a completely new player appearance.

## Choose the scope first

A custom **class** changes rules. A custom **recruit** is one retained character instance. A custom **model** changes
appearance. They can be combined, but each needs a separate definition and acceptance boundary.

In this engine a player's model is a **2D layered paperdoll plus portraits**, not a required 3D mesh, skeleton or
animation rig. You may use a 3D tool to produce the images, but the current renderer consumes images and fitting
metadata. A recruit standing in the world would additionally need actor sprites. Those are a separate feature and
are not required for a recruit who joins through the Adventurer's Inn.

| Goal | New artwork needed | Current boundary |
| --- | --- | --- |
| Extra native-compatible MM8 recruit | None | Uses installed native assets. Durable acceptance is separate. |
| Dragoon-like class, existing body | Optional emblem and portraits | MM8 class packs can reuse native art; Dragoon content remains planned. |
| Unique portrait, existing body | Portrait set, optional Inn bust | MM7 static moods exist. They are not MM8 identity bindings. |
| New body | Portraits, bust, body/hands, gear fits | Needs appearance registration and renderer integration. |
| World presence or new voice | Actor animations or voice-event set | Separate optional resources, not inherited from the portrait. |

The MM8 recruit manifest accepts native class shadows, optional exact registered class forms, existing native
portrait/voice IDs and explicit empty starting equipment. The [class pack guide](mm8-custom-class-pack-guide.md)
provides a verified ordinary-file example with native appearances; additional artwork is optional for that path.
It does not accept a new class ID, a PNG path, a paperdoll name, a world model or an arbitrary voice pack. See
[MM8 custom characters](mm8-mods-and-custom-characters.md) for the actual schema and persistence contract.

## Use MM7 Dragoon as a mechanics reference

The implemented MM7 family is Dragoon → Lancer → Dragon Knight or Dread Lancer. Spear and Air are mandatory at
creation. Air and Water reach Grandmaster at the final tier, alongside the martial progression. The Light final
class can train Expert Light and the Dark final class can train Expert Dark. Those are trainable ceilings, not
free spells or mastery. Fire is excluded. HP starts at 40 with tier growth 4/6/8. Intelligence supplies SP with tier
growth 2/3/5 and a minimum five-SP pool.

It reuses native portraits, voices and paperdolls. The words “Dragon Knight” do not require a dragon-shaped body.
Its optional emblem is independent from those assets. Promotion eligibility uses a bounded Knight quest adapter,
and the class retains its own identity in saves. It adds neither the retired elemental damage packets nor a final
special ability. The authoritative skill ceilings are in `mm7_data.cpp`, rather than the name or look of the class.

For a similar new design, specify starting skills, all promotion tiers, mastery ceilings, HP/SP growth, spell access,
equipment restrictions, promotion quests and missing-definition load behavior before commissioning art. MM8 has
its own class and promotion model. Do not copy MM7 numeric IDs or its four class forms across three tiers into an MM8 definition.
The existing MM7 Dragoon implementation is a reference, not an already generic MM8 class plugin system.

## Illustrated delivery examples

Both plates below are original geometric diagrams. They contain no extracted game artwork. Their figures show
asset roles and alignment, not final production art or a loader-ready character pack. The numbered native portrait
slots deliberately do not claim to reproduce the game's frame-to-expression mapping.

![Original examples of class emblem, portrait frames, Inn bust and static mood variants](custom-character-art-portraits.svg)

![Original examples of layered bodies, grip pieces, fitted equipment, special forms and optional resources](custom-character-art-layers.svg)

## Portraits, class emblem and Inn art

| Artwork | Count / size contract | Delivery notes |
| --- | --- | --- |
| Class emblem | One optional MM7 Dragoon image, drawn at 48×48 | Keep its silhouette readable at display size. |
| Native animated HUD set | MM7/MM8 cache 56 textures per face, numbered 01–56 | Table-driven expressions and timing. Not 56 emotions. |
| Native portrait dimensions | Inspected matching references are 59×79 | Match the actual provider canvas, not the hit rectangle. |
| MM7 static override | One `normal.png`, up to 19 other moods | Optional static fallbacks, separate from native animation. |
| MM8 Inn bust | Reference 63×73, selected preview 126×146 | Registered appearances bind the bust independently of the native wire face. |
| Creation appearance | Normal portrait, bare body and UI background | MM8 reuses frame 01 and a separate 172×378 background region. |

The current MM7 private PNG loader accepts each dimension from 32 through 512 and files up to 4 MiB. Its static
portrait replacement scales to the selected native image's dimensions. The Dragoon emblem uses the same image
admission limits and its own 48×48 display rectangle. These limits do not define a new MM8 PNG registration path.
An Inn bust must read well on its small card and enlarged preview. The current lookup is face-number based. Keep
the panel background separate from the body, which MM8 creation centers independently.

For the native animation route, include idle/blink/eye movement, affirmative/negative reactions, smiles, sadness,
fear, casting, damage strengths, sleeping, unconsciousness and the condition expressions the title actually selects.
Talking jumps among four table heads: Talk, Mouth Open Wide, Mouth Open A and Mouth Open O. Each has its own table
animation and positive duration. Approve actual playback and timing. Four isolated mouth PNGs alone do not replace
the whole table and its frame resources.

The optional MM7 static-mood filenames are:

```text
normal  talk  smile  sad  hurt  pain  afraid  cast  sleep  unconscious
weak  cursed  drunk  insane  sick  paralyzed  stone  zombie  dead  eradicated
```

Place those PNGs below `portraits/1/` through `portraits/4/` in the directory selected by `ENROTH_MM7_MOD_DIR`.
A legacy `portrait-1.png` through `portrait-4.png` can supply the normal image. This loader is keyed by **party
slot**, not stable character instance. A mood image overrides only the expressions mapped by its code. Missing
ordinary moods fall back to normal, pain can fall back to hurt, and unconscious can fall back to sleep. Missing
custom death/eradication images keep the native art. Do not rename these directories to custom MM8 instance IDs
and expect the current loader to resolve them.

Use separate layered source files even if the same painted head supplies the HUD and bust. Keep small features
readable at native resolution. Review the oval/frame crop, enlarged preview and fifth HUD position separately.
Dead/eradicated markers, invisibility treatment, petrification and buff indicators may reuse shared effects. They do
not require a duplicate complete portrait set unless a bespoke effect is part of the design and supported by its loader.

## Bare body and hand poses

Work in a consistent logical screen scene. The shared MM7 paperdoll hit region is 164×345, while individual source
bitmaps can extend beyond that region with transparent margins. One inspected MM7 body is 173×353 and an MM8 body
reference is 131×324. These examples are not universal body dimensions. The actual piece size, its placement offset
and the title's clipping region jointly determine the result.

Keep a full-resolution layered master with body origin, eye line, shoulder sockets, waist, feet, weapon grips and
an outline of the destination screen. Export cropped transparent pieces with explicit integer offsets from one
origin. A different crop must update its offset. Do not resize the body when equipping an item.
Count one complete set for each distinct body variant you actually support. A single-character appearance need not
invent another sex or a promotion costume. Reusing an existing body shape may permit its existing equipment fits,
but a new head, hair or horns still needs helmet/collar occlusion review.

MM8's creation preview needs the bare torso/legs and both relaxed arm pieces. It uses the inventory recipe's
relative offsets and fits the complete visible silhouette into the creation scene with one shared transform.
Transparent margins in a torso bitmap do not define the model bounds. A bare body image by itself leaves the arms
missing. The room background remains a separate layer. See
[the native bare-body recipe](../src/GUI/UI/MM8Paperdoll.cpp) and
[the creation window](../src/GUI/UI/MM8PartyCreation.cpp).

The existing borrowed MM8 Minotaur adapter is a useful seven-piece appearance example:

| Piece | Purpose |
| --- | --- |
| Bare body | Visible skin, head and base clothing beneath equipment. |
| Left hand relaxed (`lhd`) | Empty-hand pose. |
| Left hand support/open (`lho`) | Alternate support pose for a two-handed grip. |
| Left hand closed (`lhu`) | Equipped off-hand grip and foreground fingers. |
| Right hand relaxed (`rhd`) | Empty main hand. |
| Right hand equipped (`rhu`) | Holding pose beneath the main-hand item. |
| Right foreground grip (`rhb`) | Fingers painted above the main-hand item. |

These suffixes describe that adapter's consumed resources, not a universal new-model manifest. The shared MM7
human renderer has a different six-piece base set: body, left arm down/up, right hand, left palm and left fist.
Do not assume a Minotaur sheet can simply replace a human sheet by matching file count.

Deliver every pose reachable under the model's equipment rules. At minimum review no items, a one-handed weapon,
weapon plus shield, two-handed weapon, spear, dual wield and bow storage whenever legal. If a pose cannot be reached
because a race genuinely forbids its equipment, document that rule and validation instead of silently omitting art.

The current borrowed Minotaur renderer rotates off-hand weapon images counterclockwise and transforms the grip
anchor with that image. Closed fingers then cover the grip. Its MM6/MM7 fit applies one fixed 80% transformation
about a shared scene origin to body and all equipped layers. This is a specific adapter, not a recommended global
scale for every new appearance. Approve the whole scene at one consistent scale.

## Equipment layers and fitting

Changing body shape is more work than drawing one nude figure. Every legal visible equipment family needs a
compatible model or an explicitly selected compatible fallback, with exact attachment metadata. The number of
exports depends on legal equipment, distinct silhouettes and required body variants. There is no honest universal
“one armor image per character” total.

| Family | Required fitting/artwork decisions |
| --- | --- |
| Body armor | Torso fit, shoulders and sleeves for every consumed pose/body variant. Retain leather, chain, plate and unique-item distinctions where supported. |
| Cloaks | Back piece behind the body and front collar over the chest. Some styles use a third front piece. Fit around shoulders, neck, horns, hair and weapons. |
| Belts | Waist position and front overlap with armor/cloak. A belt icon alone is not necessarily the fitted waist layer. |
| Boots and helmets | Correct feet/head shape, hair or horn occlusion, and any required alternate pose. Omit only under explicit equipment rules. |
| Main/off-hand weapons, wands, shields | Grip anchors, handedness, rotation, foreground fingers and click target. Check long weapons against the backpack boundary. |
| Bow/crossbow | Stored/back position and overlap with cloak/body. This is not an in-world firing animation. |
| Rings, amulets and gauntlets | Normal inventory/detail icons. The Minotaur adapter displays these in the equipment detail view rather than floating over the body. |
| Special/unique equipment | A compatible fit plus an approved appearance distinction. Preserving the item's identity, rules and grid footprint is mandatory. |

Read draw order from the selected renderer. The Minotaur path broadly draws stored bow/back cloak, body and arm
poses, fitted armor, cloak front, belt, main hand, weapon, foreground grip, then off-hand weapon and fingers.
This is an example, not a promise that MM7 human or future MM8 model paths share one identical order.

Art and hit testing must use the **same transformed image**. Clothing and weapon layers select the topmost pixel whose
alpha is greater than zero; native MM8 jewelry instead uses rectangular targets, including transparent holes.
The unavailable-body panel uses bounded thumbnails with full 32-pixel cell targets so thin items remain removable.
Even an almost invisible stray pixel in an alpha-tested layer can intercept a click. Crop or clear accidental
pixels, test overlapping items and confirm the correct item can be removed. Inventory icons and item grid sizes are
independent from fitted paperdoll layers. The shared inventory view uses 32-pixel cells, with footprints supplied
by the matching item catalog. Do not stretch an inventory icon into a fitted armor texture or change its footprint
as part of body fitting. Changing a fit must not change gameplay item IDs or physical inventory slots.

## Conditional forms, shared effects and optional resources

- **Lich/zombie/transformation forms:** define whether face, voice, body or all three change, plus the restoration
  binding. Only create alternate art where the title/class actually uses that form. Saved previous-face/voice
  identity must remain resolvable.
- **Underwater suit:** MM7 has a dedicated suit body/arm renderer. A custom MM7 appearance needs an approved suit
  policy if it can enter that sequence. This is not a universal MM8 artwork requirement.
- **Flight, invisibility and petrification:** reuse the selected title's existing feet/pose hooks, tint, alpha and
  overlays where appropriate. Add artwork only for a deliberately different supported effect.
- **Voice:** existing voices need no new recordings. A new voice needs a complete event-to-clip/variant map,
  supported audio format, gain and silence handling. Attack, hurt, casting, skills, item interactions, refusals,
  rest and condition reactions can use different events. One greeting file is not a complete character voice.
  The current MM8 `voice` field selects a native binding and is not a new audio-directory loader.
- **World NPC/monster:** add sprite-frame/action definitions, direction bindings, timing, palette/transparency and
  collision/gameplay metadata only if the character must appear as an actor. Actor graphics use action frame
  groups and up to eight directional bindings, including supported mirroring rules. Do not manufacture an eight-view
  player sprite sheet just for an Inn-only recruit. A 3D world mesh is not consumed by the current actor renderer.
- **New spells or abilities:** only genuinely new visuals need spell/effect resources and icons. Changing a class's
  access to an existing spell can reuse that spell's installed art and sound.

The optional actor animation contract has eight named slots: standing, walking, melee attack, ranged attack,
getting hit, dying, dead and bored. Frame counts and directional reuse come from the selected sprite definitions,
not a universal sheet length. Agree those definitions before estimating a world-sprite commission.

## Export and artist handoff

Use original artwork or assets whose license permits the intended distribution. Native artwork can be read from
the owner's installation for private play, but it must not be copied into this repository, this guide or a public
character pack. The SVG plates are original schematics and may accompany this repository under its existing license.

Keep editable source masters separate from runtime exports. For proposed custom-image delivery, use RGBA PNG with
transparent outer pixels, no painted checkerboard and no white/black matte. Preserve crisp edges at the intended
logical scale. This is an authoring recommendation, not an assertion that the current MM8 manifest accepts PNGs.
Native LOD resources use their own indexed-color and transparency rules. A future importer must convert them
explicitly instead of guessing that a particular RGB color is transparent.

Include a small metadata sheet with stable appearance ID/version, title, every file's role/dimensions, origin and
anchor coordinates, body variant, layer order, legal equipment, frame/expression timings, voice reuse choice and
license/credit. Keep gameplay class IDs, recruit instance IDs, item IDs and appearance IDs distinct. Provide a
contact sheet at native display size and one exploded equipment composite. Do not use party slot as permanent identity.

A useful commission brief for a “Storm Lancer” would therefore contain:

1. A Dragoon-like rules brief with its own promotion and class IDs, keeping MM8 mechanics separate from MM7.
2. A choice between reused native human appearance and a new appearance. Native reuse needs no body repaint.
3. If new, the portrait frame/mood plan and Inn bust, bare-body/hand pose list and equipment compatibility sheet.
4. A declaration of shared voices, condition effects and spells, or the separate replacement resources being commissioned.
5. Original source files, transparent exports, attachment metadata and licensing/credits.

## Detached MM8 appearance file contract

The [appearance file loader](../src/Engine/MM8/MM8AppearanceManifest.h) accepts `mods/mm8/appearances.json` and PNG
paths below `mods/mm8/appearances/`. This is a validated authoring API. Selected-profile startup, live rendering,
character selection and fresh-process registered-art acceptance still need integration before a pack is playable.

The root has exactly `version: 1`, `game: "mm8"`, `assets`, `models` and `appearances` arrays.

| Entry | Required fields | Policy |
| --- | --- | --- |
| Asset | Namespaced `id`, relative `path` ending in `.png` | `optional: true` permits a missing file. A referenced missing image also needs a usable explicit fallback. |
| Model | `id`, positive `version`, `nativeTemplate`, `canvas: [width, height]`, `poses`, `equipment` | Every selected pose and equipment fit must be covered. |
| Pose | `key`, ordered `layers` | Each layer has `art`, `position: [x, y]` and optional boolean `rectangularHit`. |
| Equipment fit | Native `item`, `pose`, `part` | Exactly one of `layers`, `inventoryThumbnail: [x, y, width, height]`, or contract-permitted `hidden: true`. |
| Appearance | `id`, `version`, `nativeShadow`, `name`, `model`, `portraits`, `innBust`, `creationBackground` | Exact model ID/version and 56 portrait bindings. |

Every image binding has `image` and optionally `fallback`, both declared asset IDs. For example, a layer's `art`
may be `{"image":"example:coat","fallback":"example:neutral-coat"}`. The primary's asset declaration may be
`{"id":"example:coat","path":"storm/coat.png","optional":true}`. A present damaged primary refuses instead of
silently selecting the fallback. Reusing one image for multiple portrait slots still requires 56 explicit bindings.

The native template selects the independent equipment/pose contract, not the appearance's stored face shadow.
The selected game-data provider supplies that contract. Authors cannot remove required fits or permit additional
hidden parts by editing the recipe. The complete provider is returned only after all definitions and images pass.

Limits are 1 MiB JSON, nesting depth 32, 4 MiB per encoded image, 64 MiB total encoded images and 64 MiB decoded
pixels. Each image and model canvas is at most 512 by 512. Unknown or duplicate properties, coerced numeric types,
unsupported IDs and noncanonical paths refuse. The supplied filesystem owns physical root and symlink policy.

## Renderer and registration work still required

The MM8 source now has a native face/layer resolver and equipment path, and shared arm caches accommodate five
members. It preserves all thirty accepted numeric face IDs. Twenty-eight have supplied native body layers.
The last two table slots lack both portrait and body art and show a neutral unavailable-body panel with removable
equipment icons when explicitly selected. A retained numeric face ID
does not guarantee installed portrait images; missing portrait art keeps a missing-art indicator instead of
substituting another identity. Hidden fitting captures cover the native body, fallback and special skill rows;
broader input verification remains pending. This does not establish arbitrary custom-model registration.

Ordinary class/rule registration, native-appearance recruitment and required class-provider save compatibility are
implemented. Custom appearances now have copied definitions, file validation and required saved current/previous
appearance/model identities. Missing exact saved providers refuse before publication or native-backup substitution.
The selected-profile loader now includes appearance files with renderer-selected contracts. Registered HUD,
paperdoll, creation and Inn consumers resolve the selected provider. Creation preserves the chosen class, stats,
skills and existing native voice, and stages fitting and owned preview images before publishing an appearance.
Ordinary equipment changes preflight both displayed views. Copied providers cover five-member input, creation,
dismissal and rehire. Existing-character model changes, rendered-fit admission while loading saved worlds and
full selected-profile fresh-process registered-art acceptance remain open. New definition defaults must not
overwrite saved bodies. New voice/audio providers remain separate work.

Acceptance includes ordinary creation/recruitment, portrait reactions/talking, fifth member and empty slots,
all legal grip/equipment combinations, click removal, detail view, special forms where applicable, inactive state,
manifest reorder/insertion, missing assets and fresh-process save/load. Use a few representative hidden frames for
actual fitting defects before any broader render matrix. Existing native reuse passing does not close this work.

## Source

- [MM7 Dragoon](mm7-dragoon.md), [class mastery tables](../src/Engine/mm7_data.cpp),
  [character health/mana and voice consumers](../src/Engine/Objects/Character.cpp)
- [Private MM7 image/mood loader](../src/Engine/Mods/PrivateMods.cpp),
  [loader declarations](../src/Engine/Mods/PrivateMods.h), [asset integration](../src/Engine/AssetsManager.cpp)
- [MM7 creation icon and portrait drawing](../src/GUI/UI/UIPartyCreation.cpp),
  [MM8 creation](../src/GUI/UI/MM8PartyCreation.cpp), [MM8 Inn](../src/GUI/UI/Houses/MM8AdventurersInn.cpp)
- [HUD frame loading](../src/GUI/UI/UIGame.cpp), [MM8 HUD layout](../src/GUI/MM8HudLayout.h),
  [portrait frames](../src/Engine/Data/PortraitFrameData.h), [talking](../src/Engine/Objects/TalkAnimation.cpp)
- [Paperdoll loader, layers and hit testing](../src/GUI/UI/UICharacter.cpp), [hit-map alpha rule](../src/Engine/HitMap.h)
- [Borrowed Minotaur equipment](../src/Engine/Mods/MinotaurItemArt.cpp),
  [appearance verification and image transforms](../src/Engine/Resources/ResourceManager.cpp),
  [equipment restrictions](../src/Engine/Mods/MinotaurEquipment.h), [Minotaur design](minotaur-cleric.md)
- [Actor sprite directions](../src/Engine/Graphics/Sprites.cpp), [Atlas launch isolation](../launcher/GameBuild.swift)
- [Optional actor animation slots](../src/Engine/Objects/ActorEnums.h)
- [Typed MM8 recruit capability](../src/Engine/MM8/MM8CustomRecruits.h),
  [ordinary additional-recruit controls](../test/Bin/GameTest/GameTests_MM8CustomRecruits.cpp),
  [cross-process profile controls](../test/Bin/GameTest/GameTests_MM8CustomProfile.cpp)

See also: [MM8 custom characters](mm8-mods-and-custom-characters.md), [MM7 Dragoon](mm7-dragoon.md),
[Minotaur Cleric](minotaur-cleric.md), [Cross-game character plan](cross-game-characters.md)
