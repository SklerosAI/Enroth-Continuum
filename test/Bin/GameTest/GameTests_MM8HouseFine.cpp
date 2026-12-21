#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Timer.h"
#include "Utility/ScopeGuard.h"

namespace house_fine_test {
constexpr HouseId requested = static_cast<HouseId>(173);
constexpr int event = 197;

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

std::array<int64_t, 7> resources() {
    return {pParty->GetPlayingTime().ticks(), pParty->uFine, pParty->uNumPrisonTerms,
        pParty->GetGold(), pParty->uNumDeaths, pParty->uNumBountiesCollected, pParty->GetFood()};
}

std::vector<size_t> occupied() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

int surface() {
    return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse ? std::to_underlying(window_SpeakInHouse->houseId()) : 0;
}

void pointAtOriginalDoor(EngineController &game) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const auto &instruction = engine->_localEventMap.instruction(event, 0);
    ASSERT_EQ(instruction.opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(instruction.data.house_id, requested);
    ASSERT_TRUE(engine->_localEventMap.isInteractive(event));
    ASSERT_EQ(houseTable[requested].uAnimationID, 14);
    ASSERT_EQ(houseAnimation(14).uBuildingType, HOUSE_TYPE_THRONE_ROOM);
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const auto &face = pOutdoor->faces[faceId];
        if (face.eventId != event || !face.Clickable() || face.attributes & FACE_EVENT_IS_HINT ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float bottom = center.z;
        for (int vertex : face.vertexIds)
            bottom = std::min(bottom, pOutdoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, bottom + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                pParty->velocity = Vec3f();
                try {
                    game.pointMouseAtFace(faceId);
                    return;
                } catch (const Exception &) {
                    // Only choose an observable original face, without dispatching any event during placement.
                }
            }
        }
    }
    FAIL() << "No visible original out01 event197 door";
}
} // namespace house_fine_test

GAME_TEST(MM8HouseFine, OriginalMovie20HouseKeepsItsNativeDestinationAndRetainedFineWithoutMM7PrisonDiversion) {
    namespace h = house_fine_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50);
    const bool noActors = engine->config->debug.NoActors.value();
    const bool noDamage = engine->config->debug.NoDamage.value();
    const bool paused = gameTimer->isPaused();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors); engine->config->debug.NoDamage.setValue(noDamage);
        gameTimer->setPaused(paused));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    const auto backing = retainMM8NewSessionBacking(*pParty);
    for (int fine : {0, 100}) {
        SCOPED_TRACE(fine);
        game.goToGame();
        ASSERT_NO_FATAL_FAILURE(h::pointAtOriginalDoor(game));
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_TRUE(pParty->hasActiveCharacter());
        ASSERT_TRUE(pParty->activeCharacter().CanAct());
        pParty->uFine = fine; // Explicit retained native payload fixture, not a naturally earned MM8 fine.
        gameTimer->setPaused(true); // Isolate entry from ordinary world-clock drift. Native entry charges no time.
        auto owners = tapes.custom([backing] { return h::retainedOwners(backing); });
        auto resources = tapes.custom(h::resources);
        auto order = tapes.custom(h::occupied);
        auto surface = tapes.custom(h::surface);
        auto bank = tapes.bankGoldWord();
        auto held = tapes.custom([] { return ore_test::nativeItem(pParty->pPickedItem); });
        auto quests = tapes.custom([] {
            std::vector<int> result;
            for (int bit = 1; bit <= 512; ++bit)
                result.push_back(pParty->_questBits[static_cast<QuestBit>(bit)]);
            return result;
        });
        const auto expected = h::resources();
        test.startTaping();
        game.tick();
        ASSERT_EQ(surface, tape(0));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        test.stopTaping();
        EXPECT_EQ(surface, tape(0, std::to_underlying(h::requested)));
        EXPECT_EQ(resources, tape(expected));
        EXPECT_EQ(owners, tape(owners.front()));
        EXPECT_EQ(order, tape(order.front()));
        EXPECT_EQ(bank, tape(bank.front()));
        EXPECT_EQ(held, tape(held.front()));
        EXPECT_EQ(quests, tape(quests.front()));
        game.goToGame();
    }
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_original_movie20_door_inputs", 2);
    testing::Test::RecordProperty("declared_positive_retained_fine_rows", 1);
    testing::Test::RecordProperty("native_retained_owner_rows_per_input", 50);
}
