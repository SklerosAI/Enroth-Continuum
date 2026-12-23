#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DragonPromotionTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8JourneyTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8TrollPromotionTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8CannonRules.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/GameResourceArchive.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

namespace bosses_test {

struct KillCheck {
    ActorKillCheckPolicy policy;
    int param; // Monster ids count from 1 here, the scripts count them from 0.
};

struct HuntEntrance {
    int outdoorGate;
    int event;
};

struct BossGate {
    std::string_view map;
    int event;
    std::vector<KillCheck> checks;
    int count; // How many must fall, 0 when all of them must.
    std::function<void(EngineController &)> prepare; // Declared progression fixtures, what an earlier route leaves behind.
    int done; // Quest bit the gate sets.
    int cleared = 0; // Quest bit the gate clears, 0 for none.
    std::optional<HuntEntrance> hunt = std::nullopt;
};

std::vector<KillCheck> monsters(std::initializer_list<int> ids) {
    std::vector<KillCheck> result;
    for (int id : ids)
        result.push_back({KILL_CHECK_MONSTERID, id});
    return result;
}

void sleepTwoMonths(EngineController &game) {
    // 57 nights in the Dagger Wound inn are at least 56 whole days, the 1344 hours the pirate counter waits for.
    pParty->SetGold(1000); // Enough for 57 rooms.
    for (int night = 0; night < 57; ++night) {
        SCOPED_TRACE(night);
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107)));
        const auto day = pParty->GetPlayingTime().toDays();
        game.pressGuiButton("HouseDialogue_Option0"); // Rent a room.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Leaving the rest screen completes the night.
        game.tick();
        game.goToGame();
        ASSERT_EQ(pParty->GetPlayingTime().toDays(), day + 1);
    }
}

void pirateLeaderFell(EngineController &game) {
    // What the Pirate Outpost's map leave records once its leader is dead, two months before the pirates come.
    pParty->_questBits.set(static_cast<QuestBit>(6));
    pParty->PartyTimes.CounterEventValues[0] = pParty->GetPlayingTime();
    ASSERT_NO_FATAL_FAILURE(sleepTwoMonths(game));
}

const std::vector<BossGate> &bossGates() {
    static const std::vector<BossGate> gates = {
        {"d06.blv", 6, {{KILL_CHECK_UNIQUE_NAME, 1}}, 0, {}, 6},
        {"d08.blv", 6, monsters({85, 86, 87}), 0, {}, 140, 0, HuntEntrance{7, 502}},
        {"d12.blv", 6, monsters({31, 32, 33, 106, 107, 108}), 0, {}, 130, 0, HuntEntrance{8, 502}},
        {"d16.blv", 9, monsters({43, 44, 45}), 0, {}, 158, 0, HuntEntrance{10, 501}},
        {"d17.blv", 9, monsters({190, 191, 192, 70, 71, 72}), 0, {}, 155, 0, HuntEntrance{9, 502}},
        {"d43.blv", 10, monsters({88, 89, 90}), 0, {}, 69},
        {"out02.odm", 131, {{KILL_CHECK_GROUPID, 10}}, 0, pirateLeaderFell, 58, 57},
        {"out02.odm", 132, monsters({85, 86, 87}), 0, {}, 141},
        {"out03.odm", 131, monsters({31, 32, 33}), 0, {}, 131},
        {"out05.odm", 131, monsters({190, 191, 192}), 0, {}, 156},
        {"out05.odm", 131, monsters({43, 44, 45}), 0, {}, 159},
        {"out05.odm", 131, {{KILL_CHECK_GROUPID, 24}}, 0, {}, 75},
        {"out05.odm", 131, {{KILL_CHECK_UNIQUE_NAME, 2}}, 1, {}, 200},
    };
    return gates;
}

/**
 * Kill checks whose gates the tests below play on their own, as "file:event policy:param:count".
 */
constexpr std::array otherKillChecks = {
    "d12:12 1:5:1", "out01:460 4:8:1", "out01:460 4:9:1",
    "out01:463 1:10:0", "out01:463 1:11:0", "out01:463 1:12:0", "out01:463 1:13:0",
};

std::string killCheckName(std::string_view file, int event, ActorKillCheckPolicy policy, int param, int count) {
    return fmt::format("{}:{} {}:{}:{}", file, event, std::to_underlying(policy), param, count);
}

std::map<MapId, PartyPlacement> nativeArrivals() {
    // Where the scripts and the travel table put a party that comes to each map.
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

void arrive(EngineController &game, std::string_view file) {
    // Takes the party to where the map's own doors and routes bring it.
    const MapId map = pMapTable->GetMapInfo(file);
    const auto arrivals = nativeArrivals();
    const auto found = arrivals.find(map);
    if (found == arrivals.end() && file.ends_with(".blv"))
        throw Exception("No authored arrival for {}", file);
    game.goToGame();
    game.teleportTo(map, found == arrivals.end() ? Vec3f(0, 0, 1000) : found->second.pos, 0);
    game.goToGame();
}

struct ScopedNoDamage {
    ScopedNoDamage() : _old(engine->config->debug.NoDamage.value()) {
        engine->config->debug.NoDamage.setValue(true);
    }
    ~ScopedNoDamage() {
        engine->config->debug.NoDamage.setValue(_old);
    }
    bool _old;
};

void createFighter(EngineController &game) {
    // A knight with a sword and a bow on Dagger Wound, past the island's greeting.
    ASSERT_NO_FATAL_FAILURE(journey_test::createJourneyHero(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::equipStartingWeapon(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

bool standing(const Actor &actor) {
    return !actor.buffs[ACTOR_BUFF_STONED].Active() && actor.aiState != Dying && actor.aiState != Dead &&
        actor.aiState != Removed && actor.aiState != Summoned && actor.aiState != Disabled;
}

bool matches(const Actor &actor, KillCheck check) {
    if (!!(actor.attributes & ACTOR_UNKNOW7) != GetAlertStatus())
        return false; // Kill checks only count actors of the map's current alert state.
    switch (check.policy) {
    case KILL_CHECK_GROUPID: return actor.group == static_cast<unsigned int>(check.param);
    case KILL_CHECK_MONSTERID: return std::to_underlying(actor.monsterInfo.id) == check.param;
    case KILL_CHECK_UNIQUE_NAME: return actor.uniqueNameIndex == check.param;
    default: return false;
    }
}

std::vector<int> standingMatches(std::span<const KillCheck> checks) {
    std::vector<int> result;
    for (const Actor &actor : pActors) {
        const auto matched = [&](KillCheck check) { return matches(actor, check); };
        if (standing(actor) && std::ranges::any_of(checks, matched))
            result.push_back(actor.id);
    }
    return result;
}

std::vector<Vec3f> standsAround(const Actor &actor) {
    std::vector<Vec3f> result;
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const bool hunterCamp = indoor && pIndoor->filename == "d16.blv";
    const Vec3f center = actor.pos + Vec3f(0, 0, actor.height / 2);
    std::vector<float> distances;
    for (float reach : {120.0f, 200.0f, 60.0f, 300.0f})
        distances.push_back(actor.radius + reach);
    if (actor.monsterInfo.flying)
        for (float reach : {600.0f, 900.0f, 1300.0f, 1800.0f})
            distances.push_back(actor.radius + reach);
    for (float distance : distances) {
        for (int step = 0; step < 8; ++step) {
            const float angle = step * std::numbers::pi_v<float> / 4;
            Vec3f stand = actor.pos + Vec3f(std::cos(angle), std::sin(angle), 0) * distance;
            if (indoor) {
                std::optional<float> found;
                for (float probe : {40.0f, 200.0f, 400.0f}) {
                    int sector = 0;
                    int face = -1;
                    const float floor = GetIndoorFloorZ(Vec3f(stand.x, stand.y, actor.pos.z + probe), &sector, &face);
                    if (floor <= -29000 || face == -1 || !sector)
                        continue;
                    if (!actor.monsterInfo.flying && std::abs(floor - actor.pos.z) > 200)
                        continue;
                    const BLVFace &floorFace = pIndoor->faces[face];
                    const bool hunterGreetingFloor = hunterCamp && (floorFace.eventId == 451 || floorFace.eventId == 452);
                    if (floorFace.eventId && floorFace.Pressure_Plate() && !hunterGreetingFloor)
                        break;
                    found = floor;
                    break;
                }
                if (!found)
                    continue; // A wall, a drop or a pressure plate.
                stand.z = *found + 1;
                if (!hasIndoorFloor(stand))
                    continue;
                if (Check_LOS_Obscurred_Indoors(center, stand + Vec3f(0, 0, pParty->eyeLevel)))
                    continue;
            } else {
                bool water;
                int face;
                stand.z = ODM_GetPartyFloorLevel(stand + Vec3f(0, 0, 40), &water, &face, false) + 1;
                if (water)
                    continue;
                if (!actor.monsterInfo.flying && std::abs(stand.z - actor.pos.z) > 200)
                    continue;
                if (Check_LOS_Obscurred_Outdoors_Bmodels(center, stand + Vec3f(0, 0, pParty->eyeLevel)))
                    continue;
            }
            const Vec3f sight = center - stand - Vec3f(0, 0, pParty->eyeLevel);
            if (std::abs(std::atan2(sight.z, sight.xy().length())) > std::numbers::pi_v<float> / 6)
                continue; // The view can't tilt far enough to keep the monster on screen.
            result.push_back(stand);
        }
    }
    return result;
}

std::string actorState(int id) {
    const Actor &actor = pActors[id];
    return fmt::format("actor {} at ({}, {}, {}) state {} hp {} radius {} flying {}, party at ({}, {}, {}), screen {}, paused {}, "
        "active {}, ready {}", id, actor.pos.x, actor.pos.y, actor.pos.z, std::to_underlying(actor.aiState), actor.hp,
        actor.radius, actor.monsterInfo.flying, pParty->pos.x, pParty->pos.y, pParty->pos.z,
        std::to_underlying(current_screen_type), gameTimer->isPaused(), pParty->hasActiveCharacter(),
        pParty->pCharacters[0].CanAct() && !pParty->pCharacters[0].timeToRecovery);
}

bool ready() {
    return pParty->hasActiveCharacter() && !pParty->activeCharacter().timeToRecovery;
}

bool nearestStanding(int id) {
    // Whether no other standing actor is as close to the party as this one, so that an attack with nothing under the
    // cursor goes to it.
    const float distance = (pActors[id].pos - pParty->pos).length();
    return std::ranges::none_of(pActors, [&](const Actor &actor) {
        return actor.id != id && standing(actor) && (actor.pos - pParty->pos).length() <= distance;
    });
}

void strikeDown(EngineController &game, int id) {
    // The party steps up to the monster and the hero attacks until it falls. A walker is fought in melee reach, so no
    // arrow flies past it into a monster the test spares. A flyer is shot down.
    const bool flying = pActors[id].monsterInfo.flying;
    const int hp = pActors[id].hp;
    int spots = 0;
    int interrupted = 0;
    int unseen = 0;
    int mispicked = 0;
    int unreached = 0;
    int swings = 0;
    std::string last;
    for (int approach = 0; approach < 32 && standing(pActors[id]); ++approach) {
        pActors[id].monsterInfo.ac = 0;
        if (flying)
            pActors[id].hp = 1; // Combat fixture, an arrow that lands fells the flyer.
        const std::vector<Vec3f> stands = standsAround(pActors[id]);
        if (stands.empty())
            throw Exception("No floor with a view around {}", actorState(id));
        spots = stands.size();
        const Vec3f stand = stands[approach % stands.size()];
        const Vec3f aim = pActors[id].pos + Vec3f(0, 0, pActors[id].height / 2);
        const Vec2f delta = aim.xy() - stand.xy();
        const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
        const int pitch = std::clamp<int>(std::lround(std::atan2(aim.z - stand.z - pParty->eyeLevel, delta.length()) *
            180 / std::numbers::pi), -40, 40);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
        pParty->velocity = Vec3f();
        game.tick();
        for (int frame = 0; frame < 80 && standing(pActors[id]); ++frame) {
            if (current_screen_type != SCREEN_GAME) {
                ++interrupted; // Someone greets the party.
                ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
            }
            if (!ready()) {
                game.tick(); // The hero recovers from the last blow.
                continue;
            }
            try {
                journey_test::aimAtActor(game, id);
            } catch (const Exception &error) {
                last = error.what();
            }
            const Pid picked = engine->PickMouseForTargeting().pid;
            if (picked != Pid::actor(id)) {
                if (picked.type() == OBJECT_Actor && pActors[picked.id()].CanBeDamaged()) {
                    ++mispicked;
                    last = fmt::format("picked actor {}", picked.id());
                    break; // The blow would land on another monster.
                }
                if (!nearestStanding(id)) {
                    ++unseen;
                    break; // Out of sight and another monster is closer, the next approach comes from another side.
                }
                // A corpse in front of the monster, or nothing under the cursor. The attack goes to the nearest monster.
            }
            const float reach = (pActors[id].pos - pParty->pos).length() - pActors[id].radius;
            if (!flying && reach > 380) {
                ++unreached;
                last = fmt::format("{} out of reach", reach);
                break; // The monster walked off, the next approach steps up to it again.
            }
            ++swings;
            pActors[id].hp = 1; // Combat fixture, a blow that lands fells the monster.
            journey_test::tap(game, PlatformKey::KEY_A);
            if (!flying && standing(pActors[id]))
                pActors[id].hp = hp; // A monster low on hit points runs off, so it has one only while the blow lands.
        }
    }
    if (standing(pActors[id]))
        throw Exception("Still standing after {} approaches over {} spots: {}. {} interrupted, {} out of sight, {} picked something "
            "else, {} out of reach, {} swings, last {}", 32, spots, actorState(id), interrupted, unseen, mispicked, unreached,
            swings, last);
    for (int frame = 0; frame < 100 && (pActors[id].aiState != Dead || !ready()); ++frame)
        game.tick(); // The monster falls and the hero recovers, a party with nobody ready can't use a door.
}

std::optional<std::string> gateMessage(std::span<const EvtInstruction> function, int done) {
    // The status text the gate shows right after it sets its quest bit.
    const auto sets = std::ranges::find_if(function, [done](const EvtInstruction &ir) {
        return (ir.opcode == EVENT_Set || ir.opcode == EVENT_Add) && ir.data.variable_descr.type == VAR_QBits_QuestsDone &&
            ir.data.variable_descr.value == done;
    });
    if (sets == function.end())
        throw Exception("The gate sets no quest bit {}", done);
    for (auto it = sets + 1; it != function.end(); ++it) {
        if (it->opcode == EVENT_StatusText)
            return engine->_levelStrings.at(it->data.text_id);
        if (it->opcode == EVENT_Exit || it->opcode == EVENT_Jmp || it->opcode == EVENT_Compare || it->opcode == EVENT_IsActorKilled)
            break;
    }
    return std::nullopt;
}

int exitEvent() {
    // The lowest event on a clickable face of the dungeon that takes the party outdoors.
    std::optional<int> result;
    for (const BLVFace &face : pIndoor->faces) {
        if (!face.eventId || !face.Visible() || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            !engine->_localEventMap.hasEvent(face.eventId) || (result && *result <= face.eventId))
            continue;
        const auto &function = engine->_localEventMap.function(face.eventId);
        if (std::ranges::any_of(function, [](const EvtInstruction &ir) {
                return ir.opcode == EVENT_MoveToMap && ascii::toLower(ir.str).ends_with(".odm");
            }))
            result = face.eventId;
    }
    if (!result)
        throw Exception("No way out of {}", pIndoor->filename);
    return *result;
}

void walkOut(EngineController &game, int exit, std::optional<DungeonFaceInput> &input) {
    // Uses the dungeon's way out, confirms the trip and waits until the party can play on the map outside.
    const MapId source = engine->_currentLoadedMapId;
    if (input)
        repeatDungeonFaceInput(game, *input);
    if (!offersDungeonDialog(exit)) {
        game.goToGame(); // A monster or a corpse can stand where the party reached the way out the last time.
        input = useEventFace(game, exit, [&] { return offersDungeonDialog(exit); });
    }
    auto *transition = dynamic_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
    if (!offersDungeonDialog(exit) || !transition)
        throw Exception("The way out of {} offers no trip, screen {}", pMapTable->pInfos[source].fileName,
            std::to_underlying(current_screen_type));
    const MapId target = transition->destination().map();
    game.pressGuiButton("Transition_Yes");
    game.tick();
    for (int frame = 0; frame < 300; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_NPC_DIALOGUE)
            ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game)); // A greeting on arrival.
        if (engine->_currentLoadedMapId == target && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT) && !bDialogueUI_InitializeActor_NPC_ID)
            return;
        game.tick();
    }
    throw Exception("Walking out of {} did not settle at {}: map {}, screen {}, game state {}", pMapTable->pInfos[source].fileName,
        pMapTable->pInfos[target].fileName, pMapTable->pInfos[engine->_currentLoadedMapId].fileName,
        std::to_underlying(current_screen_type), std::to_underlying(uGameState));
}

int timerFrames(std::span<const EvtInstruction> function) {
    // Frames between two runs of the event's timer. A frame is three game seconds.
    const auto timer = std::ranges::find(function, EVENT_OnTimer, &EvtInstruction::opcode);
    if (timer == function.end())
        throw Exception("The gate runs on no timer");
    return timer->data.timer_descr.alt_halfmin_interval * 10;
}

void clearOutdoorHunt(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const BossGate &gate) {
    ASSERT_NO_FATAL_FAILURE(arrive(game, gate.map));
    const std::vector<int> targets = standingMatches(gate.checks);
    ASSERT_FALSE(targets.empty());
    const auto &event = engine->_localEventMap.function(gate.event);
    const int frames = timerFrames(event);
    const auto firstClearStep = std::ranges::find_if(event, [&gate](const EvtInstruction &ir) {
        return ir.opcode == EVENT_Set && ir.data.variable_descr.type == VAR_QBits_QuestsDone && ir.data.variable_descr.value == gate.done;
    });
    ASSERT_NE(firstClearStep, event.end());
    const auto summon = std::ranges::find(event, firstClearStep->step + 1, &EvtInstruction::step);
    ASSERT_NE(summon, event.end());
    ASSERT_EQ(summon->opcode, EVENT_SummonMonsters);
    const unsigned legacyGroup = summon->data.monster_descr.group;
    auto firstClear = tapes.questBit(static_cast<QuestBit>(gate.done));
    auto standingTape = tapes.custom([&gate] { return std::ssize(standingMatches(gate.checks)); });
    auto hidden = tapes.custom([legacyGroup] {
        return std::ranges::count_if(pActors, [legacyGroup](const Actor &actor) {
            return actor.group == legacyGroup && (actor.attributes & ACTOR_UNKNOW11);
        });
    });
    test.startTaping();
    ScopeGuard stop([&] { test.stopTaping(); });
    game.tick(); // The first outdoor update settles actors onto the terrain after the warp.
    for (int target : targets)
        ASSERT_NO_FATAL_FAILURE(strikeDown(game, target));

    for (int frame = 0; frame < 2 * frames + 20 && !firstClear.back(); ++frame)
        game.tick();
    ASSERT_EQ(firstClear, tape(false, true));
    ASSERT_EQ(standingTape.back(), 0);
    EXPECT_EQ(hidden.size(), 1);
}

void playBossGate(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const BossGate &gate) {
    // Every monster the gate waits for but one falls to the party, and the gate stays shut on the next way out or
    // timer run. Then the last one falls, and the gate sets its quest bit and shows its message once.
    ScopedNoDamage noDamage; // The monsters fight back.
    ASSERT_NO_FATAL_FAILURE(createFighter(game));
    const MapId map = pMapTable->GetMapInfo(gate.map);
    const auto enterHuntDungeon = [&] {
        useDungeonFace(game, gate.hunt->event);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, map);
    };
    if (gate.prepare)
        ASSERT_NO_FATAL_FAILURE(gate.prepare(game));
    if (gate.hunt) {
        ASSERT_NO_FATAL_FAILURE(clearOutdoorHunt(game, test, tapes, bossGates()[gate.hunt->outdoorGate]));
        enterHuntDungeon();
    } else {
        ASSERT_NO_FATAL_FAILURE(arrive(game, gate.map));
    }
    const auto &function = engine->_localEventMap.function(gate.event);
    const bool leave = std::ranges::contains(function, EVENT_OnMapLeave, &EvtInstruction::opcode);
    const std::optional<std::string> message = gateMessage(function, gate.done);
    const int exit = leave ? exitEvent() : 0;
    const int frames = leave ? 0 : timerFrames(function);
    const std::vector<int> targets = standingMatches(gate.checks);
    ASSERT_FALSE(targets.empty());
    const int needed = gate.count ? gate.count : static_cast<int>(targets.size());
    ASSERT_LE(needed, std::ssize(targets));
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(gate.done)]);

    auto doneTape = tapes.questBit(static_cast<QuestBit>(gate.done));
    std::optional<TestTape<bool>> clearedTape;
    if (gate.cleared)
        clearedTape = tapes.questBit(static_cast<QuestBit>(gate.cleared));
    auto standingTape = tapes.custom([&] {
        return engine->_currentLoadedMapId == map ? std::optional(std::ssize(standingMatches(gate.checks))) : std::nullopt;
    });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    std::optional<DungeonFaceInput> way;
    for (bool last : {false, true}) {
        SCOPED_TRACE(last);
        if (engine->_currentLoadedMapId != map) {
            if (gate.hunt) {
                enterHuntDungeon();
            } else {
                ASSERT_NO_FATAL_FAILURE(arrive(game, gate.map));
            }
        }
        for (int i = last ? needed - 1 : 0; i < (last ? needed : needed - 1); ++i)
            ASSERT_NO_FATAL_FAILURE(strikeDown(game, targets[i]));
        if (leave) {
            if (!last)
                ASSERT_TRUE(standing(pActors[targets[needed - 1]])); // Nothing but the party felled the last one.
            ASSERT_NO_FATAL_FAILURE(walkOut(game, exit, way));
        } else {
            for (int frame = 0; frame < 2 * frames + 20 && (!last || !pParty->_questBits[static_cast<QuestBit>(gate.done)]); ++frame)
                game.tick(); // The map's timer checks on the monsters.
            if (!last)
                ASSERT_TRUE(standing(pActors[targets[needed - 1]]));
        }
        if (!last)
            ASSERT_FALSE(doneTape.back());
    }
    test.stopTaping();

    const auto onMap = standingTape.filter([](const auto &count) { return count.has_value(); });
    EXPECT_EQ(onMap.front(), std::ssize(targets));
    EXPECT_EQ(onMap.back(), std::ssize(targets) - needed);
    EXPECT_EQ(doneTape, tape(false, true));
    if (clearedTape)
        EXPECT_EQ(*clearedTape, tape(true, false));
    if (message)
        EXPECT_EQ(std::ranges::count(statusTape, *message), 1);
}

int topicSlot(int npc, int event) {
    const NPCData &data = pNPCStats->pNPCData[npc];
    const std::array topics = {data.dialogue_1_evt_id, data.dialogue_2_evt_id, data.dialogue_3_evt_id,
                               data.dialogue_4_evt_id, data.dialogue_5_evt_id, data.dialogue_6_evt_id};
    const auto found = std::ranges::find(topics, static_cast<unsigned int>(event));
    return found == topics.end() ? -1 : static_cast<int>(found - topics.begin());
}

void askTopic(EngineController &game, std::string_view map, HouseId house, int npc, int event) {
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, map, house));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
    const int slot = topicSlot(npc, event);
    ASSERT_GE(slot, 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot)));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
}

void takeVisibleChestItem(EngineController &game, int chest, ItemId item) {
    ASSERT_EQ(chestWindow(), chest);
    const auto entry = vChests[chest].inventory.find(item);
    ASSERT_TRUE(entry);
    clickChestCell(game, chest, entry.geometry().topLeft());
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
}

void takeFromChest(EngineController &game, int event, int chest, ItemId item) {
    if (pIndoor->filename == "d46.blv") {
        ASSERT_EQ(pIndoor->faces.at(kEepChestSideFace).eventId, event);
        ASSERT_TRUE(hasIndoorFloor(kEepChestSide));
        if (!pParty->hasActiveCharacter()) {
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
            game.tick();
        }
        ASSERT_TRUE(pParty->hasActiveCharacter());
        pParty->activeCharacter().setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_GRANDMASTER));
        clickChestFace(game, kEepChestSideFace, kEepChestSide);
    } else {
        useEventFace(game, event, [chest] { return chestWindow() == chest; });
    }
    ASSERT_NO_FATAL_FAILURE(takeVisibleChestItem(game, chest, item));
}

void lootCorpse(EngineController &game, int id, ItemId item) {
    // Clicks the corpse from beside it until the item it carried is in the party's packs.
    std::string last = "no spot";
    for (const Vec3f &stand : standsAround(pActors[id])) {
        const Vec3f center = pActors[id].pos + Vec3f(0, 0, pActors[id].height / 2);
        const Vec2f delta = center.xy() - stand.xy();
        const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
        const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
            180 / std::numbers::pi), -40, 40);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
        pParty->velocity = Vec3f();
        game.tick();
        try {
            game.pointMouseAtActor(id);
        } catch (const Exception &error) {
            last = error.what();
            continue;
        }
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        if (pParty->pPickedItem.itemId != ITEM_NULL) {
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
            game.tick();
        }
        if (pParty->hasItem(item))
            return;
        last = "the click took nothing";
    }
    throw Exception("Corpse {} gave up no item {}: {}", actorState(id), std::to_underlying(item), last);
}

int namedBoss(int name) {
    const auto actor = std::ranges::find(pActors, name, &Actor::uniqueNameIndex);
    if (actor == pActors.end())
        throw Exception("No authored actor with unique name {}", name);
    return actor->id;
}

} // namespace bosses_test

GAME_TEST(MM8Round52Bosses, KillGateTableNamesEveryShippedKillCheck) {
    // Every kill check in the shipped scripts is played by one of the tests in this file.
    namespace bt = bosses_test;
    createClassProfileHero(game);
    GameResourceArchive archive;
    archive.open(*dfs, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    std::vector<std::string> names = {"global"};
    for (MapId map : pMapTable->pInfos.indices()) {
        const std::string &file = pMapTable->pInfos[map].fileName;
        if (file.ends_with(".odm") || file.ends_with(".blv"))
            names.push_back(ascii::toLower(file.substr(0, file.size() - 4)));
    }
    std::vector<std::string> shipped;
    for (const std::string &name : names) {
        if (!archive.exists(name + ".evt"))
            continue; // A map that ships no script of its own.
        const EvtProgram program = EvtProgram::load(engine->resources()->eventsData(name + ".evt"), GameTitle::MM8);
        for (int event = 0; event <= 0xFFFF; ++event) {
            if (!program.hasEvent(event))
                continue;
            for (const EvtInstruction &ir : program.function(event))
                if (ir.opcode == EVENT_IsActorKilled || ir.opcode == EVENT_CanShowTopic_IsActorKilled)
                    shipped.push_back(bt::killCheckName(name, event, ir.data.actor_descr.policy, ir.data.actor_descr.param,
                                                        ir.data.actor_descr.num));
        }
    }
    std::vector<std::string> played(bt::otherKillChecks.begin(), bt::otherKillChecks.end());
    for (const bt::BossGate &gate : bt::bossGates()) {
        const std::string_view file = gate.map.substr(0, gate.map.size() - 4);
        for (const bt::KillCheck &check : gate.checks)
            played.push_back(bt::killCheckName(file, gate.event, check.policy, check.param, gate.count));
    }
    std::ranges::sort(shipped);
    std::ranges::sort(played);
    EXPECT_EQ(shipped.size(), 44);
    EXPECT_EQ(shipped, played);
}

GAME_TEST(MM8Round52Bosses, PirateLeaderFallsAndTheWayOutOfTheOutpostEndsThePirateWar) {
    // Walking out of the Pirate Outpost once its leader fell ends the pirate war on Dagger Wound.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[0]);
}

GAME_TEST(MM8Round52Bosses, DenWolvesFallAndTheWayOutFinishesTheWolfHunt) {
    // Walking out of the Dire Wolf Den once its wolves fell finishes the hunt that Ravenshore's wolves began.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[1]);
}

GAME_TEST(MM8Round52Bosses, FortressOgresFallAndTheWayOutFinishesTheOgreHunt) {
    // Walking out of the Ogre Fortress once its ogres fell finishes the hunt that Alvar's ogres began.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[2]);
}

GAME_TEST(MM8Round52Bosses, CampHuntersFallAndTheWayOutFinishesTheHunterHunt) {
    // Walking out of the Dragon Hunter's Camp once its hunters fell finishes the hunt that Garrote Gorge's hunters began.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[3]);
}

GAME_TEST(MM8Round52Bosses, CaveDragonsFallAndTheWayOutFinishesTheDragonHunt) {
    // Walking out of the Dragon Cave once its dragons fell finishes the hunt that Garrote Gorge's dragons began.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[4]);
}

GAME_TEST(MM8Round52Bosses, TrollHomeBasilisksFallAndTheWayOutFindsTheHome) {
    // Walking out of the Ancient Troll Home once its basilisks fell finds the trolls' homeland.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[5]);
}

GAME_TEST(MM8Round52Bosses, InvadingPiratesFallAndRavenshoreIsFreed) {
    // Two months after the Pirate Leader fell the pirates invade Ravenshore, and once the last of them falls the town's
    // timer ends the invasion.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[6]);
}

GAME_TEST(MM8Round52Bosses, RavenshoreWolvesFallAndTheTimerStartsTheWolfHunt) {
    // Once Ravenshore's wolves fell the town's timer marks the first half of the wolf hunt done.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[7]);
}

GAME_TEST(MM8Round52Bosses, AlvarOgresFallAndTheTimerStartsTheOgreHunt) {
    // Once Alvar's ogres fell the region's timer marks the first half of the ogre hunt done.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[8]);
}

GAME_TEST(MM8Round52Bosses, GorgeDragonsFallAndTheTimerStartsTheDragonHunt) {
    // Once Garrote Gorge's young dragons fell the gorge's timer marks the first half of the dragon hunt done.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[9]);
}

GAME_TEST(MM8Round52Bosses, GorgeHuntersFallAndTheTimerStartsTheHunterHunt) {
    // Once Garrote Gorge's dragon hunters fell the gorge's timer marks the first half of the hunter hunt done.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[10]);
}

GAME_TEST(MM8Round52Bosses, SlayerCampFallsAndTheTimerMarksItCleared) {
    // Once every dragon slayer of the southwest camp in Garrote Gorge fell the gorge's timer marks the camp cleared.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[11]);
}

GAME_TEST(MM8Round52Bosses, WhistleboneFallsAndTheTimerFreesHisSword) {
    // Once Whistlebone the Slayer fell the gorge's timer marks his sword as there to be found.
    bosses_test::playBossGate(game, test, tapes, bosses_test::bossGates()[12]);
}

GAME_TEST(MM8Round52Bosses, CannonCrewsFallAndTheirCannonsFallSilent) {
    // Dagger Wound's two cannons fire on their timer while their named crews stand. Each one falls silent once its own
    // crew fell, and the other keeps firing.
    namespace bt = bosses_test;
    bt::ScopedNoDamage noDamage; // The pirates fight back.
    ASSERT_NO_FATAL_FAILURE(bt::createFighter(game));
    constexpr int crewTimer = 460;
    const auto &function = engine->_localEventMap.function(crewTimer);
    const int frames = bt::timerFrames(function);
    std::vector<Vec3f> muzzles;
    for (const EvtInstruction &ir : function)
        if (ir.opcode == EVENT_CastSpell && std::to_underlying(ir.data.spell_descr.spell_id) == mm8::kCannonNativeSpell)
            muzzles.push_back(Vec3f(ir.data.spell_descr.fromx, ir.data.spell_descr.fromy, ir.data.spell_descr.fromz));
    ASSERT_EQ(muzzles.size(), 2); // The first fires for crew 8, the second for crew 9.
    std::array<int, 2> crews = {};
    for (int i = 0; i < 2; ++i) {
        const auto crew = std::ranges::find(pActors, 8 + i, &Actor::uniqueNameIndex);
        ASSERT_NE(crew, pActors.end());
        crews[i] = crew->id;
    }
    const auto balls = [&](int muzzle) {
        return std::ranges::count_if(pSpriteObjects, [&](const SpriteObject &object) {
            return object.uObjectDescID && object.uSpellID == SPELL_MM8_CANNONBALL && object.initialPosition == muzzles[muzzle];
        });
    };
    int fallen = 0;
    auto ballTape = tapes.custom([&] { return std::tuple(fallen, balls(0), balls(1)); });
    test.startTaping();
    game.tick();
    for (int round = 0; round < 3; ++round) {
        SCOPED_TRACE(round);
        if (round > 0) {
            ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, crews[round - 1]));
            for (int frame = 0; frame < 100 && balls(0) + balls(1) > 0; ++frame)
                game.tick(); // The balls already flying land.
            fallen = round;
        }
        for (int frame = 0; frame < 2 * frames + 20; ++frame)
            game.tick(); // The timer runs twice.
    }
    test.stopTaping();

    for (int round = 0; round < 3; ++round) {
        SCOPED_TRACE(round);
        const auto during = ballTape.filter([&](const auto &frame) { return std::get<0>(frame) == round; });
        for (int muzzle = 0; muzzle < 2; ++muzzle) {
            const bool fires = muzzle >= round;
            EXPECT_EQ(std::ranges::any_of(during, [&](const auto &frame) {
                return (muzzle == 0 ? std::get<1>(frame) : std::get<2>(frame)) > 0;
            }), fires);
        }
    }
}

GAME_TEST(MM8Round52Bosses, PirateGroupFallsAndDaggerWoundSendsTwelveMore) {
    // While the pirate war on Dagger Wound lasts, a pirate band that fell to the last man is replaced by twelve fresh
    // pirates on the island's next timer run. A band with one man standing gets nobody.
    namespace bt = bosses_test;
    bt::ScopedNoDamage noDamage; // The pirates fight back.
    ASSERT_NO_FATAL_FAILURE(bt::createFighter(game));
    constexpr int reinforcements = 463;
    const int frames = bt::timerFrames(engine->_localEventMap.function(reinforcements));
    const Vec3f camp = pParty->pos;
    auto warTape = tapes.questBit(static_cast<QuestBit>(6));
    constexpr int bands = 4;
    const auto strength = [](int group) {
        const std::array<bt::KillCheck, 1> band = {{{KILL_CHECK_GROUPID, group}}};
        return std::ssize(bt::standingMatches(band));
    };
    for (int i = 0; i < bands; ++i) {
        const int group = 10 + i;
        SCOPED_TRACE(group);
        const std::array<bt::KillCheck, 1> band = {{{KILL_CHECK_GROUPID, group}}};
        const auto pirates = bt::standingMatches(band);
        ASSERT_GE(pirates.size(), 2);
        const int survivor = pirates.back();
        Vec3f stand = camp + Vec3f(0, 160.0f * (i + 1), 0);
        bool water = false;
        int floor = -1;
        stand.z = ODM_GetPartyFloorLevel(stand + Vec3f(0, 0, 40), &water, &floor, false) + 1;
        ASSERT_FALSE(water);
        // The survivor waits by the party's camp while the rest of its band is fought elsewhere.
        pActors[survivor].pos = stand;
        pActors[survivor].velocity = {};
        pActors[survivor].moveSpeed = 0;
        pActors[survivor].monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;

        auto strengthTape = tapes.custom([strength, group] { return strength(group); });
        auto survivorTape = tapes.custom([survivor] { return bt::standing(pActors[survivor]); });
        auto rosterTape = tapes.custom([] {
            std::array<int, bands> result = {};
            for (const Actor &actor : pActors)
                if (actor.group >= 10 && actor.group < 10 + bands)
                    ++result[actor.group - 10];
            return result;
        });
        test.startTaping();
        game.tick();
        for (size_t pirate = 0; pirate + 1 < pirates.size(); ++pirate)
            ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, pirates[pirate]));
        ASSERT_EQ(strengthTape.back(), 1);
        ASSERT_EQ(survivorTape, tape(true));
        for (int frame = 0; frame < frames + 1 && survivorTape.back(); ++frame)
            game.tick(); // Waits through a timer run with one pirate left.
        ASSERT_EQ(strengthTape.back(), 1);
        ASSERT_EQ(survivorTape, tape(true));
        ASSERT_EQ(rosterTape.size(), 1);
        ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, survivor));
        for (int frame = 0; frame < 2 * frames + 20 && rosterTape.back()[i] == rosterTape.front()[i]; ++frame)
            game.tick();
        test.stopTaping();

        const auto counts = strengthTape.unique();
        const auto zero = std::ranges::find(counts, 0);
        ASSERT_NE(zero, counts.end());
        EXPECT_TRUE(std::ranges::is_sorted(counts.begin(), zero + 1, std::greater<>()));
        EXPECT_EQ(counts.front(), std::ssize(pirates));
        EXPECT_EQ(counts.back(), 12);
        EXPECT_EQ(survivorTape, tape(true, false));
        auto reinforced = rosterTape.front();
        reinforced[i] += 12;
        EXPECT_EQ(rosterTape, tape(rosterTape.front(), reinforced));
    }
    EXPECT_EQ(warTape, tape(false));
}

GAME_TEST(MM8Round52Bosses, FortressFamilyIsFreedWithTheKeyItsJailerCarried) {
    // The Ogre Fortress cell requires the jailer's Prison Key. The family thanks the party and the rescue is
    // recorded while everyone in the family is alive.
    namespace bt = bosses_test;
    bt::ScopedNoDamage noDamage; // The ogres fight back.
    ASSERT_NO_FATAL_FAILURE(bt::createFighter(game));
    const QuestBit assignment = static_cast<QuestBit>(119);
    pParty->_questBits.set(assignment);
    ASSERT_NO_FATAL_FAILURE(bt::arrive(game, "d12.blv"));
    constexpr int cellDoor = 12;
    constexpr int cellDoorId = 2;
    constexpr int jailer = 0;
    constexpr ItemId prisonKey = static_cast<ItemId>(621);
    const QuestBit rescued = static_cast<QuestBit>(120);
    const std::array<bt::KillCheck, 1> family = {{{KILL_CHECK_GROUPID, 5}}};
    ASSERT_FALSE(bt::standingMatches(family).empty());
    ASSERT_EQ(pActors[jailer].carriedItemId, prisonKey);
    ASSERT_TRUE(bt::standing(pActors[jailer]));
    const auto door = [=] { return std::ranges::find(pIndoor->doors, cellDoorId, &BLVDoor::doorId)->state; };

    auto rescuedTape = tapes.questBit(rescued);
    auto keyTape = tapes.totalItemCount(prisonKey);
    auto doorTape = tapes.custom([&] { return uCurrentlyLoadedLevelType == LEVEL_INDOOR ? std::optional(door()) : std::nullopt; });
    auto familyTape = tapes.custom([&] { return std::ssize(bt::standingMatches(family)); });
    auto speakerTape = tapes.custom([] { return current_screen_type == SCREEN_NPC_DIALOGUE ? speakingNpcId : 0; });
    auto portraitTape = charTapes.portrait(0);
    auto assignmentTape = tapes.questBit(assignment);
    auto experienceTape = tapes.totalExperience();
    auto reply = tapes.custom([] { return current_npc_text; });
    test.startTaping();
    game.tick();
    const DungeonFaceInput input = useEventFace(game, cellDoor, [] { return pParty->pCharacters[0].portrait == PORTRAIT_NO; });
    ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, jailer));
    ASSERT_NO_FATAL_FAILURE(bt::lootCorpse(game, jailer, prisonKey));
    const auto speaks = [] { return current_screen_type == SCREEN_NPC_DIALOGUE; };
    repeatDungeonFaceInput(game, input);
    for (int frame = 0; frame < 10 && !speaks(); ++frame)
        game.tick(); // The family speaks once the cell event runs.
    if (!speaks()) {
        game.goToGame(); // The jailer's corpse can lie between the party and the cell door.
        useEventFace(game, cellDoor, speaks);
    }
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    for (int frame = 0; frame < 100 && door() != DOOR_CLOSED; ++frame)
        game.tick();
    test.stopTaping();

    EXPECT_EQ(rescuedTape, tape(false, true));
    EXPECT_EQ(keyTape, tape(0, 1));
    EXPECT_EQ(doorTape.front(), std::optional(DOOR_OPEN));
    EXPECT_EQ(doorTape.back(), std::optional(DOOR_CLOSED));
    EXPECT_EQ(familyTape.size(), 1);
    EXPECT_CONTAINS(speakerTape, 285);
    EXPECT_CONTAINS(portraitTape, PORTRAIT_NO);
    EXPECT_EQ(assignmentTape, tape(true, false));
    EXPECT_CONTAINS(experienceTape.adjacentDeltas(), 5000);
    EXPECT_CONTAINS(reply, pNPCTopics.at(935 - 1).pText);
}

GAME_TEST(MM8Round52Bosses, CheeseConnoisseurPaysOnceForTheThreeTempleCheeses) {
    // Asael Fromago in Alvar asks for the three cheeses the temples of Eep keep in their chests. Two of them get the party
    // nothing, all three get it 25000 gold, 20000 experience each and his award, and the topic is gone afterwards.
    namespace bt = bosses_test;
    bt::ScopedNoDamage noDamage; // The temples' monsters fight back.
    ASSERT_NO_FATAL_FAILURE(bt::createFighter(game));
    constexpr int asael = 442;
    constexpr int cheeseTopic = 656;
    constexpr int templeChestEvent = 82;
    constexpr int templeChest = 1;
    const HouseId house = pNPCStats->pNPCData[asael].house;
    const std::array<std::pair<std::string_view, ItemId>, 3> cheeses = {{
        {"d44.blv", static_cast<ItemId>(658)}, {"d45.blv", static_cast<ItemId>(659)}, {"d46.blv", static_cast<ItemId>(660)},
    }};
    const AwardId award = static_cast<AwardId>(42);
    const int members = std::ssize(pParty->pCharacters);

    auto askedTape = tapes.questBit(static_cast<QuestBit>(176));
    auto doneTape = tapes.questBit(static_cast<QuestBit>(179));
    auto goldTape = tapes.gold();
    auto experienceTape = tapes.totalExperience();
    auto cheeseTape = tapes.custom([&] {
        int result = 0;
        for (const auto &[temple, cheese] : cheeses)
            result += pParty->hasItem(cheese);
        return result;
    });
    auto awardTape = tapes.custom([award] { return pParty->pCharacters[0]._achievedAwardsBits.test(award); });
    auto topicTape = tapes.custom([] { return bt::topicSlot(asael, cheeseTopic) >= 0; });
    auto chestTape = tapes.custom([] { return chestWindow(); });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(bt::askTopic(game, "out03.odm", house, asael, cheeseTopic));
    for (const auto &[temple, cheese] : cheeses) {
        SCOPED_TRACE(temple);
        {
            auto &noActors = engine->config->debug.NoActors;
            const bool oldNoActors = noActors.value();
            MM_AT_SCOPE_EXIT(noActors.setValue(oldNoActors));
            if (temple == "d46.blv")
                noActors.setValue(true);
            ASSERT_NO_FATAL_FAILURE(bt::arrive(game, temple));
        }
        ASSERT_NO_FATAL_FAILURE(bt::takeFromChest(game, templeChestEvent, templeChest, cheese));
        if (cheese != cheeses[1].second)
            continue;
        ASSERT_NO_FATAL_FAILURE(bt::askTopic(game, "out03.odm", house, asael, cheeseTopic)); // Two of three.
        ASSERT_EQ(doneTape, tape(false));
        ASSERT_EQ(goldTape, tape(goldTape.front()));
        ASSERT_EQ(experienceTape, tape(experienceTape.front()));
        ASSERT_EQ(cheeseTape, tape(0, 1, 2));
    }
    ASSERT_NO_FATAL_FAILURE(bt::askTopic(game, "out03.odm", house, asael, cheeseTopic));
    test.stopTaping();

    EXPECT_EQ(askedTape, tape(false, true, false));
    EXPECT_EQ(doneTape, tape(false, true));
    EXPECT_EQ(chestTape, tape(-1, 1, -1, 1, -1, 1, -1));
    EXPECT_EQ(cheeseTape, tape(0, 1, 2, 3, 0));
    EXPECT_EQ(goldTape.delta(), 25000);
    EXPECT_EQ(experienceTape.delta(), 20000 * members);
    EXPECT_EQ(awardTape, tape(false, true));
    EXPECT_EQ(topicTape, tape(true, false));
}

GAME_TEST(MM8Round52Bosses, ShadowspireStashAsksForPerceptionThree) {
    // The secret stash in Shadowspire asks for Perception 3 and drops one of five reagents. A hero one rank short finds
    // nothing, and a found stash stays empty.
    createClassProfileHero(game);
    constexpr int stash = 494;
    const QuestBit found = static_cast<QuestBit>(281);
    constexpr std::array<int, 5> reagents = {200, 205, 210, 215, 220};
    Character &hero = pParty->pCharacters[0];
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    for (Actor &actor : pActors)
        actor.aiState = Removed; // No monster or townsperson walks between the party and the stash.
    const auto decoration = std::ranges::find(pLevelDecorations, stash, &LevelDecoration::uEventID);
    ASSERT_NE(decoration, pLevelDecorations.end());
    const int index = decoration - pLevelDecorations.begin();

    auto rewardTape = tapes.custom([=] {
        return std::ranges::count_if(pSpriteObjects, [=](const SpriteObject &object) {
            return object.uObjectDescID != 0 && std::ranges::contains(reagents, std::to_underlying(object.containing_item.itemId));
        });
    });
    auto bitTape = tapes.questBit(found);
    test.startTaping();
    game.tick();
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(2, MASTERY_NOVICE));
    clickDecoration(game, index);
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(3, MASTERY_NOVICE));
    clickDecoration(game, index);
    clickDecoration(game, index);
    test.stopTaping();

    EXPECT_EQ(rewardTape.size(), 2);
    EXPECT_EQ(rewardTape.delta(), 1);
    EXPECT_EQ(bitTape, tape(false, true));
}

GAME_TEST(MM8EarnedPromotions, TrollEarnsWarTrollAfterFindingTheHome) {
    // Leaving the home with lizards alive keeps the reward hidden.
    namespace bt = bosses_test;
    namespace tt = troll_test;
    bt::ScopedNoDamage noDamage;
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_TROLL));
    auto clazz = charTapes.clazz(0);
    auto experience = charTapes.experience(0);
    auto active = tapes.questBit(tt::activeQuest);
    auto found = tapes.questBit(tt::visibleQuest);
    auto award = tapes.custom([] { return pParty->pCharacters[0]._achievedAwardsBits.test(tt::promotedAward); });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(tt::enterHouse(game));
    ASSERT_EQ(pNPCStats->pNPCData[tt::initialNpc].dialogue_1_evt_id, 35u);
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    EXPECT_TRUE(active.back());
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(bt::arrive(game, "out07.odm"));
    useDungeonFace(game, 504);
    game.pressGuiButton("Transition_Yes");
    finishDungeonTransition(game, pMapTable->GetMapInfo("d43.blv"));
    EXPECT_FALSE(found.back());
    const auto lizards = bt::standingMatches(bt::monsters({88, 89, 90}));
    ASSERT_FALSE(lizards.empty());
    for (int lizard : lizards)
        ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, lizard));
    std::optional<DungeonFaceInput> exit;
    ASSERT_NO_FATAL_FAILURE(bt::walkOut(game, 501, exit));
    ASSERT_TRUE(found.back());
    ASSERT_NO_FATAL_FAILURE(tt::enterHouse(game));
    const int64_t before = experience.back();
    ASSERT_NO_FATAL_FAILURE(tt::choose(game, tt::initialEvent));
    test.stopTaping();

    EXPECT_EQ(clazz, tape(CLASS_MM8_TROLL, CLASS_MM8_WAR_TROLL));
    EXPECT_EQ(active, tape(false, true, false));
    EXPECT_EQ(found, tape(false, true));
    EXPECT_EQ(award, tape(false, true));
    EXPECT_EQ(experience.back() - before, 35000);
}

GAME_TEST(MM8CampaignOptional, UnicornKingDropsTheKeyThatOpensTheVaultOfTime) {
    // The Unicorn King's corpse gives Emperor Thorn's Key, which opens the Vault of Time and is spent there.
    namespace bt = bosses_test;
    bt::ScopedNoDamage noDamage;
    ASSERT_NO_FATAL_FAILURE(bt::createFighter(game));
    for (int bit = 186; bit <= 194; ++bit)
        pParty->_questBits.set(static_cast<QuestBit>(bit));
    pParty->playing_time = Time::fromDays(5 * 28 + 23) + Duration::fromHours(10); // Midsummer morning.
    const MapId woods = pMapTable->GetMapInfo("out07.odm");
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    game.teleportTo(woods, Vec3f(-20346, 480, 187), 0); // The Ancient Troll Home's outdoor arrival.
    game.goToGame();
    const int king = bt::namedBoss(7);
    for (Actor &actor : pActors)
        if (actor.id != king)
            actor.aiState = Removed;
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(10, MASTERY_GRANDMASTER));

    constexpr ItemId key = static_cast<ItemId>(661);
    constexpr ItemId vaultReward = static_cast<ItemId>(504);
    auto map = tapes.map();
    auto state = tapes.custom([=]() -> std::optional<AIState> {
        if (engine->_currentLoadedMapId == woods)
            return pActors[king].aiState;
        return std::nullopt;
    });
    auto carrier = tapes.custom([=]() -> std::optional<ItemId> {
        if (engine->_currentLoadedMapId == woods)
            return pActors[king].carriedItemId;
        return std::nullopt;
    });
    auto experience = tapes.totalExperience();
    auto looted = tapes.questBit(static_cast<QuestBit>(195));
    auto keys = tapes.totalItemCount(key);
    auto chest = tapes.custom([] { return chestWindow(); });
    auto reward = tapes.totalItemCount(vaultReward);
    test.startTaping();
    game.tick();
    ASSERT_TRUE(bt::standing(pActors[king]));
    ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, king));
    ASSERT_EQ(state.back(), Dead);
    EXPECT_EQ(keys, tape(0));
    EXPECT_EQ(looted, tape(false));
    ASSERT_NO_FATAL_FAILURE(bt::lootCorpse(game, king, key));
    ASSERT_EQ(keys, tape(0, 1));

    ASSERT_NO_FATAL_FAILURE(bt::arrive(game, "out02.odm"));
    useEventFace(game, 100, [] { return chestWindow() == 19; });
    ASSERT_NO_FATAL_FAILURE(bt::takeVisibleChestItem(game, 19, vaultReward));
    test.stopTaping();

    EXPECT_EQ(map, tape(woods, ravenshore));
    EXPECT_CONTAINS(state, std::optional(Dead));
    EXPECT_CONTAINS(state, std::optional(Removed));
    EXPECT_EQ(carrier, tape<std::optional<ItemId>>(key, ITEM_NULL, std::nullopt));
    EXPECT_GT(experience.delta(), 0);
    EXPECT_EQ(looted, tape(false, true));
    EXPECT_EQ(keys, tape(0, 1, 0));
    EXPECT_EQ(chest, tape(-1, 19, -1));
    EXPECT_EQ(reward, tape(0, 1));
}

GAME_TEST(MM8CampaignOptional, SixPirateChestsCanFinishTheTreasureQuestForOneReward) {
    // Each pirate chest in Ravage Roaming completes the search and the Regna contact pays experience once.
    namespace bt = bosses_test;
    bt::ScopedNoDamage noDamage;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    constexpr int npc = 278;
    constexpr int event = 249;
    constexpr QuestBit asked = static_cast<QuestBit>(236);
    constexpr QuestBit found = static_cast<QuestBit>(168);
    constexpr ItemId treasure = static_cast<ItemId>(503);
    const HouseId house = pNPCStats->pNPCData[npc].house;

    auto request = tapes.questBit(asked);
    auto experience = tapes.totalExperience();
    auto gold = tapes.gold();
    auto reply = tapes.custom([] { return current_npc_text; });
    auto topic = tapes.custom([] { return bt::topicSlot(npc, event); });
    auto offered = tapes.custom([] {
        return current_screen_type == SCREEN_HOUSE && pDialogueWindow && currentHouseNpc >= 0 &&
            currentHouseNpc < std::ssize(houseNpcs) && houseNpcs[currentHouseNpc].npc == &pNPCStats->pNPCData[npc] &&
            std::ranges::any_of(pDialogueWindow->vButtons, [](const GUIButton *button) {
                return button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
            });
    });
    auto owned = tapes.totalItemCount(treasure);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(bt::askTopic(game, "out13.odm", house, npc, event));
    ASSERT_EQ(request, tape(false, true));
    EXPECT_CONTAINS(reply, pNPCTopics.at(690 - 1).pText);
    EXPECT_EQ(experience.size(), 1u);
    test.stopTaping();

    {
        auto &noActors = engine->config->debug.NoActors;
        const bool previous = noActors.value();
        MM_AT_SCOPE_EXIT(noActors.setValue(previous));
        noActors.setValue(true);
        ASSERT_NO_FATAL_FAILURE(bt::arrive(game, "out08.odm"));
    }
    for (int chest = 10; chest <= 15; ++chest) {
        SCOPED_TRACE(chest);
        pParty->_questBits.reset(found); // Each of the six chests must independently finish the search.
        auto discovered = tapes.questBit(found);
        auto opened = tapes.custom([] { return chestWindow(); });
        test.startTaping();
        game.tick();
        clickEventFace(game, 81 + chest);
        ASSERT_EQ(opened.back(), chest);
        if (chest == 10) {
            ASSERT_NO_FATAL_FAILURE(bt::takeVisibleChestItem(game, chest, treasure));
        } else {
            ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        }
        test.stopTaping();
        EXPECT_EQ(discovered, tape(false, true));
        EXPECT_EQ(opened, tape(-1, chest, -1));
    }

    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(bt::askTopic(game, "out13.odm", house, npc, event));
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out13.odm", house));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
    test.stopTaping();
    EXPECT_EQ(request, tape(false, true, false));
    EXPECT_EQ(topic, tape(0, -1));
    EXPECT_EQ(experience.delta(), 15500);
    EXPECT_EQ(gold.size(), 1u);
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_CONTAINS(reply, pNPCTopics.at(694 - 1).pText);
    EXPECT_CONTAINS(offered, true);
    EXPECT_FALSE(offered.back());
}

GAME_TEST(MM8CampaignOptional, NamedDenFortressAndLairDefendersPayExperienceAndThePartyCanClaimTheFixedHoard) {
    // The named defenders award combat experience and the fortress and Yaardrake also have fixed chest rewards.
    namespace bt = bosses_test;
    struct Encounter {
        std::string_view map;
        int name;
        int experience;
        int chestEvent = 0;
        int chest = -1;
        ItemId item = ITEM_NULL;
    };
    constexpr std::array encounters = {
        Encounter{"d08.blv", 11, 375},
        Encounter{"d25.blv", 12, 3000, 82, 1, static_cast<ItemId>(605)},
        Encounter{"d47.blv", 108, 13000},
        Encounter{"d48.blv", 109, 12000},
        Encounter{"d49.blv", 107, 13000, 81, 0, static_cast<ItemId>(542)},
    };
    bt::ScopedNoDamage noDamage;
    ASSERT_NO_FATAL_FAILURE(bt::createFighter(game));
    pParty->pCharacters[0].setSkillValue(SKILL_LEARNING, {});
    pParty->pCharacters[0].setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    for (const Encounter &encounter : encounters) {
        SCOPED_TRACE(encounter.map);
        ASSERT_NO_FATAL_FAILURE(bt::arrive(game, encounter.map));
        const int boss = bt::namedBoss(encounter.name);
        for (Actor &actor : pActors)
            if (actor.id != boss)
                actor.aiState = Removed;
        auto hp = actorTapes.hp(boss);
        auto state = actorTapes.aiState(boss);
        auto experience = tapes.totalExperience();
        auto recovery = charTapes.isRecovering(0);
        auto chest = tapes.custom([] { return chestWindow(); });
        auto treasure = tapes.custom([&] {
            return encounter.item == ITEM_NULL ? 0 : static_cast<int>(std::ranges::distance(pParty->pCharacters[0].inventory.entries(encounter.item)));
        });
        test.startTaping();
        game.tick();
        ASSERT_TRUE(bt::standing(pActors[boss]));
        ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, boss));
        if (encounter.chestEvent) {
            useEventFace(game, encounter.chestEvent, [&] { return chestWindow() == encounter.chest; });
            ASSERT_NO_FATAL_FAILURE(bt::takeVisibleChestItem(game, encounter.chest, encounter.item));
        }
        test.stopTaping();

        EXPECT_GT(hp.front(), 1);
        EXPECT_LE(hp.back(), 0);
        EXPECT_EQ(state.back(), Dead);
        EXPECT_CONTAINS(recovery, true);
        EXPECT_EQ(experience.delta(), encounter.experience);
        EXPECT_EQ(chest, encounter.chestEvent ? tape(-1, encounter.chest, -1) : tape(-1));
        EXPECT_EQ(treasure, encounter.chestEvent ? tape(0, 1) : tape(0));
    }
}

GAME_TEST(MM8CampaignOptional, DysonOpensTheTempleOfTheSunSecretDoorDuringTheAssignment) {
    // The Temple of the Sun's secret switch opens door one during the Transformer assignment with Dyson present.
    namespace bt = bosses_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    constexpr QuestBit assignment = static_cast<QuestBit>(28);
    constexpr size_t dyson = 34;
    pParty->_questBits.set(assignment);
    pack_test::setOrder(std::array<size_t, 2>{0, dyson}, 0);
    {
        auto &noActors = engine->config->debug.NoActors;
        const bool previous = noActors.value();
        MM_AT_SCOPE_EXIT(noActors.setValue(previous));
        noActors.setValue(true);
        ASSERT_NO_FATAL_FAILURE(bt::arrive(game, "d22.blv"));
    }

    auto door = tapes.doorState(1);
    auto quest = tapes.questBit(assignment);
    auto companion = tapes.custom([] { return pParty->pCharacters.activeIndexForRoster(dyson).has_value(); });
    test.startTaping();
    game.tick();
    useEventFace(game, 452, [&] { return door.back() != DOOR_CLOSED; });
    test.stopTaping();

    EXPECT_EQ(door, tape(DOOR_CLOSED, DOOR_OPENING));
    EXPECT_EQ(quest, tape(true));
    EXPECT_EQ(companion, tape(true));
}

GAME_TEST(MM8CampaignOptional, HuntAndRescueQuestGiversPayOnceForTheCompletedAssignments) {
    // The four hunt rewards and the fortress rescue reward pay once and retire the original offer.
    namespace bt = bosses_test;
    struct HandIn {
        std::string_view map;
        int doorEvent;
        int npc;
        int topic;
        unsigned int followup;
        int quest;
        int cleared;
        int secondClear;
        int alliance;
        int gold;
        int experience;
        int award;
        int reply;
    };
    constexpr std::array handIns = {
        HandIn{"out02.odm", 461, 91, 186, 0, 139, 140, 141, 0, 2500, 7500, 60, 753},
        HandIn{"out03.odm", 73, 123, 198, 200, 129, 130, 131, 0, 5000, 10000, 53, 645},
        HandIn{"out05.odm", 19, 240, 219, 220, 154, 155, 156, 22, 2500, 20000, 62, 772},
        HandIn{"d17.blv", 131, 273, 221, 222, 157, 158, 159, 21, 2500, 20000, 63, 773},
        HandIn{"d07.blv", 201, 4, 187, 0, 120, 120, 0, 0, 10000, 15000, 56, 755},
    };
    bt::ScopedNoDamage noDamage;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    for (const HandIn &row : handIns) {
        SCOPED_TRACE(row.topic);
        const HouseId house = pNPCStats->pNPCData[row.npc].house;
        const auto enterContact = [&] {
            if (row.map.ends_with(".blv")) {
                ASSERT_NO_FATAL_FAILURE(bt::arrive(game, row.map));
                useEventFace(game, row.doorEvent, [house] {
                    return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
                });
            } else {
                ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, row.map, house, row.doorEvent));
            }
            ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, row.npc));
        };
        if (row.alliance) {
            pParty->_questBits.reset(static_cast<QuestBit>(row.alliance == 21 ? 22 : 21));
            pParty->_questBits.set(static_cast<QuestBit>(row.alliance));
        }
        if (row.topic == 186) {
            ASSERT_NO_FATAL_FAILURE(enterContact());
            ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
            ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        } else {
            pParty->_questBits.set(static_cast<QuestBit>(row.quest));
        }
        pParty->_questBits.set(static_cast<QuestBit>(row.cleared));
        if (row.secondClear)
            pParty->_questBits.set(static_cast<QuestBit>(row.secondClear));
        auto active = tapes.questBit(static_cast<QuestBit>(row.quest));
        auto cleared = tapes.questBit(static_cast<QuestBit>(row.cleared));
        auto gold = tapes.gold();
        auto experience = tapes.totalExperience();
        auto award = tapes.custom([&] { return pParty->pCharacters[0]._achievedAwardsBits.test(static_cast<AwardId>(row.award)); });
        auto reply = tapes.custom([] { return current_npc_text; });
        auto topic = tapes.custom([&] {
            const NPCData &owner = pNPCStats->pNPCData[row.npc];
            return row.topic == 187 ? owner.dialogue_3_evt_id : owner.dialogue_1_evt_id;
        });
        test.startTaping();
        game.tick();

        ASSERT_NO_FATAL_FAILURE(enterContact());
        const int slot = bt::topicSlot(row.npc, row.topic);
        ASSERT_GE(slot, 0);
        ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot)));
        ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        ASSERT_NO_FATAL_FAILURE(enterContact());
        ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
        test.stopTaping();

        EXPECT_EQ(active, tape(true, false));
        EXPECT_EQ(cleared, row.cleared == row.quest ? tape(true, false) : tape(true));
        EXPECT_EQ(gold.delta(), row.gold);
        EXPECT_EQ(experience.delta(), row.experience);
        EXPECT_EQ(award, tape(false, true));
        EXPECT_EQ(topic, tape(static_cast<unsigned int>(row.topic), row.followup));
        EXPECT_CONTAINS(reply, pNPCTopics.at(row.reply - 1).pText);
    }
}

GAME_TEST(MM8EarnedPromotions, DragonEarnsGreatWyrmFromTheSlayerCampClearAndCorpseLoot) {
    // The camp timer and the leader's carried item are separate reward prerequisites.
    namespace bt = bosses_test;
    namespace dt = dragon_test;
    bt::ScopedNoDamage noDamage;
    ASSERT_NO_FATAL_FAILURE(bt::createFighter(game));
    constexpr auto site = dt::Site::MAIN_CAVE;
    constexpr size_t dragon = 8;
    auto item = tapes.totalItemCount(dt::questItem);
    auto active = tapes.questBit(dt::activeQuest);
    auto cleared = tapes.questBit(dt::visibleQuest);
    auto clazz = tapes.custom([=]() -> std::optional<Class> {
        if (const auto slot = pParty->pCharacters.activeIndexForRoster(dragon))
            return pParty->pCharacters[*slot].classType;
        return std::nullopt;
    });
    auto experience = tapes.custom([=] { return pParty->pCharacters.rosterAt(dragon).experience; });
    auto award = tapes.custom([=] { return pParty->pCharacters.rosterAt(dragon)._achievedAwardsBits.test(dt::promotedAward); });
    auto recruited = tapes.custom([=] { return pParty->pCharacters.activeIndexForRoster(dragon).has_value(); });
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(dt::enterHouse(game, site));
    ASSERT_EQ(pNPCStats->pNPCData[dt::mainNpc].dialogue_2_evt_id, 60u);
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_2));
    EXPECT_TRUE(active.back());
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(bt::arrive(game, "out05.odm"));
    game.tick();
    const std::array<bt::KillCheck, 1> slayerCamp = {{{KILL_CHECK_GROUPID, 24}}};
    const auto targets = bt::standingMatches(slayerCamp);
    const auto carrier = std::ranges::find_if(targets, [](int id) { return pActors[id].carriedItemId == dt::questItem; });
    ASSERT_NE(carrier, targets.end());
    for (int target : targets)
        if (target != *carrier)
            ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, target));
    ASSERT_NO_FATAL_FAILURE(bt::strikeDown(game, *carrier));
    ASSERT_NO_FATAL_FAILURE(bt::lootCorpse(game, *carrier, dt::questItem));
    const int frames = bt::timerFrames(engine->_localEventMap.function(131));
    for (int frame = 0; frame < frames + 20 && !cleared.back(); ++frame)
        game.tick();
    ASSERT_TRUE(cleared.back());

    ASSERT_NO_FATAL_FAILURE(bt::arrive(game, "d17.blv"));
    useEventFace(game, 132, [] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == static_cast<HouseId>(351);
    });
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 457));
    ASSERT_EQ(pNPCStats->pNPCData[457].dialogue_1_evt_id, 608u);
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(journey_test::topic(game, DIALOGUE_MM8_RECRUIT_JOIN));
    ASSERT_TRUE(recruited.back());
    ASSERT_EQ(clazz.back(), CLASS_MM8_DRAGON);
    ASSERT_NO_FATAL_FAILURE(journey_test::closeToGame(game));
    ASSERT_NO_FATAL_FAILURE(dt::enterHouse(game, site));
    const int64_t before = experience.back();
    ASSERT_NO_FATAL_FAILURE(dt::choose(game, site, dt::initialEvent));
    test.stopTaping();

    EXPECT_EQ(clazz, tape<std::optional<Class>>(std::nullopt, CLASS_MM8_DRAGON, CLASS_MM8_GREAT_WYRM));
    EXPECT_EQ(active, tape(false, true, false));
    EXPECT_EQ(cleared, tape(false, true));
    EXPECT_EQ(recruited, tape(false, true));
    EXPECT_EQ(award, tape(false, true));
    EXPECT_EQ(item, tape(0, 1, 0));
    EXPECT_EQ(experience.back() - before, 35000);
}
