#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8EnhancedMinotaurTestHelpers.h"

#include "Engine/Objects/NPC.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

namespace minotaur_recruit_test {

inline constexpr size_t nativeRecruit = 5; // The native Minotaur recruit offered by NPC 454 in house 257, on out02.
inline constexpr int nativeRecruitNpc = 454;
inline constexpr HouseId nativeRecruitHouse = static_cast<HouseId>(257);
inline constexpr HouseId inn = static_cast<HouseId>(185); // The Adventurer's Inn of both out01 and out02.

inline std::vector<size_t> rosterIds() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

inline void pressTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string buttonId;
    for (GUIButton *button : pDialogueWindow->vButtons)
        if ((button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic))
            buttonId = button->id;
    ASSERT_FALSE(buttonId.empty()) << std::to_underlying(topic);
    game.pressGuiButton(buttonId);
    game.tick();
}

inline void leaveHouse(EngineController &game) {
    for (int i = 0; i < 4 && current_screen_type == SCREEN_HOUSE; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void hireNativeRecruit(EngineController &game) {
    pack_test::enterOutdoorHouse(game, "out02.odm", nativeRecruitHouse);
    const auto resident = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[nativeRecruitNpc], &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[nativeRecruitNpc]);
    ASSERT_NO_FATAL_FAILURE(pressTopic(game, DIALOGUE_SCRIPTED_LINE_1));
    ASSERT_NO_FATAL_FAILURE(pressTopic(game, DIALOGUE_MM8_RECRUIT_JOIN));
    ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(nativeRecruit));
    ASSERT_NO_FATAL_FAILURE(leaveHouse(game));
}

inline void enterInn(EngineController &game, std::string_view map) {
    pack_test::enterOutdoorHouse(game, map, inn);
}

inline void dismissAtInn(EngineController &game, size_t slot) {
    game.pressGuiButton(fmt::format("Game_Character{}", slot + 1));
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss"); // The first click only asks.
    game.tick();
}

inline void hireAtInn(EngineController &game, std::string_view name) {
    pack_test::selectRetained(game, name);
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
}

} // namespace minotaur_recruit_test
