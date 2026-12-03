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

inline void request(EngineController &game, DialogueId topic = DIALOGUE_SCRIPTED_LINE_1) {
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [topic](const GUIButton *candidate) {
        return candidate->msg_param == std::to_underlying(topic);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    const auto id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

inline void recruitDeliveryCleric(EngineController &game) {
    const auto resident = [&](int npc) {
        const auto found = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
        ASSERT_NE(found, houseNpcs.end());
        if (currentHouseNpc == -1) {
            game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
            game.tick();
        }
        ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npc]);
    };
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    // Original delivery and recruitment input only. No quest bits, items, topics or membership are injected.
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(173));
    resident(1);
    request(game, DIALOGUE_SCRIPTED_LINE_2);
    ASSERT_EQ(pNPCStats->pNPCData[1].dialogue_2_evt_id, 21);
    request(game, DIALOGUE_SCRIPTED_LINE_2);
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(617));
    game.goToGame();
    ASSERT_TRUE(pParty->hasItem(static_cast<ItemId>(617)));
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(237));
    resident(32);
    request(game, DIALOGUE_SCRIPTED_LINE_3);
    ASSERT_EQ(pNPCStats->pNPCData[32].dialogue_3_evt_id, 602);
    request(game, DIALOGUE_SCRIPTED_LINE_3);
    request(game, DIALOGUE_MM8_RECRUIT_JOIN);
    ASSERT_EQ(pParty->pCharacters.size(), 2);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), 2);
    ASSERT_TRUE(pNPCStats->pNPCData[32].Hired());
    game.goToGame();
}

} // namespace bounty_test
