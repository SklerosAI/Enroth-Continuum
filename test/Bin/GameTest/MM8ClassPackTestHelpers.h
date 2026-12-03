#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <string>
#include <string_view>

#include "MM8ProfileTestHelpers.h"
#include "MM8PromotionTestHelpers.h"

#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/MM8/MM8SessionResources.h"

namespace pack_test {

inline constexpr std::string_view alphaId = "test.pack:alpha";
inline constexpr std::string_view betaId = "test.pack:beta";
inline constexpr std::array<size_t, 4> nativeOrder = {0, 7, 11, 3};
inline constexpr std::array<size_t, 5> initialOrder = {0, 7, 11, 3, 50};
inline constexpr std::array<size_t, 5> followupOrder = {50, 51, 7, 0, 3};

inline mm8::ClassFormIdentity base() { return {4, mm8::ClassFormRef{"test.pack:base", 11}}; }
inline mm8::ClassFormIdentity promoted() { return {5, mm8::ClassFormRef{"test.pack:promoted", 11}}; }

/** Ordinary authored outdoor door input, with explicit placement rather than a travel/acquisition claim. */
inline void enterOutdoorHouse(EngineController &game, std::string_view map, HouseId house, int expectedEvent = 0) {
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    const auto correct = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (expectedEvent != 0 && face.eventId != expectedEvent)
            continue;
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.isInteractive(face.eventId) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
        }))
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (correct())
                    return;
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
                try {
                    game.pointMouseAtFace(faceId);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // The next side/pitch remains bounded actual input, never an event/house replacement.
                }
                if (correct())
                    return;
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
            }
        }
    }
    throw Exception("No authored {} door accepted input for house {}", map, std::to_underlying(house));
}

inline void pressHouseDialogue(EngineController &game, DialogueId topic) {
    if (!pDialogueWindow)
        throw Exception("No live NPC/proprietor dialogue for pack input");
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [topic](const GUIButton *candidate) {
        return (candidate->msg == UIMSG_SelectHouseNPCDialogueOption || candidate->msg == UIMSG_SelectProprietorDialogueOption) &&
            candidate->msg_param == std::to_underlying(topic);
    });
    if (button == pDialogueWindow->vButtons.end())
        throw Exception("No displayed pack dialogue {}", std::to_underlying(topic));
    const std::string id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

inline void selectConfigured(EngineController &game, std::string_view instance) {
    const auto button = std::ranges::find_if(window_SpeakInHouse->vButtons, [instance](const GUIButton *candidate) {
        return candidate->id.starts_with("MM8Inn_ConfiguredOffer") && candidate->label.find(instance) != std::string::npos;
    });
    if (button == window_SpeakInHouse->vButtons.end())
        throw Exception("No actual configured pack offer {}", instance);
    const std::string id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

inline void selectRetained(EngineController &game, std::string_view name) {
    const auto button = std::ranges::find_if(window_SpeakInHouse->vButtons, [name](const GUIButton *candidate) {
        return candidate->id.starts_with("MM8Inn_Offer") && candidate->label == name;
    });
    if (button == window_SpeakInHouse->vButtons.end())
        throw Exception("No actual retained pack offer {}", name);
    const std::string id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

inline void setOrder(std::span<const size_t> order, size_t active) {
    pParty->pCharacters.setActiveRosterIds(order); // Explicit party-occupancy fixture, never a recruitment claim.
    pParty->setActiveCharacterIndex(active);
    for (size_t slot = 0; slot < order.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

inline void assertOrdinaryProviders(bool reader, bool bindings = true) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_TRUE(ufs->exists("mods/mm8/classes.json"));
    ASSERT_TRUE(ufs->exists("mods/mm8/recruits.json"));
    const auto &resources = engine->_mm8SessionResources->view();
    ASSERT_NE(resources.classForms, nullptr);
    ASSERT_NE(resources.customRecruits, nullptr);
    EXPECT_EQ(engine->_mm8SessionResources->promotionQuestBindings() != nullptr, bindings);
    EXPECT_EQ(resources.classForms->resolve(4, base().form).rules.name, "Pack arcanist");
    EXPECT_EQ(resources.classForms->resolve(5, promoted().form).rules.name, "Pack archon");
    const auto alpha = resources.customRecruits->findDefinition("test.pack:adept");
    ASSERT_TRUE(alpha);
    EXPECT_EQ(alpha->classForm, base().form);
    EXPECT_EQ(alpha->identity.definitionVersion, 1u);
    EXPECT_EQ(alpha->name, reader ? "ChangedAlpha" : "Alpha");
    EXPECT_EQ(alpha->level, reader ? 20 : 3);
}

} // namespace pack_test
