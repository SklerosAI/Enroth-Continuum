#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

namespace encounter_journey {
struct Birth {
    size_t actor;
    MonsterId nativeKind;
    unsigned group;
    int name;
    int sector;
    Vec3f initial, current;
    AIState state;
    friend bool operator==(const Birth &, const Birth &) = default;
};

void PrintTo(const Birth &birth, std::ostream *stream) {
    *stream << fmt::format("actor{} kind{} group{} name{} sector{} initial({},{},{}) current({},{},{}) state{}",
        birth.actor, std::to_underlying(birth.nativeKind), birth.group, birth.name, birth.sector,
        birth.initial.x, birth.initial.y, birth.initial.z, birth.current.x, birth.current.y, birth.current.z,
        std::to_underlying(birth.state));
}

class AngleRandom final : public RandomEngine {
 public:
    std::vector<int> requests;
    int floatCalls = 0;
    float randomFloat() override { ++floatCalls; return 0; }
    int random(int hi) override { requests.push_back(hi); return 0; }
    int peek(int) const override { return 0; }
    void seed(int) override {}
};

struct Source {
    int step, slot, group, monster;
    Vec3f operand, nativeBirth;
};

// Independent original opcode19 reader and native actor WORD stores. Ordinary ring checks retain full32 operands.
const std::array<Source, 16> siege = {{
    {7, 2, 10, 182, {776, -66192, 0}, {776, -656, 0}},
    {8, 2, 10, 182, {0, -5608, 0}, {0, -5608, 0}},
    {9, 2, 10, 182, {-656, -5696, 23}, {-656, -5696, 23}},
    {10, 2, 10, 182, {-1280, -5720, 0}, {-1280, -5720, 0}},
    {12, 2, 11, 182, {-2744, 4864, 176}, {-2744, 4864, 176}},
    {13, 2, 11, 182, {-2984, 4208, 561}, {-2984, 4208, 561}},
    {14, 2, 11, 182, {-3624, 4280, 400}, {-3624, 4280, 400}},
    {15, 2, 11, 182, {-3504, 4992, 74}, {-3504, 4992, 74}},
    {17, 1, 12, 5, {5208, -736, 46}, {5208, -736, 46}},
    {18, 1, 12, 5, {3120, 800, 226}, {3120, 800, 226}},
    {19, 1, 12, 5, {3480, -2656, 88}, {3480, -2656, 88}},
    {20, 1, 12, 5, {2080, -2248, 539}, {2080, -2248, 539}},
    {22, 1, 13, 5, {-896, 55504, 384}, {-896, -10032, 384}},
    {23, 1, 13, 5, {-104, 5328, 384}, {-104, 5328, 384}},
    {24, 1, 13, 5, {-880, 4464, 510}, {-880, 4464, 510}},
    {25, 1, 13, 5, {-1256, 5296, 241}, {-1256, 5296, 241}},
}};

static std::vector<std::string> retainedOwners(const MM8PartyRecord &backing) {
    const auto &resources = engine->_mm8SessionResources->view();
    std::vector<std::string> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
        auto record = backing.character(roster);
        captureMM8CharacterProgression(body, record, &record);
        captureMM8CharacterFlags(body, record, &record);
        captureMM8CharacterAttributes(body, record, &record);
        captureMM8CharacterConditions(body, record, &record);
        captureMM8CharacterAppearance(body, record, resources.portraits, &record);
        captureMM8CharacterRecovery(body, record, &record);
        captureMM8CharacterResistances(body, record, &record);
        replaceMM8CharacterBuffs(captureMM8CharacterBuffs(body), &record);
        replaceMM8CharacterUsage(captureMM8CharacterUsage(body), &record);
        MM8BeaconPreviews previews;
        previews.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        previews.characterIdentity = binding.instanceId;
        for (int slot = 0; slot < 5; ++slot)
            if (body.vBeacons[slot])
                previews.images[slot] = body.vBeacons[slot]->image;
        captureMM8CharacterBeacons(body, record, resources.beacons, previews, &record);
        captureMM8Inventory(body.inventory, record, resources.inventory, &record);
        // Live portrait/talk animation is deliberately excluded from this retained-body comparison.
        std::string value = fmt::format("{}:{}:{}:{}:{}:", binding.instanceId, binding.definitionId,
            binding.definitionVersion, binding.rosterIndex, pParty->pCharacters.mm8FirstHirePaid(roster));
        value.append(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
        result.push_back(std::move(value));
    }
    return result;
}


std::vector<Birth> births(MapId map, size_t first) {
    std::vector<Birth> result;
    if (engine->_currentLoadedMapId == map) {
        for (size_t actor = first; actor < pActors.size(); ++actor) {
            const Actor &body = pActors[actor];
            result.push_back({actor, body.monsterInfo.id, body.group, body.uniqueNameIndex,
                body.sectorId, body.initialPosition, body.pos, body.aiState});
        }
    }
    return result;
}

std::vector<std::array<int64_t, 10>> operands(int event, const std::vector<int> &steps) {
    std::vector<std::array<int64_t, 10>> result;
    for (int step : steps) {
        const auto &source = engine->_localEventMap.instruction(event, step);
        const auto &m = source.data.monster_descr;
        result.push_back({step, std::to_underlying(source.opcode), m.type, m.level, m.count, m.x, m.y, m.z, m.group, m.name_id});
    }
    return result;
}

std::array<int64_t, 7> resources() {
    return {pParty->GetGold(), pParty->GetBankGold(), pParty->GetFood(), pParty->uFine,
        pParty->uNumPrisonTerms, pParty->uNumDeaths, pParty->uNumBountiesCollected};
}

std::vector<size_t> occupied() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

void pointAtTempleSource(EngineController &game) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d05.blv"));
    ASSERT_GT(pIndoor->faces.size(), 2551);
    const auto &face = pIndoor->faces[2551];
    ASSERT_EQ(face.eventId, 23);
    ASSERT_TRUE(face.Clickable());
    ASSERT_FALSE(face.attributes & FACE_EVENT_IS_HINT);
    ASSERT_TRUE(engine->_localEventMap.isInteractive(23));
    const Vec3f center = face.boundingBox.center();
    ASSERT_GT(face.facePlane.normal.xy().length(), 0.5f);
    const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
    float bottom = center.z;
    for (int vertex : face.vertexIds)
        bottom = std::min(bottom, pIndoor->vertices[vertex].z);
    for (int side : {1, -1}) {
        Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, bottom + 1);
        int sector = pIndoor->GetSector(stand), floorFace = -1;
        const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floorFace);
        if (!sector || floorFace < 0 || floor == -30000)
            continue;
        stand.z = floor + 1;
        const Vec2f delta = center.xy() - stand.xy();
        const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
        const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
            180 / std::numbers::pi), -40, 40);
        for (int pitch : {aim, 0, -20, 20}) {
            pParty->velocity = Vec3f();
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
            pParty->velocity = Vec3f();
            try {
                game.pointMouseAtFace(2551);
                return;
            } catch (const Exception &) {
                // Find a visible original source face without dispatching a replacement event during placement.
            }
        }
    }
    FAIL() << "No visible original d05 event23 face";
}

void validateSiegeSource() {
    const auto &header = engine->_localEventMap.instruction(463, 0);
    ASSERT_EQ(header.opcode, EVENT_OnTimer);
    ASSERT_EQ(header.data.timer_descr.alt_halfmin_interval, 20);
    ASSERT_FALSE(header.data.timer_descr.is_yearly);
    ASSERT_FALSE(header.data.timer_descr.is_monthly);
    ASSERT_FALSE(header.data.timer_descr.is_weekly);
    const auto &quest = engine->_localEventMap.instruction(463, 1);
    ASSERT_EQ(quest.opcode, EVENT_Compare);
    ASSERT_EQ(quest.data.variable_descr.type, VAR_QBits_QuestsDone);
    ASSERT_EQ(quest.data.variable_descr.value, 6);
    ASSERT_EQ(quest.target_step, 26);
    for (int group = 10; group <= 13; ++group) {
        const auto &gate = engine->_localEventMap.instruction(463, group - 8);
        ASSERT_EQ(gate.opcode, EVENT_IsActorKilled);
        ASSERT_EQ(gate.data.actor_descr.policy, KILL_CHECK_GROUPID);
        ASSERT_EQ(gate.data.actor_descr.param, group);
        ASSERT_EQ(gate.data.actor_descr.num, 0);
        ASSERT_EQ(gate.data.actor_descr.invisible_as_dead, 1);
        ASSERT_EQ(gate.target_step, 7 + (group - 10) * 5);
    }
    const auto &coincident = engine->_localEventMap.instruction(479, 1);
    ASSERT_EQ(coincident.opcode, EVENT_RandomGoTo);
    ASSERT_EQ(coincident.data.random_goto_descr.random_goto_len, 6);
    for (int branch = 0; branch < 6; ++branch)
        ASSERT_EQ(coincident.data.random_goto_descr.random_goto[branch], 2 + 2 * branch);
    for (const Source &source : siege) {
        const auto &ir = engine->_localEventMap.instruction(463, source.step);
        ASSERT_EQ(ir.opcode, EVENT_SummonMonsters);
        const auto &m = ir.data.monster_descr;
        ASSERT_EQ(m.type, source.slot);
        ASSERT_EQ(m.level, 2);
        ASSERT_EQ(m.count, 3);
        ASSERT_EQ(Vec3f(m.x, m.y, m.z), source.operand);
        ASSERT_EQ(m.group, source.group);
        ASSERT_EQ(m.name_id, 0);
    }
}
} // namespace encounter_journey

GAME_TEST(MM8EncounterJourney, OriginalTempleClickAndJointSiegeTimerPublishNativeBirthFieldsAndConserveRetainedOwnersFromOneGame) {
    namespace e = encounter_journey;
    const bool oldNoActors = engine->config->debug.NoActors.value();
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    const bool oldPaused = gameTimer->isPaused();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldNoActors); engine->config->debug.NoDamage.setValue(oldNoDamage);
        gameTimer->setPaused(oldPaused); engineFlags &= ~ENGINE_SKIP_NEXT_WORLD_UPDATE);
    engine->config->debug.NoActors.setValue(true); // Suppress earlier native timer spawns during declared greeting and placement setup.
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50);
    ASSERT_EQ(engine->config->gameplay.MaxActors.value(), 500);
    ASSERT_EQ(engine->config->gameplay.SpawnCountMultiplier.value(), 1);
    ASSERT_TRUE(engine->config->gameplay.FixMapTimers.value());
    const MapId island = pMapTable->GetMapInfo("out01.odm"), temple = pMapTable->GetMapInfo("d05.blv");
    const Vec3f originalIslandPosition = pParty->pos;
    const int originalIslandYaw = pParty->_viewYaw;
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, temple));
    gameTimer->setPaused(true);
    ASSERT_NO_FATAL_FAILURE(e::pointAtTempleSource(game));
    ASSERT_FALSE(GetAlertStatus());
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_TRUE(pParty->activeCharacter().CanAct());
    ASSERT_EQ(engine->_persistentVariables.mapVars[20], 0);
    ASSERT_EQ(pIndoor->GetSector(Vec3f(8000, 640, -640)), 23);
    ASSERT_EQ(pIndoor->GetSector(Vec3f(8064, 640, -640)), 23);
    ASSERT_EQ(BLV_GetFloorLevel(Vec3f(8064, 640, -640), 23), -640);
    ASSERT_LT(pActors.size() + 1, 500);
    ASSERT_EQ(pMonsterStats->FindMonsterByInternalName(pMapTable->pInfos[temple].encounter1MonsterInternalName + " C"),
        static_cast<MonsterId>(96));
    const auto backing = [&] {
        if (const auto packet = retainMM8SessionPacket(*pParty))
            return MM8PartyRecord(packet->read("party.bin"));
        return retainMM8NewSessionBacking(*pParty);
    }();
    e::AngleRandom random;
    {
        const size_t first = pActors.size();
        const std::vector<std::array<int64_t, 10>> expectedSource = {{1, 19, 1, 3, 1, 8000, 640, -640, 0, 0}};
        auto source = tapes.custom([temple] {
            return engine->_currentLoadedMapId == temple ? e::operands(23, {1}) : std::vector<std::array<int64_t, 10>>{};
        });
        auto born = tapes.custom([temple, first] { return e::births(temple, first); });
        auto owners = tapes.custom([backing] { return e::retainedOwners(backing); });
        auto resources = tapes.custom(e::resources);
        auto order = tapes.custom(e::occupied);
        auto held = tapes.custom([] { return ore_test::nativeItem(pParty->pPickedItem); });
        auto gate = tapes.custom([] { return engine->_persistentVariables.mapVars[20]; });
        auto rng = tapes.custom([&random] { return random.requests; });
        auto map = tapes.map();
        auto clock = tapes.time();
        engine->config->debug.NoActors.setValue(false);
        ScopedRollback<RandomEngine *> restoreRng(&grng, &random);
        test.startTaping();
        game.tick();
        ASSERT_EQ(born, tape(std::vector<e::Birth>{}));
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE; // Observe original birth before unrelated first-frame AI.
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        test.stopTaping();
        const std::vector<e::Birth> expected = {{first, static_cast<MonsterId>(96), 0, 0, 23,
            Vec3f(8000, 640, -640), Vec3f(8000, 640, -640), Standing}};
        EXPECT_EQ(born, tape(std::vector<e::Birth>{}, expected));
        EXPECT_EQ(source, tape(expectedSource));
        EXPECT_EQ(gate, tape(uint8_t(0), uint8_t(1)));
        EXPECT_EQ(rng, tape(std::vector<int>{}, std::vector<int>{2048}));
        EXPECT_EQ(random.floatCalls, 0);
        EXPECT_EQ(owners, tape(owners.front()));
        EXPECT_EQ(resources, tape(resources.front()));
        EXPECT_EQ(order, tape(order.front()));
        EXPECT_EQ(held, tape(held.front()));
        EXPECT_EQ(map, tape(temple));
        EXPECT_EQ(clock, tape(clock.front()));
    }
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(island, originalIslandPosition, originalIslandYaw); // Declared return placement at the actual earlier island position.
    game.goToGame();
    gameTimer->setPaused(true);
    ASSERT_EQ(engine->_currentLoadedMapId, island);
    const Time loadedAt = pParty->GetPlayingTime();
    ASSERT_NO_FATAL_FAILURE(e::validateSiegeSource());
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(6)]);
    ASSERT_FALSE(GetAlertStatus());
    for (int group = 10; group <= 13; ++group)
        ASSERT_TRUE(std::ranges::none_of(pActors, [group](const Actor &actor) { return actor.group == group; }));
    ASSERT_LT(pActors.size() + 48, 500); // Enough native capacity for every admitted fixed-tier outdoor request.
    ASSERT_EQ(pMonsterStats->FindMonsterByInternalName(pMapTable->pInfos[island].encounter1MonsterInternalName + " B"),
        static_cast<MonsterId>(5));
    ASSERT_EQ(pMonsterStats->FindMonsterByInternalName(pMapTable->pInfos[island].encounter2MonsterInternalName + " B"),
        static_cast<MonsterId>(182));
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_TRUE(pParty->activeCharacter().CanAct());
    const size_t first = pActors.size();
    std::vector<e::Birth> expected;
    std::vector<std::array<int64_t, 10>> expectedSource;
    std::vector<int> steps;
    for (const auto &s : e::siege) {
        steps.push_back(s.step);
        expectedSource.push_back({s.step, 19, s.slot, 2, 3, static_cast<int>(s.operand.x), static_cast<int>(s.operand.y),
            static_cast<int>(s.operand.z), s.group, 0});
        for (int count = 0; count < 3; ++count)
            expected.push_back({first + expected.size(), static_cast<MonsterId>(s.monster), static_cast<unsigned>(s.group),
                0, 0, s.nativeBirth, s.nativeBirth, Standing});
    }
    random.requests.clear();
    random.floatCalls = 0;
    pParty->playing_time = loadedAt + Duration::fromMinutes(10); // Declared clock prerequisite for the untouched original periodic bank.
    auto source = tapes.custom([steps] { return e::operands(463, steps); });
    auto born = tapes.custom([island, first] { return e::births(island, first); });
    auto owners = tapes.custom([backing] { return e::retainedOwners(backing); });
    auto resources = tapes.custom(e::resources);
    auto order = tapes.custom(e::occupied);
    auto held = tapes.custom([] { return ore_test::nativeItem(pParty->pPickedItem); });
    auto quest = tapes.questBit(static_cast<QuestBit>(6));
    auto rng = tapes.custom([&random] { return random.requests; });
    auto map = tapes.map();
    auto clock = tapes.time();
    engine->config->debug.NoActors.setValue(false);
    ScopedRollback<RandomEngine *> restoreRng(&grng, &random);
    test.startTaping();
    game.tick(); // Paused baseline precedes ordinary timer execution.
    ASSERT_EQ(born, tape(std::vector<e::Birth>{}));
    gameTimer->setPaused(false);
    for (int frame = 0; frame < 40 && pActors.size() == first; ++frame) {
        // onTimer runs normally before this flag skips unrelated AI and physics, preserving a passive birth observation.
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        game.tick();
    }
    gameTimer->setPaused(true);
    test.stopTaping();
    EXPECT_EQ(born, tape(std::vector<e::Birth>{}, expected));
    const auto published = e::births(island, first);
    ASSERT_EQ(published.size(), expected.size());
    for (size_t index : {0u, 1u, 2u, 36u, 37u, 38u}) {
        SCOPED_TRACE(fmt::format("native overflow source at published slot{}", index));
        EXPECT_EQ(published[index], expected[index]);
    }
    EXPECT_EQ(source, tape(expectedSource));
    std::vector<int> expectedRequests(48, 2048);
    expectedRequests.push_back(6); // Original co-due event479 chooses one otherwise inert Jump/Exit branch.
    EXPECT_EQ(rng, tape(std::vector<int>{}, expectedRequests));
    EXPECT_EQ(random.floatCalls, 0);
    EXPECT_EQ(owners, tape(owners.front()));
    EXPECT_EQ(resources, tape(resources.front()));
    EXPECT_EQ(order, tape(order.front()));
    EXPECT_EQ(held, tape(held.front()));
    EXPECT_EQ(quest, tape(false));
    EXPECT_EQ(map, tape(island));
    EXPECT_GE(clock.back(), loadedAt + Duration::fromMinutes(10));
    EXPECT_LT(clock.back(), loadedAt + Duration::fromMinutes(11));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_original_face_inputs", 1);
    testing::Test::RecordProperty("actual_original_periodic_callbacks", 2);
    testing::Test::RecordProperty("original_summon_source_rows", 17);
    testing::Test::RecordProperty("overflow_coordinate_source_rows", 2);
    testing::Test::RecordProperty("native_expected_birth_rows", 49);
}
