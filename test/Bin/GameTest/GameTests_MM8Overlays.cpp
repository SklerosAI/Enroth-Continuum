#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8OverlaySnapshot.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIPopup.h"

#include "Io/Mouse.h"

#include "Library/LodFormats/LodFormats.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Math/TrigLut.h"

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
        pParty->pCharacters[4].setSpellKnown(*mm8::engineSpell(c.spell)); // Declared learned-spell metadata fixture.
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
    const auto captured = captureMM8CharacterBuffs(caster);
    EXPECT_EQ(captured.buffs[6].overlayId, 60);
    EXPECT_EQ(captured.buffs[6].caster, 0);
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

GAME_TEST(MM8PersonalBuffs, AllTwentyPotionsUseNativeMetadataThroughTheFifthPortrait) {
    createCaster(game);
    clearMonsters(game);
    const std::array<size_t, 5> members = {0, 49, 7, 12, 28};
    for (size_t index : members)
        if (index != 0)
            pParty->pCharacters.rosterAt(index) = pParty->pCharacters.rosterAt(0);
    pParty->pCharacters.setActiveRosterIds(members);
    GameUI_LoadPlayerPortraitsAndVoices();
    struct Case { ItemId item; CharacterBuff buff; bool master; };
    const std::array cases = {
        Case{ITEM_POTION_HASTE, CHARACTER_BUFF_HASTE, true},
        Case{ITEM_POTION_HEROISM, CHARACTER_BUFF_HEROISM, true},
        Case{ITEM_POTION_BLESS, CHARACTER_BUFF_BLESS, true},
        Case{ITEM_POTION_STONESKIN, CHARACTER_BUFF_STONESKIN, true},
        Case{ITEM_POTION_WATER_BREATHING, CHARACTER_BUFF_WATER_WALK, true},
        Case{ITEM_POTION_PRESERVATION, CHARACTER_BUFF_PRESERVATION, false},
        Case{ITEM_POTION_SHIELD, CHARACTER_BUFF_SHIELD, false},
        Case{ITEM_POTION_MIGHT_BOOST, CHARACTER_BUFF_STRENGTH, false},
        Case{ITEM_POTION_INTELLECT_BOOST, CHARACTER_BUFF_INTELLIGENCE, false},
        Case{ITEM_POTION_PERSONALITY_BOOST, CHARACTER_BUFF_PERSONALITY, false},
        Case{ITEM_POTION_ENDURANCE_BOOST, CHARACTER_BUFF_ENDURANCE, false},
        Case{ITEM_POTION_SPEED_BOOST, CHARACTER_BUFF_SPEED, false},
        Case{ITEM_POTION_ACCURACY_BOOST, CHARACTER_BUFF_ACCURACY, false},
        Case{ITEM_POTION_LUCK_BOOST, CHARACTER_BUFF_LUCK, false},
        Case{ITEM_POTION_FIRE_RESISTANCE, CHARACTER_BUFF_RESIST_FIRE, false},
        Case{ITEM_POTION_AIR_RESISTANCE, CHARACTER_BUFF_RESIST_AIR, false},
        Case{ITEM_POTION_WATER_RESISTANCE, CHARACTER_BUFF_RESIST_WATER, false},
        Case{ITEM_POTION_EARTH_RESISTANCE, CHARACTER_BUFF_RESIST_EARTH, false},
        Case{ITEM_POTION_MIND_RESISTANCE, CHARACTER_BUFF_RESIST_MIND, false},
        Case{ITEM_POTION_BODY_RESISTANCE, CHARACTER_BUFF_RESIST_BODY, false},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(std::to_underlying(c.item));
        for (Character &member : pParty->pCharacters)
            member.pCharacterBuffs[c.buff].Reset();
        Character &target = pParty->pCharacters[4];
        target.conditions.reset(CONDITION_WEAK);
        target.timeToRecovery = 0_ticks;
        pParty->pPickedItem = Item(c.item);
        pParty->pPickedItem.potionPower = 7;
        const Time before = pParty->GetPlayingTime();
        const Pointi portrait = mm8HudPortraitPosition(4) + Pointi(31, 40);
        game.pressAndReleaseButton(BUTTON_RIGHT, portrait.x, portrait.y);
        game.tick();
        const SpellBuff &buff = target.pCharacterBuffs[c.buff];
        ASSERT_TRUE(buff.Active());
        EXPECT_EQ(buff.expireTime, before + Duration::fromMinutes(210));
        EXPECT_EQ(buff.power, c.master ? 5 : 21);
        EXPECT_EQ(buff.skillMastery, c.master ? MASTERY_MASTER : MASTERY_NONE);
        EXPECT_EQ(buff.caster, 0); // Literal personal token, independent of caster slot and retained roster28.
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_FALSE(buff.isGM);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        for (int slot = 0; slot < 4; ++slot)
            EXPECT_FALSE(pParty->pCharacters[slot].pCharacterBuffs[c.buff].Active());
        EXPECT_NO_THROW(captureMM8CharacterBuffs(target));
    }
}

GAME_TEST(MM8PersonalBuffs, FifthCasterBlessKeepsLiteralMetadataAcrossRosterCompaction) {
    createCaster(game);
    clearMonsters(game);
    const std::array<size_t, 5> members = {0, 49, 7, 12, 28};
    for (size_t index : members)
        if (index != 0)
            pParty->pCharacters.rosterAt(index) = pParty->pCharacters.rosterAt(0);
    pParty->pCharacters.setActiveRosterIds(members);
    GameUI_LoadPlayerPortraitsAndVoices();
    Character &caster = pParty->pCharacters[4];
    caster.setSkillValue(SKILL_SPIRIT, CombinedSkillValue(4, MASTERY_MASTER));
    caster.setSpellKnown(SPELL_SPIRIT_BLESS, true);
    caster.mana = 1000;
    caster.timeToRecovery = 0_ticks;
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(SPELL_SPIRIT_BLESS), 4);
    game.tick();
    for (Character &member : pParty->pCharacters) {
        const SpellBuff &buff = member.pCharacterBuffs[CHARACTER_BUFF_BLESS];
        ASSERT_TRUE(buff.Active());
        EXPECT_EQ(buff.power, 9);
        EXPECT_EQ(buff.caster, 0);
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_NO_THROW(captureMM8CharacterBuffs(member));
    }
    const auto before = captureMM8CharacterBuffs(pParty->pCharacters.rosterAt(28));
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 3>{49, 7, 28});
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(2), 28u);
    EXPECT_EQ(captureMM8CharacterBuffs(pParty->pCharacters[2]), before);
}

GAME_TEST(MM8PersonalBuffs, CaptureDoesNotConsumeHasteExpiryOrCauseWeaknessFromReset) {
    createCaster(game);
    clearMonsters(game);
    Character &hero = pParty->pCharacters[0];
    hero.conditions.reset(CONDITION_WEAK);
    SpellBuff &haste = hero.pCharacterBuffs[CHARACTER_BUFF_HASTE];
    haste.expireTime = pParty->GetPlayingTime() - 1_ticks;
    haste.power = 5;
    haste.skillMastery = MASTERY_MASTER;
    haste.caster = 0;
    haste.overlayId = 0;
    EXPECT_TRUE(haste.IsBuffExpiredToTime(pParty->GetPlayingTime()));
    ASSERT_TRUE(haste.Expired());
    EXPECT_NO_THROW(captureMM8CharacterBuffs(hero));
    EXPECT_TRUE(haste.Expired()); // Capture must not consume the live weakness notification.
    game.tick(4);
    EXPECT_TRUE(hero.conditions.has(CONDITION_WEAK));
    EXPECT_FALSE(haste.Active());
    EXPECT_FALSE(haste.Expired());
    EXPECT_NO_THROW(captureMM8CharacterBuffs(hero));
    hero.conditions.reset(CONDITION_WEAK);
    haste.Reset();
    game.tick(4);
    EXPECT_FALSE(hero.conditions.has(CONDITION_WEAK));
    EXPECT_NO_THROW(captureMM8CharacterBuffs(hero));
}

GAME_TEST(MM8PersonalBuffs, TargetedSpellsRetainTheFifthCharacterAndLiteralSource) {
    createCaster(game);
    clearMonsters(game);
    const std::array<size_t, 5> members = {0, 49, 7, 12, 28};
    for (size_t index : members)
        if (index != 0)
            pParty->pCharacters.rosterAt(index) = pParty->pCharacters.rosterAt(0);
    pParty->pCharacters.setActiveRosterIds(members);
    GameUI_LoadPlayerPortraitsAndVoices();
    struct Case { SpellId spell; Skill skill; Mastery mastery; CharacterBuff buff; };
    const std::array cases = {
        Case{SPELL_SPIRIT_BLESS, SKILL_SPIRIT, MASTERY_NOVICE, CHARACTER_BUFF_BLESS},
        Case{SPELL_SPIRIT_FATE, SKILL_SPIRIT, MASTERY_NOVICE, CHARACTER_BUFF_FATE},
        Case{SPELL_SPIRIT_PRESERVATION, SKILL_SPIRIT, MASTERY_EXPERT, CHARACTER_BUFF_PRESERVATION},
        Case{SPELL_BODY_REGENERATION, SKILL_BODY, MASTERY_EXPERT, CHARACTER_BUFF_REGENERATION},
        Case{SPELL_BODY_HAMMERHANDS, SKILL_BODY, MASTERY_MASTER, CHARACTER_BUFF_HAMMERHANDS},
        Case{SPELL_DARK_PAIN_REFLECTION, SKILL_DARK, MASTERY_EXPERT, CHARACTER_BUFF_PAIN_REFLECTION},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(std::to_underlying(c.spell));
        Character &caster = pParty->pCharacters[0];
        caster.setSkillValue(c.skill, CombinedSkillValue(4, c.mastery));
        caster.setSpellKnown(c.spell, true);
        caster.mana = 1000;
        caster.timeToRecovery = 0_ticks;
        for (Character &member : pParty->pCharacters)
            member.pCharacterBuffs[c.buff].Reset();
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(c.spell), 0);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
        game.tick();
        const SpellBuff &buff = pParty->pCharacters.rosterAt(28).pCharacterBuffs[c.buff];
        ASSERT_TRUE(buff.Active());
        EXPECT_EQ(buff.caster, 0);
        EXPECT_EQ(buff.overlayId, c.buff == CHARACTER_BUFF_HAMMERHANDS ? 4 : 0);
        for (size_t index : {0u, 49u, 7u, 12u})
            EXPECT_FALSE(pParty->pCharacters.rosterAt(index).pCharacterBuffs[c.buff].Active());
        EXPECT_NO_THROW(captureMM8CharacterBuffs(pParty->pCharacters.rosterAt(28)));
    }
}

GAME_TEST(MM8PersonalBuffs, NativeReplacementPreservesFlagsAndBoundsPhysicalRelease) {
    createCaster(game);
    clearMonsters(game);
    game.runGameRoutine([&] {
        SpellBuff &buff = pParty->pCharacters[0].pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS];
        buff.Reset();
        const Time expiry = pParty->GetPlayingTime() + Duration::fromHours(2);
        ASSERT_TRUE(mm8::applyPersonalBuff(&buff, expiry, MASTERY_NONE, 65535, 50));
        buff.isGM = true; // Set preserves this flag even though audited personal producers do not set it.
        auto &overlay = pActiveOverlayList->pOverlays[49];
        overlay.mm8OpaqueWord = 0xBEEF;
        overlay.projSize = 7;
        pActiveOverlayList->mm8OpaqueTail = 0x87654321;
        pActiveOverlayList->mm8Redraw = 0;
        EXPECT_FALSE(mm8::applyPersonalBuff(&buff, expiry - 1_ticks, MASTERY_GRANDMASTER, 7, 0));
        EXPECT_EQ(buff.expireTime, expiry);
        EXPECT_EQ(buff.power, 65535);
        EXPECT_EQ(buff.overlayId, 50);
        EXPECT_TRUE(buff.isGM);
        EXPECT_EQ(overlay.projSize, 7);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 0);
        EXPECT_TRUE(mm8::applyPersonalBuff(&buff, expiry, MASTERY_NONE, 3, 60));
        EXPECT_EQ(buff.power, 3);
        EXPECT_EQ(buff.skillMastery, MASTERY_NONE);
        EXPECT_EQ(buff.overlayId, 60);
        EXPECT_EQ(buff.caster, 0);
        EXPECT_TRUE(buff.isGM);
        EXPECT_EQ(overlay.projSize, 0);
        EXPECT_EQ(overlay.mm8OpaqueWord, 0xBEEF);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 1);
        overlay.projSize = 9;
        pActiveOverlayList->mm8Redraw = 0;
        EXPECT_THROW(mm8::applyPersonalBuff(&buff, expiry, MASTERY_MASTER, 4, 65536), Exception);
        EXPECT_EQ(buff.overlayId, 60);
        EXPECT_EQ(buff.power, 3);
        EXPECT_TRUE(mm8::applyPersonalBuff(&buff, expiry + 1_ticks, MASTERY_MASTER, 4));
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_TRUE(buff.isGM);
        EXPECT_EQ(overlay.projSize, 9);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 0);
        EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 0x87654321);
    });
}

GAME_TEST(MM8PersonalBuffs, InvalidHeldPotionRefusesBeforeEffectRecoveryOrConsumption) {
    createCaster(game);
    clearMonsters(game);
    Character &hero = pParty->pCharacters[0];
    hero.pCharacterBuffs[CHARACTER_BUFF_BLESS].Reset();
    hero.timeToRecovery = 0_ticks;
    const auto before = captureMM8CharacterBuffs(hero);
    Item potion;
    mm8::setItemIdIntoNull(&potion, ITEM_POTION_BLESS, std::to_underlying(ITEM_IDENTIFIED));
    potion.potionPower = 7;
    pParty->setHoldingItem(potion);
    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord.has_value());
    const auto backing = *pParty->pPickedItem.mm8RawRecord;
    pParty->pPickedItem.maxCharges = 256;
    const Pointi portrait = mm8HudPortraitPosition(0) + Pointi(31, 40);
    game.runGameRoutine([&] {
        mouse->setPosition(portrait);
        rightClickItemActionPerformed = false;
        EXPECT_THROW(tryUseItemOnPortrait(portrait), Exception);
        EXPECT_EQ(captureMM8CharacterBuffs(hero), before);
        EXPECT_EQ(hero.timeToRecovery, 0_ticks);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_POTION_BLESS);
        EXPECT_EQ(pParty->pPickedItem.potionPower, 7);
        EXPECT_EQ(pParty->pPickedItem.maxCharges, 256);
        ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord.has_value());
        EXPECT_TRUE(std::ranges::equal(pParty->pPickedItem.mm8RawRecord->bytes(), backing.bytes()));
    });
    pParty->pPickedItem.maxCharges = 0; // Restore a supported cursor for ordinary fixture teardown.
}

GAME_TEST(MM8BuffLifecycle, NativeReplacementOrderingPreservesFlagsAndWholeOverlayOwnersAcrossBothSettersAndModes) {
    createCaster(game);
    clearMonsters(game);
    const bool previous = engine->config->gameplay.FixStrongerShorterBuff.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixStrongerShorterBuff.setValue(previous));
    game.runGameRoutine([&] {
        const auto originalOverlays = *pActiveOverlayList;
        MM_AT_SCOPE_EXIT(*pActiveOverlayList = originalOverlays);
        ASSERT_FALSE(pOverlayTable->overlays.empty());
        const MM8OverlayContext context(GameTitle::MM8, pOverlayTable->overlays.size());
        MM8OverlayRecord backing(Blob::fromString(std::string(MM8OverlayRecord::byteSize, '\0')));
        for (int slot = 0; slot < MM8OverlayRecord::count; ++slot) {
            backing.setWord(slot, 0, 0xBE00 + slot);
            backing.setWord(slot, 2, 0);
            backing.setWord(slot, 4, 9);
            backing.setWord(slot, 6, 123);
            backing.setWord(slot, 8, 456);
            backing.setWord(slot, 10, 567);
            backing.setWord(slot, 12, 0);
            backing.setWord(slot, 14, 0xA5A5);
            backing.setDamageBits(slot, 0xE1000000u + slot);
        }
        backing.setTail(0, 0x87654321);
        backing.setTail(1, 0);
        const auto bytes = [](const MM8OverlayRecord &record) {
            return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
        };
        const auto signature = [](const SpellBuff &buff) {
            return std::tuple(buff.expireTime.ticks(), buff.power, buff.skillMastery, buff.overlayId, buff.caster, buff.isGM);
        };
        constexpr std::array oldHandles = {0, 1, 50, 51, 65535};
        int rows = 0, acceptedRows = 0, refusedRows = 0, physicalReleases = 0, sameMetadata = 0, unownedMetadata = 0;
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixStrongerShorterBuff.setValue(fixed);
            for (bool personal : {false, true}) {
                for (int expiryDelta : {-1, 0, 1}) {
                    for (int powerDelta : {-1, 0, 1}) {
                        SCOPED_TRACE(fmt::format("fixed={} personal={} expiryDelta={} powerDelta={}", fixed, personal, expiryDelta, powerDelta));
                        applyMM8Overlays(backing, context, pActiveOverlayList);
                        const int oldHandle = oldHandles[rows % oldHandles.size()];
                        const int newHandle = rows % 3 == 0 ? oldHandle : oldHandle == 50 ? 1 : 50;
                        const Time oldExpiry = pParty->GetPlayingTime() + Duration::fromHours(2);
                        SpellBuff buff;
                        buff.expireTime = oldExpiry;
                        buff.power = 100;
                        buff.skillMastery = MASTERY_MASTER;
                        buff.overlayId = oldHandle;
                        buff.caster = personal ? 0 : 7;
                        buff.isGM = true; // Setter retention fixture, independent of flags emitted by native personal producers.
                        auto expected = buff;
                        auto expectedOverlays = backing;
                        const bool accepts = expiryDelta >= 0 || (fixed && powerDelta > 0);
                        const Mastery mastery = personal ? MASTERY_NONE : MASTERY_GRANDMASTER;
                        if (accepts) {
                            expected.expireTime = oldExpiry + Duration::fromTicks(expiryDelta);
                            expected.power = 100 + powerDelta;
                            expected.skillMastery = mastery;
                            expected.overlayId = newHandle;
                            expected.caster = personal ? 0 : 49;
                            if (oldHandle && oldHandle != newHandle && oldHandle <= MM8OverlayRecord::count) {
                                const int slot = oldHandle - 1;
                                for (int offset = 2; offset <= 14; offset += 2)
                                    expectedOverlays.setWord(slot, offset, 0);
                                expectedOverlays.setDamageBits(slot, 65536);
                                expectedOverlays.setTail(1, 1);
                                ++physicalReleases;
                            }
                            sameMetadata += oldHandle == newHandle;
                            unownedMetadata += oldHandle > MM8OverlayRecord::count && oldHandle != newHandle;
                        }
                        const bool accepted = personal ?
                            mm8::applyPersonalBuff(&buff, oldExpiry + Duration::fromTicks(expiryDelta), mastery, 100 + powerDelta, newHandle) :
                            buff.Apply(oldExpiry + Duration::fromTicks(expiryDelta), mastery, 100 + powerDelta, newHandle, 49);
                        EXPECT_EQ(accepted, accepts);
                        EXPECT_EQ(signature(buff), signature(expected));
                        MM8OverlayRecord captured = backing;
                        captureMM8Overlays(*pActiveOverlayList, backing, context, &captured);
                        EXPECT_EQ(bytes(captured), bytes(expectedOverlays));
                        acceptedRows += accepts;
                        refusedRows += !accepts;
                        ++rows;
                    }
                }
            }
        }
        EXPECT_EQ(rows, 36);
        EXPECT_EQ(acceptedRows, 26);
        EXPECT_EQ(refusedRows, 10);
        EXPECT_GT(physicalReleases, 0);
        EXPECT_GT(sameMetadata, 0);
        EXPECT_GT(unownedMetadata, 0);
        testing::Test::RecordProperty("initialized_games", 1);
        testing::Test::RecordProperty("native_setter_reapplication_rows", rows);
        testing::Test::RecordProperty("native_setter_acceptances", acceptedRows);
        testing::Test::RecordProperty("native_setter_refusals", refusedRows);
        testing::Test::RecordProperty("bounded_physical_overlay_releases", physicalReleases);
        testing::Test::RecordProperty("retained_same_overlay_metadata", sameMetadata);
        testing::Test::RecordProperty("ignored_unowned_overlay_metadata", unownedMetadata);
    });
}

namespace actor_extension_lifecycle {
using State = std::tuple<int64_t, int, int, int, int, bool>;
State state(const SpellBuff &buff) {
    return {buff.expireTime.ticks(), buff.power, std::to_underlying(buff.skillMastery), buff.overlayId, buff.caster, buff.isGM};
}
void ready(EngineController &game, int slot) {
    game.goToGame();
    for (int frame = 0; frame < 1200 && pParty->pCharacters[slot].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[slot].timeToRecovery, 0_ticks);
}
void point(EngineController &game, int target) {
    SCOPED_TRACE(fmt::format("physical target={} state={} hp={}", target, std::to_underlying(pActors[target].aiState), pActors[target].hp));
    try {
        game.pointMouseAtActor(target);
        return;
    } catch (const Exception &) {
        // Near targets and their earned corpses can cover the center probe. Pick actual visible pixels instead.
    }
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    ASSERT_NE(viewport, pPrimaryWindow->vButtons.end());
    const Recti rect = (*viewport)->rect;
    for (int y = rect.y + rect.h - 3; y >= rect.y; y -= 4) {
        for (int x = rect.x + 2; x < rect.x + rect.w; x += 4) {
            const auto picked = engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(), x, y, &vis_anything_filter, &vis_face_filter);
            if (picked.pid != Pid::actor(target))
                continue;
            game.moveMouse({x, y});
            game.tick();
            if (engine->PickMouseForTargeting().pid == Pid::actor(target))
                return;
        }
    }
    FAIL() << "No native viewport pixel reaches the declared physical actor";
}
void cast(EngineController &game, int slot, SpellId spell, int target) {
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_NO_FATAL_FAILURE(ready(game, slot));
    const int mana = pParty->pCharacters[slot].mana;
    game.castSpell(slot, spell); // Actual school/page/icon/confirmation, then native actor picker and physical impact.
    ASSERT_NO_FATAL_FAILURE(point(game, target));
    game.pressAndReleaseButton(BUTTON_LEFT);
    for (int frame = 0; frame < 30 && pActors[target].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Inactive(); ++frame)
        game.tick();
    EXPECT_EQ(pParty->pCharacters[slot].mana, mana - pSpellDatas[spell].mana_per_skill[MASTERY_MASTER]);
    EXPECT_TRUE(pActors[target].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Active());
}
void expectApplied(const SpellBuff &buff, Time earliest, Time latest, Duration duration) {
    const Time applied = buff.expireTime - duration;
    EXPECT_GE(applied, earliest);
    EXPECT_LE(applied, latest);
    EXPECT_EQ(buff.power, 0);
    EXPECT_EQ(buff.skillMastery, MASTERY_MASTER);
    EXPECT_EQ(buff.overlayId, 0);
    EXPECT_EQ(buff.caster, -1);
    EXPECT_FALSE(buff.isGM);
}
void pass(EngineController &game) {
    if (pTurnEngine->turn_stage == TE_MOVEMENT ||
        (pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() && !pParty->activeCharacter().timeToRecovery))
        game.pressAndReleaseKey(PlatformKey::KEY_B);
    game.tick();
}
void kill(EngineController &game, int target) {
    // Actual attacks earn death. The source's accuracy/might and target HP are declared prerequisites, not earned progression.
    for (int attempt = 0; attempt < 20 && pActors[target].aiState != Dying && pActors[target].aiState != Dead; ++attempt) {
        if (pParty->bTurnBasedModeOn) {
            for (int frame = 0; frame < 1000 && (pTurnEngine->turn_stage != TE_ATTACK || !pParty->hasActiveCharacter() ||
                pParty->activeCharacter().timeToRecovery > 0_ticks); ++frame)
                pass(game);
        } else {
            ASSERT_NO_FATAL_FAILURE(ready(game, 0));
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
            game.tick();
        }
        ASSERT_NO_FATAL_FAILURE(point(game, target));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
    }
    ASSERT_TRUE(pActors[target].aiState == Dying || pActors[target].aiState == Dead);
    ASSERT_EQ(pActors[target].hp, 0);
}
} // namespace actor_extension_lifecycle

GAME_TEST(MM8ActorBuffLifecycle, ActualBlindAndDarkGraspExpireAndClearOnEarnedDeathInRealtimeAndTurnBasedFromOneGame) {
    namespace a = actor_extension_lifecycle;
    createCaster(game);
    clearMonsters(game);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90); // Declared stable scene, not natural travel.
    for (auto &actor : pActors)
        actor.aiState = Removed;
    const Character prototype = pParty->pCharacters[0];
    pParty->pCharacters.rosterAt(49) = prototype;
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 49});
    auto &lich = pParty->pCharacters[0];
    lich.classType = CLASS_MM8_LICH;
    lich.mm8ClassForm.reset();
    lich.setSpellKnown(SPELL_DARK_DARK_GRASP);
    auto &elf = pParty->pCharacters[1];
    elf.classType = CLASS_MM8_PATRIARCH;
    elf.mm8ClassForm.reset();
    elf.setSpellKnown(SPELL_DARK_ELF_BLIND); // Learning/class/rank prerequisites compose the existing111-spell acquisition catalogue.
    GameUI_LoadPlayerPortraitsAndVoices();
    int contexts = 0, acquired = 0, expired = 0, deaths = 0;
    for (bool death : {false, true}) {
        for (bool turnBased : {false, true}) {
            SCOPED_TRACE(fmt::format("death={} turnBased={}", death, turnBased));
            game.goToGame();
            if (pParty->bTurnBasedModeOn) {
                game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
                game.tick();
            }
            ASSERT_FALSE(pParty->bTurnBasedModeOn);
            for (auto &actor : pActors)
                actor.aiState = Removed;
            const int rank = death ? 10 : 1;
            lich.setSkillValue(SKILL_DARK, CombinedSkillValue(rank, MASTERY_MASTER));
            elf.setSkillValue(SKILL_DARK_ELF_ABILITY, CombinedSkillValue(rank, MASTERY_MASTER));
            for (auto &body : pParty->pCharacters) {
                body.mana = 50000;
                body._stats[ATTRIBUTE_MIGHT] = 2000;
                body._stats[ATTRIBUTE_ACCURACY] = 2000;
            }
            const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
            const Vec3f left(-facing.y, facing.x, 0);
            const int distance = death ? 150 : 700;
            const int sideways = death ? 100 : 200; // Death contexts must be in ordinary melee reach before actual attack input.
            const int blind = game.spawnMonster(pParty->pos + facing * distance + left * sideways, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
            const int grasp = game.spawnMonster(pParty->pos + facing * distance - left * sideways, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
            for (int target : {blind, grasp}) {
                pActors[target].hp = death ? 1 : 10000;
                pActors[target].monsterInfo.attack1DamageDiceRolls = 20;
                pActors[target].monsterInfo.attack1DamageDiceSides = 1;
                pActors[target].monsterInfo.attack1DamageBonus = 3; // Deterministic production-method damage observation, not a natural attack profile.
            }
            const Time beforeBlind = pParty->GetPlayingTime();
            ASSERT_NO_FATAL_FAILURE(a::cast(game, 1, SPELL_DARK_ELF_BLIND, blind));
            const Time afterBlind = pParty->GetPlayingTime();
            const Time beforeGrasp = pParty->GetPlayingTime();
            ASSERT_NO_FATAL_FAILURE(a::cast(game, 0, SPELL_DARK_DARK_GRASP, grasp));
            const Time afterGrasp = pParty->GetPlayingTime();
            const Duration duration = Duration::fromMinutes(5 * rank);
            a::expectApplied(pActors[blind].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY], beforeBlind, afterBlind, duration);
            a::expectApplied(pActors[blind].mm8Buffs[ACTOR_BUFF_MM8_WANDER], beforeBlind, afterBlind, duration);
            a::expectApplied(pActors[grasp].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY], beforeGrasp, afterGrasp, duration);
            a::expectApplied(pActors[grasp].mm8Buffs[ACTOR_BUFF_MM8_DAMAGE_HALVED], beforeGrasp, afterGrasp, duration);
            EXPECT_EQ(pActors[grasp]._43B3E0_CalcDamage(ABILITY_ATTACK1), 13);
            acquired += 4;
            if (turnBased) {
                game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
                game.tick();
                ASSERT_TRUE(pParty->bTurnBasedModeOn);
            }
            if (death) {
                for (int target : {blind, grasp}) {
                    ASSERT_TRUE(pActors[target].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].Active());
                    ASSERT_NO_FATAL_FAILURE(a::kill(game, target));
                    for (const auto &buff : pActors[target].buffs)
                        EXPECT_EQ(a::state(buff), a::state(SpellBuff()));
                    for (const auto &buff : pActors[target].mm8Buffs)
                        EXPECT_EQ(a::state(buff), a::state(SpellBuff()));
                    ++deaths;
                }
            } else {
                const Time deadline = std::max(pActors[blind].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].expireTime,
                    pActors[grasp].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].expireTime);
                for (int frame = 0; frame < 6000 && pParty->GetPlayingTime() <= deadline; ++frame) {
                    if (turnBased)
                        a::pass(game);
                    else
                        game.tick();
                }
                ASSERT_GT(pParty->GetPlayingTime(), deadline);
                game.tick(2); // Native actor ticking follows the committed ordinary clock/turn transaction.
                for (int target : {blind, grasp}) {
                    for (ActorBuff key : pActors[target].mm8Buffs.indices()) {
                        const auto &buff = pActors[target].mm8Buffs[key];
                        const bool applied = key == ACTOR_BUFF_MM8_MELEE_ONLY ||
                            (target == blind ? key == ACTOR_BUFF_MM8_WANDER : key == ACTOR_BUFF_MM8_DAMAGE_HALVED);
                        // Runtime Expired(-1) represents native cleared time. Expiry retains the literal source and flag.
                        const a::State expected = applied ? a::State{-1, 0, 0, 0, -1, false} : a::state(SpellBuff());
                        EXPECT_EQ(a::state(buff), expected);
                        EXPECT_FALSE(buff.Active());
                    }
                }
                EXPECT_EQ(pActors[grasp]._43B3E0_CalcDamage(ABILITY_ATTACK1), 23);
                expired += 4;
            }
            ++contexts;
        }
    }
    if (pParty->bTurnBasedModeOn) {
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
    }
    EXPECT_EQ(contexts, 4);
    EXPECT_EQ(acquired, 16);
    EXPECT_EQ(expired, 8);
    EXPECT_EQ(deaths, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actor_extension_lifecycle_contexts", contexts);
    testing::Test::RecordProperty("actual_acquired_extension_records", acquired);
    testing::Test::RecordProperty("naturally_expired_extension_records", expired);
    testing::Test::RecordProperty("earned_actor_deaths", deaths);
}

namespace actor_metadata_boundary {
std::vector<Actor_MM8> nativeActors(const Blob &compressed) {
    const Blob data = lod::decodeCompressedData(compressed);
    if (data.size() < sizeof(LocationHeader_MM7))
        throw Exception("Native outdoor delta has no complete location header");
    LocationHeader_MM7 header{};
    memcpy(&header, data.data(), sizeof(header));
    // Native unsized map arrays precede the actor count. Read their declared lengths, not a runtime actor snapshot oracle.
    const size_t offset = sizeof(header) + 2 * 88 * 11 + 4 * static_cast<size_t>(header.totalFacesCount) +
        2 * static_cast<size_t>(header.decorationCount);
    if (offset > data.size() || data.size() - offset < sizeof(uint32_t))
        throw Exception("Native outdoor delta has no bounded actor count");
    uint32_t count = 0;
    memcpy(&count, data.str().data() + offset, sizeof(count));
    if (count > (data.size() - offset - sizeof(count)) / sizeof(Actor_MM8))
        throw Exception("Native outdoor actor records exceed the emitted map delta");
    std::vector<Actor_MM8> result(count);
    memcpy(result.data(), data.str().data() + offset + sizeof(count), count * sizeof(Actor_MM8));
    return result;
}
std::vector<Actor_MM8> capturedActors() {
    const auto deltas = captureMM8MapDeltas(pParty->GetPlayingTime());
    const auto found = deltas.find("pbp.ddm");
    if (found == deltas.end())
        throw Exception("The production map-save capture omitted the actual PBP scene");
    return nativeActors(found->second);
}
using NativeState = std::tuple<int64_t, int, int, int, int, int>;
NativeState state(const SpellBuff_MM7 &buff) {
    return {buff.expireTime, buff.power, buff.skillMastery, buff.overlayId, buff.caster, buff.isGM};
}
void expectRecords(const std::vector<Actor_MM8> &native, int blind, int grasp, bool expired) {
    ASSERT_EQ(native.size(), pActors.size());
    for (int target : {blind, grasp}) {
        SCOPED_TRACE(fmt::format("actual actor={} expired={}", target, expired));
        EXPECT_EQ(state(native[target].actorBuffZeroUnused), (NativeState{}));
        for (int slot = 1; slot <= 29; ++slot) {
            const bool acquired = target == blind ? slot == 22 || slot == 24 : slot == 7 || slot == 21 || slot == 22 || slot == 23;
            SCOPED_TRACE(fmt::format("native actor buff slot={}", slot));
            NativeState expected{};
            if (acquired && !expired) {
                const SpellBuff &live = slot >= 22 ? pActors[target].mm8Buffs[static_cast<ActorBuff>(
                    std::to_underlying(ACTOR_BUFF_FIRST_MM8) + slot - 22)] :
                    pActors[target].buffs[slot == 7 ? ACTOR_BUFF_SLOWED : ACTOR_BUFF_HALVED_ARMOR];
                expected = {live.expireTime.ticks(), slot == 7 ? 4 : 0, std::to_underlying(MASTERY_MASTER), 0, 0, 0};
            }
            // Owned native Blind/Dark Grasp setters write literal caster0. Native expiry writes time0 and retains that byte.
            EXPECT_EQ(state(native[target].buffs[slot - 1]), expected);
        }
    }
}
} // namespace actor_metadata_boundary

GAME_TEST(MM8ActorBuffMetadata, ActualBlindDarkGraspAndExpiryEmitNativeMapRecordsFromOneGame) {
    namespace a = actor_extension_lifecycle;
    namespace m = actor_metadata_boundary;
    createCaster(game);
    clearMonsters(game);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90); // Stable declared scene, not natural travel.
    for (auto &actor : pActors)
        actor.aiState = Removed;
    pParty->pCharacters.rosterAt(49) = pParty->pCharacters[0];
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 49});
    auto &lich = pParty->pCharacters[0];
    lich.classType = CLASS_MM8_LICH;
    lich.mm8ClassForm.reset();
    lich.setSpellKnown(SPELL_DARK_DARK_GRASP);
    lich.setSkillValue(SKILL_DARK, CombinedSkillValue(1, MASTERY_MASTER));
    auto &elf = pParty->pCharacters[1];
    elf.classType = CLASS_MM8_PATRIARCH;
    elf.mm8ClassForm.reset();
    elf.setSpellKnown(SPELL_DARK_ELF_BLIND);
    elf.setSkillValue(SKILL_DARK_ELF_ABILITY, CombinedSkillValue(1, MASTERY_MASTER));
    for (auto &body : pParty->pCharacters)
        body.mana = 50000; // Legal source/learning/rank prerequisites, actual paid book casts acquire every measured record.
    GameUI_LoadPlayerPortraitsAndVoices();
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-facing.y, facing.x, 0);
    const int blind = game.spawnMonster(pParty->pos + facing * 700 + left * 200, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    const int grasp = game.spawnMonster(pParty->pos + facing * 700 - left * 200, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[blind].hp = pActors[grasp].hp = 10000;
    ASSERT_NO_FATAL_FAILURE(a::cast(game, 1, SPELL_DARK_ELF_BLIND, blind));
    ASSERT_NO_FATAL_FAILURE(a::cast(game, 0, SPELL_DARK_DARK_GRASP, grasp));
    ASSERT_NO_FATAL_FAILURE(m::expectRecords(m::capturedActors(), blind, grasp, false));
    const Time deadline = std::max(pActors[blind].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].expireTime,
        pActors[grasp].mm8Buffs[ACTOR_BUFF_MM8_MELEE_ONLY].expireTime);
    for (int frame = 0; frame < 6000 && pParty->GetPlayingTime() <= deadline; ++frame)
        game.tick();
    ASSERT_GT(pParty->GetPlayingTime(), deadline);
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(m::expectRecords(m::capturedActors(), blind, grasp, true));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_actor_buff_acquisitions", 6);
    testing::Test::RecordProperty("native_map_wire_observations", 12);
    testing::Test::RecordProperty("all_native_actor_slots_checked", 120);
}
