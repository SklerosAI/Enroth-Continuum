#include <algorithm>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIHouses.h"

#include "Io/KeyboardActionMapping.h"

#include "Media/Audio/AudioPlayer.h"

static bool shipsArt(const std::string &name) {
    // Names a drawn image whose art MM8's icons, language, bitmap or sprite archive holds.
    std::string_view source = name;
    constexpr std::string_view paperdoll = "mm8-paperdoll/";
    if (source.starts_with(paperdoll))
        source = source.substr(source.rfind('/') + 1);
    else if (source.empty() || source.contains('/'))
        return true; // Art the engine composes itself.
    ResourceManager *resources = engine->resources();
    return resources->hasArchiveIcon(source) || resources->hasLocalizedIcon(source) ||
        resources->hasArchiveBitmap(source) || resources->hasSprite(source);
}

static std::vector<std::string> missingArt(const TestMultiTape<std::string> &textures) {
    const auto drawn = textures.flatten();
    std::vector<std::string> result;
    for (const std::string &name : std::set<std::string>(drawn.begin(), drawn.end()))
        if (!shipsArt(name))
            result.push_back(name);
    return result;
}

static std::vector<std::string> overflowingText(const TestMultiTape<DrawnTextBounds> &texts) {
    // Strings whose glyphs reach past the left or right edge of their frame, or off the 640x480 screen.
    const Recti screen(0, 0, 640, 480);
    std::set<std::string> result;
    for (const DrawnTextBounds &text : texts.flatten()) {
        const bool fitsFrame = text.bounds.x >= text.frame.x && text.bounds.x + text.bounds.w <= text.frame.x + text.frame.w;
        if (!fitsFrame || !screen.contains(text.bounds))
            result.insert(text.text);
    }
    return {result.begin(), result.end()};
}

static void pressAction(EngineController &game, InputAction action) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(action));
    game.tick(2); // The world key queues its window for the next frame.
}

static void walkCharacterScreensAndHouse(EngineController &game) {
    // Opens the inventory, stats, skills and awards tabs, then talks to the proprietor of house 1.
    pressAction(game, INPUT_ACTION_OPEN_INVENTORY);
    for (PlatformKey key : {PlatformKey::KEY_C, PlatformKey::KEY_S, PlatformKey::KEY_A, PlatformKey::KEY_ESCAPE}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(1));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    if (currentHouseNpc == -1) {
        game.pressGuiButton("House_Npc0");
        game.tick();
    }
}

static void walkBooksRestAndMenu(EngineController &game) {
    // Opens the four books, the rest screen on house 107's doorstep, then clicks the sound and gamma arrows in the menu.
    for (InputAction action : {INPUT_ACTION_OPEN_QUESTS, INPUT_ACTION_OPEN_AUTONOTES, INPUT_ACTION_OPEN_MAP,
                               INPUT_ACTION_OPEN_CALENDAR}) {
        pressAction(game, action);
        ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107)); // Its doorstep is quiet enough to rest on.
    game.goToGame();
    pressAction(game, INPUT_ACTION_REST);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2); // The menu dispatches click messages after presenting the current frame.
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(345, 212)); // The sound volume's left arrow.
    game.tick(2);
    game.pressGuiButton("Controls_Video");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_VIDEO_OPTIONS);
    game.pressGuiButton("Video_GammaDecrease");
    game.tick(2);
}

GAME_TEST(MM8Round52Data, CharacterScreensAndHouseDialogueDrawOnlyArtMM8Ships) {
    // Inventory, paperdoll, stats, skills, awards and house dialogue draw only images MM8's own archives hold.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto screen = tapes.screen();
    auto tab = tapes.custom([] { return current_screen_type == SCREEN_CHARACTERS ? current_character_screen_window : WINDOW_NULL; });
    auto textures = tapes.hudTextures();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walkCharacterScreensAndHouse(game));
    EXPECT_TRUE(screen.contains(SCREEN_CHARACTERS));
    EXPECT_TRUE(screen.contains(SCREEN_HOUSE));
    EXPECT_EQ(tab, tape(WINDOW_NULL, WINDOW_CHARACTER_INVENTORY, WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_SKILLS,
                        WINDOW_CHARACTER_AWARDS, WINDOW_NULL));
    EXPECT_TRUE(textures.flatten().contains("fr_inven")); // The inventory backdrop, so the inventory tab was drawn.
    EXPECT_CONTAINS(textures.flatten(), "but22d");
    EXPECT_CONTAINS(textures.flatten(), "but24u");
    EXPECT_TRUE(textures.flatten().contains("npc2109"));
    EXPECT_EQ(missingArt(textures), std::vector<std::string>());
}

GAME_TEST(MM8Round52Data, BooksRestAndMenuDrawOnlyArtMM8Ships) {
    // The books, the rest screen, the game menu and its option sliders draw only images MM8's archives hold. Clicking
    // a volume or gamma arrow drew MM7's pressed arrow, which MM8 doesn't have.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto screen = tapes.screen();
    auto textures = tapes.hudTextures();
    auto volume = tapes.custom([] { return engine->config->settings.SoundLevel.value(); });
    auto gamma = tapes.custom([] { return engine->config->graphics.Gamma.value(); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walkBooksRestAndMenu(game));
    EXPECT_TRUE(screen.contains(SCREEN_BOOKS));
    EXPECT_TRUE(screen.contains(SCREEN_REST));
    EXPECT_TRUE(screen.contains(SCREEN_MENU));
    EXPECT_TRUE(screen.contains(SCREEN_OPTIONS));
    EXPECT_TRUE(screen.contains(SCREEN_VIDEO_OPTIONS));
    EXPECT_EQ(volume.delta(), -1);
    EXPECT_EQ(gamma.delta(), -1);
    EXPECT_EQ(missingArt(textures), std::vector<std::string>());
}

GAME_TEST(MM8Round52Data, CalendarDrawsTheLocalizedExitButton) {
    // The calendar drew the missing icon for a different title's exit button.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    const auto screen = tapes.screen();
    const auto art = tapes.hudTextures();
    test.startTaping();
    game.tick();
    pressAction(game, INPUT_ACTION_OPEN_CALENDAR);
    EXPECT_TRUE(screen.contains(SCREEN_BOOKS));
    EXPECT_TRUE(art.flatten().contains(std::string(mm8SharedExitIcon)));
    EXPECT_EQ(missingArt(art), std::vector<std::string>());
}

GAME_TEST(MM8Round52Data, TextOnTheWalkedScreensFitsItsFrames) {
    // Every string the character screens, house dialogue, books, rest screen and game menu draw stays inside the frame
    // it is drawn into, in the font the screen uses.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto texts = tapes.textBounds();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walkCharacterScreensAndHouse(game));
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(walkBooksRestAndMenu(game));
    EXPECT_GT(texts.flatten().size(), 0u);
    EXPECT_EQ(overflowingText(texts), std::vector<std::string>());
}

GAME_TEST(MM8Round52Data, CalendarDrawsTheMM8BookAndClosesAtItsLocalizedButton) {
    // The calendar requested a missing MM7 background and showed the Erathia title in Jadame.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto quads = tapes.hudQuads();
    auto texts = tapes.textBounds();
    auto screens = tapes.screen();
    test.startTaping();
    game.tick();
    pressAction(game, INPUT_ACTION_OPEN_CALENDAR);
    ASSERT_EQ(screens.back(), SCREEN_BOOKS);
    EXPECT_CONTAINS(quads.flatten(), (DrawnQuad{"irbgrnd", {0, 0}}));
    EXPECT_CONTAINS(quads.flatten(), (DrawnQuad{"c_close_up", {555, 445}}));
    const auto drawnText = texts.flatten();
    EXPECT_TRUE(std::ranges::any_of(drawnText, [](const DrawnTextBounds &text) {
        return text.text == localization->str(LSTR_CALENDAR);
    }));
    game.pressAndReleaseButton(BUTTON_LEFT, {600, 460});
    game.tick();
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
}

GAME_TEST(MM8Round52Data, DungeonDoorsPlayTheirMapsNativeSound) {
    // MM8 doors played MM7's per-map sound ids, which MM8's sound table gives to wind, battle cries and clicks.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(6)); // The island's reload event reveals the Pirate Outpost.
    const auto sounds = tapes.sounds();

    const auto checkSwitch = [&](int event, int doorId, int movingSound, int stoppingSound) {
        SCOPED_TRACE(event);
        const MapId dungeon = engine->_currentLoadedMapId;
        const auto isMoving = [=] {
            if (engine->_currentLoadedMapId != dungeon)
                return false;
            const auto door = std::ranges::find(pIndoor->doors, doorId, &BLVDoor::doorId);
            return door != pIndoor->doors.end() && (door->state == DOOR_OPENING || door->state == DOOR_CLOSING);
        };
        const auto moving = tapes.custom(isMoving);
        const auto firstSoundFrame = sounds.size();
        test.startTaping();
        game.tick();
        useEventFace(game, event, isMoving);
        for (int frame = 0; frame < 300 && isMoving(); ++frame) {
            pAudioPlayer->stopSounds(); // OpenAL's wall clock can keep the moving sample on the door's PID through the stop frame.
            game.tick(); // The door slides to its stop.
        }
        test.stopTaping();
        EXPECT_EQ(moving, tape(false, true, false));
        const auto doorSounds = std::ranges::subrange(sounds.begin() + firstSoundFrame, sounds.end()) | std::views::join;
        EXPECT_TRUE(std::ranges::contains(doorSounds, static_cast<SoundId>(movingSound)));
        EXPECT_TRUE(std::ranges::contains(doorSounds, static_cast<SoundId>(stoppingSound)));
    };

    walkThroughTempleDoor(game, pMapTable->GetMapInfo("d05.blv"));
    checkSwitch(13, 3, 181, 182);
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("out01.odm"));
    useDungeonFace(game, 502);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, pMapTable->GetMapInfo("d06.blv"));
    checkSwitch(14, 4, 169, 170);
}

GAME_TEST(MM8Round52Data, OutdoorFogRollsEachMapsNativeChances) {
    // MM8 rolled its outdoor fog from MM7's per-map chances, so the Plane of Air fogged at every dawn and Shadowspire's
    // certain fog rarely came.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true); // Monsters near the arrival point would keep the party from resting.
    auto map = tapes.map();
    auto weather = tapes.custom([] {
        const bool foggy = uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && (pOutdoor->weather.flags & MAP_WEATHER_FOGGY);
        return std::pair(engine->_currentLoadedMapId, foggy);
    });
    test.startTaping();
    game.tick();
    const MapId shadowspire = pMapTable->GetMapInfo("out06.odm");
    const MapId air = pMapTable->GetMapInfo("elema.odm");
    for (const auto &[outside, position, fogged] : {std::tuple(shadowspire, Vec3f(11520, 4608, 1281), true),
                                                    std::tuple(air, Vec3f(1657, 182, 776), false)}) {
        game.teleportTo(outside, position, 0);
        game.goToGame();
        for (int frame = 0; frame < 100 && (pParty->uFlags & PARTY_FLAG_AIRBORNE); ++frame)
            game.tick(); // The party drops onto the ground.
        pressAction(game, INPUT_ACTION_REST);
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        game.pressGuiButton("Rest_WaitTillDawn");
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Cancelling completes the wait, through 3am.
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(weather.contains(std::pair(outside, true)), fogged);
    }
    EXPECT_CONTAINS(map, shadowspire);
    EXPECT_CONTAINS(map, air);
}
