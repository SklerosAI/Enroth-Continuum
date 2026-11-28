#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"
#include "Utility/Math/TrigLut.h"

#include "OffscreenCaptureForTest.h"

static void createProtagonistThroughCreationScreen(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 30 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
}

static void dismissIntroductoryConversation(EngineController &game) {
    for (int step = 0; step < 30 && current_screen_type == SCREEN_GAME; ++step)
        game.tick(); // The introductory conversation opens a moment after the party arrives.
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pDialogueWindow, nullptr);
}

static void assertHiddenOffscreenWindow() {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
}

struct CaptureStart {
    PartyPlacement placement;
    std::string source;
};

static const std::unordered_map<std::string, std::vector<CaptureStart>> &shippedCaptureEntrances() {
    static const auto entrances = [] {
        std::unordered_map<std::string, std::vector<CaptureStart>> result;
        for (MapId map : pMapTable->pInfos.indices()) {
            const std::string &name = pMapTable->pInfos[map].fileName;
            if (name.size() < 4)
                continue;
            const std::string file = name.substr(0, name.size() - 4) + ".evt";
            const Blob data = Blob::copy(engine->resources()->eventsData(file));
            if (data.size() == 0)
                continue;
            const EvtProgram program = EvtProgram::load(data, GameTitle::MM8);
            for (int eventId = 0; eventId <= 0xffff; ++eventId) {
                if (!program.hasEvent(eventId))
                    continue;
                for (const EvtInstruction &instruction : program.function(eventId)) {
                    if (instruction.opcode != EVENT_MoveToMap || instruction.str.empty() || instruction.str == "0")
                        continue;
                    const auto &move = instruction.data.move_map_descr;
                    if (!(move.x || move.y || move.z))
                        continue;
                    const int yaw = move.yaw == -1 ? 0 : move.yaw & TrigTableLookup::uDoublePiMask;
                    result[ascii::toLower(instruction.str)].push_back({
                        PartyPlacement(Vec3f(move.x, move.y, move.z), yaw, move.pitch, move.zspeed),
                        fmt::format("{} event {}", file, eventId)});
                }
            }
        }
        return result;
    }();
    return entrances;
}

static std::optional<CaptureStart> firstAvailableCaptureStart(MapId map) {
    const auto &entrances = shippedCaptureEntrances();
    const auto found = entrances.find(ascii::toLower(pMapTable->pInfos[map].fileName));
    if (found != entrances.end())
        for (const CaptureStart &start : found->second)
            if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR || pIndoor->GetSector(start.placement.pos))
                return start;
    for (MapStartPoint point : std::array{MAP_START_POINT_PARTY, MAP_START_POINT_NORTH, MAP_START_POINT_SOUTH,
                                         MAP_START_POINT_EAST, MAP_START_POINT_WEST}) {
        if (std::optional<PartyPlacement> placement = MapDestination(map, point).resolvePlacement())
            return CaptureStart{*placement, "named map start"};
    }
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) // out15.odm has no entrance and no named start.
        return CaptureStart{PartyPlacement(Vec3f(0, 0, pOutdoor->pTerrain.heightByPos(Vec3f(0, 0, 0))), 0, 0, 0), "map center"};
    return std::nullopt;
}

static void loadCaptureMap(EngineController &game, MapId map) {
    if (map == engine->_currentLoadedMapId)
        return;
    game.runGameRoutine([map] {
        engine->_pendingTransition = MapDestination(map, MAP_START_POINT_PARTY);
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
        onMapLeave();
    });
    game.tick();
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, map);
}

GAME_TEST(MM8OffscreenFrame, DISABLED_FirstOutdoorCapture) {
    // Progress capture of the first map after creation, for enroth-capture. MM8_OFFSCREEN_CAPTURE_PATH is the PNG to
    // write.
    assertHiddenOffscreenWindow();
    const char *capturePath = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));

    createProtagonistThroughCreationScreen(game);
    dismissIntroductoryConversation(game);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    ASSERT_FALSE(window->isVisible());

    const RgbaImage frame = drawOffscreenGameFrame(game);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    size_t nonblackWorld = 0;
    size_t nonblackHud = 0;
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x) {
            const Color pixel = frame[y][x];
            if (pixel.r || pixel.g || pixel.b) {
                nonblackWorld += x < 460 && y < 350;
                nonblackHud += y >= 350;
            }
        }
    }
    EXPECT_GT(nonblackWorld, 10000u);
    EXPECT_GT(nonblackHud, 10000u);
    writeOffscreenCapture(capturePath, frame);
}

GAME_TEST(MM8OffscreenFrame, DISABLED_MapCapture) {
    // Progress capture from a shipped entrance, a named map start or an outdoor map's center, for enroth-capture.
    // MM8_OFFSCREEN_CAPTURE_MAP is a map file name or an index into the map table that wraps around,
    // MM8_OFFSCREEN_CAPTURE_PATH the PNG to write.
    assertHiddenOffscreenWindow();
    const char *capturePath = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    const char *mapValue = std::getenv("MM8_OFFSCREEN_CAPTURE_MAP");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_NE(mapValue, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));

    std::vector<MapId> maps;
    for (MapId id : pMapTable->pInfos.indices())
        if (!pMapTable->pInfos[id].fileName.empty())
            maps.push_back(id);
    const MapId map = offscreenCaptureMap(mapValue, maps);
    ASSERT_NE(map, MAP_INVALID) << mapValue;
    fmt::print("offscreen capture map: {}\n", pMapTable->pInfos[map].fileName);

    createProtagonistThroughCreationScreen(game);
    dismissIntroductoryConversation(game);
    loadCaptureMap(game, map);
    const std::optional<CaptureStart> start = firstAvailableCaptureStart(map);
    ASSERT_TRUE(start);
    placeParty(start->placement);
    ASSERT_EQ(pParty->pos, start->placement.pos);
    fmt::print("offscreen capture placement: {}\n", start->source);
    ASSERT_FALSE(window->isVisible());

    const RgbaImage frame = drawOffscreenGameFrame(game);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(capturePath, frame);
}
