#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/Exception.h"

static bool shipsArt(const std::string &name) {
    // Names a drawn image whose art MM8's icons, language, bitmap or sprite archive holds.
    std::string_view source = name;
    constexpr std::string_view paperdoll = "mm8-paperdoll/";
    if (source.starts_with(paperdoll))
        source = source.substr(source.rfind('/') + 1);
    else if (source.empty() || source.contains('/'))
        return true; // Art the engine composes itself.
    ResourceManager *resources = engine->resources();
    return resources->iconSize(source) != Sizei() || resources->localizedIconSize(source) != Sizei() ||
        resources->bitmapSize(source) != Sizei() || resources->hasSprite(source);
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
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107)); // Its doorstep is quiet enough to rest on.
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("GameMenu_Controls");
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(345, 212)); // The sound volume's left arrow.
    game.tick();
    game.pressGuiButton("Controls_Video");
    game.tick();
    game.pressGuiButton("Video_GammaDecrease");
    game.tick();
}

static void enterDungeon(EngineController &game, std::string_view dungeon) {
    // Walks up to the loaded outdoor map's entrance into `dungeon`, presses Space and accepts the transition.
    const MapId target = pMapTable->GetMapInfo(dungeon);
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [target](const EvtInstruction &ir) {
            return ir.opcode == EVENT_MoveToMap && pMapTable->GetMapInfo(ir.str) == target;
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, face.boundingBox.z1 + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            if (current_screen_type != SCREEN_INPUT_BLV && current_screen_type != SCREEN_CHANGE_LOCATION)
                continue;
            game.pressGuiButton("Transition_Yes");
            game.tick();
            game.skipLoadingScreen();
            game.goToGame();
            if (engine->_currentLoadedMapId == target)
                return;
        }
    }
    throw Exception("No entrance into {} accepted Space", dungeon);
}

static bool onlyMovesADoor(int eventId) {
    // Event scripts that show a hint and move one door with a sound, without a lock or a trap.
    const auto &function = engine->_localEventMap.function(eventId);
    if (!std::ranges::all_of(function, [](const EvtInstruction &ir) {
        return ir.opcode == EVENT_MouseOver || ir.opcode == EVENT_ChangeDoorState || ir.opcode == EVENT_Exit;
    }) || std::ranges::count(function, EVENT_ChangeDoorState, &EvtInstruction::opcode) != 1)
        return false;
    const int doorId = std::ranges::find(function, EVENT_ChangeDoorState, &EvtInstruction::opcode)->data.door_descr.door_id;
    const auto door = std::ranges::find(pIndoor->doors, doorId, &BLVDoor::doorId);
    return door != pIndoor->doors.end() && !(door->attributes & DOOR_NOSOUND) && door->numVertices != 0;
}

static void clickDoorSwitch(EngineController &game) {
    // Stands on the floor in front of the first face whose event only moves a door, and clicks it.
    for (size_t faceId = 0; faceId < pIndoor->faces.size(); ++faceId) {
        const BLVFace &face = pIndoor->faces[faceId];
        if (!face.eventId || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f || !onlyMovesADoor(face.eventId))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f probe(center.x + side * normal.x * 150, center.y + side * normal.y * 150, face.boundingBox.z1 + 40);
            const int sector = pIndoor->GetSector(probe);
            if (!sector)
                continue;
            const float floor = BLV_GetFloorLevel(probe, sector);
            if (std::abs(floor - face.boundingBox.z1) > 100)
                continue; // Not the floor in front of the face, or no floor at all.
            const Vec2f delta = center.xy() - probe.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, Vec3f(probe.x, probe.y, floor + 1), yaw);
            try {
                game.pointMouseAtFace(faceId);
            } catch (const Exception &) {
                continue;
            }
            if (engine->PickMouseForInteraction().pid != Pid::face(faceId))
                continue;
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            if (std::ranges::any_of(pIndoor->doors, [](const BLVDoor &door) {
                return door.state == DOOR_OPENING || door.state == DOOR_CLOSING;
            }))
                return;
        }
    }
    throw Exception("No door switch in map {} moved a door", std::to_underlying(engine->_currentLoadedMapId));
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
    EXPECT_EQ(volume.delta(), -1);
    EXPECT_EQ(gamma.delta(), -1);
    EXPECT_EQ(missingArt(textures), std::vector<std::string>());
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

GAME_TEST(MM8Round52Data, DungeonDoorsPlayTheirMapsNativeSound) {
    // MM8 doors played MM7's per-map sound ids, which MM8's sound table gives to wind, battle cries and clicks.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto map = tapes.map();
    auto moving = tapes.custom([] {
        return uCurrentlyLoadedLevelType == LEVEL_INDOOR && std::ranges::any_of(pIndoor->doors, [](const BLVDoor &door) {
            return door.state == DOOR_OPENING || door.state == DOOR_CLOSING;
        });
    });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    for (std::string_view dungeon : {"d05.blv", "d06.blv"}) {
        if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("out01.odm")) {
            game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(0, 0, 1000), 0);
            game.goToGame();
        }
        ASSERT_NO_FATAL_FAILURE(enterDungeon(game, dungeon));
        ASSERT_NO_FATAL_FAILURE(clickDoorSwitch(game));
        while (std::ranges::any_of(pIndoor->doors, [](const BLVDoor &door) {
            return door.state == DOOR_OPENING || door.state == DOOR_CLOSING;
        }))
            game.tick(); // The door slides to its stop.
    }
    EXPECT_CONTAINS(map, pMapTable->GetMapInfo("d05.blv"));
    EXPECT_CONTAINS(map, pMapTable->GetMapInfo("d06.blv"));
    EXPECT_EQ(moving.count(true), 2); // One door moved in each dungeon and stopped again.
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(181)); // d05's stone door0301 moving.
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(182)); // Its stopping sound.
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(169)); // d06's wood door0201 moving.
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(170)); // Its stopping sound.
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
