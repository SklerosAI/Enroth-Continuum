#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Tables/OverlayTable.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"

static void createCaster(EngineController &game) {
    // Creates the MM8 hero as a Vampire, who has spell points, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 12; face++) { // Up to the first Vampire face.
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill4");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
    pParty->pCharacters[0].mana = 100;
}

static void clearMonsters(EngineController &game) {
    // Takes the monsters off the first map, so that none raises the alert or is there to aim at.
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(20); // Release the first map's deferred introductory conversation before the input fixture.
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_FALSE(pParty->GetRedOrYellowAlert());
}


GAME_TEST(MM8Overlays, TravelVisibilityUsesOwnedControlWordAndLeavesDecorationVariablesUntouched) {
    for (uint16_t handle : {0, 50}) {
        test.prepareForNextTest();
        createCaster(game);
        clearMonsters(game);
        SCOPED_TRACE(handle);
        pParty->pPartyBuffs[PARTY_BUFF_FLY].Reset();
        pParty->pPartyBuffs[PARTY_BUFF_FLY].Apply(pParty->GetPlayingTime() + Duration::fromHours(1),
                                              MASTERY_GRANDMASTER, 0, handle, 0);
        pParty->pCharacters[0].mana = 100;
        auto &overlay = pActiveOverlayList->pOverlays[49];
        overlay.mm8OpaqueWord = 0xBEEF;
        overlay.projSize = std::bit_cast<int16_t>(uint16_t(0xA5A5));
        engine->_persistentVariables.decorVars[119] |= 1;
        const auto decorationVariables = engine->_persistentVariables.decorVars;
        game.pressKey(PlatformKey::KEY_PAGEUP);
        game.tick(10);
        game.releaseKey(PlatformKey::KEY_PAGEUP);
        game.tick();
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_FLY].overlayId, handle);
        EXPECT_TRUE(pParty->bFlying);
        EXPECT_EQ(engine->_persistentVariables.decorVars, decorationVariables);
        EXPECT_EQ(std::bit_cast<uint16_t>(overlay.projSize), handle ? 0xA5A4 : 0xA5A5);
        EXPECT_EQ(overlay.mm8OpaqueWord, 0xBEEF);
    }
}

GAME_TEST(MM8Overlays, ExplicitReleaseAndExpiryHaveDistinctOwnershipWrites) {
    createCaster(game);
    clearMonsters(game);
    game.runGameRoutine([&] {
        auto &overlay = pActiveOverlayList->pOverlays[49];
        overlay.mm8OpaqueWord = 0xBEEF;
        overlay.indexToOverlayTable = 2;
        overlay.animLength = 123;
        overlay.projSize = 7;
        pActiveOverlayList->mm8OpaqueTail = 0x87654321;
        pActiveOverlayList->mm8Redraw = 0;
        SpellBuff buff;
        const Time now = pParty->GetPlayingTime();
        buff.Apply(now + Duration::fromHours(1), MASTERY_MASTER, 7, 50, 0);
        buff.isGM = true;
        EXPECT_TRUE(buff.IsBuffExpiredToTime(now + Duration::fromHours(2)));
        EXPECT_EQ(buff.caster, 0);
        EXPECT_TRUE(buff.isGM);
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_EQ(overlay.animLength, 123);
        EXPECT_EQ(overlay.projSize, 7);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 0);
        buff.Apply(now + Duration::fromHours(3), MASTERY_MASTER, 7, 50, 0);
        buff.Reset();
        EXPECT_EQ(overlay.mm8OpaqueWord, 0xBEEF);
        EXPECT_EQ(overlay.animLength, 0);
        EXPECT_EQ(overlay.projSize, 0);
        EXPECT_EQ(overlay.fpDamageMod, 65536);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 1);
        EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 0x87654321);
        buff.overlayId = 51; // Generic metadata words are not all validated bank handles.
        buff.power = 7;
        pActiveOverlayList->mm8Redraw = 0;
        buff.Reset();
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_EQ(buff.power, 0);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 0);
        EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 0x87654321);
        EXPECT_THROW(buff.Apply(now, MASTERY_MASTER, 1, -1, 0), Exception);
        EXPECT_THROW(buff.Apply(now, MASTERY_MASTER, 1, 65536, 0), Exception);
        EXPECT_EQ(buff.overlayId, 0);
    });
}

GAME_TEST(MM8Overlays, AllocationUsesDefinitionZeroFallbackAndNativeCurrentWordPolicy) {
    createCaster(game);
    clearMonsters(game);
    game.runGameRoutine([&] {
        std::vector<OverlayData> definitions(1);
        definitions[0].uOverlayID = 123;
        definitions[0].uSpriteFramesetID = 0;
        ScopedRollback table(&pOverlayTable->overlays, definitions);
        ScopedRollback duration(&pSpriteFrameTable->pSpriteSFrames[0].animationLength, Duration::fromTicks(432));
        pActiveOverlayList->Reset();
        pActiveOverlayList->mm8OpaqueTail = 0x87654321;
        pActiveOverlayList->mm8Redraw = 0;
        pActiveOverlayList->pOverlays[0].mm8OpaqueWord = 0xBEEF;
        const Pid target(OBJECT_Actor, 17);
        EXPECT_EQ(pActiveOverlayList->_4418B6(32000, target, 0_ticks, -123, -1), 1);
        const auto &first = pActiveOverlayList->pOverlays[0];
        EXPECT_EQ(first.indexToOverlayTable, 0);
        EXPECT_EQ(first.mm8OpaqueWord, 0);
        EXPECT_EQ(first.animLength, 432);
        EXPECT_EQ(first.pid, target);
        EXPECT_EQ(first.fpDamageMod, -123);
        EXPECT_EQ(first.projSize, -1);
        EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 0x87654321);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 1);
        // Nonzero full32 request chooses its own low16 duration, not the default sprite length.
        EXPECT_EQ(pActiveOverlayList->_4418B6(123, target, Duration::fromTicks(65537), 0, 0), 1);
        EXPECT_EQ(pActiveOverlayList->pOverlays[1].animLength, 1);
        for (auto &overlay : pActiveOverlayList->pOverlays)
            overlay.animLength = 1;
        EXPECT_EQ(pActiveOverlayList->_4418B6(123, target, 0_ticks, 0, 0), 0);
        pActiveOverlayList->pOverlays[49].animLength = 0;
        pActiveOverlayList->pOverlays[49].mm8OpaqueWord = 0xBEEF;
        pOverlayTable->overlays.clear();
        EXPECT_THROW(pActiveOverlayList->_4418B6(123, target, 0_ticks, 0, 0), Exception);
        EXPECT_EQ(pActiveOverlayList->pOverlays[49].mm8OpaqueWord, 0xBEEF);
        EXPECT_EQ(pActiveOverlayList->pOverlays[49].animLength, 0);
    });
}

GAME_TEST(MM8Overlays, OrdinaryCastsPreserveNativePowerAndOverlayMetadataClasses) {
    createCaster(game);
    clearMonsters(game);
    const std::array<size_t, 5> members = {0, 49, 7, 12, 28};
    for (size_t index : members)
        if (index != 0)
            pParty->pCharacters.rosterAt(index) = pParty->pCharacters.rosterAt(0);
    pParty->pCharacters.setActiveRosterIds(members);
    GameUI_LoadPlayerPortraitsAndVoices();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    struct Case { int spell; PartyBuff buff; bool powerMetadata; };
    const std::array cases = {
        Case{12, PARTY_BUFF_WIZARD_EYE, true}, Case{13, PARTY_BUFF_FEATHER_FALL, true},
        Case{45, PARTY_BUFF_DETECT_LIFE, true},
        Case{1, PARTY_BUFF_TORCHLIGHT, false}, Case{3, PARTY_BUFF_RESIST_FIRE, false},
        Case{5, PARTY_BUFF_HASTE, false}, Case{14, PARTY_BUFF_RESIST_AIR, false},
        Case{17, PARTY_BUFF_SHIELD, false}, Case{19, PARTY_BUFF_INVISIBILITY, false},
        Case{25, PARTY_BUFF_RESIST_WATER, false}, Case{36, PARTY_BUFF_RESIST_EARTH, false},
        Case{38, PARTY_BUFF_STONE_SKIN, false}, Case{51, PARTY_BUFF_HEROISM, false},
        Case{58, PARTY_BUFF_RESIST_MIND, false}, Case{69, PARTY_BUFF_RESIST_BODY, false},
        Case{75, PARTY_BUFF_PROTECTION_FROM_MAGIC, false}, Case{83, PARTY_BUFF_DAY_OF_GODS, false},
    };
    for (Skill skill : {SKILL_FIRE, SKILL_AIR, SKILL_WATER, SKILL_EARTH, SKILL_SPIRIT,
                        SKILL_MIND, SKILL_BODY, SKILL_LIGHT, SKILL_DARK})
        pParty->pCharacters[4].setSkillValue(skill, CombinedSkillValue(4, MASTERY_GRANDMASTER));
    for (const Case &c : cases) {
        SCOPED_TRACE(c.spell);
        pParty->pCharacters[4].mana = 10000;
        pParty->pCharacters[4].timeToRecovery = 0_ticks;
        SpellBuff &buff = pParty->pPartyBuffs[c.buff];
        buff.Reset();
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), 4);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(*mm8::engineSpell(c.spell)), 4);
        game.tick();
        ASSERT_TRUE(buff.Active());
        EXPECT_EQ(buff.caster, -1);
        EXPECT_EQ(buff.overlayId, c.powerMetadata ? 0 : 29); // Roster28+1, not occupied slot4+1.
        if (c.powerMetadata)
            EXPECT_EQ(buff.power, 29);
    }
}

GAME_TEST(MM8Overlays, HighHammerhandsMetadataRemainsPlayableAndNeverReleasesUnownedMemory) {
    createCaster(game);
    clearMonsters(game);
    Character &caster = pParty->pCharacters[0];
    caster.inventory.clear(); // Isolate the native skill-level metadata from random starting equipment.
    caster.setSkillValue(SKILL_BODY, CombinedSkillValue(63, MASTERY_GRANDMASTER));
    caster.setSpellKnown(SPELL_BODY_HAMMERHANDS, true);
    caster.mana = 10000;
    caster.timeToRecovery = 0_ticks;
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(SPELL_BODY_HAMMERHANDS), 0);
    game.tick();
    SpellBuff &buff = caster.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS];
    ASSERT_TRUE(buff.Active());
    EXPECT_EQ(buff.power, 60); // Effective skill is capped at 60, still above the owned overlay bank.
    EXPECT_EQ(buff.overlayId, 60);
    game.runGameRoutine([&] {
        const Time oldExpiry = buff.expireTime;
        pActiveOverlayList->pOverlays[49].mm8OpaqueWord = 0xBEEF;
        pActiveOverlayList->pOverlays[49].projSize = 7;
        pActiveOverlayList->mm8OpaqueTail = 0x87654321;
        pActiveOverlayList->mm8Redraw = 0;
        EXPECT_FALSE(buff.Apply(oldExpiry - 1_ticks, MASTERY_MASTER, 1, 0, -1));
        EXPECT_EQ(buff.overlayId, 60);
        EXPECT_EQ(buff.expireTime, oldExpiry);
        buff.Reset();
        EXPECT_FALSE(buff.Active());
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_EQ(pActiveOverlayList->pOverlays[49].mm8OpaqueWord, 0xBEEF);
        EXPECT_EQ(pActiveOverlayList->pOverlays[49].projSize, 7);
        EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 0x87654321);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 0);
    });
}
