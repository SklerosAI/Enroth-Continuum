#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>
#include <span>
#include <string>

#include "MM8JourneyTestHelpers.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/ChestTable.h"
#include "GUI/UI/MM8ChestLayout.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UITransition.h"

namespace dungeon_journey_test {

inline constexpr ItemId book = static_cast<ItemId>(652);
inline constexpr QuestBit acceptedQuest = static_cast<QuestBit>(135);
inline constexpr QuestBit acquiredQuest = static_cast<QuestBit>(136);
inline constexpr HouseId questHouse = static_cast<HouseId>(226);

inline int count(ItemId id) {
    int result = pParty->pPickedItem.itemId == id;
    for (const Character &member : pParty->pCharacters)
        result += std::ranges::distance(member.inventory.entries(id));
    return result;
}

inline void requireOrdinaryWorld() {
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    ASSERT_EQ(pParty->uNumDeaths, 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::alive());
}

inline void walkToWaypoint(EngineController &game, Vec2f target) {
    const MapId map = engine->_currentLoadedMapId;
    float best = (target - pParty->pos.xy()).length();
    int stalled = 0;
    for (int step = 0; step < 2400 && (target - pParty->pos.xy()).length() > 70; ++step) {
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        ASSERT_EQ(engine->_currentLoadedMapId, map);
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            journey_test::closeToGame(game);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        const int error = journey_test::headingError(target);
        if (std::abs(error) > 60) {
            journey_test::tap(game, error > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT);
            continue;
        }
        const float distance = (target - pParty->pos.xy()).length();
        journey_test::tap(game, PlatformKey::KEY_UP, distance < 200 ? 1 : 3);
        const float remaining = (target - pParty->pos.xy()).length();
        if (remaining + 8 < best) {
            best = remaining;
            stalled = 0;
        } else {
            ++stalled;
        }
        if (stalled == 8 || stalled == 16)
            journey_test::tap(game, keyboardActionMapping->keyFor(stalled == 8 ? INPUT_ACTION_STRAFE_LEFT : INPUT_ACTION_STRAFE_RIGHT), 4);
        if (stalled >= 24)
            throw Exception("Dungeon waypoint blocked: map={} party=({},{},{}) target=({},{}) remaining={} health={}/{}",
                std::to_underlying(map), pParty->pos.x, pParty->pos.y, pParty->pos.z, target.x, target.y,
                remaining, pParty->pCharacters[0].health, pParty->pCharacters[1].health);
    }
    ASSERT_LE((target - pParty->pos.xy()).length(), 70);
}

inline void walkLeg(EngineController &game, std::string_view label, std::span<const Vec2f> points) {
    journey_test::phase(label);
    for (size_t index = 0; index < points.size(); ++index) {
        std::printf("Dungeon waypoint %zu/%zu target=(%.0f,%.0f)\n", index + 1, points.size(), points[index].x, points[index].y);
        for (const Character &member : pParty->pCharacters)
            std::printf("  retained member health=%d mana=%d\n", member.health, member.mana);
        std::fflush(stdout);
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        ASSERT_NO_FATAL_FAILURE(walkToWaypoint(game, points[index]));
    }
}

inline void checkpoint(EngineController &game, std::string_view label) {
    journey_test::phase(label);
    ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
    const auto previous = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), previous.str());
    const auto saved = journey_test::saved("save000.mm8");
    EXPECT_EQ(pMapTable->GetMapInfo(saved->header().mapName()), engine->_currentLoadedMapId);
    EXPECT_EQ(saved->party()._questBits, pParty->_questBits);
    EXPECT_EQ(saved->party().GetGold(), pParty->GetGold());
    EXPECT_EQ(saved->party().uNumDeaths, 0);
}

inline void expectLoaded(const MM8StagedSession &expected) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(expected.header().mapName()));
    EXPECT_EQ(uCurrentlyLoadedLevelType, expected.indoors() ? LEVEL_INDOOR : LEVEL_OUTDOOR);
    EXPECT_EQ(pParty->_questBits, expected.party()._questBits);
    EXPECT_EQ(pParty->GetGold(), expected.party().GetGold());
    EXPECT_EQ(pParty->GetBankGold(), expected.party().GetBankGold());
    EXPECT_EQ(pParty->GetFood(), expected.party().GetFood());
    EXPECT_EQ(pParty->uNumDeaths, 0);
    ASSERT_EQ(pParty->pCharacters.size(), expected.party().pCharacters.size());
    ASSERT_EQ(pParty->pCharacters.rosterSize(), expected.party().pCharacters.rosterSize());
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(active), expected.party().pCharacters.rosterIdAt(active));
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        EXPECT_EQ(pParty->pCharacters[active].health, expected.party().pCharacters[active].health);
        EXPECT_EQ(pParty->pCharacters[active].mana, expected.party().pCharacters[active].mana);
    }
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &actual = pParty->pCharacters.rosterAt(roster);
        const auto &saved = expected.party().pCharacters.rosterAt(roster);
        EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
            expected.party().pCharacters.mm8BindingForRoster(roster).instanceId);
        EXPECT_EQ(actual.name, saved.name);
        EXPECT_EQ(actual.classType, saved.classType);
        EXPECT_EQ(actual.uLevel, saved.uLevel);
        EXPECT_EQ(actual.experience, saved.experience);
        EXPECT_EQ(actual.uSkillPoints, saved.uSkillPoints);
        EXPECT_EQ(actual._stats, saved._stats);
        EXPECT_EQ(actual.uCurrentFace, saved.uCurrentFace);
        EXPECT_EQ(actual.uVoiceID, saved.uVoiceID);
        EXPECT_EQ(actual._achievedAwardsBits, saved._achievedAwardsBits);
        for (Condition condition : allConditions())
            EXPECT_EQ(actual.conditions.get(condition), saved.conditions.get(condition));
        EXPECT_EQ(journey_test::inventoryReceipt(actual), journey_test::inventoryReceipt(saved));
        for (int native = 0; native < mm8::kSkillCount; ++native)
            EXPECT_EQ(actual.getSkillValue(*mm8::engineSkill(native)), saved.getSkillValue(*mm8::engineSkill(native)));
        for (int native = 1; native <= 132; ++native)
            if (const auto spell = mm8::engineSpell(native))
                EXPECT_EQ(actual.knowsSpell(*spell), saved.knowsSpell(*spell));
    }
    EXPECT_GE(pParty->GetPlayingTime(), expected.party().playing_time);
}

inline void openQuestHouse(EngineController &game) {
    // The market and northern bank streets have existing ordinary-input regional witnesses. A direct diagonal
    // from either starting point crosses house walls before reaching this eastern residence.
    if (pParty->pos.x < 10000) {
        if (pParty->pos.y > 10000) {
            const std::array<Vec2f, 9> fromBank = {{{4352, 13056}, {4352, 12544}, {5888, 12032},
                {6400, 10300}, {8000, 10300}, {8400, 9450}, {5800, 8800}, {5800, 7600}, {5800, 6240}}};
            ASSERT_NO_FATAL_FAILURE(walkLeg(game, "quest-bank-to-market", fromBank));
        } else {
            const std::array<Vec2f, 2> fromStart = {{{5800, 7600}, {5800, 6240}}};
            ASSERT_NO_FATAL_FAILURE(walkLeg(game, "quest-start-to-market", fromStart));
        }
        const std::array<Vec2f, 2> east = {{{9470, 6240}, {12508, 6240}}};
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, "quest-eastern-street", east));
    }
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, questHouse));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 34));
}

inline void crossPlate(EngineController &game, int event, Vec2f arrival) {
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    const auto found = std::ranges::min_element(pOutdoor->faces, {}, [event](const BLVFace &face) {
        return face.eventId == event && (face.attributes & FACE_PRESSURE_PLATE) ?
            (face.boundingBox.center().xy() - pParty->pos.xy()).length() : std::numeric_limits<float>::max();
    });
    ASSERT_NE(found, pOutdoor->faces.end());
    ASSERT_EQ(found->eventId, event);
    const Vec2f center = found->boundingBox.center().xy();
    const Vec2f delta = pParty->pos.xy() - center;
    ASSERT_GT(delta.length(), 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, center + delta / delta.length() * 300, 55));
    ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, center));
    bool arrived = false;
    for (int frame = 0; frame < 180; ++frame) {
        journey_test::tap(game, PlatformKey::KEY_UP);
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        if ((pParty->pos.xy() - arrival).length() < 180) {
            arrived = true;
            break;
        }
    }
    ASSERT_TRUE(arrived) << "Authored plate " << event << " did not reach its native arrival";
    journey_test::phase(fmt::format("crossed-plate-{}", event));
}

inline void templeDoor(EngineController &game, bool entering) {
    const auto &faces = entering ? pOutdoor->faces : pIndoor->faces;
    const auto found = std::ranges::min_element(faces, {}, [](const BLVFace &face) {
        return face.eventId == 501 && face.Clickable() && !(face.attributes & FACE_EVENT_IS_HINT) ?
            (face.boundingBox.center() - pParty->pos).length() : std::numeric_limits<float>::max();
    });
    ASSERT_NE(found, faces.end());
    ASSERT_EQ(found->eventId, 501);
    const size_t index = found - faces.begin();
    ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, found->boundingBox.center().xy()));
    journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
    journey_test::tap(game, PlatformKey::KEY_SPACE);
    if (current_screen_type == SCREEN_GAME) {
        game.pointMouseAtFace(index);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    const auto destination = pMapTable->GetMapInfo(entering ? "d05.blv" : "out01.odm");
    auto *transition = dynamic_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
    ASSERT_NE(transition, nullptr);
    ASSERT_EQ(transition->destination().map(), destination);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            journey_test::closeToGame(game);
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT) && !bDialogueUI_InitializeActor_NPC_ID)
            break;
        game.tick();
    }
    ASSERT_EQ(engine->_currentLoadedMapId, destination);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
    journey_test::phase(entering ? "entered-temple" : "returned-from-temple");
}

} // namespace dungeon_journey_test
