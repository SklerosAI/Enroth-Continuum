#pragma once

#include <algorithm>
#include <string>

#include "MM8ClassPackTestHelpers.h"
#include "Engine/MM8/MM8BountyRules.h"
#include "GUI/UI/UIHouses.h"

namespace bounty_test {

inline void enterProvider(EngineController &game, int npc = 297) {
    const HouseId house = static_cast<HouseId>(npc == 297 ? 272 : 301);
    pack_test::enterOutdoorHouse(game, npc == 297 ? "out02.odm" : "out03.odm", house);
    const auto resident = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npc]);
}

inline void request(EngineController &game) {
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    const auto id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

} // namespace bounty_test
