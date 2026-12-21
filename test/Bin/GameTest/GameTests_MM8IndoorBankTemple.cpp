#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/Graphics/Indoor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/SaveLoad.h"
#include "GUI/GUIButton.h"
#include "Utility/ScopeGuard.h"

namespace indoor_service_test {
constexpr HouseId temple = static_cast<HouseId>(79);
constexpr HouseId bank = static_cast<HouseId>(132);
constexpr HouseId wrecked = static_cast<HouseId>(405);
constexpr QuestBit drained = static_cast<QuestBit>(23);

std::vector<std::vector<uint64_t>> bodies() {
    std::vector<std::vector<uint64_t>> result;
    for (const auto &body : pParty->pCharacters.roster()) {
        std::vector<uint64_t> row = {static_cast<uint64_t>(body.classType), static_cast<uint64_t>(body.health),
            static_cast<uint64_t>(body.mana), body.experience, static_cast<uint64_t>(body.uLevel),
            static_cast<uint64_t>(body.uSkillPoints), static_cast<uint64_t>(body.uBirthYear), static_cast<uint64_t>(body.sAgeModifier)};
        for (int skill = 0; skill < 39; ++skill)
            row.push_back(body.getSkillValue(*mm8::engineSkill(skill)).joined());
        for (Condition condition : allConditions())
            row.push_back(condition == CONDITION_GOOD ? 0 : body.conditions.get(condition).ticks());
        result.push_back(std::move(row));
    }
    return result;
}

HouseId surface() {
    return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse ? window_SpeakInHouse->houseId() : HOUSE_INVALID;
}

void enter(EngineController &game, int event, HouseId expected) {
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d24.blv"));
    for (size_t index = 0; index < pIndoor->faces.size(); ++index) {
        const BLVFace face = pIndoor->faces[index];
        if (face.eventId != event || !face.Clickable() || face.attributes & FACE_EVENT_IS_HINT ||
            !engine->_localEventMap.isInteractive(event) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float bottom = center.z;
        for (int vertex : face.vertexIds)
            bottom = std::min(bottom, pIndoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, bottom + 1);
            int sector = pIndoor->GetSector(stand);
            int floorFace = -1;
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
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (surface() == expected)
                    return;
                game.goToGame();
                try {
                    game.pointMouseAtFace(index);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // Try the next bounded original face viewpoint when this one is occluded.
                }
                if (surface() == expected)
                    return;
                game.goToGame();
            }
        }
    }
    FAIL() << "No native d24 event " << event << " opened expected house " << std::to_underlying(expected);
}

void proprietor(EngineController &game) {
    ASSERT_NE(window_SpeakInHouse, nullptr);
    if (currentHouseNpc == -1) {
        const auto found = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(found, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_LT(currentHouseNpc, houseNpcs.size());
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}
} // namespace indoor_service_test

GAME_TEST(MM8IndoorServices, OriginalDrainedLairBankAndTempleDoorsKeepTheirGateAndNativeTransactionsFromOneGame) {
    namespace s = indoor_service_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const bool damage = engine->config->debug.NoDamage.value();
    const bool actors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoDamage.setValue(damage);
        engine->config->debug.NoActors.setValue(actors);
    });
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    autoSave();
    // Original arrival and geometry placements are supplied prerequisites, not walked access or quest acquisition.
    game.teleportTo(pMapTable->GetMapInfo("d24.blv"), {-4458, -1472, -3007}, 180);
    game.goToGame();
    pParty->SetGold(1000, true);
    pParty->SetBankGold(0);
    const auto inventory = ore_test::ownedItems(*pParty);
    const auto held = ore_test::nativeItem(pParty->pPickedItem);
    int doors = 0;
    for (auto [event, house] : std::array{std::pair{472, s::temple}, std::pair{476, s::bank}}) {
        SCOPED_TRACE(event);
        game.goToGame();
        pParty->_questBits.reset(s::drained);
        auto owners = tapes.custom(s::bodies);
        auto gold = tapes.goldWord();
        auto account = tapes.bankGoldWord();
        auto surface = tapes.custom(s::surface);
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(s::enter(game, event, s::wrecked));
        test.stopTaping();
        EXPECT_EQ(owners, tape(owners.front()));
        EXPECT_EQ(gold, tape(1000u));
        EXPECT_EQ(account, tape(0u));
        EXPECT_EQ(surface, tape(HOUSE_INVALID, s::wrecked));
        EXPECT_FALSE(pParty->_questBits[s::drained]);
        EXPECT_EQ(ore_test::ownedItems(*pParty), inventory);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), held);
        ++doors;
        game.goToGame();
        pParty->_questBits.set(s::drained); // Declared original door prerequisite outside the measured input window.
        ASSERT_NO_FATAL_FAILURE(s::enter(game, event, house));
        ASSERT_NO_FATAL_FAILURE(s::proprietor(game));
        ASSERT_EQ(s::surface(), house);
        ASSERT_EQ(window_SpeakInHouse->buildingType(), house == s::bank ? HOUSE_TYPE_BANK : HOUSE_TYPE_TEMPLE);
        ++doors;
        auto owner = tapes.custom(s::bodies);
        auto purse = tapes.goldWord();
        auto balance = tapes.bankGoldWord();
        auto clock = tapes.time();
        auto quests = tapes.custom([] { return pParty->_questBits; });
        if (house == s::bank) {
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(transfer(game, DIALOGUE_BANK_PUT_GOLD, "25"));
            ASSERT_NO_FATAL_FAILURE(transfer(game, DIALOGUE_BANK_GET_GOLD, "25"));
            test.stopTaping();
            EXPECT_EQ(purse, tape(1000u, 975u, 1000u));
            EXPECT_EQ(balance, tape(0u, 25u, 0u));
            EXPECT_EQ(owner, tape(owner.front()));
        } else {
            ASSERT_EQ(houseTable[s::temple].fPriceMultiplier, 40.0f); // Independent original2devents price, not an inferred outdoor sample.
            auto &hero = pParty->pCharacters[0];
            hero.health = hero.GetMaxHealth() - 3; // Paused wound prerequisite, not an earned combat source.
            hero.mana = hero.GetMaxMana();
            game.tick();
            test.startTaping();
            game.tick();
            auto expected = owner.front();
            expected[0][1] = hero.GetMaxHealth();
            game.pressGuiButton("HouseDialogue_Option0");
            game.tick(2);
            test.stopTaping();
            EXPECT_EQ(purse, tape(1000u, 960u));
            EXPECT_EQ(balance, tape(0u));
            EXPECT_EQ(owner, tape(owner.front(), expected));
        }
        EXPECT_EQ(clock, tape(clock.front()));
        EXPECT_EQ(quests, tape(quests.front()));
        EXPECT_EQ(ore_test::ownedItems(*pParty), inventory);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), held);
        // Restore only the supplied purse before the other independent provider fixture.
        pParty->SetGold(1000, true);
    }
    EXPECT_EQ(doors, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_indoor_native_gated_door_contexts", doors);
    testing::Test::RecordProperty("actual_indoor_bank_transactions", 2);
    testing::Test::RecordProperty("actual_indoor_temple_transactions", 1);
}
