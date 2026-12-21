#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/HouseTable.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UITransition.h"
#include "Media/MediaPlayer.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

extern GraphicsImage *transition_ui_icon; // Read-only observation of the transition screen's existing image owner.
void MM7_LoadLods(); // Reopens the game resources with the current gameplay config, as startup does.

static void createDungeonParty(EngineController &game) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
}

static int nativeTransitionString(std::string_view map) {
    const auto &exe = mm8::executable();
    for (int i = 0; i < 14; ++i) {
        const auto name = exe.string(exe.u32(0x4F90DC + 4 * i));
        if (name && ascii::noCaseEquals(*name, map))
            return i + 1;
    }
    return 0;
}

/** Placement/camera are fixtures. Space or a picked mouse click must reach the original clickable face. */
static void useDungeonFace(EngineController &game, int event) {
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    const auto correct = [&] {
        auto *window = dynamic_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
        return current_screen_type == SCREEN_INPUT_BLV && window && window->continuation().context.eventId == event;
    };
    for (size_t i = 0; i < faces.size(); ++i) {
        const auto face = faces[i];
        if (face.eventId != event || !face.Visible() || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT))
            continue;
        const Vec3f center = face.boundingBox.center();
        const auto &vertices = indoor ? pIndoor->vertices : pOutdoor->vertices;
        float doorFloor = center.z;
        for (int vertex : face.vertexIds)
            doorFloor = std::min(doorFloor, vertices[vertex].z); // Bounds include a below-floor margin.
        std::vector<Vec2f> approaches;
        if (face.facePlane.normal.xy().length() >= 0.5f) {
            const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
            approaches = {normal, -normal};
        } else {
            approaches = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; // Native clickable stair/floor entrances.
        }
        std::vector<Vec3f> anchors = {center};
        for (int vertex : face.vertexIds) {
            const auto &point = vertices[vertex];
            const Vec3f anchor(0.05f * center.x + 0.95f * point.x, 0.05f * center.y + 0.95f * point.y, center.z);
            if (std::ranges::find(anchors, anchor) == anchors.end())
                anchors.push_back(anchor); // A panel's center can sit beside a narrow approach floor.
        }
        for (const auto &anchor : anchors) {
            for (const auto &approach : approaches) {
                for (int distance : {180, 80, 32, 320, 480}) {
                    Vec3f stand(anchor.x + approach.x * distance, anchor.y + approach.y * distance, doorFloor + 1);
                    if (indoor && !pIndoor->GetSector(stand))
                        continue;
                    const Vec2f delta = center.xy() - stand.xy();
                    const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                    const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                        180 / std::numbers::pi), -40, 40);
                    for (int pitch : {aim, 0, -20, 20}) {
                        pParty->velocity = Vec3f(); // Clear the placement fixture before teleportTo advances physics.
                        game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                        pParty->velocity = Vec3f();
                        game.tick();
                        if ((pParty->pos.xy() - stand.xy()).length() > 96)
                            continue; // A native touch event can move this placement before the interaction.
                        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                        game.tick();
                        if (correct())
                            return;
                        game.goToGame();
                        try {
                            game.pointMouseAtFace(i);
                            game.pressAndReleaseButton(BUTTON_LEFT);
                            game.tick();
                        } catch (const Exception &) {
                            // Another bounded side/pitch can reach the actual face, never a replacement event.
                        }
                        if (correct())
                            return;
                        game.goToGame();
                    }
                }
            }
        }
    }
    throw Exception("No native face accepted input on {} event {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName, event);
}

static void finishDungeonTransition(EngineController &game, MapId target) {
    for (int frame = 0; frame < 120; ++frame) {
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame(); // Dismiss only the original destination's greeting.
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
    }
    throw Exception("Dungeon transition did not settle at {}", pMapTable->pInfos[target].fileName);
}

static void expectAuthoredDialog(const EvtInstruction &move) {
    ASSERT_NE(pDialogueWindow, nullptr);
    auto *window = dynamic_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
    ASSERT_NE(window, nullptr);
    const auto &d = move.data.move_map_descr;
    const int special = nativeTransitionString(move.str);
    ASSERT_NE(transition_ui_icon, nullptr);
    EXPECT_EQ(transition_ui_icon->name(), ascii::toLower(pHouse_ExitPictures[d.exit_pic_id]));
    EXPECT_EQ(window->_transitionStringId, special ? special : std::to_underlying(d.house_id));
    EXPECT_EQ(window->destination().map(), pMapTable->GetMapInfo(move.str));
    const auto placement = window->destination().resolvePlacement();
    ASSERT_TRUE(placement);
    EXPECT_EQ(placement->pos, Vec3f(d.x, d.y, d.z));
    EXPECT_EQ(placement->yaw, d.yaw == -1 ? -1 : (d.yaw & 2047));
    EXPECT_EQ(placement->pitch, d.pitch);
    EXPECT_EQ(placement->zSpeed, d.zspeed);
    if (d.house_id == HOUSE_INVALID || special || houseTable[d.house_id].uAnimationID == 159)
        EXPECT_EQ(pMovie_Track, nullptr);
}

GAME_TEST(MM8DungeonTravel, AuthoredD20ExitDoesNotUseMm7HeightWorkaround) {
    createDungeonParty(game);
    game.teleportTo(pMapTable->GetMapInfo("d20.blv"), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    const auto original = engine->_localEventMap.instruction(501, 0);
    ASSERT_EQ(original.opcode, EVENT_MoveToMap);
    ASSERT_NE(original.data.move_map_descr.z, 3088);
    useDungeonFace(game, 501);
    expectAuthoredDialog(original);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, pMapTable->GetMapInfo(original.str));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(original.data.move_map_descr.x, original.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, original.data.move_map_descr.yaw & 2047);
}

static std::map<MapId, PartyPlacement> nativeDungeonArrivals() {
    std::map<MapId, PartyPlacement> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".blv") && !file.ends_with(".odm"))
            continue;
        auto program = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (const auto &trigger : program.enumerateTriggers(EVENT_MoveToMap)) {
            const auto &move = program.instruction(trigger.eventId, trigger.eventStep);
            const auto &d = move.data.move_map_descr;
            if (move.str.starts_with('0') || !(d.x || d.y || d.z))
                continue;
            const auto target = pMapTable->GetMapInfo(move.str);
            if (target != MAP_INVALID)
                result.try_emplace(target, Vec3f(d.x, d.y, d.z), d.yaw, d.pitch, d.zspeed);
        }
    }
    for (const auto &route : mm8::travelRules().routes)
        result.try_emplace(static_cast<MapId>(route.map), Vec3f(route.pos.x, route.pos.y, route.pos.z), route.yaw, 0, 0);
    return result;
}

static void loadDungeonSource(EngineController &game, MapId map, const std::map<MapId, PartyPlacement> &arrivals) {
    const auto found = arrivals.find(map);
    if (found == arrivals.end() && pMapTable->pInfos[map].fileName.ends_with(".blv"))
        throw Exception("No authored arrival fixture for {}", pMapTable->pInfos[map].fileName);
    game.goToGame();
    game.teleportTo(map, found == arrivals.end() ? Vec3f(0, 0, 1000) : found->second.pos, 0);
    game.goToGame();
}

GAME_TEST(MM8DungeonTravel, EveryVisibleFaceBoundSimpleDungeonDialogKeepsNativeTextCancelAndDestination) {
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    int checked = 0;
    int special = 0;
    int still = 0;
    int expectedStill = 0;
    int expectedDoors = 0;
    for (MapId source : pMapTable->pInfos.indices()) {
        const auto file = pMapTable->pInfos[source].fileName;
        if (!file.ends_with(".blv") && !file.ends_with(".odm"))
            continue;
        loadDungeonSource(game, source, arrivals);
        std::vector<std::pair<int, EvtInstruction>> doors;
        const auto &faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces;
        std::set<int> faceEvents;
        for (const auto &face : faces)
            if (face.eventId && face.Visible() && face.Clickable() && !(face.attributes & FACE_EVENT_IS_HINT) && face.facePlane.normal.xy().length() >= 0.5f)
                faceEvents.insert(face.eventId);
        for (int event : faceEvents) {
            if (!engine->_localEventMap.hasEvent(event))
                continue;
            const auto &function = engine->_localEventMap.function(event);
            if (!std::ranges::all_of(function, [](const EvtInstruction &ir) {
                    return ir.opcode == EVENT_MouseOver || ir.opcode == EVENT_Exit || ir.opcode == EVENT_MoveToMap;
                }) || std::ranges::count(function, EVENT_MoveToMap, &EvtInstruction::opcode) != 1)
                continue; // Conditional, pressure-floor, same-map and non-modal routes have separate gates.
            const auto &move = *std::ranges::find(function, EVENT_MoveToMap, &EvtInstruction::opcode);
            if (move.str.starts_with('0') || (!move.str.ends_with(".blv") && !file.ends_with(".blv")) ||
                (move.data.move_map_descr.house_id == HOUSE_INVALID && !move.data.move_map_descr.exit_pic_id))
                continue;
            doors.push_back({event, move});
        }
        expectedDoors += doors.size();
        for (const auto &[event, move] : doors)
            expectedStill += move.data.move_map_descr.house_id != HOUSE_INVALID && houseTable[move.data.move_map_descr.house_id].uAnimationID == 159;
        for (const auto &[event, move] : doors) {
            SCOPED_TRACE(fmt::format("{} event {}", file, event));
            loadDungeonSource(game, source, arrivals);
            useDungeonFace(game, event);
            expectAuthoredDialog(move);
            const auto time = pParty->GetPlayingTime();
            const int food = pParty->GetFood();
            const int gold = pParty->GetGold();
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
            game.tick();
            EXPECT_EQ(engine->_currentLoadedMapId, source);
            EXPECT_EQ(current_screen_type, SCREEN_GAME);
            EXPECT_LT(pParty->GetPlayingTime() - time, Duration::fromMinutes(1));
            EXPECT_EQ(pParty->GetFood(), food);
            EXPECT_EQ(pParty->GetGold(), gold);
            useDungeonFace(game, event);
            const auto departure = pParty->GetPlayingTime();
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
            finishDungeonTransition(game, pMapTable->GetMapInfo(move.str));
            EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
            EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
            EXPECT_EQ(pParty->_viewPitch, move.data.move_map_descr.pitch);
            EXPECT_EQ(pParty->GetFood(), food);
            EXPECT_EQ(pParty->GetGold(), gold);
            EXPECT_LT(pParty->GetPlayingTime() - departure, Duration::fromMinutes(1));
            ++checked;
            special += nativeTransitionString(move.str) != 0;
            still += move.data.move_map_descr.house_id != HOUSE_INVALID && houseTable[move.data.move_map_descr.house_id].uAnimationID == 159;
        }
    }
    EXPECT_GT(checked, 50);
    EXPECT_GT(special, 10);
    EXPECT_EQ(still, expectedStill);
    EXPECT_EQ(checked, expectedDoors);
    ::testing::Test::RecordProperty("native_visible_vertical_dialogs", checked);
    ::testing::Test::RecordProperty("native_special_dialogs", special);
}

GAME_TEST(MM8DungeonTravel, DrainedLairUsesNativeStillImageWithoutOpeningMovie) {
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    pParty->_questBits.set(static_cast<QuestBit>(23)); // Native drained-lair progression fixture, before the original reload script.
    loadDungeonSource(game, pMapTable->GetMapInfo("out08.odm"), arrivals);
    const auto original = engine->_localEventMap.instruction(504, 0);
    ASSERT_EQ(houseTable[original.data.move_map_descr.house_id].uAnimationID, 159);
    useDungeonFace(game, 504);
    expectAuthoredDialog(original);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    const int food = pParty->GetFood();
    const int gold = pParty->GetGold();
    useDungeonFace(game, 504);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, pMapTable->GetMapInfo(original.str));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(original.data.move_map_descr.x, original.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, original.data.move_map_descr.yaw & 2047);
    const auto back = engine->_localEventMap.instruction(501, 0);
    useDungeonFace(game, 501);
    expectAuthoredDialog(back);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, pMapTable->GetMapInfo(back.str));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(back.data.move_map_descr.x, back.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, back.data.move_map_descr.yaw & 2047);
    EXPECT_EQ(pParty->GetFood(), food);
    EXPECT_EQ(pParty->GetGold(), gold);
}

GAME_TEST(MM8DungeonTravel, OgreFortAndUpliftedLibraryEntrancesFaceTheGrayFaceDirection) {
    // Entering the Ogre Raiding Fort and the Uplifted Library left the party facing the wrong way.
    AnyConfigEntry *facing = engine->config->gameplay.entry("fix_mm8_entrance_facing");
    const std::string initial = facing ? facing->string() : "";
    MM_AT_SCOPE_EXIT({
        if (facing)
            facing->setString(initial);
        MM7_LoadLods();
    });
    struct Entrance {
        const char *source;
        int event;
        const char *target;
        Vec2f arrival;
        int nativeYaw;
        int fixedYaw;
    };
    const std::array<Entrance, 2> entrances = {{
        {"out03.odm", 502, "d12.blv", Vec2f(-3424, 32), 520, 1024},
        {"out01.odm", 503, "d40.blv", Vec2f(-592, 624), 552, 0},
    }};
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        if (facing)
            facing->setString(fixed ? "true" : "false");
        MM7_LoadLods(); // Map scripts are patched as each map loads.
        createDungeonParty(game);
        const auto arrivals = nativeDungeonArrivals();
        for (const Entrance &entrance : entrances) {
            SCOPED_TRACE(entrance.source);
            const MapId source = pMapTable->GetMapInfo(entrance.source);
            const MapId target = pMapTable->GetMapInfo(entrance.target);
            loadDungeonSource(game, source, arrivals);
            useDungeonFace(game, entrance.event);
            auto map = tapes.map();
            auto yaw = tapes.custom([] { return pParty->_viewYaw; });
            auto pitch = tapes.custom([] { return pParty->_viewPitch; });
            test.startTaping();
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
            finishDungeonTransition(game, target);
            test.stopTaping();
            EXPECT_EQ(map, tape(source, target));
            EXPECT_EQ(yaw.back(), fixed ? entrance.fixedYaw : entrance.nativeYaw);
            EXPECT_EQ(pitch.back(), 0);
            EXPECT_EQ(pParty->pos.xy(), entrance.arrival);
        }
    }
}

GAME_TEST(MM8DungeonTravel, DISABLED_CaptureOgreFortArrival) {
    // Frames for review: the first view inside the Ogre Raiding Fort with the entrance facing fix on and off.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    AnyConfigEntry *facing = engine->config->gameplay.entry("fix_mm8_entrance_facing");
    ASSERT_NE(facing, nullptr);
    const std::string initial = facing->string();
    MM_AT_SCOPE_EXIT({
        facing->setString(initial);
        MM7_LoadLods();
    });
    for (bool fixed : {true, false}) {
        game.goToMainMenu();
        facing->setString(fixed ? "true" : "false");
        MM7_LoadLods();
        createDungeonParty(game);
        const auto arrivals = nativeDungeonArrivals();
        const MapId target = pMapTable->GetMapInfo("d12.blv");
        loadDungeonSource(game, pMapTable->GetMapInfo("out03.odm"), arrivals);
        useDungeonFace(game, 502);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, target);
        writeOffscreenCapture(fmt::format("{}-{}.png", base, fixed ? "fixed" : "native").c_str(), drawOffscreenGameFrame(game));
    }
    for (int yaw : {0, 512, 1024, 1536}) {
        pParty->_viewYaw = yaw; // Review views around the arrival point.
        game.tick();
        writeOffscreenCapture(fmt::format("{}-yaw{}.png", base, yaw).c_str(), drawOffscreenGameFrame(game));
    }
}

GAME_TEST(MM8DungeonTravel, DISABLED_EntranceAndReturnCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_DUNGEON_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    createDungeonParty(game);
    const auto capture = [&](const char *suffix) {
        const auto path = fmt::format("{}-{}.png", stem, suffix);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        game.tick(2); // Capture the settled modal, while its game clock remains paused.
        ASSERT_TRUE(current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_GAME);
        ASSERT_EQ(pMovie_Track, nullptr);
        ::testing::Test::RecordProperty(fmt::format("pose_{}", suffix), fmt::format("{},{},{},{}", pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw));
        bool water = false;
        int floor = -1;
        if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
            ::testing::Test::RecordProperty(fmt::format("ground_{}", suffix), ODM_GetFloorLevel(pParty->pos, &water, &floor));
        ::testing::Test::RecordProperty(fmt::format("image_{}", suffix), transition_ui_icon->name());
        ::testing::Test::RecordProperty(fmt::format("image_size_{}", suffix), fmt::format("{}x{}", transition_ui_icon->width(), transition_ui_icon->height()));
        RgbaImage frame;
        for (int probe = 0; probe < 8; ++probe) {
            frame = drawOffscreenGameFrame(game, true);
            if (current_screen_type == SCREEN_INPUT_BLV) {
                const auto &icon = transition_ui_icon->rgba();
                int tested = 0, mismatched = 0;
                for (int y = 16; y < icon.height(); ++y) { // Three-line native titles can overlap the icon's upper edge.
                    for (int x = 0; x < icon.width(); ++x) {
                        const auto expected = icon[y][x];
                        if (expected.a != 255) continue;
                        const auto actual = frame[y + 38][x + 521]; // Native portrait coordinates, independent of the window's draw calls.
                        ++tested;
                        mismatched += std::abs(int(expected.r) - actual.r) > 2 || std::abs(int(expected.g) - actual.g) > 2 ||
                            std::abs(int(expected.b) - actual.b) > 2;
                    }
                }
                ::testing::Test::RecordProperty(fmt::format("icon_mismatch_{}", suffix), fmt::format("{}/{}", mismatched, tested));
                ::testing::Test::RecordProperty(fmt::format("icon_gl_id_{}", suffix), transition_ui_icon->renderId().value());
                EXPECT_LE(mismatched, tested / 100) << suffix << " frame " << probe;
            }
        }
        writeOffscreenCapture(path.c_str(), frame);
    };
    const auto arrivals = nativeDungeonArrivals();
    bool found = false;
    for (MapId source : pMapTable->pInfos.indices()) {
        if (!pMapTable->pInfos[source].fileName.ends_with(".odm"))
            continue;
        loadDungeonSource(game, source, arrivals);
        for (const auto &face : pOutdoor->faces) {
            if (!face.Visible() || !face.Clickable() || !engine->_localEventMap.hasEvent(face.eventId))
                continue;
            const auto &function = engine->_localEventMap.function(face.eventId);
            const auto move = std::ranges::find(function, EVENT_MoveToMap, &EvtInstruction::opcode);
            if (move == function.end() || !nativeTransitionString(move->str) || move->step != 0)
                continue;
            const int event = face.eventId;
            const auto original = *move;
            useDungeonFace(game, event);
            expectAuthoredDialog(original);
            found = true;
            break;
        }
        if (found)
            break;
    }
    ASSERT_TRUE(found);
    game.moveMouse({400, 300});
    game.tick();
    capture("special-entrance");
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
    game.tick();
    pParty->_questBits.set(static_cast<QuestBit>(23)); // Native drained-lair progression fixture, before the original reload script.
    loadDungeonSource(game, pMapTable->GetMapInfo("out08.odm"), arrivals);
    useDungeonFace(game, 504);
    expectAuthoredDialog(engine->_localEventMap.instruction(504, 0));
    capture("still-entrance");
    const int viewYaw = pParty->_viewYaw;
    pParty->_viewYaw = (viewYaw + 512) & 2047; // Diagnostic camera fixture distinguishes a close wall from a missing world.
    capture("still-side");
    pParty->_viewYaw = viewYaw;
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
    game.tick();
    loadDungeonSource(game, pMapTable->GetMapInfo("d20.blv"), arrivals);
    const auto exit = engine->_localEventMap.instruction(501, 0);
    useDungeonFace(game, 501);
    expectAuthoredDialog(exit);
    capture("return-offer");
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, pMapTable->GetMapInfo(exit.str));
    capture("returned");
}
