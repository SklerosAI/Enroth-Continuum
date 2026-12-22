#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UITransition.h"
#include "Library/Lod/LodReader.h"
#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"

namespace travel_boundary_test {
using ParkedHashes = std::map<std::string, size_t>;
using BuffRecord = std::tuple<Time, uint16_t, Mastery>;

struct FaceExit {
    int event;
    EvtInstruction move;
};

struct Phase {
    TestTape<ScreenType> screen;
    TestTape<GameState> state;
    TestTape<bool> pending;
    TestTape<int> selection;
    TestTape<Time> time;
    TestTape<int> food;
    TestTape<int> hp;
    TestTape<BuffRecord> mistform;
    TestTape<ParkedHashes> parked;
    TestTape<std::optional<Time>> sourceStamp;
};

constexpr Pointi confirm = {550, 405};
constexpr Pointi cancel = {550, 445};

static ParkedHashes parkedHashes() {
    ParkedHashes result;
    for (const auto &[name, bytes] : pMapDeltas)
        result.emplace(name, std::hash<std::string_view>()(bytes.str()));
    return result;
}

static std::vector<std::string> changedParkedMaps(const ParkedHashes &before, const ParkedHashes &after) {
    std::vector<std::string> result;
    for (const auto &[name, hash] : after) {
        const auto found = before.find(name);
        if (found == before.end() || found->second != hash)
            result.push_back(name);
    }
    for (const auto &[name, hash] : before)
        if (!after.contains(name))
            result.push_back(name);
    std::ranges::sort(result);
    return result;
}

static std::string parkedName(MapId map) {
    std::string name = pMapTable->pInfos[map].fileName;
    name[name.find_last_of('.') + 1] = 'd';
    return name;
}

static Time parkedVisitTime(MapId map) {
    const std::string &file = pMapTable->pInfos[map].fileName;
    const Blob original = engine->_mm8SessionResources->view().originalGames.read(file);
    const Blob &parked = pMapDeltas.at(parkedName(map));
    if (file.ends_with(".blv")) {
        auto base = std::make_unique<IndoorLocation_MM8>();
        decodeMM8IndoorBase(original, base.get());
        auto delta = std::make_unique<IndoorDelta_MM8>();
        decodeMM8IndoorDelta(parked, *base, delta.get());
        return Time::fromTicks(delta->lastVisitTime);
    }
    auto base = std::make_unique<OutdoorLocation_MM8>(); // Native terrain arrays are too large for the stack.
    decodeMM8OutdoorBase(original, base.get());
    auto delta = std::make_unique<OutdoorDelta_MM8>();
    decodeMM8OutdoorDelta(parked, *base, delta.get());
    return Time::fromTicks(delta->lastVisitTime);
}

static Phase observe(CommonTapeRecorder &tapes, CharacterTapeRecorder &charTapes, MapId source) {
    return {
        .screen = tapes.screen(),
        .state = tapes.custom([] { return uGameState; }),
        .pending = tapes.custom([] { return engine->_pendingTransition.has_value(); }),
        .selection = tapes.activeCharacterIndex(),
        .time = tapes.time(),
        .food = tapes.food(),
        .hp = charTapes.hp(0),
        .mistform = charTapes.custom(0, [](const Character &character) {
            const SpellBuff &buff = character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM];
            return BuffRecord(buff.expireTime, buff.power, buff.skillMastery);
        }),
        .parked = tapes.custom(parkedHashes),
        .sourceStamp = tapes.custom([source, hash = std::optional<size_t>(), stamp = std::optional<Time>()]() mutable {
            const size_t current = std::hash<std::string_view>()(pMapDeltas.at(parkedName(source)).str());
            if (hash && *hash != current)
                stamp = parkedVisitTime(source); // Only entries parked during the phase are decoded.
            hash = current;
            return stamp;
        }),
    };
}

static std::vector<FaceExit> faceExits(bool dialogOnly) {
    // Visible clickable face events whose whole script is one map change.
    std::vector<FaceExit> result;
    const auto &faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces;
    std::set<int> seen;
    for (const auto &face : faces) {
        const int event = face.eventId;
        if (!event || !face.Visible() || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f || !seen.insert(event).second || !engine->_localEventMap.hasEvent(event))
            continue;
        const auto &function = engine->_localEventMap.function(event);
        if (!std::ranges::all_of(function, [](const EvtInstruction &ir) {
                return ir.opcode == EVENT_MouseOver || ir.opcode == EVENT_Exit || ir.opcode == EVENT_MoveToMap;
            }) || std::ranges::count(function, EVENT_MoveToMap, &EvtInstruction::opcode) != 1)
            continue;
        const auto &move = *std::ranges::find(function, EVENT_MoveToMap, &EvtInstruction::opcode);
        const bool dialog = move.data.move_map_descr.house_id != HOUSE_INVALID || move.data.move_map_descr.exit_pic_id;
        if (move.str.starts_with('0') || pMapTable->GetMapInfo(move.str) == MAP_INVALID || (dialogOnly && !dialog))
            continue;
        result.push_back({event, move});
    }
    return result;
}

static bool useExitFace(EngineController &game, int event) {
    // Placement and camera are fixtures, then Space or a click reaches the face. True when it offered a dialog.
    const MapId source = engine->_currentLoadedMapId;
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    const auto &vertices = indoor ? pIndoor->vertices : pOutdoor->vertices;
    const auto offered = [&] {
        auto *window = dynamic_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
        return current_screen_type == SCREEN_INPUT_BLV && window && window->continuation().context.eventId == event;
    };
    const auto departed = [&] {
        return engine->_currentLoadedMapId != source || uGameState == GAME_STATE_CHANGE_LOCATION || pGameLoadingUI_ProgressBar->IsActive();
    };
    for (size_t i = 0; i < faces.size(); ++i) {
        const auto face = faces[i];
        if (face.eventId != event || !face.Visible() || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        float doorFloor = center.z;
        for (int vertex : face.vertexIds)
            doorFloor = std::min(doorFloor, vertices[vertex].z); // Bounds include a below-floor margin.
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        std::vector<Vec3f> anchors = {center};
        for (int vertex : face.vertexIds) {
            const auto &point = vertices[vertex];
            const Vec3f anchor(0.05f * center.x + 0.95f * point.x, 0.05f * center.y + 0.95f * point.y, center.z);
            if (std::ranges::find(anchors, anchor) == anchors.end())
                anchors.push_back(anchor); // A panel's center can sit beside a narrow approach floor.
        }
        for (const auto &anchor : anchors) {
            for (const Vec2f approach : {normal, -normal}) {
                for (int distance : {180, 80, 32, 320, 480}) {
                    const Vec3f stand(anchor.x + approach.x * distance, anchor.y + approach.y * distance, doorFloor + 1);
                    if (indoor && !pIndoor->GetSector(stand))
                        continue;
                    const Vec2f delta = center.xy() - stand.xy();
                    const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                    const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                        180 / std::numbers::pi), -40, 40);
                    for (int pitch : {aim, 0, -20, 20}) {
                        pParty->velocity = Vec3f();
                        game.teleportTo(source, stand, yaw, pitch);
                        pParty->velocity = Vec3f();
                        game.tick();
                        if ((pParty->pos.xy() - stand.xy()).length() > 96)
                            continue; // A native touch event can move this placement before the interaction.
                        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                        game.tick();
                        if (offered())
                            return true;
                        if (departed())
                            return false;
                        game.goToGame();
                        try {
                            game.pointMouseAtFace(i);
                            game.pressAndReleaseButton(BUTTON_LEFT);
                            game.tick();
                        } catch (const Exception &) {
                            // Another bounded side or pitch can reach the same face.
                        }
                        if (offered())
                            return true;
                        if (departed())
                            return false;
                        game.goToGame();
                    }
                }
            }
        }
    }
    throw Exception("No face accepted input on {} event {}", pMapTable->pInfos[source].fileName, event);
}

static void finishDungeonTransition(EngineController &game, MapId target) {
    for (int frame = 0; frame < 120; ++frame) {
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame(); // Dismiss only the destination's greeting.
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_GAME && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            return;
    }
    throw Exception("Dungeon transition did not settle at {}", pMapTable->pInfos[target].fileName);
}

static void openBorder(EngineController &game, MapId map, int direction) {
    // Dry, nearly level edge placement is a fixture, then the party crosses with forward input.
    game.goToGame();
    game.teleportTo(map, Vec3f(0, 0, 1000), 0); // A bare cross-map teleport runs leave events but doesn't park the source.
    constexpr std::array<int, 4> yaw = {90, 270, 0, 180};
    for (int tangent = -22016; tangent <= 22016; tangent += 512) {
        Vec3f point;
        if (direction < 2)
            point = Vec3f(tangent, direction == 0 ? 22450 : -22450, 0);
        else
            point = Vec3f(direction == 2 ? 22450 : -22450, tangent, 0);
        bool water = false;
        int face = -1;
        point.z = ODM_GetFloorLevel(point, &water, &face);
        if (water || face != -1)
            continue;
        Vec3f outside = point;
        if (direction < 2)
            outside.y = direction == 0 ? 22560 : -22560;
        else
            outside.x = direction == 2 ? 22560 : -22560;
        const float height = ODM_GetFloorLevel(outside, &water, &face);
        if (water || face != -1 || std::abs(height - point.z) > 32)
            continue;
        game.teleportTo(map, point, yaw[direction]);
        game.tick();
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 16 && current_screen_type == SCREEN_GAME; ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        if (current_screen_type == SCREEN_CHANGE_LOCATION)
            return;
        game.goToGame();
    }
    throw Exception("No dry native edge accepted walking input on {} direction {}", pMapTable->pInfos[map].fileName, direction);
}

static void finishBorder(EngineController &game, MapId destination) {
    for (int frame = 0; frame < 100; ++frame) {
        if (current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == destination && !pParty->isAirborne())
            return;
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
    }
    throw Exception("Border travel did not settle at {}", pMapTable->pInfos[destination].fileName);
}

static std::optional<Vec3f> pursuerPost() {
    // The first spot, closest to straight behind the party, whose ground runs dry to the party in steps a monster
    // walks up without help.
    const Vec3f party = pParty->pos;
    for (int distance : {1000, 800, 1200, 600}) {
        for (int step = 0; step < 16; ++step) {
            const int turn = 1024 + (step % 2 ? 1 : -1) * ((step + 1) / 2) * 128;
            const int angle = ((pParty->_viewYaw + turn) % 2048 + 2048) % 2048;
            const Vec2f direction(TrigLUT.cos(angle), TrigLUT.sin(angle));
            float floor = party.z;
            bool walkable = true;
            for (int along = 64; along <= distance && walkable; along += 64) {
                bool water = false;
                int face = -1;
                const float next = ODM_GetFloorLevel(Vec3f(party.x + direction.x * along, party.y + direction.y * along, floor + 128), &water, &face);
                walkable = !water && std::abs(next - floor) < 64;
                floor = next;
            }
            if (walkable)
                return Vec3f(party.x + direction.x * distance, party.y + direction.y * distance, floor + 1);
        }
    }
    return std::nullopt;
}
} // namespace travel_boundary_test

GAME_TEST(MM8TravelBoundaryJourney, RefusedTravelKeepsParkedMapsAndRetryParksOnlyItsSourceBeforeBoundaryTimeAndRecovery) {
    // Refused travel changes nothing, and each crossing parks only its source before its boundary time and rest.
    namespace tb = travel_boundary_test;
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Declared fixture. Monsters can't wound the party between boundaries.
    const auto hero = []() -> Character & { return pParty->pCharacters[0]; };
    const MapId island = engine->_currentLoadedMapId;
    ASSERT_EQ(pMapTable->pInfos[island].fileName, "out01.odm");
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero().mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM],
        pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_MASTER, 7)); // Declared instead of cast. It outlasts the journey unless rest clears it.

    std::vector<tb::FaceExit> doors = tb::faceExits(true);
    std::erase_if(doors, [](const tb::FaceExit &candidate) { return !candidate.move.str.ends_with(".blv"); });
    ASSERT_FALSE(doors.empty());
    const auto temple = std::ranges::find(doors, 501, &tb::FaceExit::event);
    const tb::FaceExit door = temple == doors.end() ? doors.front() : *temple;
    const MapId dungeon = pMapTable->GetMapInfo(door.move.str);
    const auto &route = mm8::travelRules().borders[1][2];
    ASSERT_NE(route.map, 0);
    ASSERT_GT(route.travelDays, 0);
    const MapId field = pMapTable->GetMapInfo("out02.odm");
    const MapId beyond = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map));

    auto mapTape = tapes.map();
    auto goldTape = tapes.gold();
    auto itemsTape = tapes.totalItemCount();
    auto mistformTape = charTapes.custom(0, [](const Character &character) {
        return character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active();
    });

    ASSERT_TRUE(tb::useExitFace(game, door.event));
    hero().health = 1; // Declared wound, so rest healing shows on the hp tapes.
    const tb::Phase doorRefusal = tb::observe(tapes, charTapes, island);
    test.startTaping();
    game.tick(); // Record the offered dialog before the input changes it.
    game.pressAndReleaseButton(BUTTON_LEFT, tb::cancel);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(doorRefusal.screen, tape(SCREEN_INPUT_BLV, SCREEN_GAME));
    EXPECT_EQ(doorRefusal.state, tape(GAME_STATE_PLAYING));
    EXPECT_EQ(doorRefusal.pending, tape(false));
    EXPECT_EQ(doorRefusal.selection.size(), 1);
    EXPECT_EQ(doorRefusal.parked.size(), 1);
    EXPECT_LT(doorRefusal.time.delta(), Duration::fromMinutes(1));
    EXPECT_EQ(doorRefusal.food.size(), 1);
    EXPECT_EQ(doorRefusal.hp, tape(1));
    EXPECT_EQ(doorRefusal.mistform.size(), 1);

    ASSERT_TRUE(tb::useExitFace(game, door.event));
    const tb::Phase entering = tb::observe(tapes, charTapes, island);
    test.startTaping();
    game.tick(); // Record the offered dialog before the input changes it.
    game.pressAndReleaseButton(BUTTON_LEFT, tb::confirm);
    tb::finishDungeonTransition(game, dungeon);
    test.stopTaping();
    EXPECT_EQ(entering.screen.frontBack(), tape(SCREEN_INPUT_BLV, SCREEN_GAME));
    EXPECT_EQ(entering.state.back(), GAME_STATE_PLAYING);
    EXPECT_EQ(entering.pending.frontBack(), tape(false, false));
    ASSERT_EQ(entering.parked.size(), 2);
    EXPECT_EQ(tb::changedParkedMaps(entering.parked.front(), entering.parked.back()), std::vector{tb::parkedName(island)});
    ASSERT_EQ(entering.sourceStamp.size(), 2);
    const Time islandParked = *entering.sourceStamp.back();
    EXPECT_GE(islandParked, entering.time.front());
    EXPECT_LT(islandParked - entering.time.front(), Duration::fromMinutes(1));
    EXPECT_LT(entering.time.delta(), Duration::fromMinutes(1));
    EXPECT_EQ(entering.food.size(), 1);
    EXPECT_LT(entering.hp.max(), hero().GetMaxHealth());
    EXPECT_EQ(entering.mistform.size(), 1);

    std::vector<tb::FaceExit> exits = tb::faceExits(false);
    std::erase_if(exits, [&](const tb::FaceExit &candidate) { return pMapTable->GetMapInfo(candidate.move.str) != island; });
    ASSERT_FALSE(exits.empty());
    const auto sameEvent = std::ranges::find(exits, door.event, &tb::FaceExit::event);
    const int exitEvent = sameEvent == exits.end() ? exits.front().event : sameEvent->event;
    const tb::Phase leaving = tb::observe(tapes, charTapes, dungeon);
    test.startTaping();
    const bool exitOffered = tb::useExitFace(game, exitEvent); // A direct exit face departs on its input frame.
    if (exitOffered)
        game.pressAndReleaseButton(BUTTON_LEFT, tb::confirm);
    tb::finishDungeonTransition(game, island);
    test.stopTaping();
    EXPECT_EQ(leaving.screen.back(), SCREEN_GAME);
    EXPECT_EQ(leaving.state.back(), GAME_STATE_PLAYING);
    EXPECT_EQ(leaving.pending.frontBack(), tape(false, false));
    ASSERT_EQ(leaving.parked.size(), 2);
    EXPECT_EQ(tb::changedParkedMaps(leaving.parked.front(), leaving.parked.back()), std::vector{tb::parkedName(dungeon)});
    ASSERT_EQ(leaving.sourceStamp.size(), 2);
    const Time dungeonParked = *leaving.sourceStamp.back();
    EXPECT_GE(dungeonParked, leaving.time.front());
    EXPECT_LT(leaving.time.back() - dungeonParked, Duration::fromMinutes(1));
    EXPECT_EQ(leaving.food.size(), 1);
    EXPECT_LT(leaving.hp.max(), hero().GetMaxHealth());
    EXPECT_EQ(leaving.mistform.size(), 1);

    tb::openBorder(game, field, 2);
    pParty->SetFood(route.travelDays); // Declared rations for exactly one crossing.
    const tb::Phase borderRefusal = tb::observe(tapes, charTapes, field);
    test.startTaping();
    game.tick(); // Record the offered dialog before the input changes it.
    game.pressAndReleaseButton(BUTTON_LEFT, tb::cancel);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(borderRefusal.screen, tape(SCREEN_CHANGE_LOCATION, SCREEN_GAME));
    EXPECT_EQ(borderRefusal.state, tape(GAME_STATE_PLAYING));
    EXPECT_EQ(borderRefusal.pending, tape(false));
    EXPECT_EQ(borderRefusal.selection.size(), 1);
    EXPECT_EQ(borderRefusal.parked.size(), 1);
    EXPECT_LT(borderRefusal.time.delta(), Duration::fromMinutes(1));
    EXPECT_EQ(borderRefusal.food, tape(route.travelDays));
    EXPECT_EQ(borderRefusal.hp.size(), 1);
    EXPECT_LT(borderRefusal.hp.front(), hero().GetMaxHealth());
    EXPECT_EQ(borderRefusal.mistform.size(), 1);

    tb::openBorder(game, field, 2);
    const tb::Phase crossing = tb::observe(tapes, charTapes, field);
    test.startTaping();
    game.tick(); // Record the offered dialog before the input changes it.
    game.pressAndReleaseButton(BUTTON_LEFT, tb::confirm);
    tb::finishBorder(game, beyond);
    test.stopTaping();
    EXPECT_EQ(crossing.screen.frontBack(), tape(SCREEN_CHANGE_LOCATION, SCREEN_GAME));
    EXPECT_EQ(crossing.state.back(), GAME_STATE_PLAYING);
    EXPECT_EQ(crossing.pending.frontBack(), tape(false, false));
    ASSERT_EQ(crossing.parked.size(), 2);
    EXPECT_EQ(tb::changedParkedMaps(crossing.parked.front(), crossing.parked.back()), std::vector{tb::parkedName(field)});
    ASSERT_EQ(crossing.sourceStamp.size(), 2);
    const Time fieldParked = *crossing.sourceStamp.back();
    EXPECT_GE(fieldParked, crossing.time.front());
    EXPECT_LT(fieldParked - crossing.time.front(), Duration::fromMinutes(1));
    EXPECT_GE(crossing.time.back() - fieldParked, Duration::fromDays(route.travelDays));
    EXPECT_EQ(crossing.food, tape(route.travelDays, 0));
    EXPECT_LT(crossing.hp.front(), hero().GetMaxHealth());
    EXPECT_EQ(crossing.hp.back(), hero().GetMaxHealth());
    EXPECT_EQ(crossing.mistform.size(), 2);

    EXPECT_EQ(mapTape, tape(island, dungeon, island, field, beyond));
    EXPECT_EQ(mistformTape, tape(true, false));
    EXPECT_EQ(goldTape.size(), 1);
    EXPECT_EQ(itemsTape.size(), 1);

    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_refused_door_and_border_offers", 2);
    testing::Test::RecordProperty("actual_door_exit_and_border_transitions", 3);
    testing::Test::RecordProperty("actual_dialog_confirmations", exitOffered ? 3 : 2);
}

GAME_TEST(MM8TravelBoundaryJourney, PursuerStaysOnItsMapAndIsBackAtItsPostWhenThePartyReturns) {
    // A monster chasing the party doesn't follow it through a dungeon door. When the party comes back out, the monster
    // stands where it started and comes after the party again.
    namespace tb = travel_boundary_test;
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true); // Declared fixture. The pursuer can't wound the party.
    const MapId island = engine->_currentLoadedMapId;
    ASSERT_EQ(pMapTable->pInfos[island].fileName, "out01.odm");
    const std::vector<tb::FaceExit> doors = tb::faceExits(true);
    const auto door = std::ranges::find(doors, 501, &tb::FaceExit::event);
    ASSERT_NE(door, doors.end());
    const MapId temple = pMapTable->GetMapInfo(door->move.str);
    ASSERT_TRUE(tb::useExitFace(game, door->event));
    game.pressAndReleaseButton(BUTTON_LEFT, tb::cancel);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);

    const std::optional<Vec3f> post = tb::pursuerPost();
    ASSERT_TRUE(post);
    testing::Test::RecordProperty("pursuer_post", fmt::format("{} {} {}", post->x, post->y, post->z));
    constexpr MonsterId soldier = static_cast<MonsterId>(4); // A lizardman soldier, which comes at the party until it's badly hurt.
    const int pursuer = game.spawnMonster(*post, soldier)->id;
    const auto here = [island, pursuer] {
        // Loading frames and the temple have no pursuer to read.
        return engine->_currentLoadedMapId == island && !pGameLoadingUI_ProgressBar->IsActive() && static_cast<size_t>(pursuer) < pActors.size();
    };

    auto chaseTape = tapes.custom([here, pursuer] { return here() ? std::optional(pActors[pursuer].aiState) : std::nullopt; });
    auto closingTape = tapes.custom([here, pursuer] {
        return here() ? std::optional(static_cast<int>((pActors[pursuer].pos - pParty->pos).length())) : std::nullopt;
    });
    const auto closed = [&] { return *closingTape.front() - *closingTape.back(); };
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 300 && closed() < 256; ++frame)
        game.tick(); // The soldier notices the party and closes in.
    test.stopTaping();
    EXPECT_CONTAINS(chaseTape, Pursuing);
    ASSERT_GE(closed(), 256);

    auto mapTape = tapes.map();
    auto postTape = tapes.custom([here, pursuer, at = *post] {
        return here() ? std::optional(static_cast<int>((pActors[pursuer].pos - at).length())) : std::nullopt;
    });
    test.startTaping();
    ASSERT_TRUE(tb::useExitFace(game, door->event));
    game.pressAndReleaseButton(BUTTON_LEFT, tb::confirm);
    tb::finishDungeonTransition(game, temple);
    std::vector<tb::FaceExit> exits = tb::faceExits(false);
    std::erase_if(exits, [&](const tb::FaceExit &candidate) { return pMapTable->GetMapInfo(candidate.move.str) != island; });
    ASSERT_FALSE(exits.empty());
    const auto sameEvent = std::ranges::find(exits, door->event, &tb::FaceExit::event);
    if (tb::useExitFace(game, sameEvent == exits.end() ? exits.front().event : sameEvent->event))
        game.pressAndReleaseButton(BUTTON_LEFT, tb::confirm);
    tb::finishDungeonTransition(game, island);
    test.stopTaping();
    EXPECT_EQ(mapTape, tape(island, temple, island));
    const auto left = std::find(postTape.begin(), postTape.end(), std::nullopt);
    ASSERT_NE(left, postTape.begin());
    ASSERT_NE(left, postTape.end());
    const auto returned = std::find_if(left, postTape.end(), [](const std::optional<int> &distance) { return distance.has_value(); });
    ASSERT_NE(returned, postTape.end());
    EXPECT_EQ(std::find(returned, postTape.end(), std::nullopt), postTape.end());
    EXPECT_GE(**(left - 1), 256); // The soldier had left its post to chase the party.
    EXPECT_LT(**returned, **(left - 1));

    auto againTape = actorTapes.aiState(pursuer);
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 300 && !againTape.contains(Pursuing); ++frame)
        game.tick(); // The soldier notices the party again.
    test.stopTaping();
    EXPECT_CONTAINS(againTape, Pursuing);
}
