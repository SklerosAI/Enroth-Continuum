# MM6 media and UI

How the engine draws MM6's own screens, HUD, portraits, movies and cursor instead of MM7's, and where each title seam
lives in source.

## The pattern

MM6 presentation is a set of title seams over the shared MM7 UI code. Most seams take one of two shapes.

- A small resource header in `src/GUI` returns the MM6 asset names or positions for `GameTitle::MM6` and passes the
  MM7 values through unchanged for every other title. Examples are `hudFrameAssets`, `hudNavigationResources`,
  `hudStatusBarIcon` and `mainMenuResources`. Game tests check them against the real MM6 data.
- A `GameTitle::MM6` branch inside the shared screen code (`UIGame.cpp`, `GUIWindow.cpp`, `UIBooks.cpp`, `UIRest.cpp`
  and others), or a separate MM6 window class (`GUIWindow_MM6House`, `GUIWindow_MM6GameOver`).

MM6 renders at 640x480 like MM7. Coordinates in the MM6 headers are 640x480 render coordinates, mostly taken from
`MM6.exe`'s own blits and hit tests, often with the executable address in a comment or an `@offset` tag. Where a
comment says "CreateButton adds a pixel", the value passed is the original size minus one, because
`GUIWindow::CreateButton` treats its size as a closed interval.

No MM6 image, movie or sound bytes are tracked. All art is read from the owner's install through the asset manager.

## Experimental HD rendering

The [isolated MM6 HD rendering experiment](mm6-hd-rendering.md) owns the opt-in settings, implementation boundaries
and paused dungeon art pilot. Its renderer changes remain unmerged and uninstalled.

## Main menu

`mainMenuResources(GameTitle)` in [MainMenuResources.h](../src/GUI/UI/MainMenuResources.h) holds the background,
the four button positions (New, Load, Credits, Exit), hit box size, hover animation and music. `GUIWindow_MainMenu`
in [UIMainMenu.cpp](../src/GUI/UI/UIMainMenu.cpp) and `MainMenuState` consume it.

How MM6 differs from MM7:

| Aspect | MM6 | MM7 |
|---|---|---|
| Hover art | Animates through `start00x`..`start06x` and back, one step per frame at most, first step 500 ms after the menu opens, then every 50 ms | One still image per button |
| Hit boxes | Fixed 132x44, smaller than the 135x45 art | Sized from the hover image |
| Pressed art | Separate `mm*1` icons | Same image as hover |
| Exit hotkey | None | `INPUT_ACTION_EXIT_GAME` |
| Music | Track 13 from `sounds/` | `MUSIC_MAIN_MENU` from `music/` |

MM6 starts the title track 18.5 s in (`MM6.exe` 0x45377E). `AudioPlayer::MusicPlayTrack` passes the start time to the
audio track, which skips decoded sample frames and preserves the remainder of the buffer containing the start.
The offset also applies when the track loops.
Map music for MM6 also comes from numbered MP3 files under `sounds/` instead of `music/`.

Main-menu Load uses the MM6 slot list and refuses a slot `mm6MayLoadFromMainMenu` rejects. Quick load from the main
menu is refused for MM6 unless a test override is set (`mm6::testing::setMainMenuAutosaveQuickLoadOverride`). See
[mm6-save-format.md](mm6-save-format.md) for the save side.

## Loading presentation

Fullscreen loading uses MM6's original casting poses, moving fireball and red creature's impact/reaction poses
over its native background. Completed loading work selects each pose and the fireball position, using the current
callback count. Releasing an unfinished fullscreen loader presents its final impact pose before closing it.
The geometry and truncation follow MM6.exe 0x438E20. Native first-map callbacks and nine hidden-render progress
samples cover the sequence; MM7's loading presentation remains unchanged.

## Intro, loss and ending movies

The intro sequence in `GameFsmBuilder::_buildIntroVideoSequence` is shared by all titles and asks for the MM7 base
names. `VideoState` moves to the next state when a name can't be loaded, so a name the MM6 archives lack is skipped.
Not every inherited intro name exists in the MM6 VID archives.

- New game: MM6 goes straight to `oute3.odm` without MM7's post-intro movie.
- Party death: the shared path in `Game.cpp` plays `losegame`.
- Finale: `mm6::playFinaleEnding` in [MM6Finale.cpp](../src/Engine/MM6/MM6Finale.cpp) plays the MM6 ending movies by
  name and then opens `GUIWindow_MM6GameOver` ([UIGameOver.h](../src/GUI/UI/UIGameOver.h)). That screen takes input
  only after 5 seconds. The win screen then shows a farewell box.

## Credits

The MM6 Credits button requests the original `credits` Smacker movie (`MM6.exe` 0x4A6C90). When it ends or is skipped,
a project credit screen names Enroth Continuum, the OpenEnroth team and contributors, SklerosAI and the upstream
LGPL license. Escape returns to the title screen. `NoVideo` skips the movie and still shows the project credit.
MM6 does not request the `credits.txt` file used by MM7's scrolling credits.

## Movie lookup

MM6 ships two VID archives, `anims/anims1.vid` and `anims/anims2.vid`, which `MPlayer::Initialize` opens in place of
MM7's `might7.vid` and `magic7.vid`. Every MM6 entry is a Smacker file stored under an extensionless name. The unit
test `MM6MovieLookup.ResolvesEveryShippedMovieByItsExtensionlessName` checks 40 entries in the first archive and 87 in
the second.

`lookupMovieBlob` in [MM6MovieLookup.h](../src/Media/MM6MovieLookup.h) is the title seam behind `MPlayer::LoadMovie`.

| | MM6 | MM7 |
|---|---|---|
| Name match | Exact requested name, no suffix added | Tries `<name>.bik`, then `<name>.smk` |
| Archive order | Name must be in exactly one archive. A name in both throws | First archive wins |
| Payload check | Must start with `SMK`, otherwise throws | None |
| Missing name | Empty blob | Empty blob |

The MM6 path never rewrites a caller's name or falls back to an MM7 movie. Decoding goes through the shared FFmpeg
path. `mm6::probeRoomMovieFirstFrame` in [MediaPlayer.cpp](../src/Media/MediaPlayer.cpp) decodes one bounded first
frame for tests, without audio or UI.

## Room movies and house presentation

### Room descriptors

House rooms come from `MM6.exe`, not from a data file. `decodeRoomDescriptors` in
[MM6RoomDescriptors.cpp](../src/GUI/UI/MM6RoomDescriptors.cpp) reads 119 rows of 16 bytes at `0x4BE888`: movie name
pointer, panel background index, proprietor picture, raw house type and sound group. Room 0 has no movie. The inherited
MM7 `pAnimatedRooms` table is not used for MM6. `houseServiceData()` in
[MM6HouseServiceData.cpp](../src/GUI/UI/MM6HouseServiceData.cpp) joins these rooms with the MM6 `2DEvents.txt` rows.
Houses 600 and 601 are terminal pseudo-houses with no room.

### Entry

`enterHouse` hands MM6 to `mm6EnterHouse` in [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp). In order, it:

1. Refuses blank, unused and terminal entries with a status line.
2. Refuses a closed house, using the open and close hours from `2DEvents.txt` (`mm6::isHouseOpen`).
3. Refuses when the proprietor icon or the room movie payload is missing.
4. Opens the room movie. A room that can't play its movie still opens when it has a proprietor portrait, a resident
   NPC or an offered exit.

`MPlayer::tryOpenHouseMovie` pauses game time and audio for MM6 only once a movie has actually opened. MM7 pauses on
entry even when the movie is off or missing. If a loop restart fails, `HouseMovieLoop` unloads the track for MM6,
which resumes time and audio.

Room sounds go through `mm6PlayHouseSound` (MM6.exe 0x496520), which plays `30000 + 100 * soundGroup + kind` for rooms
with a nonzero sound group. Once a house is entered, MM6.exe (0x43C71C) plays the room's greeting, kind 1. A guild
(houses 119 to 152) the active character hasn't joined plays kind 3 instead, its members only line, judged by the first
character when nobody is active. A stable or boat (houses 48 to 68) with no route today (0x49CDA0) plays nothing. Then,
in houses 204 to 550, the residences, the active character says speech 84 (0x43C7A5). Every one of those rooms has sound
group 0. `planHousePresentation` still computes a candidate greeting id that nothing reads.

The dungeon entry and exit dialog (0x43A070) plays the room's greeting of the event's house, if it has one, and the
active character says speech 47 when the party is indoors under a red or yellow alert. The level type is MM6.exe's
0x6107D4, 1 indoors and 2 outdoors, and the alert is bits 0x10 and 0x20 of the party flags at 0x90E838, as in the port.
Of the `MoveToMap` events with a house in the 83 `.evt` files of MM6 `icons.lod`, only the castle doors (houses 153 to
163, sound group 9) and the Oracle's door (house 170, sound group 2) have a sound group. No dungeon door does.

### The house screen

`GUIWindow_MM6House` ([MM6House.h](../src/GUI/UI/Houses/MM6House.h)) replaces MM7's house dialogue for every MM6 house.
`mm6CreateHouseUI` picks a subclass by service family: shop, magic guild, transport, skill guild, tavern, temple,
training. The services themselves are documented in [mm6-houses-and-services.md](mm6-houses-and-services.md).

Presentation facts:

- The room movie is 460x344 and is copied unscaled to (8, 8). MM7 scales its movie to the configured house rectangle.
- The right panel is `evpanNNN`, where NNN is the room's background index, or `backevt` for a room without one. The
  hour-selected top panel (see below) is drawn behind it so its edges show.
- The resident list holds the proprietor, the house's resident NPCs and the house exit, if offered. The original lays
  out at most six portraits, so the exit is dropped past six.
- The proprietor portrait is `npcNNN` (at least three digits) from the room's picture field. A zero picture means no
  proprietor portrait. Resident NPCs use `npcNNN` from their portrait id.
- The exit portrait comes from an eight-entry table in `MM6.exe` (`mm6::houseExitIcon` in
  [MM6HouseExit.h](../src/Engine/MM6/MM6HouseExit.h)). The exit is offered only once its quest bit, if any, is set.
- The house exit button is `buttesc2` at (526, 313).

The Oracle and Circus use their room movies for the left view. A hidden capture must enable video before entry and
call `HouseMovieLoop` after clearing its frame. Clearing a frame and drawing only the HUD omits that movie. The
King's Library uses the original striped `evpan055` panel, as selected by its native room descriptor.

### One-shot room movies

[MM6RoomMovie.h](../src/Engine/MM6/MM6RoomMovie.h) carries the King's Library sequence. A party carrying Tanir's Bell
sees a one-shot movie in place of the statue loop. When it has played out the party is moved to the room where
Archibald is awake, and once a script moves him away the loop stops and the party ends in the empty room.
`roomMovieLength` reads frame count and frame rate from the Smacker header to know when a one-shot pass ends.
Game tests `MM6HouseExit.KingsLibraryNeedsTheBell` and `MM6HouseExit.ArchibaldLeavesTheLibrary` cover it.

## Character screen input

The I key opens the inventory background on the first character-screen frame. Tab retains the selected tab and
cycles party members. With `fix_inventory_character_cycle` enabled, recovering members are selectable throughout the
character screen, matching GrayFace's `FreeTabInInventory` option. Disabling it retains the original MM6 recovery
restriction. The setting does not change recovery time or cycling while playing in the world.

## Keyboard interaction

MM6 keyboard face selection samples the visible part of an event face when its projected centre is hidden. It uses
the original central 100-pixel strip at two-pixel intervals (`MM6.exe` 0x45B8A0), clipped to that face's bounds, and
checks nearer walls and billboards before accepting it. Space can therefore reach New Sorpigal's well water while
the well wall covers its centre. The broader shared keyboard selection of NPCs and already visible faces is retained.

## In-game HUD

The MM6 frame is four images: right panel at (468, 141), portrait strip at (0, 371), top edge at (0, 0) and left edge
at (0, 8) (`hudFrameAssets` and `hudFramePositions` in [HudFrameResources.h](../src/GUI/HudFrameResources.h)). The 3D
viewport is 460x343 at (7, 8). Most MM6 HUD controls are baked into the frame art, so MM6 creates textureless hit boxes
where MM7 creates image buttons. Layout constants live in [MM6HudLayout.h](../src/GUI/MM6HudLayout.h).

### Books and actions

The right frame shows four book spines and four oval action buttons. MM6 has no fifth History book, so `pBtn_History`
is null for MM6.

| Control | Header | Notes |
|---|---|---|
| Quest, Notes, Map, Calendar books | [MM6HudBookControls.h](../src/GUI/MM6HudBookControls.h) | The manual calls the fourth book Events. It manages time, so it opens the Calendar |
| Cast, Rest, Quick Reference, Options | [MM6HudActionControls.h](../src/GUI/MM6HudActionControls.h) | Rectangles are `MM6.exe`'s hit boxes. Options has no hotkey |

`OnButtonClick` skips the pressed image for the four MM6 action buttons and still plays the click sound.

### Top panel, minimap and compass

- The top-right panel is one of four `tap` images chosen by the party's hour (`mm6TopPanelIconForHour` in
  [MM6TopPanelResources.h](../src/GUI/MM6TopPanelResources.h)). The original's unsigned compare sends an out-of-range
  hour to the night panel. The images are 172x142. Palette index 0 decodes as transparent although the image header
  doesn't flag it, and that hole is where the minimap shows through.
- `GameUI_DrawMinimap` draws into a 152x115 rectangle at (480, 25), then draws the hour panel over it. Indoors MM6 draws
  a `mapback` background first instead of MM7's flat fill. With the All Artifacts mod, Wizard Eye adds purple dots for
  artifacts and relics and lilac dots for possible artifact loot (see [Mods and the Atlas launcher](mods-and-atlas.md)).
- The direction arrow is one of the eight `MAPDIR` icons, indexed by `mm6HudMinimapArrowIndex`.
- The compass strip scrolls behind a 42-pixel slot in the top panel (`mm6HudCompassPosition`, `mm6HudCompassClipRect`).
- Zoom in and out are two circular hit areas on the panel's plus and minus marks. A click shows `buttplus` or
  `buttminu` pressed art for one frame. It is not a toggle.
- The date and time hover area covers the panel top.

### Status strip, food and gold

The status strip uses the MM6 `footer` image (`hudStatusBarIcon` in
[HudStatusResources.h](../src/GUI/HudStatusResources.h)). Text sits at y 355. An event message is drawn pale yellow
while it lasts, a hover hint white. Food and gold are right-aligned numbers at y 356, with hover areas over the apple
and the coin stack.

### Party strip

| Element | Source | Notes |
|---|---|---|
| Faces | `hudPortraitFacePosition` in [HudPortraitSelectionResources.h](../src/GUI/HudPortraitSelectionResources.h) | Four slots, y 383 |
| Selection frame | `hudPortraitSelectionPosition` | Sprite `aframe1`, centred on each slot, bottom row at y 467 |
| Turn-order gem | [HudPortraitAlertResources.h](../src/GUI/HudPortraitAlertResources.h) | Green, yellow or red gem, y 378 |
| Hit point and mana bars | [HudVitalBarResources.h](../src/GUI/HudVitalBarResources.h), `mm6HudHealthBar` | 6x78 fills, health x 93, mana 9 pixels to its right |
| Portrait hit boxes | `mm6HudPortraitCenters`, `mm6HudPortraitRadius` | Circles, not rectangles |

The bar positions come from the HUD draw at `0x417C10`, which reads a per-character x offset table (0, 113, 226, 338)
at `0x4BD0FC`. The strip frame already contains the empty bar slots. The MM6 hit point bar is not linear. Its top half
is `hitsfull`, the next quarter `hitshalf` and the last quarter `hitsqtr`, each cropped from the top.

With Fortune's Turn on, four tiny bottom-left squares form a two-by-two grid. Skull and chest icons occupy the left
column, with independent X checkboxes to their right. Hovering each row explains its loot sources. See
[Mods and Atlas](mods-and-atlas.md#independent-in-game-checkboxes-mm6-and-mm7).

### Right panel extras

- Hirelings sit in two 64x74 boxes at (491, 149) and (561, 149). The follower scroll arrows are `npc_lup` and `npc_rup`
  (`hudNpcArrowResources` in [HudNpcArrowResources.h](../src/GUI/HudNpcArrowResources.h)).
- Seven party buffs are shown as animated sprites on the right panel (`mm6HudBuffSprites`). Wizard Eye is one of them.
  MM6 has no torch light sprite, so `GameUI_DrawTorchlightAndWizardEye` returns early for MM6.
- The party's light reaches 1024 units for each point of Torch Light power, 1024 without it (`0x46B798`). MM6 ignores
  the `torchlight_distance` setting.

### Screen overlays

MM6 draws portrait sparkles and buff icons from `doverlay.bin` through one overlay list of 50 slots (`0x5E2190`), the
same list that holds the splashes on hit monsters. `MM6.exe`'s add routine (`0x4358F0`) takes an overlay id and a
position code: 100 to 103 are the portrait centres, 200 to 203 places in the 3D view, 310 to 353 the buff icons around
each portrait. Its draw and update routine (`0x4361A0`) centres each sprite on its point and advances it by the frame
time, and an overlay without the persistent flag is dropped once its animation has played.
[MM6ScreenOverlays.h](../src/Engine/MM6/MM6ScreenOverlays.h) holds the port.

- A spell that takes effect sparkles over the portraits it acted on. The overlay id is `1000 * school + 10 * index`,
  and the cast routine (`0x422BE0`) decides per spell whether every portrait, the target or one of them by mastery
  sparkles (`mm6::sparkleSpellPortraits`). Stone to Flesh uses Shield's sparkle, and spell 75 at Master uses 6030.
- The Heroism, Haste, Stone Skin and Bless potions (`0x459300`) and a hired Acolyte's Bless or Piper's Heroism
  (`0x4A2D9C`, `0x4A2E36`) sparkle over the portraits they buff.
- Bless, Heroism, Haste, Shield and Stone Skin put an icon on the portrait for as long as they last, overlays 10000 to
  10004 at codes 310 to 350. `MM6.exe` drops the icon when its buff ends (`0x44AB00`). The port draws the icons from the
  buffs, so they come back after a load.
- Fly, Water Walk and Guardian Angel show an icon in the 3D view while they last, `fly` at code 203 in the top right
  corner, `watwalk` at 201 in the bottom left and `guardang` at 202 in the top left, and only on the game screen. The
  Fly wings flap only while the party flies and the Water Walk icon animates only on water (`0x465CA2`), otherwise
  they hold their frame.
- A hit monster gets a splash, overlay 904 to 907 for the damage, sized by it, and the elemental splashes 900 to 903,
  908 and 909 at full size (`0x432808` onwards). `MM6.exe` draws them over the 3D view, centred at 0.8 of the monster's
  height and scaled with its distance (`0x4363B3`). The elemental ones circle 32 units around that point. The shared
  `Actor::AddOnDamageOverlay` records the elemental ones with a zero scale and no circling flag, so the MM6 draw
  supplies both. A per-monster height offset `MM6.exe` subtracts (`0x4be5fe`) is not applied.
- The sparkles of other sources, the event variable writes (`0x440AAC` onwards), the temple heal (`0x49E24A`)
  and the item effects at `0x481900`, are not ported.

### Object trails

An object with the trail flag (`0x100`) leaves dots behind it as it flies (`0x462D0B`). MM6's particle system keeps 100
of them, each a single pixel of the object's 16-bit trail colour that drifts up and lasts 256 to 319 ticks
(`0x4348E0`, `0x434DD0`, `0x46A290`). The fire (`0x200`) and line (`0x400`) variants place the dot off the object's
path. MM6 has no `effpar` particle bitmaps. `mm6::createTrailDot` leaves a small dot of the trail colour for all three.

## Portraits and voice

[MM6Portraits.h](../src/Engine/MM6/MM6Portraits.h) holds the portrait model.

- MM6 has 12 faces in the order of a face-name table in `MM6.exe`: eight masculine families then four feminine ones.
  `portraitStem` builds the icon stem from that order, so no asset list is carried.
- Each face family has 53 frames, loaded as `<stem>01`..`<stem>53` by `GameUI_LoadPlayerPortraitsAndVoices`. MM7 has 56.
  A frame index outside 1..53 falls back to frame 1 with a warning.
- MM6 offers 12 native faces and 12 voices. When an explicitly configured vanilla MM8 icon archive supplies the
  optional Minotaur art, creation also offers two masculine Minotaur appearances. They use MM6 masculine voices
  as an initial fallback. Party capacity stays four and all existing MM6 class choices remain available.
  Native faces use the eight masculine and four feminine split. MM7 retains its 22 portraits and 20 voices.
- Portrait expressions use the original portrait-frame table, read through the shared `PortraitFrameTable`.

Voice reactions go through the shared `Character::playReaction`, which asks `mm6::speechSound` in
[MM6VoiceRules.h](../src/Engine/MM6/MM6VoiceRules.h) for the MM6 sample, as MM6.exe does at 0x488D12. MM6.exe's speech
table (0x4C22F0, 103 rows of 8 bytes) gives each speech up to two recorded lines in bytes 0 and 1, and its portrait
reactions in bytes 3 to 7. The table at 0x4C20D0 holds the number of takes of each of the 45 lines for each of the 12
voices. The character says one of the speech's lines, picked at random, then one take of it, sound
`5000 + 100 * voice + 2 * line + take`. In `dsounds.bin` these are `MaleA` to `MaleH` and `GirlA` to `GirlD`, then the
line number and a take letter. The portrait reaction is one of bytes 3 to 7 of the same row, picked at random
(`mm6::speechPortraits`). They match MM7's table but for speeches 63 and 64, look up and look down, which show frames 31
and 32 in MM6.

Speeches 1 to 5, 7 to 13, 15 to 31, 37 to 39, 41, 42, 44 to 48, 53 to 59, 62, 67, 69, 80, 84 to 86 and 99 to 102 have a
voice line. The rest have none in MM6.exe, the coach and boat departures 71 and 72 among them. Every take has a sample
in `dsounds.bin` and `Audio.snd` but nine. 5135, 5282, 5578, 5629, 5635, 5956 and 6033 have no `dsounds.bin` entry, and
5674 (`MaleG37a`) and 6074 (`GirlC37a`) have no sample in `Audio.snd`. Those takes play nothing.

When a conversation opens, the active character greets the NPC unless the NPC is hired. MM6.exe does it at the end of
its dialogue setup (0x43C075): speech 22 at an effective reputation of zero or more, speech 23 below zero, at any hour.
MM7 names the two good day and good evening and picks by the hour. The setup (0x43BE50) serves the street and quest NPCs
the party talks to, hirelings and the `SpeakNPC` event alike, so a conversation an event opens is greeted too.
`mm6::npcGreetingSpeech` in [MM6NpcDialogue.h](../src/GUI/UI/MM6NpcDialogue.h) picks the speech.

Street NPC portraits are picked uniformly from per-sex lists in
[MM6StreetNpcPortraits.h](../src/Engine/MM6/MM6StreetNpcPortraits.h), as `MM6.exe` does. The MM6 icon archive lacks
the `npc397`..`npc500` range that MM7 uses for elves.

The paperdoll layers and offsets in [MM6PaperdollArt.h](../src/GUI/UI/MM6PaperdollArt.h) follow GrayFace
MMExtension's MM6 `PaperDol.txt` at a pinned commit, in the same face order.
Armor sleeves draw over the character's complete arm pose. Replacing the full arm with the sleeve was a rendering
bug that removed the forearm and hand.
With a two-handed weapon or an unaccompanied spear, the folded second arm and its sleeve draw in front of the
weapon, as the reference's `hand2h` pieces do. One-handed arm and sleeve layers remain behind the weapon.

The optional Minotaur art reads the canonical MM8 archive in place through `ENROTH_MM6_MINOTAUR_ICONS`.
Atlas supplies its selected MM8 icon archive on MM6 launches. It does not duplicate or modify the installation.
The qualified appearance namespace cannot fall through into ordinary MM6 resource lookup. Both Minotaur portrait
sets and body pieces must exist before creation offers them. Saves retain their distinct appearance IDs, and loading
one without the required archive is refused during detached staging before the live party changes.
The initial adapter uses vanilla MM8 body, hand and fitted armor art. An in-memory MM6 oval frame adapts the borrowed
portraits to MM6's creation screen and HUD without changing either archive. Other equipped slots remain visible and
removable as icons alongside the body. The optional [Minotaur Cleric](minotaur-cleric.md) adds a Cleric-with-Axe
class family. Native MM8 voices and cross-game transfer remain future work.


## Monster popup

MM6 picture offsets come from its signed family table in `MM6.exe` at 0x4BD10C, indexed by `(monsterId - 1) / 3`.
[MM6MonsterPopup.h](../src/GUI/UI/MM6MonsterPopup.h) applies them within the shared popup's 128-pixel portrait crop.
The overall popup layout and crop remain shared. After standing, the picture chooses attack with a 30 percent chance
and bored otherwise (`MM6.exe` 0x41CF4A). MM6 monster IDs are not excluded by MM7's peasant-family test.

## Cursor images

The cursor is shared code in [Mouse.cpp](../src/Io/Mouse.cpp). The arrow is `MICON1`, drawn as the system cursor unless
`AlwaysCustomCursor` is set. A held item is drawn from its item-table icon, red when broken and green when
unidentified.

The MM6 save keeps the held item as a raw 28-byte record. `mm6::stageRawCursorImagePlan` in
[MM6RawCursorImagePlan.h](../src/Engine/MM6/MM6RawCursorImagePlan.h) checks that record against the party's held item
and derives the icon name and tint, without touching the live mouse. The save does not hold the pickup offset, so the
plan carries none for an occupied cursor. `requirePostWorldEmptyCursorReady` checks that an empty cursor is the
`MICON1` arrow with a zero offset after world preparation. The cursor owner itself is a save concern, see
[mm6-save-format.md](mm6-save-format.md).

## Screens that differ from MM7

MM6, MM7 and MM8 creation display the engine's signed parameter bonus beside each attribute value. The annotation
updates with point changes and keeps the native allocation rules. MM6 retains its original stat labels and clickable
rows. The right selection arrow sits outside the value and annotation so it does not obscure either number.

| Screen | Where | What is MM6-specific |
|---|---|---|
| Party creation | [MM6PartyCreationLayout.h](../src/GUI/UI/MM6PartyCreationLayout.h) | Original positions, face arrows baked into the background, 12 faces |
| Game menus | [MM6GameMenuLayout.h](../src/GUI/UI/MM6GameMenuLayout.h) | `options` panel, `ControlBG`, one `loadsave` window. Every menu exits straight to the game. The sound, music and voice sliders sound 218, 217 and 5044 (`0x42B686`, `0x42B586`, `0x42E90C`) |
| Save and load lists | [MM6SaveLoadMenu.h](../src/GUI/UI/MM6SaveLoadMenu.h) | MM6 slots from the MM6 profile, sorted by display name. The Save menu hides autosave and quick saves. New saves carry a 150 by 112 viewport thumbnail, and older saves remain loadable without one |
| Books | [MM6BookLayout.h](../src/GUI/UI/Books/MM6BookLayout.h) | 460x344 `book` frame at (8, 8), `tabexit` at (360, 332), pages at (47, 22), side tabs at x 415 (on) and 418 (off) |
| Calendar | [CalendarBook.cpp](../src/GUI/UI/Books/CalendarBook.cpp) | `time_bg` page and MM6 moon phases |
| Autonotes | [AutonotesBook.cpp](../src/GUI/UI/Books/AutonotesBook.cpp) | `note_bg`, MM6 categories (potion, fountain, obelisk, seer, misc) |
| Map book | [MapBook.cpp](../src/GUI/UI/Books/MapBook.cpp) | `zoom+`/`zoom-` tabs and four scroll tabs |
| Spellbook | [MM6Spellbook.h](../src/GUI/UI/MM6Spellbook.h) | Eleven spells per school page, quick spell hot spots, right-click popup from `0x40C580` |
| Character screen | [MM6CharacterScreen.h](../src/GUI/UI/MM6CharacterScreen.h) | MM6 tab art, five resistances, side borders over the paperdoll |
| Chest | [UIChest.cpp](../src/GUI/UI/UIChest.cpp) | `buttesc1`/`buttesc2` exit at (392, 318), side borders, page button (`con_arrr`) at (400, 284), reroll at (396, 254). The shared cancel button background is `buttesc1` too, MM6 has no `ib-bcu` art |
| Spell item pick | [UIInventory.cpp](../src/GUI/UI/UIInventory.cpp) | Backpack with `buttesc1`/`buttesc2` Cancel at (392, 318), no paperdoll, see [spells that pick an item](mm6-characters-items-spells.md#spells-that-pick-an-item) |
| Quick reference | [UIQuickReference.cpp](../src/GUI/UI/UIQuickReference.cpp) | `leather` background, reputation colour from the MM6 effective reputation |
| Rest | [UIRest.cpp](../src/GUI/UI/UIRest.cpp) | MM6 button sizes and positions |
| NPC conversation | [MM6NpcDialogue.h](../src/GUI/UI/MM6NpcDialogue.h), [MM6StreetNpcTalk.h](../src/GUI/UI/MM6StreetNpcTalk.h) | Right-panel layout from `0x43AB60`, street NPC topics |
| Indoor entry and exit | [MM6TransitionDialog.h](../src/GUI/UI/MM6TransitionDialog.h) | `backevt` background, exit picture from the eight-entry `MM6.exe` table |
| Loading screen | [LoadingScreenResources.h](../src/GUI/LoadingScreenResources.h) | One `loading.pcx`, no progress art and no hourglass animation |
| Game over | [UIGameOver.h](../src/GUI/UI/UIGameOver.h) | `GUIWindow_MM6GameOver` for the MM6 finale |

The 150 by 112 save preview is inset into MM6's own frame in both the in-game menus and the title Load screen.
Map and date text align with that frame, with the date below the image and above the action buttons. Preview
storage is unchanged; older saves without a preview remain loadable. Populated hidden captures and v5/v7 menu
regressions cover the layout.

The six Escape menu buttons draw their pressed art before acting (`MM6.exe` 0x410121). The menu draws the button
marked by mouse or hotkey input, then clears its pressed state.

### Spell popup

Right-clicking a known spell in the spellbook draws `drawMM6SpellPopup`, after `MM6.exe`'s `0x40C580`. The box starts
at x 90, 30 pixels below the mouse, or at y 30 when the mouse is below y 250. It is 460 wide and at least 150 tall. The
spell's book picture sits 17 pixels in from its top left corner. The spell name is the title. The text is the
`spells.txt` description, then three lines labelled Normal, Expert and Master (`global.txt` 431, 433 and 432) with
`spells.txt`'s Normal, Expert and Master columns. MM6 has no Grandmaster line. No colour marks the masteries the
character has, all text is white. The left column shows the school's skill name and the SP cost for the character's
mastery, from `spells.txt`'s cost columns whatever `gameplay.fix_spells_cost` says.

## Outdoor sky

MM6 picks the outdoor sky on map load, ignoring the sky name in the `.odm` (`mm6::outdoorSky` in
[MM6OutdoorSky.h](../src/Engine/MM6/MM6OutdoorSky.h), called from `Outdoor.cpp`). A first visit shows `sky01`, a revisit
on the same day of the month keeps the sky stored in the map delta, and any other revisit rolls a random sky.

## Testing

HUD, menu, book and house presentation tests are game tests against the real MM6 data. They tape or inspect button
rectangles, drawn quads and screen state. Visual layout is checked with hidden offscreen frame captures, see
[testing.md](testing.md).

## Source

- [MainMenuResources.h](../src/GUI/UI/MainMenuResources.h), [UIMainMenu.cpp](../src/GUI/UI/UIMainMenu.cpp),
  [MainMenuState.cpp](../src/Application/GameStates/MainMenuState.cpp),
  [GameFsmBuilder.cpp](../src/Application/GameStates/GameFsmBuilder.cpp)
- [MM6MovieLookup.h](../src/Media/MM6MovieLookup.h), [MediaPlayer.cpp](../src/Media/MediaPlayer.cpp),
  [MM6RoomMovie.h](../src/Engine/MM6/MM6RoomMovie.h)
- [MM6RoomDescriptors.cpp](../src/GUI/UI/MM6RoomDescriptors.cpp),
  [MM6HouseServiceData.h](../src/GUI/UI/MM6HouseServiceData.h), [MM6House.cpp](../src/GUI/UI/Houses/MM6House.cpp),
  [MM6HouseExit.h](../src/Engine/MM6/MM6HouseExit.h)
- [MM6HudLayout.h](../src/GUI/MM6HudLayout.h), [HudFrameResources.h](../src/GUI/HudFrameResources.h),
  [MM6TopPanelResources.h](../src/GUI/MM6TopPanelResources.h), [GUIWindow.cpp](../src/GUI/GUIWindow.cpp),
  [UIGame.cpp](../src/GUI/UI/UIGame.cpp), [UIStatusBar.cpp](../src/GUI/UI/UIStatusBar.cpp)
- [MM6Portraits.h](../src/Engine/MM6/MM6Portraits.h), [MM6VoiceRules.h](../src/Engine/MM6/MM6VoiceRules.h),
  [MM6StreetNpcPortraits.h](../src/Engine/MM6/MM6StreetNpcPortraits.h)
- [Mouse.cpp](../src/Io/Mouse.cpp), [MM6RawCursorImagePlan.cpp](../src/Engine/MM6/MM6RawCursorImagePlan.cpp)
- Screens: [UIPartyCreation.cpp](../src/GUI/UI/UIPartyCreation.cpp), [GameMenu.cpp](../src/Application/GameMenu.cpp),
  [UISaveLoad.cpp](../src/GUI/UI/UISaveLoad.cpp), [UIBooks.cpp](../src/GUI/UI/UIBooks.cpp),
  [UITransition.cpp](../src/GUI/UI/UITransition.cpp)
- Unit tests: [MM6MovieLookup_ut.cpp](../src/Media/Tests/MM6MovieLookup_ut.cpp),
  [MM6RoomDescriptors_ut.cpp](../src/GUI/UI/Tests/MM6RoomDescriptors_ut.cpp),
  [MM6HouseServiceData_ut.cpp](../src/GUI/UI/Tests/MM6HouseServiceData_ut.cpp),
  [MM6HouseExit_ut.cpp](../src/Engine/MM6/Tests/MM6HouseExit_ut.cpp),
  [MM6RawCursorImagePlan_ut.cpp](../src/Engine/MM6/Tests/MM6RawCursorImagePlan_ut.cpp)
- Game tests: [GameTests_MM6HudAudit.cpp](../test/Bin/GameTest/GameTests_MM6HudAudit.cpp),
  [GameTests_MM6Menus.cpp](../test/Bin/GameTest/GameTests_MM6Menus.cpp),
  [GameTests_MM6Books.cpp](../test/Bin/GameTest/GameTests_MM6Books.cpp),
  [GameTests_MM6TopPanel.cpp](../test/Bin/GameTest/GameTests_MM6TopPanel.cpp),
  [GameTests_MM6PortraitAlert.cpp](../test/Bin/GameTest/GameTests_MM6PortraitAlert.cpp),
  [GameTests_MM6PortraitSelection.cpp](../test/Bin/GameTest/GameTests_MM6PortraitSelection.cpp),
  [GameTests_MM6Houses.cpp](../test/Bin/GameTest/GameTests_MM6Houses.cpp),
  [GameTests_MM6HouseExit.cpp](../test/Bin/GameTest/GameTests_MM6HouseExit.cpp),
  [GameTests_MM6Chest.cpp](../test/Bin/GameTest/GameTests_MM6Chest.cpp)

See also: [MM6 port architecture](mm6-port-architecture.md), [MM6 houses](mm6-houses-and-services.md), [MM6 saves](mm6-save-format.md), [Testing](testing.md)
