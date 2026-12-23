#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

#include "MM8ClassPackTestHelpers.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8BountyRules.h"
#include "Engine/Objects/Actor.h"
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

inline void defeatActor(EngineController &game, int actorId) {
    game.goToGame();
    ASSERT_GE(actorId, 0);
    ASSERT_LT(actorId, pActors.size());
    Actor &target = pActors[actorId];
    ASSERT_TRUE(target.CanAct());
    // Soften the original enemy and strengthen the hero. The receipt must still come from physical attack input.
    target.hp = 1;
    target.monsterInfo.hp = 1;
    target.monsterInfo.ac = 0;
    target.monsterInfo.level = 1;
    target.monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
    pParty->pCharacters[0].setSkillValue(SKILL_SWORD, CombinedSkillValue(60, MASTERY_GRANDMASTER));
    bool visible = false;
    for (const Vec3f offset : {Vec3f(-240, 0, 0), Vec3f(0, -240, 0), Vec3f(240, 0, 0), Vec3f(0, 240, 0)}) {
        Vec3f stand = target.pos + offset;
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            int sector = 0;
            const float floor = GetIndoorFloorZ(stand + Vec3f(0, 0, 40), &sector);
            if (sector == 0 || std::abs(floor - target.pos.z) > 128)
                continue;
            stand.z = floor + 1;
        }
        const int yaw = std::lround(std::atan2(-offset.y, -offset.x) * 180 / std::numbers::pi);
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw);
        const Vec3f eye = pParty->pos + Vec3f(0, 0, pParty->eyeLevel);
        const Vec3f delta = target.pos + Vec3f(0, 0, target.height / 2.0f) - eye;
        const int aimedYaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
        const int pitch = std::clamp<int>(std::lround(std::atan2(delta.z, delta.xy().length()) * 180 / std::numbers::pi), -40, 40);
        game.teleportTo(engine->_currentLoadedMapId, pParty->pos, aimedYaw, pitch);
        try {
            game.pointMouseAtActor(actorId);
            visible = true;
            break;
        } catch (const Exception &) {
            // Try another side of the unchanged actor when original geometry blocks the aim.
        }
    }
    ASSERT_TRUE(visible);
    for (int attempt = 0; attempt < 30 && target.CanAct(); ++attempt) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(32);
    }
    for (int frame = 0; frame < 300 && target.aiState == Dying; ++frame)
        game.tick();
    ASSERT_LE(target.hp, 0);
    ASSERT_EQ(target.aiState, Dead);
}

inline void defeatTarget(EngineController &game, int actorId) {
    ASSERT_GE(actorId, 0);
    ASSERT_LT(actorId, pActors.size());
    ASSERT_EQ(pActors[actorId].monsterInfo.id, pParty->mm8BountyBoards[0].target);
    defeatActor(game, actorId);
}

} // namespace bounty_test
