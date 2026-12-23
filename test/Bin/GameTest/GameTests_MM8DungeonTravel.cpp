#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UITransition.h"
#include "Io/KeyboardActionMapping.h"
#include "Io/Mouse.h"
#include "Library/Color/ColorTable.h"
#include "Library/Platform/Interface/Platform.h"
#include "Media/Audio/AudioPlayer.h"
#include "Media/MediaPlayer.h"
#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

extern GraphicsImage *transition_ui_icon; // Read-only observation of the transition screen's existing image owner.
void MM7_LoadLods(); // Reopens the game resources with the current gameplay config, as startup does.

static void createDungeonParty(EngineController &game) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
}

struct MinimapBuilding {
    Pointi point;
    std::string hint;
};

static constexpr Recti minimapClickInterior(502, 385, 116, 76);

static std::string minimapModelHint(const BSPModel &model) {
    // The hint the minimap shows for a model, the last one among its faces.
    std::string result;
    for (int faceId : model.faces) {
        const BLVFace &face = pOutdoor->faces[faceId];
        if (!face.eventId || (face.attributes & FACE_EVENT_IS_HINT))
            continue;
        if (std::string hint = getEventHintString(face.eventId); !hint.empty())
            result = hint;
    }
    return result;
}

static std::optional<MinimapBuilding> minimapBuilding() {
    // A model with a hint that MM8's minimap draws well inside its button, with no other model with a hint near it.
    const float unitsPerPixel = 65536.0f / viewparams->uMinimapZoom;
    const Pointi center = mm8HudMinimapDrawRect(engine->config->gameplay.FixMM8MinimapCentering.value()).center();
    for (const BSPModel &model : pOutdoor->pBModels) {
        const std::string hint = minimapModelHint(model);
        if (hint.empty() || model.boundingRadius < 2 * unitsPerPixel)
            continue; // The minimap names a model within twice its radius, a pixel off the center still lands on it.
        const Vec2f offset = (model.boundingCenter.xy() - pParty->pos.xy()) / unitsPerPixel;
        const Pointi point = center + Pointi(static_cast<int>(offset.x), static_cast<int>(-offset.y));
        if (!minimapClickInterior.contains(point))
            continue;
        bool alone = true;
        for (const BSPModel &other : pOutdoor->pBModels)
            if (&other != &model && !minimapModelHint(other).empty() &&
                (other.boundingCenter.xy() - model.boundingCenter.xy()).length() < 2 * other.boundingRadius + 4 * unitsPerPixel)
                alone = false;
        if (alone)
            return MinimapBuilding{point, hint};
    }
    return std::nullopt;
}

static std::optional<MinimapBuilding> minimapBuildingWestEdge() {
    struct HintArea {
        Vec2f center;
        float radius;
        std::string name;
    };
    const float pixelsPerUnit = viewparams->uMinimapZoom / 65536.0f;
    const Pointi center = mm8HudMinimapDrawRect(engine->config->gameplay.FixMM8MinimapCentering.value()).center();
    std::vector<HintArea> areas;
    for (const BSPModel &model : pOutdoor->pBModels) {
        std::string name = minimapModelHint(model);
        if (name.empty())
            continue;
        const Vec2f offset = (model.boundingCenter.xy() - pParty->pos.xy()) * pixelsPerUnit;
        areas.push_back({{center.x + offset.x, center.y - offset.y}, 2 * model.boundingRadius * pixelsPerUnit, std::move(name)});
    }
    for (const HintArea &area : areas) {
        for (int y = minimapClickInterior.y; y < minimapClickInterior.y + minimapClickInterior.h; ++y) {
            const float dy = y - area.center.y;
            if (std::abs(dy) > area.radius / 2)
                continue;
            const float west = area.center.x - std::sqrt(area.radius * area.radius - dy * dy);
            const Pointi point(static_cast<int>(std::ceil(west)), y);
            const float inset = point.x - west;
            if (!minimapClickInterior.contains(point) || inset < 0.25f || inset > 0.75f)
                continue;
            const Vec2f between(point.x - 2, point.y);
            if (std::ranges::none_of(areas, [&](const HintArea &other) {
                return &area != &other && (other.center - between).length() < other.radius + 2;
            }))
                return MinimapBuilding{point, area.name};
        }
    }
    return std::nullopt;
}

static constexpr SoundId murmurwoodsWoodpecker = static_cast<SoundId>(351); // MM8's "wood pecker pecking".

enum class ForestCall {
    FOREST_CALL_BIRD,
    FOREST_CALL_WOODPECKER,
};
using enum ForestCall;

static AccessibleVector<ForestCall> forestCalls(const TestMultiTape<SoundId> &sounds) {
    // Every bird that out07.evt's two forest timers can call.
    static constexpr std::array<int, 10> birds = {335, 336, 337, 338, 339, 340, 342, 343, 345, 346};
    return sounds.flatten()
        .filter([](SoundId id) { return id == murmurwoodsWoodpecker || std::ranges::contains(birds, std::to_underlying(id)); })
        .map([](SoundId id) { return id == murmurwoodsWoodpecker ? FOREST_CALL_WOODPECKER : FOREST_CALL_BIRD; });
}

static std::optional<mm8::SessionFileCandidate> savedAutosave() {
    return mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8", engine->_mm8SessionResources->view());
}

static MapId savedMap(const mm8::SessionFileCandidate &saved) {
    return pMapTable->GetMapInfo(saved.session->header().mapName());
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

static void reloadDungeonSource(EngineController &game, MapId map, MapId elsewhere, const std::map<MapId, PartyPlacement> &arrivals) {
    // A teleport within the current map runs no load scripts, so the party passes through another map first.
    if (engine->_currentLoadedMapId == map)
        loadDungeonSource(game, elsewhere, arrivals);
    loadDungeonSource(game, map, arrivals);
}

static bool dungeonSceneReady(MapId map) {
    // Loading can publish the new map ID before the level is complete.
    return engine->_currentLoadedMapId == map && uGameState == GAME_STATE_PLAYING && current_screen_type == SCREEN_GAME &&
        !pGameLoadingUI_ProgressBar->IsActive() && uCurrentlyLoadedLevelType == LEVEL_INDOOR &&
        pIndoor->filename == pMapTable->pInfos[map].fileName && !pIndoor->faces.empty();
}

static int removableDungeonActor() {
    // A living non-NPC actor whose load state would not become Disabled.
    for (size_t i = pActors.size(); i-- > 0;) {
        const Actor &actor = pActors[i];
        if (actor.CanAct() && actor.npcId == 0 && !(actor.attributes & (ACTOR_UNKNOW7 | ACTOR_UNKNOW11)))
            return static_cast<int>(i);
    }
    throw Exception("No living non-NPC actor on {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

static EvtInstruction dungeonMove(int event) {
    return *std::ranges::find(engine->_localEventMap.function(event), EVENT_MoveToMap, &EvtInstruction::opcode);
}

struct DireWolfDenExit {
    std::string message; // The den's leave StatusText, which a party with the hunt done sees.
    DungeonFaceInput input; // Reaches the den's exit door.
};

static DireWolfDenExit prepareFinishedDireWolfHunt(EngineController &game) {
    // Stands the party in the Dire Wolf Den with Ravenshore's wolves hunted down and every wolf of the den dead.
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    pParty->_questBits.set(static_cast<QuestBit>(141)); // Progression fixture, Ravenshore's own wolves were hunted down first.
    loadDungeonSource(game, pMapTable->GetMapInfo("d08.blv"), arrivals);
    const auto &leave = engine->_localEventMap.function(6); // The den's leave script.
    const auto text = std::ranges::find(leave, EVENT_StatusText, &EvtInstruction::opcode);
    if (text == leave.end())
        throw Exception("The Dire Wolf Den's leave script shows no message");
    DireWolfDenExit result = {engine->_levelStrings.at(text->data.text_id), useDungeonFace(game, 501)};
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
    game.tick();
    for (Actor &actor : pActors) {
        const int monster = std::to_underlying(actor.monsterInfo.id);
        if (monster < 85 || monster > 87 || actor.IsNotAlive())
            continue; // Not a living Dire Wolf A to C.
        actor.hp = 0;
        Actor::Die(actor.id); // Kill fixture, the test is about the way out.
    }
    return result;
}

static void walkOutOfDireWolfDen(EngineController &game, const DireWolfDenExit &exit) {
    repeatDungeonFaceInput(game, exit.input);
    if (!offersDungeonDialog(501))
        throw Exception("The Dire Wolf Den's exit door offers no dialog");
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, pMapTable->GetMapInfo("out02.odm"));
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
            settleOnArrivalFloor(game);
            expectNotBelowFloor(); // A ramp under the arrival can still be carrying the party down.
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

GAME_TEST(MM8DungeonTravel, DragonCaveAndCastleOfFireDoorsStandThePartyOnTheFloor) {
    // The doors into the Dragon Cave and the Castle of Fire put the party under the floor.
    struct Door {
        const char *source;
        int event;
        const char *target;
        Vec2f arrival;
        int yaw;
        int sector;
        int face;
        float floor;
    };
    const std::array<Door, 2> doors = {{
        {"out05.odm", 502, "d17.blv", {223, -8}, 1088, 1, 363, 348.68f}, // A gentle slope, authored 178 under it.
        {"elemf.odm", 501, "d29.blv", {1, 1}, 256, 1, 0, 64}, // Authored 63 under the floor.
    }};
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId start = engine->_currentLoadedMapId;
    ASSERT_EQ(start, pMapTable->GetMapInfo("out01.odm"));
    auto mapTape = tapes.map();
    auto hpTape = charTapes.hps();
    test.startTaping();

    for (const Door &door : doors) {
        SCOPED_TRACE(door.target);
        loadDungeonSource(game, pMapTable->GetMapInfo(door.source), arrivals);
        useDungeonFace(game, door.event);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, pMapTable->GetMapInfo(door.target));
        landOnArrivalFloor(game);
        EXPECT_EQ(pParty->pos.xy(), door.arrival);
        EXPECT_EQ(pParty->_viewYaw, door.yaw);
        EXPECT_EQ(pParty->_viewPitch, 0);
        expectOnFloor(door.sector, door.face, door.floor);
        settleOnArrivalFloor(game); // The Dragon Cave slope carries the party down to a flatter floor.
        expectStandingOnFloor();
    }

    EXPECT_EQ(mapTape, tape(start, pMapTable->GetMapInfo("out05.odm"), pMapTable->GetMapInfo("d17.blv"),
                            pMapTable->GetMapInfo("elemf.odm"), pMapTable->GetMapInfo("d29.blv")));
    EXPECT_EQ(hpTape.size(), 1);
}

GAME_TEST(MM8DungeonTravel, AbandonedTempleDoorsStandThePartyOnTheirAuthoredFloorsBothWays) {
    // Walking into the Abandoned Temple and back out lands the party on the floor each door names, the temple's upper
    // floor over its lower one and the island's model floor over the ground, with no fall damage either way.
    engine->config->debug.NoActors.setValue(true); // Only a fall may change the party's hit points.
    createDungeonParty(game);
    engine->config->debug.NoDamage.setValue(false);
    const MapId island = engine->_currentLoadedMapId;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_EQ(island, pMapTable->GetMapInfo("out01.odm"));
    auto mapTape = tapes.map();
    auto hpTape = charTapes.hps();
    auto recoveringTape = charTapes.areRecovering();
    test.startTaping();

    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, temple);
    settleOnArrivalFloor(game);
    EXPECT_EQ(pParty->pos.xy(), Vec2f(-3008, -1696));
    EXPECT_EQ(pParty->_viewYaw, 512);
    EXPECT_EQ(pParty->_viewPitch, 0);
    expectOnFloor(15, 1718, 2464);

    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, island);
    settleOnArrivalFloor(game);
    EXPECT_EQ(pParty->pos.xy(), Vec2f(-12789, 18734));
    EXPECT_EQ(pParty->_viewYaw, 1536);
    EXPECT_EQ(pParty->_viewPitch, 0);
    expectOnFloor(0, 752, 1856);

    EXPECT_EQ(mapTape, tape(island, temple, island));
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(recoveringTape, tape({false, false}));
}

GAME_TEST(MM8DungeonTravel, YaardrakesCaveDoorLandsThePartyOnARampItSlidesDown) {
    // The Shadowspire door into Yaardrake's Cave lands the party on a ramp steep enough to slide it down to the flat
    // floor at the ramp's foot, 120 units under the arrival, with no fall damage.
    engine->config->debug.NoActors.setValue(true); // Only a fall may change the party's hit points.
    createDungeonParty(game);
    engine->config->debug.NoDamage.setValue(false);
    const auto arrivals = nativeDungeonArrivals();
    const MapId island = engine->_currentLoadedMapId;
    const MapId shadowspire = pMapTable->GetMapInfo("out06.odm");
    const MapId cave = pMapTable->GetMapInfo("d49.blv");
    auto mapTape = tapes.map();
    auto hpTape = charTapes.hps();
    auto recoveringTape = charTapes.areRecovering();
    test.startTaping();

    loadDungeonSource(game, shadowspire, arrivals);
    useDungeonFace(game, 504);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, cave);
    EXPECT_EQ(pParty->pos.xy(), Vec2f(9690, 1334));
    EXPECT_EQ(pParty->_viewYaw, 1024);
    EXPECT_EQ(pParty->_viewPitch, 0);
    EXPECT_EQ(pParty->uFallStartZ, 1176);
    settleOnArrivalFloor(game);
    expectOnFloor(2, 296, 1056);
    EXPECT_EQ(pParty->uFallStartZ, 1056);

    EXPECT_EQ(mapTape, tape(island, shadowspire, cave));
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(recoveringTape, tape({false, false}));
}

GAME_TEST(MM8DungeonTravel, WarCampSecretPlateStandsThePartyOnTheLedgeWhetherTheGateOfTheTilesBelowIsOpenOrNot) {
    // The secret plate in the War Camp's north alcove sends the party to a point 89 units under the top of the ledge
    // that rings the tile room. The party stands on the ledge, never on the tiles under it, so the gate those tiles
    // open stays as it was, and it lands there the same way with that gate open.
    engine->config->debug.NoActors.setValue(true); // Only a fall may change the party's hit points.
    createDungeonParty(game);
    engine->config->debug.NoDamage.setValue(false);
    const MapId camp = pMapTable->GetMapInfo("d30.blv");
    game.teleportTo(camp, Vec3f(-790, 384, 1), 0); // On the floor strip west of the tiles, facing east.
    game.goToGame();
    settleOnArrivalFloor(game);
    const auto door = [](int id) { return std::ranges::find(pIndoor->doors, id, &BLVDoor::doorId)->state; };
    const auto walk = [&](const auto &done) {
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 30 && !done(); ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
    };
    const auto waitOpen = [&](int id) {
        for (int frame = 0; frame < 100 && door(id) != DOOR_OPEN; ++frame)
            game.tick(); // The gate rises.
    };
    auto mapTape = tapes.map();
    auto hpTape = charTapes.hps();
    auto eastGateTape = tapes.doorState(5);
    auto northGateTape = tapes.doorState(6);
    auto alcoveGateTape = tapes.doorState(7);
    test.startTaping();

    walk([&] { return door(7) != DOOR_CLOSED; }); // East over two tiles, the second one opens the plate's alcove.
    waitOpen(7);
    for (bool northGateOpen : {false, true}) {
        SCOPED_TRACE(northGateOpen);
        if (northGateOpen) {
            game.teleportTo(camp, Vec3f(0, 800, 1), 270); // On the north floor strip, facing the tiles.
            walk([&] { return door(6) != DOOR_CLOSED; }); // South onto the row of tiles that opens the north gate.
            waitOpen(6);
        }
        ASSERT_EQ(door(6), northGateOpen ? DOOR_OPEN : DOOR_CLOSED);
        game.teleportTo(camp, Vec3f(0, 800, 1), 90); // On the north floor strip, facing the alcove.
        walk([] { return pParty->pos.z > 600; }); // North through the alcove's gate onto the plate.
        settleOnArrivalFloor(game);
        EXPECT_EQ(pParty->pos.xy(), Vec2f(0, 640));
        EXPECT_EQ(pParty->_viewYaw, 1536);
        expectOnFloor(1, 81, 768);
    }
    test.stopTaping();

    EXPECT_EQ(mapTape, tape(camp));
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(eastGateTape, tape(DOOR_CLOSED, DOOR_OPENING, DOOR_OPEN)); // The first tile east of the strip opens it.
    EXPECT_EQ(northGateTape, tape(DOOR_CLOSED, DOOR_OPENING, DOOR_OPEN));
    EXPECT_EQ(alcoveGateTape, tape(DOOR_CLOSED, DOOR_OPENING, DOOR_OPEN));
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

GAME_TEST(MM8DungeonTravel, GatedEntrancesRefuseWithoutTheirGateAndOpenWithIt) {
    // A dungeon door gated by a quest bit or an item turns the party away without it and lets the party through with it.
    enum class Refusal { REFUSAL_SPEECH, REFUSAL_NPC, REFUSAL_SILENT };
    using enum Refusal;
    struct Gate {
        const char *source;
        int event;
        int questBit; // 0 when an item is the gate.
        int item;
        Refusal refusal;
        DungeonRoute route;
    };
    const std::array<Gate, 11> gates = {{
        {"out02.odm", 503, 59, 0, REFUSAL_NPC, DUNGEON_ROUTE_DIALOG},
        {"out02.odm", 504, 0, 610, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"out13.odm", 503, 197, 0, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"out13.odm", 506, 198, 0, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"pbp.odm", 502, 0, 629, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"pbp.odm", 503, 0, 629, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"pbp.odm", 504, 0, 629, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"pbp.odm", 505, 0, 629, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"pbp.odm", 507, 0, 634, REFUSAL_SILENT, DUNGEON_ROUTE_DIALOG},
        {"d34.blv", 451, 0, 619, REFUSAL_SPEECH, DUNGEON_ROUTE_DIALOG},
        {"d06.blv", 451, 0, 619, REFUSAL_SPEECH, DUNGEON_ROUTE_IMMEDIATE},
    }};
    const auto setGate = [](const Gate &gate, bool granted) {
        if (gate.questBit) {
            if (granted)
                pParty->_questBits.set(static_cast<QuestBit>(gate.questBit));
            else
                pParty->_questBits.reset(static_cast<QuestBit>(gate.questBit));
            return;
        }
        for (Character &member : pParty->pCharacters) { // The pbp door to d50 checks only the active member.
            if (granted)
                ASSERT_TRUE(member.inventory.add(effect_test::nativeItem(static_cast<ItemId>(gate.item))));
            else
                member.inventory.take(member.inventory.find(static_cast<ItemId>(gate.item)));
        }
    };
    for (const Gate &gate : gates) {
        SCOPED_TRACE(fmt::format("{} event {}", gate.source, gate.event));
        test.prepareForNextTest(); // A speech tape can be recorded only once until the controller resets.
        createDungeonParty(game);
        const auto arrivals = nativeDungeonArrivals();
        const MapId source = pMapTable->GetMapInfo(gate.source);
        setGate(gate, true);
        loadDungeonSource(game, source, arrivals);
        const EvtInstruction move = dungeonMove(gate.event);
        const MapId target = pMapTable->GetMapInfo(move.str);
        const DungeonFaceInput input = useDungeonFace(game, gate.event, gate.route);
        if (gate.route == DUNGEON_ROUTE_DIALOG) {
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
            game.tick();
        } else {
            finishDungeonTransition(game, target);
            loadDungeonSource(game, source, arrivals);
        }

        setGate(gate, false);
        auto refusedMap = tapes.map();
        auto refusedLeaving = tapes.custom([] { return uGameState == GAME_STATE_CHANGE_LOCATION; });
        auto refusedScreen = tapes.screen();
        auto refusedSpeeches = tapes.speeches();
        test.startTaping();
        game.tick();
        repeatDungeonFaceInput(game, input);
        test.stopTaping();
        EXPECT_EQ(refusedMap, tape(source));
        EXPECT_EQ(refusedLeaving, tape(false));
        EXPECT_MISSES(refusedScreen, SCREEN_INPUT_BLV);
        if (gate.refusal == REFUSAL_SPEECH) {
            EXPECT_CONTAINS(refusedSpeeches.flatten(), SPEECH_DOOR_LOCKED);
        } else {
            EXPECT_MISSES(refusedSpeeches.flatten(), SPEECH_DOOR_LOCKED);
        }
        if (gate.refusal == REFUSAL_NPC) {
            EXPECT_CONTAINS(refusedScreen, SCREEN_NPC_DIALOGUE);
        } else {
            EXPECT_MISSES(refusedScreen, SCREEN_NPC_DIALOGUE);
        }
        game.goToGame();

        setGate(gate, true);
        auto map = tapes.map();
        auto held = gate.questBit ? tapes.questBit(static_cast<QuestBit>(gate.questBit)) : tapes.hasItem(static_cast<ItemId>(gate.item));
        test.startTaping();
        game.tick();
        repeatDungeonFaceInput(game, input);
        if (gate.route == DUNGEON_ROUTE_DIALOG) {
            ASSERT_TRUE(offersDungeonDialog(gate.event)); // The same input reached the face while the gate was off.
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        }
        finishDungeonTransition(game, target);
        test.stopTaping();
        EXPECT_EQ(map, tape(source, target));
        EXPECT_EQ(held, tape(true));
        EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
        EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
    }
}

GAME_TEST(MM8DungeonTravel, EntrancesAQuestRevealsOrHidesTakeThePartyOnlyWhileShown) {
    // An entrance that a quest bit reveals or hides when its map loads takes the party only while the map shows it.
    struct Entrance {
        const char *source;
        int event;
        const char *target;
        int questBit;
        bool reveals; // The bit shows the entrance. Otherwise the bit hides it.
        int item;     // Carried by the party throughout, 0 for none.
    };
    // The out08 load script writes its two entrance faces only while bit 23 is set, so the door that bit hides comes first.
    const std::array<Entrance, 6> entrances = {{
        {"out01.odm", 502, "d06.blv", 6, true, 0},
        {"out01.odm", 502, "d06.blv", 36, true, 0},
        {"out01.odm", 502, "d06.blv", 38, true, 0},
        {"out08.odm", 501, "d24.blv", 23, false, 0},
        {"out08.odm", 504, "d24.blv", 23, true, 0},
        {"out02.odm", 504, "d10.blv", 228, false, 610},
    }};
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    for (const Entrance &entrance : entrances) {
        SCOPED_TRACE(fmt::format("{} event {} bit {}", entrance.source, entrance.event, entrance.questBit));
        const MapId source = pMapTable->GetMapInfo(entrance.source);
        const MapId target = pMapTable->GetMapInfo(entrance.target);
        const QuestBit bit = static_cast<QuestBit>(entrance.questBit);
        const auto show = [&](bool shown) {
            if (shown == entrance.reveals)
                pParty->_questBits.set(bit);
            else
                pParty->_questBits.reset(bit);
        };
        if (entrance.item)
            ASSERT_TRUE(pParty->pCharacters[0].inventory.add(effect_test::nativeItem(static_cast<ItemId>(entrance.item))));
        show(true);
        reloadDungeonSource(game, source, target, arrivals);
        const EvtInstruction move = dungeonMove(entrance.event);
        ASSERT_EQ(pMapTable->GetMapInfo(move.str), target);
        const DungeonFaceInput input = useDungeonFace(game, entrance.event);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
        game.tick();

        show(false);
        reloadDungeonSource(game, source, target, arrivals);
        auto hiddenMap = tapes.map();
        auto hiddenScreen = tapes.screen();
        test.startTaping();
        game.tick();
        repeatDungeonFaceInput(game, input);
        test.stopTaping();
        EXPECT_EQ(hiddenMap, tape(source));
        EXPECT_MISSES(hiddenScreen, SCREEN_INPUT_BLV);
        game.goToGame();

        show(true);
        reloadDungeonSource(game, source, target, arrivals);
        auto map = tapes.map();
        test.startTaping();
        game.tick();
        repeatDungeonFaceInput(game, input);
        ASSERT_TRUE(offersDungeonDialog(entrance.event));
        expectAuthoredDialog(move);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, target);
        test.stopTaping();
        EXPECT_EQ(map, tape(source, target));
        EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
        EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
        pParty->_questBits.reset(bit);
    }
}

GAME_TEST(MM8DungeonTravel, PlanePortalsAndAnUnaskedExitArriveAtTheirScriptedPoint) {
    // The elemental plane portals, their returns and the exit that moves the party without asking all land on the scripted point.
    struct Route {
        const char *source;
        int event;
        DungeonRoute route;
    };
    const std::array<Route, 7> routes = {{
        {"out04.odm", 504, DUNGEON_ROUTE_DIALOG},
        {"elemf.odm", 505, DUNGEON_ROUTE_DIALOG},
        {"out07.odm", 503, DUNGEON_ROUTE_DIALOG},
        {"elema.odm", 505, DUNGEON_ROUTE_DIALOG},
        {"out08.odm", 508, DUNGEON_ROUTE_DIALOG},
        {"elemw.odm", 505, DUNGEON_ROUTE_DIALOG},
        {"d42.blv", 501, DUNGEON_ROUTE_IMMEDIATE},
    }};
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    for (const Route &route : routes) {
        SCOPED_TRACE(fmt::format("{} event {}", route.source, route.event));
        const MapId source = pMapTable->GetMapInfo(route.source);
        if (arrivals.contains(source)) {
            loadDungeonSource(game, source, arrivals);
        } else {
            game.goToGame();
            game.teleportTo(source, Vec3f(0, 0, 1000), 0); // No map script moves the party into d42.
            game.goToGame();
        }
        const EvtInstruction move = dungeonMove(route.event);
        const MapId target = pMapTable->GetMapInfo(move.str);
        auto map = tapes.map();
        if (route.route == DUNGEON_ROUTE_DIALOG) {
            useDungeonFace(game, route.event);
            expectAuthoredDialog(move);
            test.startTaping();
            game.tick();
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        } else {
            test.startTaping();
            game.tick();
            useDungeonFace(game, route.event, DUNGEON_ROUTE_IMMEDIATE);
        }
        finishDungeonTransition(game, target);
        test.stopTaping();
        EXPECT_EQ(map, tape(source, target));
        EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
        EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
        EXPECT_EQ(pParty->_viewPitch, move.data.move_map_descr.pitch);
    }
}

GAME_TEST(MM8DungeonTravel, PlaneOfWaterPortalTakesThePartyUnderwaterAndThePortalBackBringsItOut) {
    // The party never went underwater in the Plane of Water. Its portal from Ravage Roaming puts the party underwater,
    // in the plane's thick sea fog, and the plane's portal back to Ravage Roaming brings it out again.
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId ravage = pMapTable->GetMapInfo("out08.odm");
    const MapId water = pMapTable->GetMapInfo("elemw.odm");
    loadDungeonSource(game, ravage, arrivals);
    auto frames = tapes.custom([] {
        return std::tuple(engine->_currentLoadedMapId, engine->IsUnderwater(), pOutdoor->weather.fogWeakDistance,
                          pOutdoor->weather.fogStrongDistance);
    });
    test.startTaping();
    game.tick();

    useDungeonFace(game, 508);
    expectAuthoredDialog(dungeonMove(508));
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, water);
    useDungeonFace(game, 505);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, ravage);
    test.stopTaping();

    const auto places = frames.map([](const auto &frame) { return std::pair(std::get<0>(frame), std::get<1>(frame)); });
    EXPECT_EQ(places.unique(), tape(std::pair(ravage, false), std::pair(water, true), std::pair(ravage, false)));
    const auto underwater = frames.filter([water](const auto &frame) { return std::get<0>(frame) == water; });
    const auto fog = underwater.map([](const auto &frame) { return std::pair(std::get<2>(frame), std::get<3>(frame)); });
    EXPECT_EQ(fog.unique(), tape(std::pair(50, 5000)));
}

GAME_TEST(MM8DungeonTravel, CancelledDoorKeepsTheQuestBitItsScriptSetsBeforeTheDialog) {
    // A door script that records a quest bit before its dialog keeps the bit when the party cancels, as the script runs in order.
    struct Door {
        const char *source;
        int event;
        int questBit;
    };
    const std::array<Door, 2> doors = {{
        {"d33.blv", 503, 197},
        {"d33.blv", 504, 198},
    }};
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    for (const Door &door : doors) {
        SCOPED_TRACE(fmt::format("{} event {}", door.source, door.event));
        const MapId source = pMapTable->GetMapInfo(door.source);
        const QuestBit bit = static_cast<QuestBit>(door.questBit);
        loadDungeonSource(game, source, arrivals);
        const EvtInstruction move = dungeonMove(door.event);
        const MapId target = pMapTable->GetMapInfo(move.str);
        const DungeonFaceInput input = useDungeonFace(game, door.event);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
        game.tick();
        pParty->_questBits.reset(bit); // Finding the face ran the script once.

        auto cancelledBit = tapes.questBit(bit);
        auto cancelledMap = tapes.map();
        auto cancelledScreen = tapes.screen();
        test.startTaping();
        game.tick();
        repeatDungeonFaceInput(game, input);
        ASSERT_TRUE(offersDungeonDialog(door.event));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
        game.tick();
        test.stopTaping();
        EXPECT_EQ(cancelledBit, tape(false, true));
        EXPECT_EQ(cancelledMap, tape(source));
        EXPECT_EQ(cancelledScreen, tape(SCREEN_GAME, SCREEN_INPUT_BLV, SCREEN_GAME));

        auto keptBit = tapes.questBit(bit);
        auto map = tapes.map();
        test.startTaping();
        game.tick();
        repeatDungeonFaceInput(game, input);
        ASSERT_TRUE(offersDungeonDialog(door.event));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, target);
        test.stopTaping();
        EXPECT_EQ(keptBit, tape(true));
        EXPECT_EQ(map, tape(source, target));
        EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
        EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
    }
}

GAME_TEST(MM8DungeonTravel, DireWolfDenTellsAPartyWalkingOutWithEveryWolfDeadThatTheHuntIsDone) {
    // A party that walks out of the Dire Wolf Den once Ravenshore's wolves and every wolf of the den are dead finishes
    // the hunt, and the den's message is still on the status bar when Ravenshore has loaded. While a wolf of the den
    // lives, walking out says nothing.
    auto &huntFix = engine->config->gameplay.FixMM8TwoMapHunts;
    const bool fixed = huntFix.value();
    ScopeGuard restore([&] { huntFix.setValue(fixed); });
    huntFix.setValue(false);
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId den = pMapTable->GetMapInfo("d08.blv");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    constexpr int denExit = 501;
    constexpr int huntCheck = 6; // The den's leave script.
    const QuestBit huntDone = static_cast<QuestBit>(140);
    const QuestBit ravenshoreCleared = static_cast<QuestBit>(141);
    const auto isLivingWolf = [](Actor &actor) {
        const int monster = std::to_underlying(actor.monsterInfo.id);
        return monster >= 85 && monster <= 87 && !actor.IsNotAlive(); // Dire Wolf A to C.
    };
    pParty->_questBits.set(ravenshoreCleared); // Progression fixture, Ravenshore's own wolves were hunted down first.
    loadDungeonSource(game, den, arrivals);
    ASSERT_TRUE(std::ranges::any_of(pActors, isLivingWolf));
    const auto &leave = engine->_localEventMap.function(huntCheck);
    const auto text = std::ranges::find(leave, EVENT_StatusText, &EvtInstruction::opcode);
    ASSERT_NE(text, leave.end());
    const std::string message = engine->_levelStrings.at(text->data.text_id);
    const DungeonFaceInput input = useDungeonFace(game, denExit);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
    game.tick();

    auto mapTape = tapes.map();
    auto doneTape = tapes.questBit(huntDone);
    auto clearedTape = tapes.questBit(ravenshoreCleared);
    auto shownTape = tapes.custom([&] {
        return std::pair(engine->_currentLoadedMapId, engine->_statusBar->get() == message);
    });
    test.startTaping();
    game.tick();
    for (bool wolvesDead : {false, true}) {
        SCOPED_TRACE(wolvesDead);
        if (engine->_currentLoadedMapId != den)
            loadDungeonSource(game, den, arrivals);
        if (wolvesDead) {
            for (Actor &actor : pActors) {
                if (!isLivingWolf(actor))
                    continue;
                actor.hp = 0;
                Actor::Die(actor.id); // Kill fixture, the test is about the way out.
            }
        }
        repeatDungeonFaceInput(game, input);
        ASSERT_TRUE(offersDungeonDialog(denExit));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, ravenshore);
    }
    test.stopTaping();
    EXPECT_EQ(mapTape, tape(den, ravenshore, den, ravenshore));
    EXPECT_EQ(doneTape, tape(false, true));
    EXPECT_EQ(clearedTape, tape(true));
    EXPECT_EQ(std::ranges::count(shownTape, std::pair(ravenshore, true)), 1);
    EXPECT_EQ(shownTape.back(), std::pair(ravenshore, true));
}

GAME_TEST(MM8DungeonTravel, DireWolfDenLeaveMessageShowsForTwoSecondsOnceRavenshoreIsPlayable) {
    // The den's leave message counted its two seconds from the walk out, so the loading screen used up most of them.
    // It shows for its two seconds from the first frame Ravenshore can be played.
    auto &huntFix = engine->config->gameplay.FixMM8TwoMapHunts;
    const bool fixed = huntFix.value();
    ScopeGuard restore([&] { huntFix.setValue(fixed); });
    huntFix.setValue(false);
    const DireWolfDenExit exit = prepareFinishedDireWolfHunt(game);
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    auto frames = tapes.custom([&] {
        const bool playable = engine->_currentLoadedMapId == ravenshore && uGameState == GAME_STATE_PLAYING;
        return std::tuple(playable, engine->_statusBar->get() == exit.message, platform->tickCount());
    });
    test.startTaping();
    game.tick();
    walkOutOfDireWolfDen(game, exit);
    for (int frame = 0; frame < 40 && engine->_statusBar->get() == exit.message; ++frame)
        game.tick(); // The message counts down.
    test.stopTaping();
    const auto arrival = frames.filter([](const auto &frame) { return std::get<0>(frame); });
    ASSERT_FALSE(arrival.empty());
    EXPECT_TRUE(std::get<1>(arrival.front()));
    const auto gone = arrival.filter([](const auto &frame) { return !std::get<1>(frame); });
    ASSERT_FALSE(gone.empty());
    EXPECT_EQ(std::get<2>(gone.front()) - std::get<2>(arrival.front()), static_cast<int64_t>(StatusBar::EVENT_DURATION));
}

GAME_TEST(MM8DungeonTravel, ClickInRavenshoreDismissesTheDireWolfDenLeaveMessage) {
    // A click clears the den's leave message before its two seconds are up.
    auto &huntFix = engine->config->gameplay.FixMM8TwoMapHunts;
    const bool fixed = huntFix.value();
    ScopeGuard restore([&] { huntFix.setValue(fixed); });
    huntFix.setValue(false);
    const DireWolfDenExit exit = prepareFinishedDireWolfHunt(game);
    walkOutOfDireWolfDen(game, exit);
    auto shown = tapes.custom([&] { return engine->_statusBar->get() == exit.message; });
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {240, 378}); // The status strip, above the portraits.
    game.tick();
    test.stopTaping();
    EXPECT_EQ(shown, tape(true, false));
}

GAME_TEST(MM8DungeonTravel, TrollHomeIsFoundByWalkingOutWithEveryThunderLizardDead) {
    // The Ancient Troll Home's door marked the home found before the party went in, so walking out with every Thunder
    // Lizard dead never told the party that the home was cleared.
    const QuestBit found = static_cast<QuestBit>(69);
    const QuestBit searchStarted = static_cast<QuestBit>(68);
    const QuestBit questFeedback = static_cast<QuestBit>(225);
    const AwardId promoted = static_cast<AwardId>(21);
    const AwardId honorary = static_cast<AwardId>(22);
    constexpr int entrance = 504; // Murmurwoods' door into the home.
    constexpr int wayOut = 501;
    constexpr int clearedText = 30;
    const auto isLivingLizard = [](Actor &actor) {
        const int monster = std::to_underlying(actor.monsterInfo.id);
        return monster >= 88 && monster <= 90 && !actor.IsNotAlive(); // Thunder Lizard A to C.
    };
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8TrollHomeClearing.setValue(true);
        MM7_LoadLods();
    });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        config.FixMM8TrollHomeClearing.setValue(fixed);
        MM7_LoadLods(); // Map scripts are patched as each map loads.
        createDungeonParty(game);
        const auto arrivals = nativeDungeonArrivals();
        const MapId woods = pMapTable->GetMapInfo("out07.odm");
        const MapId home = pMapTable->GetMapInfo("d43.blv");
        loadDungeonSource(game, woods, arrivals);
        pParty->_questBits.set(searchStarted); // Quest offer fixture from global event 35.

        std::string message;
        auto maps = tapes.map();
        auto homelandFound = tapes.questBit(found);
        auto search = tapes.questBit(searchStarted);
        auto feedback = tapes.questBit(questFeedback);
        auto awardGiven = tapes.custom([=] {
            return std::ranges::any_of(pParty->pCharacters, [=](const Character &member) {
                return member._achievedAwardsBits[promoted] || member._achievedAwardsBits[honorary];
            });
        });
        auto shown = tapes.custom([&] {
            return engine->_currentLoadedMapId == woods && !message.empty() && engine->_statusBar->get() == message;
        });
        DungeonFaceInput doorInput;
        DungeonFaceInput exitInput;
        test.startTaping();
        game.tick();
        for (bool lizardsDead : {false, true}) {
            SCOPED_TRACE(lizardsDead);
            if (lizardsDead)
                repeatDungeonFaceInput(game, doorInput);
            else
                doorInput = useDungeonFace(game, entrance);
            ASSERT_TRUE(offersDungeonDialog(entrance));
            EXPECT_EQ(homelandFound.back(), !fixed);
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
            finishDungeonTransition(game, home);
            ASSERT_TRUE(std::ranges::any_of(pActors, isLivingLizard));
            if (lizardsDead) {
                for (Actor &actor : pActors) {
                    if (!isLivingLizard(actor))
                        continue;
                    actor.hp = 0;
                    Actor::Die(actor.id); // Kill fixture.
                }
                repeatDungeonFaceInput(game, exitInput);
            } else {
                message = engine->_levelStrings.at(clearedText);
                ASSERT_FALSE(message.empty());
                exitInput = useDungeonFace(game, wayOut);
            }
            ASSERT_TRUE(offersDungeonDialog(wayOut));
            EXPECT_EQ(homelandFound.back(), !fixed);
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
            finishDungeonTransition(game, woods);
            EXPECT_EQ(homelandFound.back(), !fixed || lizardsDead);
            EXPECT_EQ(shown.back(), fixed && lizardsDead);
        }
        test.stopTaping();

        EXPECT_EQ(maps, tape(woods, home, woods, home, woods));
        EXPECT_EQ(homelandFound, tape(false, true));
        EXPECT_EQ(search, tape(true));
        EXPECT_EQ(feedback, tape(false));
        EXPECT_EQ(awardGiven, tape(false));
        if (fixed)
            EXPECT_EQ(shown, tape(false, true));
        else
            EXPECT_EQ(shown, tape(false));
    }
}

GAME_TEST(MM8DungeonTravel, TempleFindsTheProphecyInAnyMembersPack) {
    // Walking out of the Abandoned Temple with the Prophecies of the Snake in another pack than the active member's
    // left the quest to find them open.
    constexpr ItemId prophecies = static_cast<ItemId>(652);
    const QuestBit findThem = static_cast<QuestBit>(135);
    const QuestBit foundThem = static_cast<QuestBit>(136);
    auto &config = engine->config->gameplay;
    MM_AT_SCOPE_EXIT({
        config.FixMM8TempleProphecies.setValue(true);
        MM7_LoadLods();
    });
    for (bool fixed : {true, false}) {
        for (int carrier : {0, 1}) {
            SCOPED_TRACE(fmt::format("fixed {} carrier {}", fixed, carrier));
            test.prepareForNextTest();
            config.FixMM8TempleProphecies.setValue(fixed);
            MM7_LoadLods(); // Map scripts are patched as each map loads.
            createDungeonParty(game);
            const MapId island = engine->_currentLoadedMapId;
            const MapId temple = pMapTable->GetMapInfo("d05.blv");
            pParty->_questBits.set(findThem); // Progression fixture, Pascella Tisk asked for the book.
            ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[carrier].inventory, prophecies));
            walkThroughTempleDoor(game, temple);
            if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
                game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
                game.tick();
            } // Selecting the already-active portrait opens inspection.
            ASSERT_EQ(pParty->activeCharacterIndex(), 0);

            auto map = tapes.map();
            auto books = tapes.totalItemCount(prophecies);
            auto asked = tapes.questBit(findThem);
            auto found = tapes.questBit(foundThem);
            test.startTaping();
            game.tick();
            walkThroughTempleDoor(game, island);
            test.stopTaping();

            const bool counted = fixed || carrier == 0;
            EXPECT_EQ(map, tape(temple, island));
            EXPECT_EQ(books, tape(1));
            EXPECT_EQ(asked, counted ? tape(true, false) : tape(true));
            EXPECT_EQ(found, counted ? tape(false, true) : tape(false));
        }
    }
}

GAME_TEST(MM8DungeonTravel, PassagesBetweenTwoDungeonsKeepBothAcrossRepeatedEntry) {
    // Going back and forth between two linked dungeons and out through a second door keeps what the party changed in each.
    struct Hop {
        MapId source;
        int event;
        MapId target;
    };
    struct Canary {
        int actor = -1;
        unsigned char mapVar = 0;
    };
    constexpr size_t variableCanary = 74; // Neither linked dungeon's script reads or writes a map variable.
    const MapId island = pMapTable->GetMapInfo("out13.odm");
    const MapId first = pMapTable->GetMapInfo("d31.blv");
    const MapId second = pMapTable->GetMapInfo("d33.blv");
    const std::array<Hop, 6> hops = {{
        {island, 501, first},
        {first, 502, second},
        {second, 501, first},
        {first, 502, second},
        {second, 503, island},
        {island, 503, second},
    }};
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();

    // Doors are found on teleported maps, which parks nothing. The back door into d33 opens only with bit 197.
    std::map<std::pair<MapId, int>, DungeonFaceInput> inputs;
    std::map<std::pair<MapId, int>, EvtInstruction> moves;
    pParty->_questBits.set(static_cast<QuestBit>(197));
    for (const Hop &hop : hops) {
        const auto key = std::pair(hop.source, hop.event);
        if (inputs.contains(key))
            continue;
        loadDungeonSource(game, hop.source, arrivals);
        moves.emplace(key, dungeonMove(hop.event));
        inputs.emplace(key, useDungeonFace(game, hop.event));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
        game.tick();
    }
    pParty->_questBits.reset(static_cast<QuestBit>(197));
    loadDungeonSource(game, island, arrivals);

    std::map<MapId, Canary> canaries;
    const auto kept = [&](MapId dungeon) {
        return tapes.custom([&canaries, dungeon]() -> std::optional<bool> {
            const auto found = canaries.find(dungeon);
            if (found == canaries.end() || !dungeonSceneReady(dungeon))
                return std::nullopt;
            const Canary &canary = found->second;
            return static_cast<size_t>(canary.actor) < pActors.size() && pActors[canary.actor].aiState == Removed &&
                engine->_persistentVariables.mapVars[variableCanary] == canary.mapVar;
        });
    };
    const auto respawns = [&](MapId dungeon) {
        return tapes.custom([dungeon]() -> std::optional<int> {
            return dungeonSceneReady(dungeon) ? std::optional(pIndoor->dlv.respawnCount) : std::nullopt;
        });
    };
    auto firstKept = kept(first);
    auto secondKept = kept(second);
    auto firstRespawns = respawns(first);
    auto secondRespawns = respawns(second);
    auto map = tapes.map();
    auto backDoor = tapes.questBit(static_cast<QuestBit>(197));
    test.startTaping();
    game.tick();
    for (const Hop &hop : hops) {
        SCOPED_TRACE(fmt::format("{} event {}", pMapTable->pInfos[hop.source].fileName, hop.event));
        const auto key = std::pair(hop.source, hop.event);
        repeatDungeonFaceInput(game, inputs.at(key));
        ASSERT_TRUE(offersDungeonDialog(hop.event));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, hop.target);
        const auto &d = moves.at(key).data.move_map_descr;
        EXPECT_EQ(pParty->pos.xy(), Vec2f(d.x, d.y));
        EXPECT_EQ(pParty->_viewYaw, d.yaw & 2047);
        if (hop.target != island && !canaries.contains(hop.target)) {
            const int actor = removableDungeonActor();
            pActors[actor].aiState = Removed; // Declared cleared-room canary.
            const unsigned char mapVar = hop.target == first ? 0x5A : 0xA5;
            engine->_persistentVariables.mapVars[variableCanary] = mapVar;
            canaries[hop.target] = {actor, mapVar};
        }
    }
    test.stopTaping();
    EXPECT_EQ(map, tape(island, first, second, first, second, island, second));
    EXPECT_EQ(backDoor, tape(false, true));
    EXPECT_EQ(firstKept, tape<std::optional<bool>>(std::nullopt, true, std::nullopt, true, std::nullopt));
    EXPECT_EQ(secondKept, tape<std::optional<bool>>(std::nullopt, true, std::nullopt, true, std::nullopt, true));
    ASSERT_EQ(firstRespawns.size(), 5u);
    EXPECT_EQ(firstRespawns[3], firstRespawns[1]);
    ASSERT_EQ(secondRespawns.size(), 6u);
    EXPECT_EQ(secondRespawns[3], secondRespawns[1]);
    EXPECT_EQ(secondRespawns[5], secondRespawns[1]);
}

GAME_TEST(MM8DungeonTravel, DoorsFromRegnaThroughItsPirateDungeonsPlayEachMapsTrack) {
    // Walking from Regna into the Pirate Stronghold, on into the Passage Under Regna and back out to Regna plays the
    // track each map names. The two dungeons name the same track, so it plays on between them.
    constexpr MusicId regnaTrack = MusicId(10); // Mapstats' Redbook Track column.
    constexpr MusicId pirateTrack = MusicId(12); // d31 and d33 both name it.
    engine->config->debug.NoActors.setValue(true); // No pirate may stop the party between the doors.
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId regna = pMapTable->GetMapInfo("out13.odm");
    const MapId stronghold = pMapTable->GetMapInfo("d31.blv");
    const MapId passage = pMapTable->GetMapInfo("d33.blv");
    loadDungeonSource(game, regna, arrivals);
    auto maps = tapes.map();
    auto requests = tapes.music();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    auto paused = tapes.custom([] { return pAudioPlayer->isMusicPaused(); });
    test.startTaping();
    game.tick();
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, stronghold);
    useDungeonFace(game, 502);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, passage);
    useDungeonFace(game, 503);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, regna);
    test.stopTaping();
    EXPECT_EQ(maps, tape(regna, stronghold, passage, regna));
    EXPECT_EQ(requests.flatten(), tape(pirateTrack, pirateTrack, regnaTrack));
    EXPECT_EQ(playing, tape(regnaTrack, pirateTrack, regnaTrack));
    EXPECT_EQ(paused, tape(false, true, false)); // Only the Regna door names a house, whose dialogue pauses the music.
}

GAME_TEST(MM8DungeonTravel, TempleOfTheSunDoorLeavesMurmurwoodsTrackPlaying) {
    // A door between two maps that name the same track leaves that track playing. The Murmurwoods door's dialogue
    // pauses it, and it plays on inside the Temple of the Sun and back out again.
    constexpr MusicId sharedTrack = MusicId(13); // Mapstats' Redbook Track column of out07 and d22.
    engine->config->debug.NoActors.setValue(true); // No monster may stop the party between the doors.
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId murmurwoods = pMapTable->GetMapInfo("out07.odm");
    const MapId temple = pMapTable->GetMapInfo("d22.blv");
    loadDungeonSource(game, murmurwoods, arrivals);
    auto maps = tapes.map();
    auto requests = tapes.music();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    auto paused = tapes.custom([] { return pAudioPlayer->isMusicPaused(); });
    test.startTaping();
    game.tick();
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, temple);
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, murmurwoods);
    test.stopTaping();
    EXPECT_EQ(maps, tape(murmurwoods, temple, murmurwoods));
    EXPECT_EQ(requests.flatten(), tape(sharedTrack, sharedTrack));
    EXPECT_EQ(playing, tape(sharedTrack));
    EXPECT_EQ(paused, tape(false, true, false)); // Only the Murmurwoods door names a house, whose dialogue pauses the music.
}

GAME_TEST(MM8Ambient, MurmurwoodsCallsItsWoodpeckerAndBirdsOnTwoTimers) {
    // Murmurwoods plays its forest sounds on two timers counted from the party's arrival. Every twelve and a half
    // minutes two birds call, and every fifteen minutes the woodpecker pecks and one more bird calls.
    engine->config->debug.NoActors.setValue(true); // No monster may make a sound while the party waits.
    createClassProfileHero(game);
    loadDungeonSource(game, pMapTable->GetMapInfo("out07.odm"), nativeDungeonArrivals());
    auto sounds = tapes.sounds();
    auto time = tapes.time();
    test.startTaping();
    for (int frame = 0; frame < 700 && forestCalls(sounds).count(FOREST_CALL_WOODPECKER) < 2; ++frame)
        game.tick(); // The party stands where it arrived for half an hour.
    test.stopTaping();
    EXPECT_EQ(forestCalls(sounds), tape(FOREST_CALL_BIRD, FOREST_CALL_BIRD, FOREST_CALL_WOODPECKER, FOREST_CALL_BIRD,
                                        FOREST_CALL_BIRD, FOREST_CALL_BIRD, FOREST_CALL_WOODPECKER, FOREST_CALL_BIRD));
    EXPECT_GT(time.delta(), Duration::fromSeconds(1770)); // Counted from the arrival, checked once per poll.
    EXPECT_LE(time.delta(), Duration::fromSeconds(1830));
}

GAME_TEST(MM8Ambient, TempleOfTheSunHearsNoneOfMurmurwoodsForestSounds) {
    // Walking from Murmurwoods into the Temple of the Sun leaves the forest's sounds outside. Back in Murmurwoods its
    // timers count again from the party's return, so two birds call before the woodpecker pecks.
    engine->config->debug.NoActors.setValue(true); // No monster may stop the party between the doors.
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId murmurwoods = pMapTable->GetMapInfo("out07.odm");
    const MapId temple = pMapTable->GetMapInfo("d22.blv");
    loadDungeonSource(game, murmurwoods, arrivals);
    auto maps = tapes.map();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, temple);
    game.tick(320); // Sixteen minutes inside, past the time both Murmurwoods timers would call.
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, murmurwoods);
    for (int frame = 0; frame < 330 && !forestCalls(sounds).contains(FOREST_CALL_WOODPECKER); ++frame)
        game.tick(); // The woodpecker pecks fifteen minutes after the party comes back.
    test.stopTaping();
    EXPECT_EQ(maps, tape(murmurwoods, temple, murmurwoods));
    EXPECT_EQ(forestCalls(sounds), tape(FOREST_CALL_BIRD, FOREST_CALL_BIRD, FOREST_CALL_WOODPECKER, FOREST_CALL_BIRD));
}

static constexpr size_t passageCanaryVariable = 74; // No script of d06, d31, d32, d33 or d34 touches it, and their shipped maps hold 0.

struct PassageHop {
    MapId source;
    int event;
    MapId target;
    DungeonRoute route = DUNGEON_ROUTE_DIALOG;
};

struct PassageDoor {
    DungeonFaceInput input;
    EvtInstruction move;
};

struct PassageCanary {
    int actor = -1;
    unsigned char mapVar = 0;
};

static std::map<std::pair<MapId, int>, PassageDoor> findPassageDoors(EngineController &game, std::span<const PassageHop> hops,
                                                                     const std::map<MapId, PartyPlacement> &arrivals) {
    // Finds each door's input on a teleported map, which parks nothing, and cancels its dialog. An immediate door
    // can't be cancelled, so finding it takes the party through.
    std::map<std::pair<MapId, int>, PassageDoor> result;
    for (const PassageHop &hop : hops) {
        const auto key = std::pair(hop.source, hop.event);
        if (result.contains(key))
            continue;
        loadDungeonSource(game, hop.source, arrivals);
        const EvtInstruction move = dungeonMove(hop.event);
        const DungeonFaceInput input = useDungeonFace(game, hop.event, hop.route);
        if (hop.route == DUNGEON_ROUTE_DIALOG) {
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
            game.tick();
        } else {
            finishDungeonTransition(game, hop.target);
        }
        result.emplace(key, PassageDoor{input, move});
    }
    return result;
}

static void crossPassage(EngineController &game, const PassageHop &hop, const PassageDoor &door) {
    // Repeats the door's input, confirms its dialog and checks the scripted arrival.
    repeatDungeonFaceInput(game, door.input);
    if (hop.route == DUNGEON_ROUTE_DIALOG) {
        ASSERT_TRUE(offersDungeonDialog(hop.event));
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    }
    finishDungeonTransition(game, hop.target);
    const auto &d = door.move.data.move_map_descr;
    EXPECT_EQ(pParty->pos.xy(), Vec2f(d.x, d.y));
    EXPECT_EQ(pParty->_viewYaw, d.yaw & 2047);
}

static void plantPassageCanary(std::map<MapId, PassageCanary> *canaries, MapId dungeon, unsigned char mapVar) {
    // Clears an actor and sets the canary map variable on the dungeon's first visit only.
    if (canaries->contains(dungeon))
        return;
    const int actor = removableDungeonActor();
    pActors[actor].aiState = Removed; // Declared cleared-room canary.
    engine->_persistentVariables.mapVars[passageCanaryVariable] = mapVar;
    canaries->emplace(dungeon, PassageCanary{actor, mapVar});
}

static bool passageCanaryRemoved(const PassageCanary &canary) {
    return static_cast<size_t>(canary.actor) < pActors.size() && pActors[canary.actor].aiState == Removed;
}

static TestTape<std::optional<bool>> keptCanaryTape(CommonTapeRecorder &tapes, const std::map<MapId, PassageCanary> &canaries,
                                                    MapId dungeon) {
    // Whether the dungeon's canary is intact, on the frames its scene is up after the canary was planted.
    return tapes.custom([&canaries, dungeon]() -> std::optional<bool> {
        const auto found = canaries.find(dungeon);
        if (found == canaries.end() || !dungeonSceneReady(dungeon))
            return std::nullopt;
        return passageCanaryRemoved(found->second) && engine->_persistentVariables.mapVars[passageCanaryVariable] == found->second.mapVar;
    });
}

static TestTape<std::optional<int>> respawnCountTape(CommonTapeRecorder &tapes, MapId dungeon) {
    return tapes.custom([dungeon]() -> std::optional<int> {
        return dungeonSceneReady(dungeon) ? std::optional(pIndoor->dlv.respawnCount) : std::nullopt;
    });
}

template<class T>
static AccessibleVector<std::optional<T>> visitTape(const std::vector<MapId> &maps, MapId dungeon, T value) {
    // The tape of a value seen on every visit to the dungeon and on no other map, for the maps in the order they load.
    AccessibleVector<std::optional<T>> result;
    for (MapId map : maps) {
        const std::optional<T> seen = map == dungeon ? std::optional<T>(value) : std::nullopt;
        if (result.empty() || result.back() != seen)
            result.push_back(seen);
    }
    return result;
}

static void sleepAtDaggerWoundUntil(EngineController &game, int day) {
    // Rents a room at the Dagger Wound tavern night after night until the morning of the given day.
    pParty->SetGold(10000); // Enough for every room.
    while (pParty->GetPlayingTime().toDays() < day) {
        SCOPED_TRACE(pParty->GetPlayingTime().toDays());
        const auto night = pParty->GetPlayingTime().toDays();
        ASSERT_NO_FATAL_FAILURE(enterVenue(game, "out01.odm", static_cast<HouseId>(107)));
        game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Leaving the rest screen completes the night.
        game.tick();
        game.goToGame();
        ASSERT_EQ(pParty->GetPlayingTime().toDays(), night + 1);
    }
}

GAME_TEST(MM8DungeonTravel, OtherPassagesBetweenDungeonsKeepBothAcrossRepeatedEntry) {
    // Going back and forth through the two other dungeon-to-dungeon passages keeps what the party changed in each
    // dungeon. The Small Sub Pen is entered from Regna and the Pirate Outpost is left onto Dagger Wound.
    const MapId regna = pMapTable->GetMapInfo("out13.odm");
    const MapId daggerWound = pMapTable->GetMapInfo("out01.odm");
    const MapId keep = pMapTable->GetMapInfo("d32.blv");
    const MapId passage = pMapTable->GetMapInfo("d33.blv");
    const MapId outpost = pMapTable->GetMapInfo("d06.blv");
    const MapId subPen = pMapTable->GetMapInfo("d34.blv");
    constexpr ItemId subPenKey = static_cast<ItemId>(619); // The doors between the outpost and the sub pen open only for a party carrying it.
    const std::array<std::vector<PassageHop>, 2> chains = {{
        {
            {regna, 502, keep},
            {keep, 502, passage},
            {passage, 502, keep},
            {keep, 502, passage},
            {passage, 502, keep},
            {keep, 501, regna},
        },
        {
            {regna, 504, subPen},
            {subPen, 451, outpost},
            {outpost, 451, subPen, DUNGEON_ROUTE_IMMEDIATE},
            {subPen, 451, outpost},
            {outpost, 501, daggerWound},
        },
    }};
    for (const auto &chain : chains) {
        SCOPED_TRACE(pMapTable->pInfos[chain.front().target].fileName);
        test.prepareForNextTest(); // Tape callbacks stay registered until the controller resets.
        createDungeonParty(game);
        const bool keyed = std::ranges::contains(chain, outpost, &PassageHop::target);
        if (keyed)
            for (Character &member : pParty->pCharacters)
                ASSERT_TRUE(member.inventory.add(effect_test::nativeItem(subPenKey)));
        const auto arrivals = nativeDungeonArrivals();
        const auto doors = findPassageDoors(game, chain, arrivals);
        loadDungeonSource(game, chain.front().source, arrivals);

        std::vector<MapId> maps = {chain.front().source};
        std::map<MapId, PassageCanary> canaries;
        std::map<MapId, TestTape<std::optional<bool>>> kept;
        std::map<MapId, TestTape<std::optional<int>>> respawns;
        for (const PassageHop &hop : chain) {
            maps.push_back(hop.target);
            if (pMapTable->pInfos[hop.target].fileName.ends_with(".blv") && !kept.contains(hop.target)) {
                kept.emplace(hop.target, keptCanaryTape(tapes, canaries, hop.target));
                respawns.emplace(hop.target, respawnCountTape(tapes, hop.target));
            }
        }
        auto map = tapes.map();
        auto key = tapes.totalItemCount(subPenKey);
        test.startTaping();
        game.tick();
        for (const PassageHop &hop : chain) {
            SCOPED_TRACE(fmt::format("{} event {}", pMapTable->pInfos[hop.source].fileName, hop.event));
            ASSERT_NO_FATAL_FAILURE(crossPassage(game, hop, doors.at(std::pair(hop.source, hop.event))));
            if (kept.contains(hop.target))
                plantPassageCanary(&canaries, hop.target, static_cast<unsigned char>(canaries.empty() ? 0x5A : 0xA5));
        }
        test.stopTaping();
        EXPECT_EQ(map, AccessibleVector<MapId>(maps.begin(), maps.end()));
        EXPECT_EQ(key, tape(keyed ? static_cast<int>(pParty->pCharacters.size()) : 0));
        for (const auto &[dungeon, intact] : kept) {
            SCOPED_TRACE(pMapTable->pInfos[dungeon].fileName);
            EXPECT_EQ(intact, visitTape(maps, dungeon, true));
            EXPECT_EQ(respawns.at(dungeon), visitTape(maps, dungeon, 0));
        }
    }
}

GAME_TEST(MM8DungeonTravel, LinkedDungeonsRefillOnlyOnceTheirRefillIntervalRunsOut) {
    // Two linked dungeons keep a cleared actor and a map variable on the last day of their refill interval, and refill
    // on the visit one night later. The quest bit that the second dungeon's island door sets survives the refill.
    const MapId island = pMapTable->GetMapInfo("out13.odm");
    const MapId daggerWound = pMapTable->GetMapInfo("out01.odm");
    const MapId first = pMapTable->GetMapInfo("d31.blv");
    const MapId second = pMapTable->GetMapInfo("d33.blv");
    const int interval = pMapTable->pInfos[first].respawnIntervalDays;
    ASSERT_EQ(pMapTable->pInfos[second].respawnIntervalDays, interval);
    ASSERT_GT(interval, 1);
    const std::array<PassageHop, 3> hops = {{
        {island, 501, first},
        {first, 502, second},
        {second, 503, island},
    }};
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const auto doors = findPassageDoors(game, hops, arrivals);
    pParty->_questBits.reset(static_cast<QuestBit>(197)); // Finding the second dungeon's island door ran its script once.
    loadDungeonSource(game, island, arrivals);

    std::map<MapId, PassageCanary> canaries;
    std::map<MapId, int> refillDays; // The day count a load must reach to refill each dungeon. A load counts the day number plus one.
    const auto removed = [&](MapId dungeon) {
        return tapes.custom([&canaries, dungeon]() -> std::optional<bool> {
            const auto found = canaries.find(dungeon);
            if (found == canaries.end() || !dungeonSceneReady(dungeon))
                return std::nullopt;
            return passageCanaryRemoved(found->second);
        });
    };
    const auto variable = [&](MapId dungeon) {
        return tapes.custom([&canaries, dungeon]() -> std::optional<int> {
            if (!canaries.contains(dungeon) || !dungeonSceneReady(dungeon))
                return std::nullopt;
            return engine->_persistentVariables.mapVars[passageCanaryVariable];
        });
    };
    const auto walk = [&] {
        for (const PassageHop &hop : hops) {
            SCOPED_TRACE(fmt::format("{} event {}", pMapTable->pInfos[hop.source].fileName, hop.event));
            ASSERT_NO_FATAL_FAILURE(crossPassage(game, hop, doors.at(std::pair(hop.source, hop.event))));
            if (hop.target == island || canaries.contains(hop.target))
                continue;
            plantPassageCanary(&canaries, hop.target, static_cast<unsigned char>(hop.target == first ? 0x5A : 0xA5));
            refillDays[hop.target] = pIndoor->dlv.lastRespawnDay + interval;
        }
    };
    auto map = tapes.map();
    auto backDoor = tapes.questBit(static_cast<QuestBit>(197));
    auto firstRemoved = removed(first);
    auto secondRemoved = removed(second);
    auto firstVariable = variable(first);
    auto secondVariable = variable(second);
    auto firstRespawns = respawnCountTape(tapes, first);
    auto secondRespawns = respawnCountTape(tapes, second);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(walk());
    ASSERT_EQ(refillDays.at(second), refillDays.at(first));
    const int refillDay = refillDays.at(first);

    ASSERT_NO_FATAL_FAILURE(sleepAtDaggerWoundUntil(game, refillDay - 2)); // The last day before the refill.
    loadDungeonSource(game, island, arrivals);
    ASSERT_NO_FATAL_FAILURE(walk());
    ASSERT_NO_FATAL_FAILURE(sleepAtDaggerWoundUntil(game, refillDay - 1));
    loadDungeonSource(game, island, arrivals);
    ASSERT_NO_FATAL_FAILURE(walk());
    test.stopTaping();

    EXPECT_EQ(map, tape(island, first, second, island, daggerWound, island, first, second, island, daggerWound, island, first, second, island));
    EXPECT_EQ(backDoor, tape(false, true));
    EXPECT_EQ(firstRemoved, tape<std::optional<bool>>(std::nullopt, true, std::nullopt, true, std::nullopt, false, std::nullopt));
    EXPECT_EQ(secondRemoved, tape<std::optional<bool>>(std::nullopt, true, std::nullopt, true, std::nullopt, false, std::nullopt));
    EXPECT_EQ(firstVariable, tape<std::optional<int>>(std::nullopt, 0x5A, std::nullopt, 0x5A, std::nullopt, 0, std::nullopt));
    EXPECT_EQ(secondVariable, tape<std::optional<int>>(std::nullopt, 0xA5, std::nullopt, 0xA5, std::nullopt, 0, std::nullopt));
    EXPECT_EQ(firstRespawns, tape<std::optional<int>>(std::nullopt, 0, std::nullopt, 0, std::nullopt, 1, std::nullopt));
    EXPECT_EQ(secondRespawns, tape<std::optional<int>>(std::nullopt, 0, std::nullopt, 0, std::nullopt, 1, std::nullopt));
}

static void selectFirstMember(EngineController &game) {
    // Pressing the digit of the member who is already active would open that member's screen instead.
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
}

static void clickEventFace(EngineController &game, int event) {
    // Placement and camera are fixtures. The click goes to a face that runs the event, from where the mouse picks it.
    for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
        const BLVFace &face = pIndoor->faces[i];
        if (face.eventId != event || !face.Visible() || !face.Clickable())
            continue;
        const Vec3f center = face.boundingBox.center();
        std::vector<Vec2f> approaches = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        if (face.facePlane.normal.xy().length() >= 0.5f)
            approaches.insert(approaches.begin(), face.facePlane.normal.xy() / face.facePlane.normal.xy().length());
        for (const Vec2f &approach : approaches) {
            for (int distance : {160, 240, 320}) {
                Vec3f stand(center.x + approach.x * distance, center.y + approach.y * distance, center.z);
                int sector = 0;
                const float floor = GetIndoorFloorZ(stand, &sector);
                if (sector == 0 || floor <= -29000 || floor > center.z)
                    continue;
                stand.z = floor + 1;
                const Vec3f aim = center - stand - Vec3f(0, 0, pParty->eyeLevel);
                const int yaw = std::lround(std::atan2(aim.y, aim.x) * 180 / std::numbers::pi);
                const int pitch = std::clamp<int>(std::lround(std::atan2(aim.z, aim.xy().length()) * 180 / std::numbers::pi), -40, 40);
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(i);
                } catch (const Exception &) {
                    continue; // Another side or distance can show the same face.
                }
                if (engine->PickMouseForInteraction().pid != Pid::face(i))
                    continue; // The face is in view but beyond the reach of a click.
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                return;
            }
        }
    }
    throw Exception("No face on {} runs event {} under the mouse", pMapTable->pInfos[engine->_currentLoadedMapId].fileName, event);
}

struct PlateStep {
    // Placement, facing and strafe frames that walked the party onto a pressure plate.
    Vec3f stand;
    int yaw = 0;
    int frames = 0;
};

static bool onEventPlate(int event) {
    if (pParty->floor_face_id < 0)
        return false;
    const BLVFace &face = pIndoor->faces[pParty->floor_face_id];
    return face.eventId == event && face.Pressure_Plate();
}

static PlateStep findPlateStep(EngineController &game, int event) {
    // Strafes across the narrow side of a pressure plate that runs the event, from the floor beside it. A plate
    // fires only for the floor face under the party at the start of a frame, so no frame may step over it.
    const PlatformKey strafe = keyboardActionMapping->keyFor(INPUT_ACTION_STRAFE_RIGHT);
    for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
        const BLVFace &face = pIndoor->faces[i];
        if (face.eventId != event || !face.Pressure_Plate() || face.facePlane.normal.z < 0.9f)
            continue;
        Vec3f low = pIndoor->vertices[face.vertexIds[0]]; // Face bounds carry a margin, the vertices don't.
        Vec3f high = low;
        for (int vertex : face.vertexIds) {
            const Vec3f &point = pIndoor->vertices[vertex];
            low = Vec3f(std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z));
            high = Vec3f(std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z));
        }
        const Vec2f center = (low.xy() + high.xy()) / 2;
        const bool acrossY = high.y - low.y < high.x - low.x;
        const float width = acrossY ? high.y - low.y : high.x - low.x;
        for (float sign : {1.0f, -1.0f}) {
            const Vec2f direction = acrossY ? Vec2f(0, sign) : Vec2f(sign, 0);
            const Vec3f stand(center.x - direction.x * (width / 2 + 64), center.y - direction.y * (width / 2 + 64), low.z + 1);
            int sector = 0;
            int floorFace = -1;
            const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, 40), &sector, &floorFace);
            if (sector == 0 || floorFace < 0 || floorFace == static_cast<int>(i) || std::abs(floor - low.z) > 1)
                continue;
            // Strafing right moves the party a quarter turn clockwise from where it faces.
            PlateStep step = {stand, static_cast<int>(std::lround(std::atan2(direction.x, -direction.y) * 180 / std::numbers::pi)), 0};
            pParty->velocity = Vec3f();
            game.teleportTo(engine->_currentLoadedMapId, stand, step.yaw);
            pParty->velocity = Vec3f();
            bool reached = false;
            game.pressKey(strafe);
            for (Vec2f last = pParty->pos.xy(); step.frames < 16 && !reached; last = pParty->pos.xy()) {
                game.tick();
                ++step.frames;
                if ((pParty->pos.xy() - last).length() >= width)
                    throw Exception("A strafe frame on {} moved further than the plate for event {} is wide",
                        pMapTable->pInfos[engine->_currentLoadedMapId].fileName, event);
                reached = onEventPlate(event);
                if (dot(pParty->pos.xy() - center, direction) > width)
                    break; // Past the plate without standing on it.
            }
            game.releaseKey(strafe);
            game.tick();
            if (reached)
                return step;
        }
    }
    throw Exception("No strafe on {} reached a plate that runs event {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName, event);
}

static void repeatPlateStep(EngineController &game, const PlateStep &step) {
    // Repeats a strafe found by findPlateStep, whether or not the plate's script lets the party through now.
    const PlatformKey strafe = keyboardActionMapping->keyFor(INPUT_ACTION_STRAFE_RIGHT);
    pParty->velocity = Vec3f();
    game.teleportTo(engine->_currentLoadedMapId, step.stand, step.yaw);
    pParty->velocity = Vec3f();
    game.pressKey(strafe);
    game.tick(step.frames);
    game.releaseKey(strafe);
    game.tick();
}

GAME_TEST(MM8DungeonTravel, EscatonsCrystalExitOpensOnlyOnceTheCrystalsAreLitInTheShownOrder) {
    // The exit plate in Escaton's Crystal does nothing until the party lights the three crystals in the order the
    // button shows. A wrong crystal starts the order over. Then the plate asks, and takes the party to the Plane
    // Between Planes only when confirmed.
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId crystal = pMapTable->GetMapInfo("d10.blv");
    const MapId plane = pMapTable->GetMapInfo("pbp.odm");
    loadDungeonSource(game, crystal, arrivals);
    const EvtInstruction move = dungeonMove(502);
    ASSERT_EQ(pMapTable->GetMapInfo(move.str), plane);

    auto refusedMap = tapes.map();
    auto refusedScreen = tapes.screen();
    auto onPlate = tapes.custom([] { return onEventPlate(502); });
    test.startTaping();
    game.tick();
    const PlateStep step = findPlateStep(game, 502);
    test.stopTaping();
    EXPECT_EQ(refusedMap, tape(crystal));
    EXPECT_MISSES(refusedScreen, SCREEN_INPUT_BLV);
    EXPECT_CONTAINS(onPlate, true);

    auto lit = tapes.custom([] {
        return static_cast<int>(engine->_persistentVariables.mapVars[10]); // The exit plate compares this variable.
    });
    test.startTaping();
    game.tick();
    clickEventFace(game, 152);
    for (int event : {153, 153, 153, 154, 155, 153, 155, 154, 153, 154, 153})
        clickEventFace(game, event);
    test.stopTaping();
    EXPECT_EQ(lit, tape(0, 1, 2, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10));

    auto cancelledMap = tapes.map();
    auto cancelledScreen = tapes.screen();
    test.startTaping();
    game.tick();
    repeatPlateStep(game, step);
    ASSERT_TRUE(offersDungeonDialog(502));
    expectAuthoredDialog(move);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 445});
    game.tick();
    test.stopTaping();
    EXPECT_EQ(cancelledMap, tape(crystal));
    EXPECT_EQ(cancelledScreen, tape(SCREEN_GAME, SCREEN_INPUT_BLV, SCREEN_GAME));

    auto map = tapes.map();
    test.startTaping();
    game.tick();
    repeatPlateStep(game, step);
    ASSERT_TRUE(offersDungeonDialog(502));
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, plane);
    test.stopTaping();
    EXPECT_EQ(map, tape(crystal, plane));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
}

GAME_TEST(MM8DungeonTravel, LeavingThePassageUnderRegnaThroughItsSecondExitOpensTheRegnaDoorBackIn) {
    // The Regna door back into the Passage Under Regna opens once the party has walked out of the passage through
    // the exit that leads to it.
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId island = pMapTable->GetMapInfo("out13.odm");
    const MapId passage = pMapTable->GetMapInfo("d33.blv");
    loadDungeonSource(game, passage, arrivals);
    const EvtInstruction exit = dungeonMove(504);
    auto map = tapes.map();
    auto backDoor = tapes.questBit(static_cast<QuestBit>(198));
    test.startTaping();
    game.tick();
    useDungeonFace(game, 504);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, island);
    EXPECT_EQ(pParty->pos.xy(), Vec2f(exit.data.move_map_descr.x, exit.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, exit.data.move_map_descr.yaw & 2047);
    const EvtInstruction entry = dungeonMove(506);
    useDungeonFace(game, 506);
    expectAuthoredDialog(entry);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, passage);
    test.stopTaping();
    EXPECT_EQ(map, tape(passage, island, passage));
    EXPECT_EQ(backDoor, tape(false, true));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(entry.data.move_map_descr.x, entry.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, entry.data.move_map_descr.yaw & 2047);
}

GAME_TEST(MM8DungeonTravel, FluteTakenInLordBrinnesTombOpensItsPlaneBetweenPlanesDoor) {
    // The flute the party takes from Lord Brinne's tomb opens the door in the Plane Between Planes that asks for it.
    const ItemId flute = static_cast<ItemId>(634);
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const MapId tomb = pMapTable->GetMapInfo("d28.blv");
    const MapId plane = pMapTable->GetMapInfo("pbp.odm");
    const MapId target = pMapTable->GetMapInfo("d50.blv");
    loadDungeonSource(game, ravenshore, arrivals);
    auto map = tapes.map();
    auto taken = tapes.questBit(static_cast<QuestBit>(237));
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto owned = tapes.totalItemCount(flute);
    test.startTaping();
    game.tick();
    useDungeonFace(game, 506);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, tomb);
    selectFirstMember(game); // The door compares only the active member's items.
    clickEventFace(game, 451);
    game.pressGuiButton("Game_Character1");
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL); // A held item would be thrown by the door clicks below.
    loadDungeonSource(game, plane, arrivals);
    const EvtInstruction move = dungeonMove(507);
    useDungeonFace(game, 507);
    expectAuthoredDialog(move);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, target);
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, tomb, plane, target));
    EXPECT_EQ(taken, tape(false, true));
    EXPECT_EQ(held, tape(ITEM_NULL, flute, ITEM_NULL));
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_TRUE(pParty->pCharacters[0].inventory.find(flute));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
}

GAME_TEST(MM8DungeonTravel, ConfluxKeyTradedForTheFourHeartsOpensEscatonsCrystal) {
    // The Ravenshore door that trades the four elemental hearts for the Conflux Key gives the key, and the key opens
    // the way into Escaton's Crystal.
    const ItemId key = static_cast<ItemId>(610);
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const MapId crystal = pMapTable->GetMapInfo("d10.blv");
    loadDungeonSource(game, ravenshore, arrivals);
    selectFirstMember(game); // The door takes the hearts from the active member.
    for (int heart : {606, 607, 608, 609}) // Declared fixture for the four elemental plane quests.
        ASSERT_TRUE(pParty->pCharacters[0].inventory.add(effect_test::nativeItem(static_cast<ItemId>(heart))));
    auto map = tapes.map();
    auto hearts = tapes.custom([] {
        int result = 0;
        for (int heart : {606, 607, 608, 609})
            for (const Character &member : pParty->pCharacters)
                result += std::ranges::distance(member.inventory.entries(static_cast<ItemId>(heart)));
        return result;
    });
    auto owned = tapes.totalItemCount(key);
    auto screen = tapes.screen();
    test.startTaping();
    game.tick();
    pack_test::enterOutdoorHouse(game, "out02.odm", static_cast<HouseId>(276), 75);
    game.goToGame();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL); // Leaving a house puts the held item into a pack.
    const EvtInstruction move = dungeonMove(504);
    useDungeonFace(game, 504);
    expectAuthoredDialog(move);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, crystal);
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, crystal));
    EXPECT_EQ(hearts, tape(4, 0));
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_CONTAINS(screen, SCREEN_HOUSE);
    EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
}

GAME_TEST(MM8DungeonTravel, PirateLeadersKeyLootedInThePirateOutpostOpensItsSubPenPassage) {
    // The key the pirate leader carries drops when the party loots the leader's body, opens the outpost's passage to
    // the Small Sub Pen, and is noted by the outpost's leave script.
    const ItemId key = static_cast<ItemId>(619);
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    const MapId outpost = pMapTable->GetMapInfo("d06.blv");
    const MapId pen = pMapTable->GetMapInfo("d34.blv");
    loadDungeonSource(game, outpost, arrivals);
    const auto carrier = std::ranges::find(pActors, key, &Actor::carriedItemId);
    ASSERT_NE(carrier, pActors.end());
    const int leader = static_cast<int>(carrier - pActors.begin());
    auto map = tapes.map();
    auto owned = tapes.totalItemCount(key);
    auto noted = tapes.questBit(static_cast<QuestBit>(214));
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(bounty_test::defeatActor(game, leader)); // Declared strength fixture, real attack input.
    game.pointMouseAtActor(leader);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    const EvtInstruction move = dungeonMove(451);
    useDungeonFace(game, 451, DUNGEON_ROUTE_IMMEDIATE);
    finishDungeonTransition(game, pen);
    test.stopTaping();
    EXPECT_EQ(map, tape(outpost, pen));
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_EQ(noted, tape(false, true));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, move.data.move_map_descr.yaw & 2047);
}

struct SavedPassage {
    std::set<int> removed; // Actors the save holds as removed.
    int mapVar = 0;
    int respawnCount = 0;
    int lastRespawnDay = 0;
};

static SavedPassage savedPassage(std::string_view dungeon) {
    // The dungeon's parked map in save000.mm8, which this profile saves on Regna.
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Passage proof requires its valid primary slot, not backup fallback");
    auto base = std::make_unique<IndoorLocation_MM8>();
    auto delta = std::make_unique<IndoorDelta_MM8>();
    decodeMM8IndoorBase(resources.originalGames.read(fmt::format("{}.blv", dungeon)), base.get());
    decodeMM8IndoorDelta(candidate->session->mapDeltas().at(fmt::format("{}.dlv", dungeon)), *base, delta.get());
    SavedPassage result;
    for (size_t i = 0; i < delta->actors.size(); ++i)
        if (delta->actors[i].aiState == std::to_underlying(Removed))
            result.removed.insert(static_cast<int>(i));
    result.mapVar = delta->eventVariables.mapVars[passageCanaryVariable];
    result.respawnCount = delta->header.info.respawnCount;
    result.lastRespawnDay = delta->header.info.lastRespawnDay;
    return result;
}

GAME_TEST(MM8DungeonPassageProfile, DISABLED_WriteProfile) {
    // A cleared actor and a map variable left in two linked dungeons, and the quest bit the second one's island door
    // sets, must reach an ordinary Save menu save made on Regna.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    const MapId island = pMapTable->GetMapInfo("out13.odm");
    const MapId first = pMapTable->GetMapInfo("d31.blv");
    const MapId second = pMapTable->GetMapInfo("d33.blv");
    const std::array<PassageHop, 3> hops = {{
        {island, 501, first},
        {first, 502, second},
        {second, 503, island},
    }};
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    loadDungeonSource(game, island, arrivals);
    std::map<MapId, PassageCanary> canaries;
    auto map = tapes.map();
    auto backDoor = tapes.questBit(static_cast<QuestBit>(197));
    test.startTaping();
    game.tick();
    for (const PassageHop &hop : hops) {
        SCOPED_TRACE(fmt::format("{} event {}", pMapTable->pInfos[hop.source].fileName, hop.event));
        useDungeonFace(game, hop.event);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, hop.target);
        if (hop.target != island)
            plantPassageCanary(&canaries, hop.target, static_cast<unsigned char>(hop.target == first ? 0x5A : 0xA5));
    }
    test.stopTaping();
    EXPECT_EQ(map, tape(island, first, second, island));
    EXPECT_EQ(backDoor, tape(false, true));
    saveClassProfile(game, true);
    for (const auto &[dungeon, canary] : canaries) {
        SCOPED_TRACE(pMapTable->pInfos[dungeon].fileName);
        const std::string &file = pMapTable->pInfos[dungeon].fileName;
        const SavedPassage saved = savedPassage(file.substr(0, file.size() - 4));
        EXPECT_CONTAINS(saved.removed, canary.actor);
        EXPECT_EQ(saved.mapVar, canary.mapVar);
    }
}

GAME_TEST(MM8DungeonPassageProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the Regna save, walks in through the door the saved quest bit opens, crosses to the first
    // dungeon and leaves through its own island door. Both dungeons hold what the save holds and neither refills.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const MapId island = pMapTable->GetMapInfo("out13.odm");
    const MapId first = pMapTable->GetMapInfo("d31.blv");
    const MapId second = pMapTable->GetMapInfo("d33.blv");
    const std::map<MapId, SavedPassage> saved = {{first, savedPassage("d31")}, {second, savedPassage("d33")}};
    for (const auto &[dungeon, passage] : saved)
        ASSERT_FALSE(passage.removed.empty());
    const std::array<PassageHop, 3> hops = {{
        {island, 503, second},
        {second, 501, first},
        {first, 501, island},
    }};
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    const auto held = [&](MapId dungeon) {
        return tapes.custom([&saved, dungeon]() -> std::optional<bool> {
            if (!dungeonSceneReady(dungeon))
                return std::nullopt;
            const SavedPassage &passage = saved.at(dungeon);
            return std::ranges::all_of(passage.removed, [](int actor) {
                       return static_cast<size_t>(actor) < pActors.size() && pActors[actor].aiState == Removed;
                   }) &&
                engine->_persistentVariables.mapVars[passageCanaryVariable] == passage.mapVar &&
                pIndoor->dlv.respawnCount == passage.respawnCount && pIndoor->dlv.lastRespawnDay == passage.lastRespawnDay;
        });
    };
    auto map = tapes.map();
    auto backDoor = tapes.questBit(static_cast<QuestBit>(197));
    auto firstHeld = held(first);
    auto secondHeld = held(second);
    test.startTaping();
    game.tick();
    for (const PassageHop &hop : hops) {
        SCOPED_TRACE(fmt::format("{} event {}", pMapTable->pInfos[hop.source].fileName, hop.event));
        const EvtInstruction move = dungeonMove(hop.event);
        useDungeonFace(game, hop.event);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, hop.target);
        EXPECT_EQ(pParty->pos.xy(), Vec2f(move.data.move_map_descr.x, move.data.move_map_descr.y));
    }
    test.stopTaping();
    EXPECT_EQ(map, tape(island, second, first, island));
    EXPECT_EQ(backDoor, tape(true));
    EXPECT_CONTAINS(firstHeld, true);
    EXPECT_MISSES(firstHeld, false);
    EXPECT_CONTAINS(secondHeld, true);
    EXPECT_MISSES(secondHeld, false);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8DungeonReturnProfile, DISABLED_WriteProfile) {
    // A party that walked out of Lord Brinne's tomb through its door must reach an ordinary Save menu save standing
    // where the door put it.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const MapId tomb = pMapTable->GetMapInfo("d28.blv");
    createDungeonParty(game);
    const auto arrivals = nativeDungeonArrivals();
    loadDungeonSource(game, ravenshore, arrivals);
    auto map = tapes.map();
    test.startTaping();
    game.tick();
    useDungeonFace(game, 506);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, tomb);
    const EvtInstruction exit = dungeonMove(501);
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, ravenshore);
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, tomb, ravenshore));
    ASSERT_EQ(pParty->pos.xy(), Vec2f(exit.data.move_map_descr.x, exit.data.move_map_descr.y));
    ASSERT_EQ(pParty->_viewYaw, exit.data.move_map_descr.yaw & 2047);
    saveClassProfile(game, true);
}

GAME_TEST(MM8DungeonReturnProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the save made after leaving Lord Brinne's tomb. The party stands on the tomb door's
    // scripted point, facing the way that door turned it, and the Ravenshore door takes it back in and the tomb door
    // out again.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    const MapId tomb = pMapTable->GetMapInfo("d28.blv");
    const auto tombProgram = EvtProgram::load(engine->resources()->eventsData("d28.evt"), GameTitle::MM8);
    const EvtInstruction exit = *std::ranges::find(tombProgram.function(501), EVENT_MoveToMap, &EvtInstruction::opcode);
    const auto &back = exit.data.move_map_descr;
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, ravenshore);
    EXPECT_EQ(pParty->pos.xy(), Vec2f(back.x, back.y));
    EXPECT_EQ(pParty->_viewYaw, back.yaw & 2047);
    EXPECT_EQ(pParty->_viewPitch, back.pitch);

    const EvtInstruction entry = dungeonMove(506);
    auto map = tapes.map();
    test.startTaping();
    game.tick();
    useDungeonFace(game, 506);
    expectAuthoredDialog(entry);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, tomb);
    EXPECT_EQ(pParty->pos.xy(), Vec2f(entry.data.move_map_descr.x, entry.data.move_map_descr.y));
    EXPECT_EQ(pParty->_viewYaw, entry.data.move_map_descr.yaw & 2047);
    useDungeonFace(game, 501);
    expectAuthoredDialog(exit);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, ravenshore);
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, tomb, ravenshore));
    EXPECT_EQ(pParty->pos.xy(), Vec2f(back.x, back.y));
    EXPECT_EQ(pParty->_viewYaw, back.yaw & 2047);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8MapMusicProfile, DISABLED_WriteProfile) {
    // A party that walked into the Abandoned Temple must reach an ordinary Save menu save inside it, with the
    // temple's track playing.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createDungeonParty(game);
    const MapId island = engine->_currentLoadedMapId;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    ASSERT_EQ(island, pMapTable->GetMapInfo("out01.odm"));
    auto maps = tapes.map();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    auto paused = tapes.custom([] { return pAudioPlayer->isMusicPaused(); });
    test.startTaping();
    game.tick();
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, temple);
    test.stopTaping();
    EXPECT_EQ(maps, tape(island, temple));
    EXPECT_EQ(playing, tape(MusicId(4), MusicId(3))); // Mapstats' Redbook Track column.
    EXPECT_EQ(paused, tape(false, true, false));
    saveClassProfile(game, true);
}

GAME_TEST(MM8MapMusicProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the save made in the Abandoned Temple. The main menu track gives way to the temple's,
    // walking out plays the island's, and loading the same save again from the game brings the temple's back.
    constexpr MusicId islandTrack = MusicId(4); // Mapstats' Redbook Track column.
    constexpr MusicId templeTrack = MusicId(3);
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    game.goToMainMenu();
    ASSERT_EQ(pAudioPlayer->playingMusicTrack(), MUSIC_MAIN_MENU);
    auto requests = tapes.music();
    auto playing = tapes.custom([] { return pAudioPlayer->playingMusicTrack(); });
    test.startTaping();
    game.tick();
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    useDungeonFace(game, 501);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, island);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto slot = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
    ASSERT_NE(slot, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishClassProfileLoad(game);
    test.stopTaping();
    EXPECT_EQ(engine->_currentLoadedMapId, temple);
    EXPECT_EQ(requests.flatten(), tape(templeTrack, islandTrack, templeTrack));
    EXPECT_EQ(playing, tape(MUSIC_MAIN_MENU, templeTrack, islandTrack, templeTrack));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8Automap, IslandMapUncoversWhereThePartyWalks) {
    // Walking from the island's start toward its eastern portal uncovers the map where the party arrives and keeps the
    // start uncovered.
    engine->config->debug.NoActors.setValue(true); // The walk is about the island's map.
    createClassProfileHero(game);
    const Vec2f arrival = journey_test::startToPortal451.back();
    const Pointi start = worldToGrid(Vec3f(islandStart.x, islandStart.y, 0)) - Pointi(20, 20); // The map's cells start 20 grid cells in.
    const Pointi end = worldToGrid(Vec3f(arrival.x, arrival.y, 0)) - Pointi(20, 20);
    auto startUncovered = tapes.custom([start] { return pOutdoor->IsMapCellFullyRevealed(start.x, start.y); });
    auto endUncovered = tapes.custom([end] { return pOutdoor->IsMapCellFullyRevealed(end.x, end.y); });
    auto endSeen = tapes.custom([end] { return pOutdoor->IsMapCellPartiallyRevealed(end.x, end.y); });
    test.startTaping();
    game.tick();
    journey_test::walkRoute(game, journey_test::startToPortal451);
    test.stopTaping();
    EXPECT_EQ(startUncovered, tape(true));
    EXPECT_EQ(endSeen, tape(false, true));
    EXPECT_EQ(endUncovered, tape(false, true));
}

GAME_TEST(MM8Automap, TempleMapKeepsTheWallsThePartyHasSeen) {
    // The map book draws the Abandoned Temple's walls the party has seen, adds the rooms of a walk down, and still
    // draws all of them after the party walks out to the island and back in.
    engine->config->debug.NoActors.setValue(true); // The walk is about the temple's walls.
    createDungeonParty(game);
    const MapId island = engine->_currentLoadedMapId;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    auto segments = tapes.lineSegments();
    walkThroughTempleDoor(game, temple);
    const auto entrance = mapBookWalls(game, test, segments);
    for (Vec2f point : templeWalk)
        journey_test::walkTo(game, point, 70);
    const auto walked = mapBookWalls(game, test, segments);
    walkThroughTempleDoor(game, island);
    walkThroughTempleDoor(game, temple);
    const auto returned = mapBookWalls(game, test, segments);
    EXPECT_FALSE(entrance.empty());
    EXPECT_GT(walked.size(), entrance.size());
    EXPECT_TRUE(drawsAll(walked, entrance));
    EXPECT_TRUE(drawsAll(returned, walked));
}

GAME_TEST(MM8Automap, TempleMapZoomsToTheIndoorLimitAndBack) {
    // Indoors the map book zooms in one step further than outdoors, every zoom draws the same walls larger, and a
    // press past either end changes nothing.
    engine->config->debug.NoActors.setValue(true); // Nothing may move while the book is open.
    createDungeonParty(game);
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("d05.blv"));
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    auto zoom = tapes.custom([] { return viewparams->uMapBookMapZoom; });
    auto segments = tapes.lineSegments();
    test.startTaping();
    game.tick();
    for (int press = 0; press < 4; ++press) {
        game.pressGuiButton("MapBook_ZoomIn");
        game.tick();
    }
    for (int press = 0; press < 4; ++press) {
        game.pressGuiButton("MapBook_ZoomOut");
        game.tick();
    }
    test.stopTaping();
    EXPECT_EQ(zoom, tape(384u, 768u, 1536u, 3072u, 1536u, 768u, 384u));
    const auto walls = segments.map([](const AccessibleVector<DrawnSegment> &frame) { return frame.filter(isMapBookWall); });
    ASSERT_EQ(walls.size(), 7u);
    EXPECT_EQ(walls, walls.reverse());
    const auto width = [](const AccessibleVector<DrawnSegment> &frame) {
        const auto xs = frame.map([](const DrawnSegment &wall) { return std::min(wall.start.x, wall.end.x); }).min();
        const auto xe = frame.map([](const DrawnSegment &wall) { return std::max(wall.start.x, wall.end.x); }).max();
        return xe - xs;
    };
    for (size_t i = 0; i < 3; ++i) {
        ASSERT_FALSE(walls[i].empty());
        EXPECT_EQ(walls[i + 1].size(), walls[i].size());
        EXPECT_LT(width(walls[i]), width(walls[i + 1]));
    }
}

GAME_TEST(MM8Automap, MinimapButtonsZoomWithinEachMapsRange) {
    // MM8's map+ and map- buttons zoom the minimap between the outdoor limits on the island, and between the wider
    // indoor limits in the Abandoned Temple, which opens at a zoom of its own.
    engine->config->debug.NoActors.setValue(true); // Only the buttons may change the minimap.
    createDungeonParty(game);
    auto zoom = tapes.custom([] { return viewparams->uMinimapZoom; });
    const auto press = [&](std::string_view button, int count) {
        for (int i = 0; i < count; ++i) {
            game.pressGuiButton(button);
            game.tick();
        }
    };
    test.startTaping();
    game.tick();
    press("Game_ZoomIn", 3);
    press("Game_ZoomOut", 3);
    test.stopTaping();
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("d05.blv"));
    test.startTaping();
    game.tick();
    press("Game_ZoomIn", 3);
    press("Game_ZoomOut", 5);
    test.stopTaping();
    EXPECT_EQ(zoom, tape(512, 1024, 2048, 1024, 512, 1024, 2048, 4096, 2048, 1024, 512, 256));
}

GAME_TEST(MM8Automap, MinimapStartsAtTheIndoorZoomOnEveryTempleVisit) {
    // The minimap opened the Abandoned Temple at the zoom the party had last used in a dungeon. MM8 starts every
    // visit at the indoor default, and the island keeps the zoom the party left it with.
    engine->config->debug.NoActors.setValue(true); // Only the buttons may change the minimap.
    createDungeonParty(game);
    const MapId island = engine->_currentLoadedMapId;
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    auto zoom = tapes.custom([] { return viewparams->uMinimapZoom; });
    test.startTaping();
    game.tick();
    for (int press = 0; press < 2; ++press) {
        game.pressGuiButton("Game_ZoomIn");
        game.tick();
    }
    walkThroughTempleDoor(game, temple);
    game.pressGuiButton("Game_ZoomIn");
    game.tick();
    walkThroughTempleDoor(game, island);
    walkThroughTempleDoor(game, temple);
    test.stopTaping();
    EXPECT_EQ(zoom, tape(512, 1024, 2048, 1024, 2048, 1024));
}

GAME_TEST(MM8Automap, MinimapClickNamesTheBuildingUnderThePointer) {
    // Clicking a building on MM8's minimap showed nothing. MM8 names the building in the status bar.
    createClassProfileHero(game);
    const auto building = minimapBuilding();
    ASSERT_TRUE(building);
    auto status = tapes.statusBar();
    test.startTaping();
    game.pressAndReleaseButton(BUTTON_LEFT, building->point);
    game.tick();
    EXPECT_CONTAINS(status, building->hint);
}

GAME_TEST(MM8Automap, MinimapClickUsesTheDrawnCenterAtTheBuildingEdge) {
    // The native hint origin made a click just inside the west edge of a building show the map name.
    engine->config->debug.NoActors.setValue(true);
    createClassProfileHero(game);
    const auto building = minimapBuildingWestEdge();
    ASSERT_TRUE(building);
    const std::string mapName = pMapTable->pInfos[engine->_currentLoadedMapId].name;
    auto status = tapes.custom([] { return std::pair(platform->tickCount(), engine->_statusBar->get()); });
    auto position = tapes.custom([] { return pParty->pos.xy(); });
    test.startTaping();
    game.moveMouse(building->point);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, building->point);
    game.tick();
    ASSERT_EQ(status.back().second, building->hint);
    game.tick(20); // The hint's two seconds elapse with the pointer still over the minimap.
    const auto named = status.filter([&](const auto &sample) { return sample.second == building->hint; });
    ASSERT_FALSE(named.empty());
    EXPECT_EQ(status.back().first - named.front().first, 2000);
    EXPECT_EQ(status.back().first - named.back().first, 100);
    EXPECT_NE(status.back().second, building->hint);
    EXPECT_NE(status.back().second, mapName);

    engine->config->gameplay.FixMM8MinimapHintCenter.setValue(false);
    game.pressAndReleaseButton(BUTTON_LEFT, building->point);
    game.tick();
    EXPECT_EQ(status.back().second, mapName);
    EXPECT_EQ(position.size(), 1);
}

GAME_TEST(MM8Automap, DISABLED_CaptureTempleMap) {
    // Frames for review: the Abandoned Temple's map book at the entrance, after a walk down its tower, and zoomed in all the way.
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_AUTOMAP_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto capture = [&](std::string_view name) {
        const std::string path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        game.moveMouse({620, 460}); // Away from the page and its buttons.
        game.tick();
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    engine->config->debug.NoActors.setValue(true); // The frames are about the temple's walls.
    createDungeonParty(game);
    walkThroughTempleDoor(game, pMapTable->GetMapInfo("d05.blv"));
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    capture("temple-entrance");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    for (Vec2f point : templeWalk)
        journey_test::walkTo(game, point, 70);
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    capture("temple-walked");
    for (int press = 0; press < 3; ++press) {
        game.pressGuiButton("MapBook_ZoomIn");
        game.tick();
    }
    ASSERT_EQ(viewparams->uMapBookMapZoom, 3072u);
    capture("temple-zoomed");
    game.pressGuiButton("MapBook_Close");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8AutomapProfile, DISABLED_WriteProfile) {
    // A party enters the Abandoned Temple, quick saves at the entrance, walks down its entrance tower, and makes an
    // ordinary Save menu save back at the entrance.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    createClassProfileHero(game);
    EXPECT_LT((pParty->pos.xy() - islandStart).length(), 512);
    bounty_test::recruitDeliveryCleric(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    auto segments = tapes.lineSegments();
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    walkThroughTempleDoor(game, temple);
    const Vec3f entrance = pParty->pos;
    const int entranceYaw = pParty->_viewYaw;
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 8 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick(); // The quick save is written once the game handles the key.
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto entranceWalls = mapBookWalls(game, test, segments);
    for (Vec2f point : templeWalk)
        journey_test::walkTo(game, point, 70);
    const auto walked = mapBookWalls(game, test, segments);
    pParty->velocity = Vec3f(); // Fixture: back to the quick save's place and facing, so both saves load to the same view.
    game.teleportTo(temple, entrance, entranceYaw);
    pParty->velocity = Vec3f();
    settleOnArrivalFloor(game);
    saveClassProfile(game, true);
    EXPECT_FALSE(entranceWalls.empty());
    EXPECT_GT(walked.size(), entranceWalls.size());
}

GAME_TEST(MM8AutomapProfile, DISABLED_VerifyProfile) {
    // A fresh process loads the quick save from the temple's entrance and the later save from the same place after
    // the walk. The later save's map book draws every wall of the quick save's and the walk's on top, and walking out
    // finds the island still uncovered where the party started.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    auto segments = tapes.lineSegments();
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    const auto entrance = mapBookWalls(game, test, segments);
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, temple);
    const auto walked = mapBookWalls(game, test, segments);
    EXPECT_FALSE(entrance.empty());
    EXPECT_GT(walked.size(), entrance.size());
    EXPECT_TRUE(drawsAll(walked, entrance));
    const Pointi start = worldToGrid(Vec3f(islandStart.x, islandStart.y, 0)) - Pointi(20, 20); // The map's cells start 20 grid cells in.
    auto startUncovered = tapes.custom([start] {
        return uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && pOutdoor->IsMapCellFullyRevealed(start.x, start.y);
    });
    test.startTaping();
    walkThroughTempleDoor(game, island);
    test.stopTaping();
    EXPECT_EQ(startUncovered, tape(false, true));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
}

GAME_TEST(MM8AutosaveBoundaryProfile, DISABLED_WriteProfile) {
    // The new party's autosave holds the start of the game. A door that asks runs the map's leave script before its
    // departure autosave, an exit that doesn't ask runs it after, and every autosave keeps the one before as its backup.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/autosave.mm8"));
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    const MapId outpost = pMapTable->GetMapInfo("d06.blv");
    const MapId pen = pMapTable->GetMapInfo("d34.blv");
    const QuestBit templeLeft = static_cast<QuestBit>(218); // The temple's leave script sets it for the Prophecies of the Sun.
    const QuestBit outpostLeft = static_cast<QuestBit>(214); // The outpost's leave script sets it for the Pirate Leader's Key.
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.

    const auto start = savedAutosave();
    ASSERT_TRUE(start);
    EXPECT_FALSE(start->fromBackup);
    EXPECT_EQ(savedMap(*start), island);
    EXPECT_EQ(start->session->party().playing_time, gameStartingTime);
    EXPECT_EQ(start->session->party().pos.xy(), pParty->pos.xy());
    EXPECT_EQ(start->session->party().GetGold(), pParty->GetGold());
    EXPECT_EQ(start->session->party().GetFood(), pParty->GetFood());
    const std::string startBytes(ufs->read("saves/autosave.mm8").str());
    Character &hero = pParty->pCharacters[0];
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, static_cast<ItemId>(626))); // Declared Prophecies of the Sun fixture.
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, static_cast<ItemId>(619))); // Declared Pirate Leader's Key fixture.
    pParty->_questBits.set(static_cast<QuestBit>(403)); // The temple's recruit has joined, so arriving opens no offer.

    useDungeonFace(game, 501);
    auto entryMap = tapes.map();
    auto entryPosition = tapes.custom([] { return pParty->pos.xy(); });
    auto entryTime = tapes.time();
    test.startTaping();
    game.tick(); // Record the party at the open dialog, which stops the clock.
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, temple);
    test.stopTaping();
    EXPECT_EQ(entryMap, tape(island, temple));
    const auto entry = savedAutosave();
    ASSERT_TRUE(entry);
    EXPECT_EQ(savedMap(*entry), island);
    EXPECT_EQ(entry->session->party().pos.xy(), entryPosition.front());
    EXPECT_EQ(entry->session->party().playing_time, entryTime.front());
    EXPECT_FALSE(entry->session->party()._questBits[templeLeft]);
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), startBytes);
    const std::string entryBytes(ufs->read("saves/autosave.mm8").str());

    useDungeonFace(game, 501);
    auto exitMap = tapes.map();
    auto exitBit = tapes.questBit(templeLeft);
    auto exitPosition = tapes.custom([] { return pParty->pos.xy(); });
    test.startTaping();
    game.tick(); // Record the party at the open dialog.
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
    finishDungeonTransition(game, island);
    test.stopTaping();
    EXPECT_EQ(exitMap, tape(temple, island));
    EXPECT_EQ(exitBit, tape(false, true));
    const auto exit = savedAutosave();
    ASSERT_TRUE(exit);
    EXPECT_EQ(savedMap(*exit), temple);
    EXPECT_EQ(exit->session->party().pos.xy(), exitPosition.front());
    EXPECT_TRUE(exit->session->party()._questBits[templeLeft]);
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), entryBytes);
    const std::string exitBytes(ufs->read("saves/autosave.mm8").str());

    loadDungeonSource(game, outpost, nativeDungeonArrivals());
    auto scriptedMap = tapes.map();
    auto scriptedBit = tapes.questBit(outpostLeft);
    test.startTaping();
    game.tick();
    useDungeonFace(game, 451, DUNGEON_ROUTE_IMMEDIATE);
    finishDungeonTransition(game, pen);
    test.stopTaping();
    EXPECT_EQ(scriptedMap, tape(outpost, pen));
    EXPECT_EQ(scriptedBit, tape(false, true));
    const auto scripted = savedAutosave();
    ASSERT_TRUE(scripted);
    EXPECT_EQ(savedMap(*scripted), outpost);
    EXPECT_FALSE(scripted->session->party()._questBits[outpostLeft]);
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), exitBytes);
    saveClassProfile(game, true);
}

GAME_TEST(MM8AutosaveBoundaryProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the outpost's departure autosave from the menu and changes no save file by loading it.
    // The party stands in the outpost without the leave script's quest bit, and the same exit autosaves again.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto files = profileSaveFiles();
    ASSERT_TRUE(files.contains("autosave.mm8"));
    ASSERT_TRUE(files.contains("save000.mm8"));
    const MapId outpost = pMapTable->GetMapInfo("d06.blv");
    const MapId pen = pMapTable->GetMapInfo("d34.blv");
    const QuestBit outpostLeft = static_cast<QuestBit>(214);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection while placing the party at authored doors.
    loadClassProfile(game, "autosave.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, outpost);
    EXPECT_FALSE(pParty->_questBits[outpostLeft]);
    EXPECT_EQ(profileSaveFiles(), files);

    auto map = tapes.map();
    auto bit = tapes.questBit(outpostLeft);
    test.startTaping();
    game.tick();
    useDungeonFace(game, 451, DUNGEON_ROUTE_IMMEDIATE);
    finishDungeonTransition(game, pen);
    test.stopTaping();
    EXPECT_EQ(map, tape(outpost, pen));
    EXPECT_EQ(bit, tape(false, true));
    const auto departure = savedAutosave();
    ASSERT_TRUE(departure);
    EXPECT_EQ(savedMap(*departure), outpost);
    EXPECT_FALSE(departure->session->party()._questBits[outpostLeft]);
    EXPECT_EQ(ufs->read("saves/autosave.mm8.bak").str(), files.at("autosave.mm8"));
    saveClassProfile(game, false);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), files.at("save000.mm8"));
}

GAME_TEST(MM8AutosaveBoundaryProfile, DISABLED_VerifyProfile) {
    // A third process loads the continued save past the outpost's exit and the departure autosave before it. Only the
    // save holds the leave script's quest bit, and neither load changes a save file.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto files = profileSaveFiles();
    const QuestBit outpostLeft = static_cast<QuestBit>(214);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection on the outpost's arrival point.
    loadClassProfile(game, "save000.mm8");
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d34.blv"));
    EXPECT_TRUE(pParty->_questBits[outpostLeft]);
    loadClassProfile(game, "autosave.mm8");
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d06.blv"));
    EXPECT_FALSE(pParty->_questBits[outpostLeft]);
    EXPECT_EQ(profileSaveFiles(), files);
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
