#pragma once

#include "Testing/Extensions/ThrowingAssertions.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"

// Explicit clock prerequisite for component tests whose contract starts after the native opening greeting.
// Original out01 event500 is a10:00 daily OnTimer, followed by SpeakNPC31 and quest232. Advancing this fixture's
// clock lets the original timer open its actual dialogue before later spell/item/actor fixtures change time.
// This is not natural progression or wait-input evidence. The normal-start journey and player start stay at09:00.
inline void completeMM8FirstMapGreeting(EngineController &game) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const QuestBit greeted = static_cast<QuestBit>(232);
    if (pParty->_questBits[greeted] && current_screen_type == SCREEN_GAME)
        return; // A caller may already have acknowledged the actual authored greeting.
    if (current_screen_type == SCREEN_GAME) {
        ASSERT_FALSE(pParty->_questBits[greeted]);
        const Time before = pParty->GetPlayingTime();
        ASSERT_GE(before, Time::fromHours(9));
        ASSERT_LT(before, Time::fromHours(10));
        pParty->playing_time = Time::fromHours(10); // Declared clock setup, not a gameplay outcome.
    }
    for (int frame = 0; frame < 40 && current_screen_type != SCREEN_NPC_DIALOGUE; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 31);
    EXPECT_TRUE(pParty->_questBits[greeted]);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(pParty->_questBits[greeted]);
}
