#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"

#include "Engine/AttackList.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8OverlaySnapshot.h"
#include "Engine/Snapshots/MM8PartyBuffs.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UIRest.h"

#include "Io/Mouse.h"

#include "Library/LodFormats/LodFormats.h"
#include "Library/Random/RandomEngine.h"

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

GAME_TEST(MM8Overlays, BuffExpiryReplacementAndResetLeaveOverlaysAlone) {
    // A party buff cast by another member, or reset, cut short the portrait animation in the slot named by its caster.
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
        buff.Apply(now + Duration::fromHours(4), MASTERY_MASTER, 7, 49, 0); // Another caster's metadata word.
        buff.Reset();
        EXPECT_EQ(overlay.mm8OpaqueWord, 0xBEEF);
        EXPECT_EQ(overlay.animLength, 123);
        EXPECT_EQ(overlay.projSize, 7);
        EXPECT_EQ(pActiveOverlayList->mm8Redraw, 0);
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

namespace mm8_metadata_profile {
namespace a = actor_extension_lifecycle;
namespace m = actor_metadata_boundary;
constexpr uint32_t blindGroup = 250719, graspGroup = 250720;
constexpr std::array<PartyBuff, 3> partyKeys = {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_WATER_WALK};
constexpr std::array<size_t, 3> nativeKeys = {5, 6, 18};

int target(uint32_t group) {
    const auto found = std::ranges::find(pActors, group, &Actor::group);
    if (found == pActors.end())
        throw Exception("Saved native metadata actor group {} is missing", group);
    return found->id;
}
MM8PartyBuff partyState(const SpellBuff &buff) {
    int64_t time = buff.expireTime.ticks();
    if (time == -1 && buff.power == 0 && buff.skillMastery == MASTERY_NONE && buff.overlayId == 0)
        time = 0;
    return {time, buff.power, static_cast<uint64_t>(std::to_underlying(buff.skillMastery)), buff.overlayId,
        static_cast<uint64_t>(buff.caster + 1), buff.isGM};
}
std::array<MM8PartyBuff, 3> partyStates() {
    std::array<MM8PartyBuff, 3> result;
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = partyState(pParty->pPartyBuffs[partyKeys[i]]);
    return result;
}
MM8OverlayRecord overlayRecord() {
    MM8OverlayRecord result(Blob::fromString(std::string(MM8OverlayRecord::byteSize, '\0')));
    captureMM8Overlays(*pActiveOverlayList, result, MM8OverlayContext(GameTitle::MM8, pOverlayTable->overlays.size()), &result);
    return result;
}
std::string overlayBytes(const MM8OverlayRecord &record) {
    return {reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size()};
}
void expectCanary(const MM8OverlayRecord &record) {
    EXPECT_EQ(record.word(1, 0), 0xBEEF);
    EXPECT_EQ(record.word(1, 2), 0);
    EXPECT_EQ(record.word(1, 4), 171);
    EXPECT_EQ(record.word(1, 6), 0); // Dormant physical record, not an active spell acquisition claim.
    EXPECT_EQ(record.word(1, 8), static_cast<uint16_t>(-71));
    EXPECT_EQ(record.word(1, 10), 129);
    EXPECT_EQ(record.word(1, 14), 6);
    EXPECT_EQ(record.damageBits(1), static_cast<uint32_t>(-123));
    EXPECT_EQ(record.tail(0), 0x13579BDFu);
}
void potion(EngineController &game, int slot) {
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(a::ready(game, slot));
    mm8::setItemIdIntoNull(&pParty->pPickedItem, ITEM_POTION_MIGHT_BOOST); // Declared native consumable source, not an acquisition journey.
    pParty->pPickedItem.potionPower = 100;
    const Time before = pParty->GetPlayingTime();
    const Pointi portrait = mm8HudPortraitPosition(slot) + Pointi(31, 40);
    game.pressAndReleaseButton(BUTTON_RIGHT, portrait.x, portrait.y);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto &buff = pParty->pCharacters[slot].pCharacterBuffs[CHARACTER_BUFF_STRENGTH];
    EXPECT_EQ(buff.expireTime, before + Duration::fromMinutes(3000));
    EXPECT_EQ(buff.power, 300);
    EXPECT_EQ(buff.skillMastery, MASTERY_NONE);
    EXPECT_EQ(buff.overlayId, 0);
    EXPECT_EQ(buff.caster, 0); // Literal personal metadata is distinct from actor/party external-source conventions.
    EXPECT_FALSE(buff.isGM);
}
void paid(EngineController &game, int slot, SpellId spell, Mastery mastery) {
    ASSERT_NO_FATAL_FAILURE(a::ready(game, slot));
    const int before = pParty->pCharacters[slot].mana;
    game.castSpell(slot, spell);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->pCharacters[slot].mana, before - pSpellDatas[spell].mana_per_skill[mastery]);
}
void verify(std::string_view file) {
    const auto saved = fortune_test::saved(file);
    const MM8PartyRecord record(saved->originalPacket().read("party.bin"));
    const auto bank = readMM8PartyBuffs(record);
    for (size_t i = 0; i < partyKeys.size(); ++i)
        EXPECT_EQ(partyState(pParty->pPartyBuffs[partyKeys[i]]), bank.buffs[nativeKeys[i]]);
    EXPECT_EQ(bank.buffs[5].power, 1u); // Source retained0+1 lives in POWER.
    EXPECT_EQ(bank.buffs[5].overlayId, 0u);
    EXPECT_EQ(bank.buffs[5].caster, 0u);
    EXPECT_EQ(bank.buffs[6].overlayId, 1u); // Same source lives in OVERLAY for the protection bank.
    EXPECT_EQ(bank.buffs[6].caster, 0u);
    EXPECT_EQ(bank.buffs[18].caster, 1u); // Water Walk stores the retained source in its own byte.
    EXPECT_EQ(bank.buffs[18].flags, 1u); // Actual grandmaster cast, independent of later occupied compaction.
    EXPECT_EQ(bank.buffs[18].overlayId, 0u);
    const auto nativePersonal = readMM8CharacterBuffs(record.character(12));
    EXPECT_EQ(captureMM8CharacterBuffs(pParty->pCharacters.rosterAt(12)), nativePersonal);
    EXPECT_GT(nativePersonal.buffs[19].expireTimeTicks, 0);
    EXPECT_EQ(nativePersonal.buffs[19].power, 300);
    EXPECT_EQ(nativePersonal.buffs[19].mastery, 0);
    EXPECT_EQ(nativePersonal.buffs[19].caster, 0);
    EXPECT_EQ(nativePersonal.buffs[24].power, 22);
    EXPECT_EQ(nativePersonal.buffs[24].mastery, std::to_underlying(MASTERY_MASTER));
    EXPECT_EQ(nativePersonal.buffs[24].caster, 0);
    EXPECT_EQ(nativePersonal.buffs[24].flags, 0);
    const MM8OverlayRecord overlay(saved->originalPacket().read("overlay.bin"));
    EXPECT_EQ(overlayBytes(overlayRecord()), overlayBytes(overlay));
    ASSERT_NO_FATAL_FAILURE(expectCanary(overlay));
    const auto nativeActors = m::nativeActors(saved->mapDeltas().at("pbp.ddm"));
    const int blind = target(blindGroup), grasp = target(graspGroup);
    ASSERT_NO_FATAL_FAILURE(m::expectRecords(nativeActors, blind, grasp, false));
    for (int index : {blind, grasp})
        for (const auto &buff : pActors[index].mm8Buffs)
            EXPECT_EQ(buff.caster, -1); // Generic reconstruction of native actor byte0 is the external runtime source.
}

void write(EngineController &game) {
    // Append one representative cohort to the existing Hour of Power game. Its original four-party/all-roster receipt remains intact.
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{49, 7, 28, 0, 12});
    auto &lich = pParty->pCharacters.rosterAt(0);
    auto &elf = pParty->pCharacters.rosterAt(12);
    lich.classType = CLASS_MM8_LICH;
    elf.classType = CLASS_MM8_PATRIARCH;
    for (auto *body : {&lich, &elf}) {
        body->mm8ClassForm.reset();
        body->conditions.resetAll();
        body->uLevel = 40;
        body->_stats[ATTRIBUTE_INTELLIGENCE] = 100;
        body->health = body->GetMaxHealth();
        body->mana = body->GetMaxMana();
        body->timeToRecovery = 0_ticks;
    }
    lich.setSkillValue(SKILL_DARK, CombinedSkillValue(40, MASTERY_MASTER));
    for (Skill skill : {SKILL_FIRE, SKILL_AIR, SKILL_WATER})
        lich.setSkillValue(skill, CombinedSkillValue(40, MASTERY_GRANDMASTER));
    for (SpellId spell : {SPELL_DARK_DARK_GRASP, SPELL_AIR_FEATHER_FALL, SPELL_FIRE_PROTECTION_FROM_FIRE, SPELL_WATER_WATER_WALK})
        lich.setSpellKnown(spell);
    elf.setSkillValue(SKILL_DARK_ELF_ABILITY, CombinedSkillValue(40, MASTERY_MASTER));
    elf.setSpellKnown(SPELL_DARK_ELF_BLIND);
    elf.setSpellKnown(SPELL_DARK_ELF_GLAMOUR);
    GameUI_LoadPlayerPortraitsAndVoices();
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90); // Native map loading, declared destination rather than natural travel.
    for (auto &actor : pActors)
        actor.aiState = Removed;
    ASSERT_NO_FATAL_FAILURE(paid(game, 3, SPELL_AIR_FEATHER_FALL, MASTERY_GRANDMASTER));
    ASSERT_NO_FATAL_FAILURE(paid(game, 3, SPELL_FIRE_PROTECTION_FROM_FIRE, MASTERY_GRANDMASTER));
    ASSERT_NO_FATAL_FAILURE(paid(game, 3, SPELL_WATER_WATER_WALK, MASTERY_GRANDMASTER));
    ASSERT_NO_FATAL_FAILURE(paid(game, 4, SPELL_DARK_ELF_GLAMOUR, MASTERY_MASTER));
    ASSERT_NO_FATAL_FAILURE(potion(game, 4));
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-facing.y, facing.x, 0);
    const int blind = game.spawnMonster(pParty->pos + facing * 700 + left * 200, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    const int grasp = game.spawnMonster(pParty->pos + facing * 700 - left * 200, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[blind].group = blindGroup;
    pActors[grasp].group = graspGroup; // Declared retained identity markers, no replacement of acquired effect truth.
    pActors[blind].hp = pActors[grasp].hp = 10000;
    ASSERT_NO_FATAL_FAILURE(a::cast(game, 4, SPELL_DARK_ELF_BLIND, blind));
    ASSERT_NO_FATAL_FAILURE(a::cast(game, 3, SPELL_DARK_DARK_GRASP, grasp));
    ASSERT_NO_FATAL_FAILURE(m::expectRecords(m::capturedActors(), blind, grasp, false));
    auto &canary = pActiveOverlayList->pOverlays[1];
    canary.Reset();
    canary.mm8OpaqueWord = 0xBEEF;
    canary.spriteFrameTime = 171;
    canary.screenSpaceX = -71;
    canary.screenSpaceY = 129;
    canary.projSize = 6;
    canary.fpDamageMod = -123;
    pActiveOverlayList->mm8OpaqueTail = 0x13579BDF;
    pActiveOverlayList->mm8Redraw = 0x2468ACE0; // Declared dormant physical/control backing canary, not generated visual art.
    ASSERT_NO_FATAL_FAILURE(expectCanary(overlayRecord()));
    testing::Test::RecordProperty("metadata_initialized_games", 1);
    testing::Test::RecordProperty("metadata_actual_sources", 7);
    testing::Test::RecordProperty("metadata_actual_actor_records", 6);
}
void continued(EngineController &) {
    ASSERT_NO_FATAL_FAILURE(verify("save000.mm8"));
    testing::Test::RecordProperty("metadata_fresh_reader", 1);
}
void retained(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(verify("quicksave0.mm8"));
    const Blob primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto party = partyStates();
    const auto inactive = captureMM8CharacterBuffs(pParty->pCharacters.rosterAt(12));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(0));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(12));
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {0, 0, 1000}, 0);
    for (auto &actor : pActors)
        actor.aiState = Removed;
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    EXPECT_EQ(partyStates(), party);
    EXPECT_EQ(captureMM8CharacterBuffs(pParty->pCharacters.rosterAt(12)), inactive);
    ASSERT_NO_FATAL_FAILURE(m::expectRecords(m::capturedActors(), target(blindGroup), target(graspGroup), false));
    ASSERT_NO_FATAL_FAILURE(expectCanary(overlayRecord()));
    // The explicit next-day clock is a boundary prerequisite. Native frame/rest consumers perform every observed transaction.
    pParty->playing_time = Time::fromDays(pParty->GetPlayingTime().toDays() + 1) + Duration::fromHours(2) + Duration::fromMinutes(50);
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(m::expectRecords(m::capturedActors(), target(blindGroup), target(graspGroup), true));
    for (auto &actor : pActors)
        actor.aiState = Removed; // Retire the already-measured scene before actual rest input, not an earned-death claim.
    pParty->days_played_without_rest = 1;
    for (auto &body : pParty->pCharacters)
        body.uNumDivineInterventionCastsThisDay = 2;
    pParty->pCharacters.rosterAt(12).uNumDivineInterventionCastsThisDay = 2;
    pParty->SetFood(10);
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick();
    ASSERT_GT(remainingRestTime, 0_ticks);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(pParty->uCurrentHour, 5);
    EXPECT_EQ(pParty->days_played_without_rest, 2);
    for (auto &body : pParty->pCharacters)
        EXPECT_EQ(body.uNumDivineInterventionCastsThisDay, 0);
    EXPECT_EQ(pParty->pCharacters.rosterAt(12).uNumDivineInterventionCastsThisDay, 2);
    EXPECT_EQ(partyStates(), party); // 3AM resets daily counters, not live school/source/flag metadata.
    EXPECT_EQ(captureMM8CharacterBuffs(pParty->pCharacters.rosterAt(12)), inactive);
    ASSERT_NO_FATAL_FAILURE(potion(game, 0)); // The occupied first body receives a fresh actual potion before heal-rest.
    const auto &active = pParty->pCharacters[0].pCharacterBuffs[CHARACTER_BUFF_STRENGTH];
    ASSERT_TRUE(active.Active());
    engine->config->debug.NoActors.setValue(true); // Declared encounter suppression for this metadata rest boundary.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    pParty->SetFood(foodRequiredToRest);
    game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
    game.tick();
    ASSERT_EQ(currentRestType, REST_HEAL);
    for (auto &body : pParty->pCharacters) {
        for (const auto &buff : body.pCharacterBuffs)
            EXPECT_FALSE(buff.Active());
        for (const auto &buff : body.mm8CharacterBuffs)
            EXPECT_FALSE(buff.Active());
    }
    for (const auto &buff : pParty->pPartyBuffs)
        EXPECT_FALSE(buff.Active());
    EXPECT_EQ(captureMM8CharacterBuffs(pParty->pCharacters.rosterAt(12)), inactive);
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(expectCanary(overlayRecord()));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    testing::Test::RecordProperty("metadata_fresh_reader", 2);
    testing::Test::RecordProperty("metadata_map_crossings", 2);
    testing::Test::RecordProperty("metadata_day_transactions", 1);
    testing::Test::RecordProperty("metadata_paid_rest_transactions", 1);
}
} // namespace mm8_metadata_profile

namespace remaining_buff_producers {
namespace a = actor_extension_lifecycle;
namespace m = actor_metadata_boundary;
void targeted(EngineController &game, int slot, SpellId spell, int actor, ActorBuff key, Mastery mastery) {
    ASSERT_NO_FATAL_FAILURE(a::ready(game, slot));
    const int mana = pParty->pCharacters[slot].mana;
    game.castSpell(slot, spell);
    ASSERT_NO_FATAL_FAILURE(a::point(game, actor));
    game.pressAndReleaseButton(BUTTON_LEFT);
    for (int frame = 0; frame < 60 && pActors[actor].buffs[key].Inactive(); ++frame)
        game.tick();
    ASSERT_TRUE(pActors[actor].buffs[key].Active());
    EXPECT_EQ(pParty->pCharacters[slot].mana, mana - pSpellDatas[spell].mana_per_skill[mastery]);
}
void expectActor(const std::vector<Actor_MM8> &native, int actor, int nativeSlot, ActorBuff key, int power, Mastery mastery) {
    ASSERT_LT(static_cast<size_t>(actor), native.size());
    SCOPED_TRACE(fmt::format("producer actor={} native slot={}", actor, nativeSlot));
    EXPECT_EQ(m::state(native[actor].buffs[nativeSlot - 1]),
        (m::NativeState{pActors[actor].buffs[key].expireTime.ticks(), power, std::to_underlying(mastery), 0, 0, 0}));
}
} // namespace remaining_buff_producers

GAME_TEST(MM8BuffProducerMetadata, ActualFearCharmWispAndTravelersBoonEmitOwnedSourceRolesFromOneGame) {
    namespace r = remaining_buff_producers;
    namespace a = actor_extension_lifecycle;
    namespace m = actor_metadata_boundary;
    createCaster(game);
    clearMonsters(game);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    for (auto &actor : pActors)
        actor.aiState = Removed;
    for (size_t roster : {7u, 28u, 12u, 49u})
        pParty->pCharacters.rosterAt(roster) = pParty->pCharacters.rosterAt(0);
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 28, 12, 49});
    const std::array<Class, 5> classes = {CLASS_MM8_VAMPIRE, CLASS_MM8_GREAT_WYRM, CLASS_MM8_NOSFERATU,
        CLASS_MM8_PATRIARCH, CLASS_MM8_PRIEST_OF_LIGHT};
    for (size_t slot = 0; slot < classes.size(); ++slot) {
        auto &body = pParty->pCharacters[slot];
        body.classType = classes[slot];
        body.mm8ClassForm.reset();
        body.conditions.resetAll();
        body.uLevel = 40;
        body.health = body.GetMaxHealth();
        body.mana = 50000; // Declared class/learned/rank/resource prerequisites, not progression or training acquisition.
    }
    pParty->pCharacters[1].setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(3, MASTERY_NOVICE));
    pParty->pCharacters[1].setSpellKnown(SPELL_DRAGON_FEAR);
    pParty->pCharacters[2].setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_MASTER));
    pParty->pCharacters[2].setSpellKnown(SPELL_VAMPIRE_CHARM);
    pParty->pCharacters[3].setSkillValue(SKILL_DARK_ELF_ABILITY, CombinedSkillValue(3, MASTERY_EXPERT));
    pParty->pCharacters[3].setSpellKnown(SPELL_DARK_ELF_TRAVELERS_BOON);
    pParty->pCharacters[4].setSkillValue(SKILL_LIGHT, CombinedSkillValue(1, MASTERY_MASTER));
    pParty->pCharacters[4].setSpellKnown(SPELL_LIGHT_SUMMON_WISP);
    GameUI_LoadPlayerPortraitsAndVoices();
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-facing.y, facing.x, 0);
    const int feared = game.spawnMonster(pParty->pos + facing * 700 + left * 400, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    const int charmed = game.spawnMonster(pParty->pos + facing * 700 - left * 400, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[feared].hp = pActors[charmed].hp = 10000;
    ASSERT_NO_FATAL_FAILURE(r::targeted(game, 1, SPELL_DRAGON_FEAR, feared, ACTOR_BUFF_AFRAID, MASTERY_NOVICE));
    ASSERT_NO_FATAL_FAILURE(r::targeted(game, 2, SPELL_VAMPIRE_CHARM, charmed, ACTOR_BUFF_CHARM, MASTERY_MASTER));
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE})
        pParty->pPartyBuffs[key] = SpellBuff(); // Empty destination prerequisite isolates the producer metadata contract.
    const Time beforeBoon = pParty->GetPlayingTime();
    ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::paid(game, 3, SPELL_DARK_ELF_TRAVELERS_BOON, MASTERY_EXPERT));
    const Time afterBoon = pParty->GetPlayingTime();
    ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::paid(game, 4, SPELL_LIGHT_SUMMON_WISP, MASTERY_MASTER));
    const auto wisp = std::ranges::find_if(pActors, [](const Actor &actor) {
        return actor.aiState != Removed && actor.summonerId == Pid(OBJECT_Character, 49) && actor.buffs[ACTOR_BUFF_SUMMONED].Active();
    });
    ASSERT_NE(wisp, pActors.end());
    ASSERT_EQ(wisp->GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
    const auto native = m::capturedActors();
    ASSERT_NO_FATAL_FAILURE(r::expectActor(native, feared, 4, ACTOR_BUFF_AFRAID, 0, MASTERY_NOVICE));
    ASSERT_NO_FATAL_FAILURE(r::expectActor(native, charmed, 1, ACTOR_BUFF_CHARM, 0, MASTERY_MASTER));
    // Native wisp power is an active-slot owner. Existing accepted MM8 policy retains roster49 in that owner field.
    ASSERT_NO_FATAL_FAILURE(r::expectActor(native, wisp->id, 2, ACTOR_BUFF_SUMMONED, 49, MASTERY_MASTER));
    // This neutral backing is only an owned scalar projection witness, not a claim of a complete original save file.
    const MM8PartyRecord backing(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\0')));
    MM8PartyRecord emitted = backing;
    captureMM8PartyBuffs(*pParty, backing, &emitted);
    const auto bank = readMM8PartyBuffs(emitted);
    for (const auto &[key, power] : std::array{std::pair{5, 0u}, std::pair{16, 3u}, std::pair{19, 0u}}) {
        const auto &buff = bank.buffs[key];
        SCOPED_TRACE(fmt::format("Travelers Boon native party slot={}", key));
        const Time applied = Time::fromTicks(buff.expireTimeTicks) - Duration::fromMinutes(90);
        EXPECT_GE(applied, beforeBoon);
        EXPECT_LE(applied, afterBoon);
        EXPECT_EQ(buff.power, power);
        EXPECT_EQ(buff.mastery, std::to_underlying(MASTERY_EXPERT));
        // Original active slot3 stores4 in OVERLAY. Existing retained-party source policy maps roster12 to13.
        EXPECT_EQ(buff.overlayId, 13u);
        EXPECT_EQ(buff.caster, 0u); // External caster0 is independent of that source WORD and wisp owner power.
        EXPECT_EQ(buff.flags, 0u);
    }
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("remaining_actual_producer_roles", 4);
    testing::Test::RecordProperty("actual_native_metadata_records", 6);
    testing::Test::RecordProperty("original_boon_source_slot_word", 4);
    testing::Test::RecordProperty("retained_boon_source_word", 13);
    testing::Test::RecordProperty("original_wisp_owner_slot", 4);
    testing::Test::RecordProperty("retained_wisp_owner", 49);
}

namespace boon_lifecycle {
using Physical = std::tuple<int, int, int, int, int, int, int, int, int>;
Physical physical(const ActiveOverlay &record) {
    return {record.mm8OpaqueWord, record.indexToOverlayTable, record.spriteFrameTime, record.animLength, record.screenSpaceX,
        record.screenSpaceY, record.pid.packed(), record.projSize, record.fpDamageMod};
}
void liveCanary(ActiveOverlay *record) {
    record->Reset();
    record->mm8OpaqueWord = 0xBEEF;
    record->spriteFrameTime = 171;
    record->animLength = 32767;
    record->screenSpaceX = -71;
    record->screenSpaceY = 129;
    record->pid = Pid(OBJECT_Decoration, 17);
    record->projSize = 6;
    record->fpDamageMod = -123;
    pActiveOverlayList->mm8Redraw = 0;
}
} // namespace boon_lifecycle

GAME_TEST(MM8BuffLifecycle, ActualTravelersBoonExpiryRetainsPhysicalSourceWordOwnerWhilePaidRestReleasesItFromOneGame) {
    namespace a = actor_extension_lifecycle;
    createCaster(game);
    clearMonsters(game);
    engine->config->debug.NoDamage.setValue(true);
    pParty->pCharacters.rosterAt(12) = pParty->pCharacters.rosterAt(0);
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 12});
    auto &source = pParty->pCharacters[1];
    source.classType = CLASS_MM8_PATRIARCH;
    source.mm8ClassForm.reset();
    source.setSkillValue(SKILL_DARK_ELF_ABILITY, CombinedSkillValue(1, MASTERY_EXPERT));
    source.setSpellKnown(SPELL_DARK_ELF_TRAVELERS_BOON);
    source.mana = 1000; // Declared source prerequisites, actual paid spellbook input acquires each metadata cohort.
    GameUI_LoadPlayerPortraitsAndVoices();
    std::vector<OverlayData> definitions = pOverlayTable->overlays;
    if (definitions.empty())
        definitions.emplace_back(); // Definition0 only backs the declared physical canary, not a rendered visual claim.
    ScopedRollback table(&pOverlayTable->overlays, definitions);
    auto &canary = pActiveOverlayList->pOverlays[12]; // Native Reset follows the source WORD as a physical index too.
    for (bool rest : {false, true}) {
        SCOPED_TRACE(rest ? "actual paid rest reset" : "actual ordinary expiry");
        ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::paid(game, 1, SPELL_DARK_ELF_TRAVELERS_BOON, MASTERY_EXPERT));
        for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE}) {
            ASSERT_TRUE(pParty->pPartyBuffs[key].Active());
            EXPECT_EQ(pParty->pPartyBuffs[key].overlayId, 13);
            EXPECT_EQ(pParty->pPartyBuffs[key].caster, -1);
        }
        boon_lifecycle::liveCanary(&canary);
        const auto before = boon_lifecycle::physical(canary);
        if (!rest) {
            const Time deadline = pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].expireTime;
            for (int frame = 0; frame < 6000 && pParty->GetPlayingTime() <= deadline; ++frame)
                game.tick();
            ASSERT_GT(pParty->GetPlayingTime(), deadline);
            game.tick(2);
            EXPECT_EQ(boon_lifecycle::physical(canary), before); // Native expiry clears the buff WORD without releasing its physical alias.
            EXPECT_EQ(pActiveOverlayList->mm8Redraw, 0);
            for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE})
                EXPECT_EQ(a::state(pParty->pPartyBuffs[key]), (a::State{-1, 0, 0, 0, -1, false}));
        } else {
            engine->config->debug.NoActors.setValue(true); // Isolate the paid native rest transaction from random encounters.
            game.pressAndReleaseKey(PlatformKey::KEY_R);
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_REST);
            pParty->SetFood(foodRequiredToRest);
            game.pressAndReleaseButton(BUTTON_LEFT, {190, 177});
            game.tick();
            ASSERT_EQ(currentRestType, REST_HEAL);
            EXPECT_EQ(boon_lifecycle::physical(canary), (boon_lifecycle::Physical{0xBEEF, 0, 0, 0, 0, 0, 0, 0, 65536}));
            EXPECT_EQ(pActiveOverlayList->mm8Redraw, 1);
            for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE})
                EXPECT_EQ(a::state(pParty->pPartyBuffs[key]), a::state(SpellBuff()));
            for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
                game.tick();
            ASSERT_EQ(remainingRestTime, 0_ticks);
            game.goToGame();
        }
    }
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_boon_lifecycle_contexts", 2);
    testing::Test::RecordProperty("actual_boon_metadata_records", 6);
    testing::Test::RecordProperty("native_reset_physical_release_preserved", 1);
}

namespace mm8_metadata_profile {
bool additional50Selected() {
    const char *value = std::getenv("MM8_METADATA_ADDITIONAL50");
    if (!value)
        return false;
    if (std::string_view(value) != "1")
        throw Exception("The isolated additional50 metadata mode accepts only explicit1");
    return true;
}
void additional50(EngineController &game) {
    game.goToMainMenu(); // Preserve the existing DarkElf profile Environment's settled input prefix.
    engine->config->debug.NoDamage.setValue(true); // Ordinary factory, Inn and storage isolation, not combat acceptance.
    engine->config->debug.AllMagic.setValue(false);
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_NE(engine->_mm8SessionResources->view().customRecruits, nullptr);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game)); // Actual startup recruit provider creates these supported additional owners.
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(pack_test::alphaId), 50u);
    auto &source = pParty->pCharacters.rosterAt(50);
    ASSERT_FALSE(source.mm8ClassForm);
    ASSERT_EQ(source.classType, CLASS_MM8_DARK_ELF);
    ASSERT_NO_FATAL_FAILURE(clearMonsters(game));
    pack_test::setOrder(pack_test::nativeOrder, 0); // Occupancy prerequisite only, additional body identity stays factory-owned.
    pParty->SetGold(10000);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, "Alpha"));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 50u);
    ASSERT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Removed;
    source.conditions.resetAll();
    source.setSkillValue(SKILL_DARK_ELF_ABILITY, CombinedSkillValue(3, MASTERY_EXPERT));
    source.setSpellKnown(SPELL_DARK_ELF_TRAVELERS_BOON);
    source.mana = source.GetMaxMana();
    source.timeToRecovery = 0_ticks;
    ASSERT_GE(source.maxSkillMastery(SKILL_DARK_ELF_ABILITY), MASTERY_EXPERT);
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true)); // A genuine additional-owner file must succeed before the measured effect.
    const Blob baseline = Blob::copy(ufs->read("saves/save000.mm8"));
    {
        const auto saved = fortune_test::saved("save000.mm8");
        EXPECT_EQ(saved->party().pCharacters.rosterSize(), 52u);
        EXPECT_EQ(saved->party().pCharacters.mm8RosterForInstance(pack_test::alphaId), 50u);
    }
    testing::Test::RecordProperty("additional50_baseline_ordinary_save", 1);
    ASSERT_NO_FATAL_FAILURE(paid(game, 4, SPELL_DARK_ELF_TRAVELERS_BOON, MASTERY_EXPERT));
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE}) {
        ASSERT_TRUE(pParty->pPartyBuffs[key].Active());
        EXPECT_EQ(pParty->pPartyBuffs[key].overlayId, 51);
        EXPECT_EQ(pParty->pPartyBuffs[key].caster, -1);
    }
    testing::Test::RecordProperty("additional50_actual_boon_source_word", 51);
    saveClassProfile(game, false); // The supported source must remain ordinarily saveable after its actual paid cast.
    if (testing::Test::HasFatalFailure()) {
        EXPECT_EQ(ufs->read("saves/save000.mm8").str(), baseline.str());
        EXPECT_FALSE(ufs->exists("saves/save000.mm8.bak"));
        testing::Test::RecordProperty("pre_boon_baseline_preserved_after_refusal", 1);
        return;
    }
    ASSERT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), baseline.str());
    const auto saved = fortune_test::saved("save000.mm8");
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE})
        EXPECT_EQ(saved->party().pPartyBuffs[key].overlayId, 51);
    testing::Test::RecordProperty("additional50_boon_ordinary_save", 1);
    const Blob flag0 = Blob::copy(ufs->read("saves/save000.mm8"));
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE})
        pParty->pPartyBuffs[key].isGM = true; // Declared valid stored flag, preserved by the subsequent actual native Set.
    source.mana = source.GetMaxMana(); // Explicit reserve for this second paid cast, not a rest/healing claim.
    ASSERT_NO_FATAL_FAILURE(paid(game, 4, SPELL_DARK_ELF_TRAVELERS_BOON, MASTERY_EXPERT));
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE}) {
        EXPECT_EQ(pParty->pPartyBuffs[key].overlayId, 51);
        EXPECT_TRUE(pParty->pPartyBuffs[key].isGM);
    }
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), flag0.str());
    const auto flagged = fortune_test::saved("save000.mm8");
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE})
        EXPECT_TRUE(flagged->party().pPartyBuffs[key].isGM);
    testing::Test::RecordProperty("additional50_actual_stored_flag_recast", 1);
}
} // namespace mm8_metadata_profile

namespace mm8_metadata_profile {
void additional50Read(EngineController &game, bool quick) {
    game.goToMainMenu();
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    const Blob primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto expected = fortune_test::saved(quick ? "quicksave0.mm8" : "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, quick ? "quicksave0.mm8" : "save000.mm8"));
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(pack_test::alphaId), 50u);
    for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE}) {
        const auto &buff = pParty->pPartyBuffs[key];
        EXPECT_EQ(partyState(buff), partyState(expected->party().pPartyBuffs[key]));
        EXPECT_EQ(buff.overlayId, 51);
        EXPECT_EQ(buff.caster, -1);
        EXPECT_TRUE(buff.isGM);
    }
    if (quick) {
        EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(50));
    } else {
        ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 50u);
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
        game.tick();
        game.pressGuiButton("MM8Inn_Dismiss");
        game.tick();
        game.pressGuiButton("MM8Inn_Dismiss");
        game.tick();
        ASSERT_EQ(pParty->pCharacters.size(), 4u);
        ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(50));
        game.goToGame();
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
            game.tick();
        ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
        const auto saved = fortune_test::saved("quicksave0.mm8");
        for (PartyBuff key : {PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_TORCHLIGHT, PARTY_BUFF_WIZARD_EYE})
            EXPECT_EQ(saved->party().pPartyBuffs[key].overlayId, 51);
    }
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    testing::Test::RecordProperty("additional50_fresh_reader", quick ? 2 : 1);
}
} // namespace mm8_metadata_profile

namespace actor_self_buff_acquisition {
struct Program {
    int monster;
    int slot;
    SpellId spell;
    ActorBuff buff;
    int nativeSlot;
    int rank;
    Mastery mastery;
    int chance;
    int64_t nativeTicks;
    int power;
};
// Independent original completion arithmetic, including its native Day of the Gods parser alias.
constexpr std::array<Program, 11> programs = {{
    {47, 1, SPELL_LIGHT_DAY_OF_PROTECTION, ACTOR_BUFF_DAY_OF_PROTECTION, 12, 7, MASTERY_EXPERT, 15, 25344, 7},
    {52, 2, SPELL_SPIRIT_BLESS, ACTOR_BUFF_BLESS, 16, 4, MASTERY_EXPERT, 10, 21504, 9},
    {53, 2, SPELL_SPIRIT_HEROISM, ACTOR_BUFF_HEROISM, 17, 4, MASTERY_EXPERT, 10, 21504, 9},
    {54, 2, SPELL_SPIRIT_HEROISM, ACTOR_BUFF_HEROISM, 17, 7, MASTERY_MASTER, 10, 43264, 12},
    {57, 2, SPELL_DARK_PAIN_REFLECTION, ACTOR_BUFF_PAIN_REFLECTION, 19, 10, MASTERY_MASTER, 10, 29184, 0},
    {64, 1, SPELL_SPIRIT_BLESS, ACTOR_BUFF_BLESS, 16, 5, MASTERY_MASTER, 10, 35584, 10},
    {65, 1, SPELL_SPIRIT_HEROISM, ACTOR_BUFF_HEROISM, 17, 7, MASTERY_MASTER, 15, 43264, 12},
    {66, 1, SPELL_SPIRIT_HEROISM, ACTOR_BUFF_HEROISM, 17, 10, MASTERY_MASTER, 20, 54784, 15},
    {74, 1, SPELL_FIRE_HASTE, ACTOR_BUFF_HASTE, 18, 9, MASTERY_MASTER, 30, 22272, 0},
    {101, 1, SPELL_AIR_SHIELD, ACTOR_BUFF_SHIELD, 14, 4, MASTERY_EXPERT, 10, 21504, 0},
    {102, 1, SPELL_AIR_SHIELD, ACTOR_BUFF_SHIELD, 14, 7, MASTERY_MASTER, 10, 43264, 0},
}};
constexpr std::array zeroAuthored = {
    SPELL_EARTH_STONESKIN, SPELL_SPIRIT_FATE, SPELL_BODY_HAMMERHANDS,
    SPELL_LIGHT_HOUR_OF_POWER, SPELL_LIGHT_DISPEL_MAGIC
};
bool acquiredKind(SpellId spell) {
    return std::ranges::any_of(programs, [spell](const Program &row) { return row.spell == spell; });
}
} // namespace actor_self_buff_acquisition

GAME_TEST(MM8ActorBuffMetadata, OriginalAuthoredSelfBuffProgramsCompleteNativeAIAndEmitWholeRecordsFromOneGame) {
    namespace a = actor_self_buff_acquisition;
    namespace m = actor_metadata_boundary;
    createCaster(game);
    clearMonsters(game);
    engine->config->debug.NoDamage.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    for (auto &actor : pActors)
        actor.aiState = Removed;
    std::vector<std::pair<int, int>> discovered;
    for (const auto &info : pMonsterStats->infos) {
        if (info.name.empty())
            continue;
        if (info.spell1UseChance && a::acquiredKind(info.spell1Id))
            discovered.emplace_back(std::to_underlying(info.id), 1);
        if (info.spell2UseChance && a::acquiredKind(info.spell2Id))
            discovered.emplace_back(std::to_underlying(info.id), 2);
        for (SpellId absent : a::zeroAuthored) {
            EXPECT_FALSE(info.spell1UseChance && info.spell1Id == absent);
            EXPECT_FALSE(info.spell2UseChance && info.spell2Id == absent);
        }
    }
    std::vector<std::pair<int, int>> expectedPrograms;
    for (const auto &row : a::programs)
        expectedPrograms.emplace_back(row.monster, row.slot);
    ASSERT_EQ(discovered, expectedPrograms);
    int acquired = 0;
    int retainedFlags = 0;
    int actualWindups = 0;
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    for (const auto &row : a::programs) {
        SCOPED_TRACE(fmt::format("original body={} slot={} spell={}", row.monster, row.slot, std::to_underlying(row.spell)));
        for (auto &actor : pActors)
            actor.aiState = Removed;
        for (auto &body : pParty->pCharacters)
            body.conditions.resetAll();
        // Only scene, hostility, movement and survival are fixtures. Both original spell programs remain untouched.
        Actor *source = game.spawnMonster(pParty->pos + facing * 300, static_cast<MonsterId>(row.monster), SPAWN_STATIONARY);
        const int id = source->id;
        const auto originalSpell1 = source->monsterInfo.spell1Id;
        const auto originalSpell2 = source->monsterInfo.spell2Id;
        const auto originalSkill1 = source->monsterInfo.spell1SkillMastery;
        const auto originalSkill2 = source->monsterInfo.spell2SkillMastery;
        const auto originalChance1 = source->monsterInfo.spell1UseChance;
        const auto originalChance2 = source->monsterInfo.spell2UseChance;
        ASSERT_EQ(row.slot == 1 ? originalSpell1 : originalSpell2, row.spell);
        ASSERT_EQ(row.slot == 1 ? originalSkill1 : originalSkill2, CombinedSkillValue(row.rank, row.mastery));
        ASSERT_EQ(row.slot == 1 ? originalChance1 : originalChance2, row.chance);
        ASSERT_TRUE(source->buffs[row.buff].Inactive());
        // Stored inactive FLAG is declared metadata only. No active buff, setter call or completed AI state is supplied.
        const bool storedFlag = acquired % 2 != 0;
        source->buffs[row.buff].isGM = storedFlag;
        const AIState casting = row.slot == 1 ? AttackingRanged3 : AttackingRanged4;
        bool windup = false;
        for (int frame = 0; frame < 6000 && pActors[id].buffs[row.buff].Inactive(); ++frame) {
            game.tick();
            windup |= pActors[id].aiState == casting;
        }
        ASSERT_TRUE(windup);
        ++actualWindups;
        ASSERT_TRUE(pActors[id].buffs[row.buff].Active());
        ASSERT_NE(pActors[id].aiState, casting);
        const auto &actor = pActors[id];
        const Time acquiredAt = pParty->GetPlayingTime();
        const auto &buff = actor.buffs[row.buff];
        EXPECT_EQ(buff.expireTime.ticks(), acquiredAt.ticks() + row.nativeTicks);
        EXPECT_EQ(buff.power, row.power);
        EXPECT_EQ(buff.skillMastery, row.mastery);
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_EQ(buff.caster, -1); // Native external caster byte zero uses the engine's generic plus-one wire conversion.
        EXPECT_EQ(buff.isGM, storedFlag);
        EXPECT_EQ(actor.monsterInfo.spell1Id, originalSpell1);
        EXPECT_EQ(actor.monsterInfo.spell2Id, originalSpell2);
        EXPECT_EQ(actor.monsterInfo.spell1SkillMastery, originalSkill1);
        EXPECT_EQ(actor.monsterInfo.spell2SkillMastery, originalSkill2);
        EXPECT_EQ(actor.monsterInfo.spell1UseChance, originalChance1);
        EXPECT_EQ(actor.monsterInfo.spell2UseChance, originalChance2);
        EXPECT_FALSE(pActors[id]._427102_IsOkToCastSpell(row.spell, 300));
        const auto native = m::capturedActors();
        ASSERT_EQ(native.size(), pActors.size());
        EXPECT_EQ(m::state(native[id].actorBuffZeroUnused), (m::NativeState{}));
        for (int slot = 1; slot <= 29; ++slot) {
            SCOPED_TRACE(fmt::format("native actor buff slot={}", slot));
            m::NativeState expected{};
            if (slot == row.nativeSlot)
                expected = {acquiredAt.ticks() + row.nativeTicks, row.power, std::to_underlying(row.mastery), 0, 0, storedFlag};
            EXPECT_EQ(m::state(native[id].buffs[slot - 1]), expected);
        }
        ++acquired;
        retainedFlags += storedFlag;
    }
    EXPECT_EQ(acquired, 11);
    EXPECT_EQ(actualWindups, 11);
    EXPECT_EQ(retainedFlags, 5);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("original_authored_self_buff_programs", acquired);
    testing::Test::RecordProperty("actual_native_ai_windups_and_completions", actualWindups);
    testing::Test::RecordProperty("native_self_buff_kinds", 6);
    testing::Test::RecordProperty("complete_native_actor_buff_records", acquired * 30);
    testing::Test::RecordProperty("actual_self_buff_stored_flag_retention", retainedFlags);
    testing::Test::RecordProperty("zero_authored_supported_branch_dispositions", a::zeroAuthored.size());
}

GAME_TEST(MM8ActorBuffMetadata, DeclaredMissingSelfBuffMasteriesCompleteNativeAIAtLegalRankEndpointsFromOneGame) {
    namespace a = actor_self_buff_acquisition;
    namespace m = actor_metadata_boundary;
    // These legal skill fixtures cover groups absent from the original eleven authored programs, not natural encounters.
    constexpr std::array<a::Program, 8> endpoints = {{
        {74, 1, SPELL_FIRE_HASTE, ACTOR_BUFF_HASTE, 18, 1, MASTERY_GRANDMASTER, 30, 16384, 0},
        {74, 1, SPELL_FIRE_HASTE, ACTOR_BUFF_HASTE, 18, 63, MASTERY_GRANDMASTER, 30, 79872, 0},
        {57, 2, SPELL_DARK_PAIN_REFLECTION, ACTOR_BUFF_PAIN_REFLECTION, 19, 1, MASTERY_NOVICE, 10, 17664, 0},
        {57, 2, SPELL_DARK_PAIN_REFLECTION, ACTOR_BUFF_PAIN_REFLECTION, 19, 63, MASTERY_NOVICE, 10, 97024, 0},
        {57, 2, SPELL_DARK_PAIN_REFLECTION, ACTOR_BUFF_PAIN_REFLECTION, 19, 1, MASTERY_EXPERT, 10, 17664, 0},
        {57, 2, SPELL_DARK_PAIN_REFLECTION, ACTOR_BUFF_PAIN_REFLECTION, 19, 63, MASTERY_EXPERT, 10, 97024, 0},
        {57, 2, SPELL_DARK_PAIN_REFLECTION, ACTOR_BUFF_PAIN_REFLECTION, 19, 1, MASTERY_GRANDMASTER, 10, 20224, 0},
        {57, 2, SPELL_DARK_PAIN_REFLECTION, ACTOR_BUFF_PAIN_REFLECTION, 19, 63, MASTERY_GRANDMASTER, 10, 258304, 0},
    }};
    createCaster(game);
    clearMonsters(game);
    engine->config->debug.NoDamage.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    int completed = 0;
    for (const auto &row : endpoints) {
        SCOPED_TRACE(fmt::format("declared rank={} mastery={} spell={}", row.rank, std::to_underlying(row.mastery), std::to_underlying(row.spell)));
        for (auto &actor : pActors)
            actor.aiState = Removed;
        for (auto &body : pParty->pCharacters)
            body.conditions.resetAll();
        Actor *source = game.spawnMonster(pParty->pos + facing * 300, static_cast<MonsterId>(row.monster), SPAWN_STATIONARY);
        const int id = source->id;
        ASSERT_EQ(row.slot == 1 ? source->monsterInfo.spell1Id : source->monsterInfo.spell2Id, row.spell);
        ASSERT_EQ(row.slot == 1 ? source->monsterInfo.spell1UseChance : source->monsterInfo.spell2UseChance, row.chance);
        auto &skill = row.slot == 1 ? source->monsterInfo.spell1SkillMastery : source->monsterInfo.spell2SkillMastery;
        skill = CombinedSkillValue(row.rank, row.mastery); // Only the missing legal mastery and rank endpoints are declared.
        ASSERT_TRUE(source->buffs[row.buff].Inactive());
        const bool storedFlag = completed % 2 != 0;
        source->buffs[row.buff].isGM = storedFlag;
        const AIState casting = row.slot == 1 ? AttackingRanged3 : AttackingRanged4;
        bool windup = false;
        for (int frame = 0; frame < 6000 && pActors[id].buffs[row.buff].Inactive(); ++frame) {
            game.tick();
            windup |= pActors[id].aiState == casting;
        }
        ASSERT_TRUE(windup);
        ASSERT_TRUE(pActors[id].buffs[row.buff].Active());
        ASSERT_NE(pActors[id].aiState, casting);
        const auto &buff = pActors[id].buffs[row.buff];
        const Time castAt = pParty->GetPlayingTime();
        EXPECT_EQ(buff.expireTime.ticks(), castAt.ticks() + row.nativeTicks);
        EXPECT_EQ(buff.power, 0);
        EXPECT_EQ(buff.skillMastery, row.mastery);
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_EQ(buff.caster, -1);
        EXPECT_EQ(buff.isGM, storedFlag);
        const auto native = m::capturedActors();
        ASSERT_EQ(native.size(), pActors.size());
        const m::NativeState expected{castAt.ticks() + row.nativeTicks, 0, std::to_underlying(row.mastery), 0, 0, storedFlag};
        EXPECT_EQ(m::state(native[id].buffs[row.nativeSlot - 1]), expected);
        EXPECT_FALSE(pActors[id]._427102_IsOkToCastSpell(row.spell, 300));
        ++completed;
    }
    EXPECT_EQ(completed, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("declared_legal_missing_mastery_contexts", 4);
    testing::Test::RecordProperty("actual_ai_rank_endpoint_completions", completed);
    testing::Test::RecordProperty("natural_authored_program_credit", 0);
}

namespace mm8_metadata_profile {
namespace day_protection50 {
constexpr std::array keys = {
    PARTY_BUFF_RESIST_BODY, PARTY_BUFF_RESIST_MIND, PARTY_BUFF_RESIST_FIRE, PARTY_BUFF_RESIST_WATER,
    PARTY_BUFF_RESIST_AIR, PARTY_BUFF_RESIST_EARTH, PARTY_BUFF_FEATHER_FALL, PARTY_BUFF_WIZARD_EYE
};
using Bank = std::array<MM8PartyBuff, keys.size()>;
Bank bank(const Party &party) {
    Bank result;
    for (size_t i = 0; i < keys.size(); ++i)
        result[i] = partyState(party.pPartyBuffs[keys[i]]);
    return result;
}
void expect(const Party &party, Mastery mastery, bool flag) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 52u);
    ASSERT_EQ(party.pCharacters.mm8RosterForInstance(pack_test::alphaId), 50u);
    const auto &source = party.pCharacters.rosterAt(50);
    EXPECT_EQ(source.classType, CLASS_MM8_PRIEST_OF_LIGHT);
    EXPECT_FALSE(source.mm8ClassForm);
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(50));
    for (size_t i = 0; i < keys.size(); ++i) {
        SCOPED_TRACE(fmt::format("DayProtection native bank={} mastery={}", std::to_underlying(keys[i]), std::to_underlying(mastery)));
        const auto &buff = party.pPartyBuffs[keys[i]];
        EXPECT_TRUE(buff.Active());
        EXPECT_EQ(buff.skillMastery, mastery);
        EXPECT_EQ(buff.power, i < 6 ? (mastery == MASTERY_MASTER ? 12 : 15) : 0); // Existing unused auxiliary power-zero policy.
        EXPECT_EQ(buff.overlayId, 51);
        EXPECT_EQ(buff.caster, -1);
        EXPECT_EQ(buff.isGM, flag); // Native Set preserves the stored flag independently of its mastery argument.
        EXPECT_EQ(buff.expireTime, party.pPartyBuffs[keys[0]].expireTime);
    }
}
void cast(EngineController &game, Mastery mastery, bool flag) {
    auto &source = pParty->pCharacters.rosterAt(50);
    ASSERT_EQ(source.classType, CLASS_MM8_PRIEST_OF_LIGHT);
    ASSERT_FALSE(source.mm8ClassForm);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 50u);
    ASSERT_GE(source.maxSkillMastery(SKILL_LIGHT), mastery);
    source.conditions.resetAll();
    source.setSkillValue(SKILL_LIGHT, CombinedSkillValue(3, mastery)); // Declared legal learning prerequisite, not class substitution.
    source.setSpellKnown(SPELL_LIGHT_DAY_OF_PROTECTION);
    source.mana = source.GetMaxMana(); // Factory-computed legal maximum supplies this measured paid cast.
    ASSERT_GE(source.mana, pSpellDatas[SPELL_LIGHT_DAY_OF_PROTECTION].mana_per_skill[mastery]);
    for (PartyBuff key : keys)
        pParty->pPartyBuffs[key].isGM = flag; // Inactive or existing stored metadata only, the paid source supplies all effect fields.
    ASSERT_NO_FATAL_FAILURE(paid(game, 4, SPELL_LIGHT_DAY_OF_PROTECTION, mastery));
    ASSERT_NO_FATAL_FAILURE(expect(*pParty, mastery, flag));
}
} // namespace day_protection50

bool dayProtection50Selected() {
    const char *value = std::getenv("MM8_METADATA_DAYPROTECTION50");
    if (!value)
        return false;
    if (std::string_view(value) != "1" || std::getenv("MM8_METADATA_ADDITIONAL50"))
        throw Exception("The isolated DayProtection50 metadata mode needs explicit1 and excludes the separate Boon mode");
    return true;
}
void dayProtection50Write(EngineController &game) {
    namespace d = day_protection50;
    game.goToMainMenu();
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    ASSERT_NE(engine->_mm8SessionResources->view().customRecruits, nullptr);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game)); // Exact startup provider creates a genuine builtin Priest of Light.
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(pack_test::alphaId), 50u);
    ASSERT_EQ(pParty->pCharacters.rosterAt(50).classType, CLASS_MM8_PRIEST_OF_LIGHT);
    ASSERT_FALSE(pParty->pCharacters.rosterAt(50).mm8ClassForm);
    ASSERT_NO_FATAL_FAILURE(clearMonsters(game));
    pack_test::setOrder(pack_test::nativeOrder, 0); // Native occupied prerequisite, no fabricated additional identity.
    pParty->SetGold(10000);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NO_FATAL_FAILURE(pack_test::selectRetained(game, "Alpha"));
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 50u);
    ASSERT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Removed;
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const Blob baseline = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto baselineState = fortune_test::saved("save000.mm8");
    ASSERT_EQ(baselineState->party().pCharacters.mm8RosterForInstance(pack_test::alphaId), 50u);
    ASSERT_EQ(baselineState->party().pCharacters.rosterAt(50).classType, CLASS_MM8_PRIEST_OF_LIGHT);
    testing::Test::RecordProperty("dayprotection50_verified_ordinary_baseline", 1);
    ASSERT_NO_FATAL_FAILURE(d::cast(game, MASTERY_MASTER, false));
    const auto acquired = d::bank(*pParty);
    testing::Test::RecordProperty("dayprotection50_actual_paid_master_source_word", 51);
    saveClassProfile(game, false); // Measure the ordinary overwrite only after a genuine baseline and paid source.
    if (testing::Test::HasFatalFailure()) {
        EXPECT_EQ(ufs->read("saves/save000.mm8").str(), baseline.str());
        EXPECT_FALSE(ufs->exists("saves/save000.mm8.bak"));
        testing::Test::RecordProperty("dayprotection50_baseline_preserved_after_refusal", 1);
        return;
    }
    ASSERT_TRUE(ufs->exists("saves/save000.mm8.bak"));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), baseline.str());
    const auto saved = fortune_test::saved("save000.mm8");
    EXPECT_EQ(d::bank(saved->party()), acquired);
    ASSERT_NO_FATAL_FAILURE(d::expect(saved->party(), MASTERY_MASTER, false));
    testing::Test::RecordProperty("dayprotection50_actual_master_ordinary_save", 1);
}
void dayProtection50Read(EngineController &game, bool quick) {
    namespace d = day_protection50;
    game.goToMainMenu();
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
    const Blob primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const Blob backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto saved = fortune_test::saved(quick ? "quicksave0.mm8" : "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, quick ? "quicksave0.mm8" : "save000.mm8"));
    EXPECT_EQ(d::bank(*pParty), d::bank(saved->party()));
    ASSERT_NO_FATAL_FAILURE(d::expect(*pParty, quick ? MASTERY_GRANDMASTER : MASTERY_MASTER, quick));
    if (quick) {
        EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(50));
    } else {
        for (auto &actor : pActors)
            actor.aiState = Removed;
        ASSERT_NO_FATAL_FAILURE(d::cast(game, MASTERY_GRANDMASTER, true));
        const auto acquired = d::bank(*pParty);
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
        game.tick();
        game.pressGuiButton("MM8Inn_Dismiss");
        game.tick();
        game.pressGuiButton("MM8Inn_Dismiss");
        game.tick();
        ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(50));
        game.goToGame();
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
            game.tick();
        ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
        const auto continued = fortune_test::saved("quicksave0.mm8");
        EXPECT_EQ(d::bank(continued->party()), acquired);
        ASSERT_NO_FATAL_FAILURE(d::expect(continued->party(), MASTERY_GRANDMASTER, true));
        testing::Test::RecordProperty("dayprotection50_actual_paid_grandmaster_source_word", 51);
    }
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    testing::Test::RecordProperty("dayprotection50_fresh_reader", quick ? 2 : 1);
}
} // namespace mm8_metadata_profile

namespace joined_school_consumers {
class UpperRolls final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi - 1; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
};
void expire(EngineController &game, Time deadline) {
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Removed;
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hour = 0; hour < 4 && pParty->GetPlayingTime() <= deadline; ++hour) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
    }
    ASSERT_GT(pParty->GetPlayingTime(), deadline);
    game.goToGame();
}
int target(EngineController &game, int bodyResistance, int hp = 10000) {
    for (auto &actor : pActors)
        actor.aiState = Removed;
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + facing * 300, static_cast<MonsterId>(4), SPAWN_DUMMY);
    actor->hp = actor->monsterInfo.hp = hp;
    actor->monsterInfo.ac = 0;
    actor->monsterInfo.resPhysical = 0;
    actor->monsterInfo.resBody = bodyResistance;
    return actor->id;
}
void melee(EngineController &game, int resistance, bool armed, int expected) {
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    if (armed) {
        Item mace(static_cast<ItemId>(66));
        ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(mace.itemId));
        ASSERT_GE(hero.maxSkillMastery(SKILL_MACE), MASTERY_NOVICE);
        hero.setSkillValue(SKILL_MACE, CombinedSkillValue::novice(1));
        ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_MAIN_HAND, mace));
    }
    ASSERT_EQ(hero.IsUnarmed(), !armed);
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, 0));
    const auto beforeBuffs = captureMM8CharacterBuffs(hero);
    const int mana = hero.mana;
    const int actor = target(game, resistance);
    UpperRolls rolls;
    ScopedRollback<RandomEngine *> restore(&grng, &rolls);
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::point(game, actor));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    for (int frame = 0; frame < 30 && pActors[actor].hp == 10000; ++frame)
        game.tick();
    EXPECT_EQ(pActors[actor].hp, 10000 - expected);
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    EXPECT_EQ(hero.mana, mana);
    EXPECT_EQ(captureMM8CharacterBuffs(hero), beforeBuffs);
}
} // namespace joined_school_consumers

GAME_TEST(MM8SchoolEffectConsumers, PaidDetectLifeRevealsActualPopupHPAndPaidHammerhandsAddsOnlyUnarmedBodyDamageFromOneGame) {
    namespace j = joined_school_consumers;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(clearMonsters(game));
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.FullMonsterID.setValue(false);
    engine->config->settings.ExtendedMonsterInfo.setValue(false); // Exercise the native separate current-HP row.
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_PRIEST_OF_LIGHT; // Declared legal caster and gear prerequisites, not promotion acquisition.
    hero.mm8ClassForm.reset();
    hero.uLevel = 50;
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    for (auto &buff : pParty->pPartyBuffs)
        buff.Reset();
    for (Skill skill : allSkills())
        hero.setSkillValue(skill, CombinedSkillValue::none());
    hero._stats.fill(13);
    hero._stats[ATTRIBUTE_ACCURACY] = 2000;
    hero._statBonuses.fill(0);
    hero._melee_dmg_bonus = hero._some_attack_bonus = hero._ranged_dmg_bonus = hero._ranged_atk_bonus = 0;
    hero.uBirthYear = pParty->uCurrentYear - 25;
    hero.sAgeModifier = 0;
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
    hero.timeToRecovery = 0_ticks;
    hero.setSkillValue(SKILL_SPIRIT, CombinedSkillValue::novice(1));
    hero.setSkillValue(SKILL_BODY, CombinedSkillValue(1, MASTERY_MASTER));
    hero.setSpellKnown(SPELL_SPIRIT_DETECT_LIFE);
    hero.setSpellKnown(SPELL_BODY_HAMMERHANDS);
    ASSERT_GE(hero.maxSkillMastery(SKILL_BODY), MASTERY_MASTER);
    ASSERT_EQ(hero.getActualSkillValue(SKILL_MONSTER_ID), CombinedSkillValue());
    auto text = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    test.startTaping();
    const auto popup = [&](bool revealed) {
        const int actor = j::target(game, 0, 137); // Distinct declared current HP, never injected popup output.
        EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active(), revealed);
        ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::point(game, actor));
        EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active(), revealed);
        game.pressButton(BUTTON_RIGHT);
        game.tick(2);
        const std::string expected = fmt::format("{}: 137", localization->str(LSTR_CURRENT_HIT_POINTS));
        ASSERT_GT(text.size(), 0u);
        EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active(), revealed);
        const Pid picked = engine->PickMouseForInfo().pid;
        EXPECT_EQ(picked, Pid::actor(actor));
        std::string observed = fmt::format("active{} time{} expiry{} extended{} fullID{} hp{} target{} picked{} ",
            pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active(), pParty->GetPlayingTime().ticks(),
            pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].expireTime.ticks(), engine->config->settings.ExtendedMonsterInfo.value(),
            engine->config->debug.FullMonsterID.value(), pActors[actor].hp, actor, picked.packed());
        for (const auto &line : text.back())
            observed += fmt::format("[{}]", line.text);
        ASSERT_GT(titles.size(), 0u);
        EXPECT_EQ(std::ranges::any_of(titles.back(), [&](const DrawnLine &line) { return line.text == expected; }), revealed) << observed;
        EXPECT_TRUE(std::ranges::any_of(titles.back(), [&](const DrawnLine &line) { return line.text == pActors[actor].GetDisplayName(); }));
        game.releaseButton(BUTTON_RIGHT);
        game.tick();
    };
    ASSERT_NO_FATAL_FAILURE(popup(false));
    ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::paid(game, 0, SPELL_SPIRIT_DETECT_LIFE, MASTERY_NOVICE));
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active());
    ASSERT_NO_FATAL_FAILURE(popup(true));
    ASSERT_NO_FATAL_FAILURE(j::expire(game, pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].expireTime));
    ASSERT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active());
    ASSERT_NO_FATAL_FAILURE(popup(false));
    ASSERT_NO_FATAL_FAILURE(j::melee(game, 0, false, 3)); // Native unarmed1d3 and neutral Might, fixed upper rolls.
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, 0));
    const int mana = hero.mana;
    game.castSpell(0, SPELL_BODY_HAMMERHANDS);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressGuiButton("CastSpell_Character1");
    game.tick();
    EXPECT_EQ(hero.mana, mana - pSpellDatas[SPELL_BODY_HAMMERHANDS].mana_per_skill[MASTERY_MASTER]);
    const auto &hammer = hero.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS];
    ASSERT_TRUE(hammer.Active());
    ASSERT_EQ(hammer.power, 1);
    ASSERT_EQ(hammer.overlayId, 1);
    ASSERT_NO_FATAL_FAILURE(j::melee(game, 0, false, 4));
    ASSERT_NO_FATAL_FAILURE(j::melee(game, 200, false, 3)); // Body immunity rejects only the separate added channel.
    const Item mace(static_cast<ItemId>(66));
    const int weapon = mace.GetDamageDice() * mace.GetDamageRoll() + mace.GetDamageMod();
    ASSERT_NO_FATAL_FAILURE(j::melee(game, 0, true, weapon)); // A legal mundane weapon cannot borrow Hammerhands.
    ASSERT_NO_FATAL_FAILURE(j::expire(game, hammer.expireTime));
    ASSERT_FALSE(hammer.Active());
    ASSERT_NO_FATAL_FAILURE(j::melee(game, 0, false, 3));
    test.stopTaping();
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("paid_DetectLife_popup_absent_present_expired_checks", 3);
    testing::Test::RecordProperty("paid_Hammerhands_actual_melee_contacts", 5);
    testing::Test::RecordProperty("unique_school_consumer_predicates", 2);
}

namespace light_dark_consumers {
using State = actor_extension_lifecycle::State;
class Boundary final : public EngineCallObserver {
 public:
    explicit Boundary(std::function<void()> callback) : _old(engine->callObserver), _callback(std::move(callback)) { engine->callObserver = this; }
    ~Boundary() override { engine->callObserver = _old; }
    int hits = 0;
 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PROCESS_UIMSG && type == typeid(UIMessageType) &&
            *static_cast<const UIMessageType *>(data) == UIMSG_CastSpellFromBook) {
            ++hits;
            _callback();
        }
        if (_old)
            _old->dispatch(call, type, data);
    }
    EngineCallObserver *_old;
    std::function<void()> _callback;
};
void clear(EngineController &game) {
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Removed;
    pSpriteObjects.clear();
    attackList.clear();
}
void prepare(EngineController &game, SpellId spell, Mastery mastery) {
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, 0));
    auto &hero = pParty->pCharacters[0];
    hero.classType = skillForSpell(spell) == SKILL_LIGHT ? CLASS_MM8_PRIEST_OF_LIGHT : CLASS_MM8_LICH;
    hero.mm8ClassForm.reset();
    ASSERT_GE(hero.maxSkillMastery(skillForSpell(spell)), mastery);
    hero.setSkillValue(skillForSpell(spell), CombinedSkillValue(7, mastery));
    hero.setSpellKnown(spell); // Declared legal source prerequisite, existing catalogue owns learning.
    hero.mana = 1000; // Explicit funded reserve, not restoration or progression evidence.
}
int target(EngineController &game, float distance, float side = 0) {
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + facing * distance + Vec3f(-facing.y, facing.x, 0) * side,
        static_cast<MonsterId>(4), SPAWN_DUMMY);
    if (!actor)
        throw Exception("Missing declared Light/Dark native target");
    actor->hp = actor->monsterInfo.hp = 10000;
    actor->monsterInfo.resLight = actor->monsterInfo.resDark = actor->monsterInfo.resPhysical = 0;
    return actor->id;
}
std::vector<State> bank(const Actor &actor) {
    std::vector<State> result;
    for (const auto &buff : actor.buffs)
        result.push_back(actor_extension_lifecycle::state(buff));
    for (const auto &buff : actor.mm8Buffs)
        result.push_back(actor_extension_lifecycle::state(buff));
    return result;
}
void seedBank(Actor &actor) {
    // Independent active bank canaries are installed only at the actual cast boundary after the scene is visible.
    for (auto &buff : actor.buffs)
        buff.Apply(pParty->GetPlayingTime() + Duration::fromHours(2), MASTERY_MASTER, 17, 0, -1);
    for (auto &buff : actor.mm8Buffs)
        buff.Apply(pParty->GetPlayingTime() + Duration::fromHours(2), MASTERY_MASTER, 23, 0, -1);
}
void assertVisible(const std::vector<int> &expected) {
    std::vector<int> actual;
    for (const Actor *actor : render->getActorsInViewport(engine->config->gameplay.MassSpellDepth.value()))
        actual.push_back(actor->id);
    std::ranges::sort(actual);
    auto sorted = expected;
    std::ranges::sort(sorted);
    ASSERT_EQ(actual, sorted); // Actual native billboard/ray census, not assumed spawn eligibility.
}
void area(EngineController &game, bool dispel) {
    ASSERT_NO_FATAL_FAILURE(clear(game));
    const SpellId spell = dispel ? SPELL_LIGHT_DISPEL_MAGIC : SPELL_LIGHT_PRISMATIC_LIGHT;
    const Mastery mastery = dispel ? MASTERY_NOVICE : MASTERY_EXPERT;
    ASSERT_NO_FATAL_FAILURE(prepare(game, spell, mastery));
    const int visible = target(game, 150, -55);
    const int immune = target(game, 150, 55);
    const int behind = target(game, -600);
    const int far = target(game, 6000);
    pActors[immune].monsterInfo.resLight = 200;
    game.tick(2);
    ASSERT_NO_FATAL_FAILURE(assertVisible({visible, immune}));
    std::vector<State> behindBefore, farBefore;
    Boundary boundary([&] {
        if (dispel) {
            for (int id : {visible, immune, behind, far})
                seedBank(pActors[id]);
            behindBefore = bank(pActors[behind]);
            farBefore = bank(pActors[far]);
        }
    });
    const int mana = pParty->pCharacters[0].mana;
    game.castSpell(0, spell);
    game.tick(2);
    ASSERT_EQ(boundary.hits, 1);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - pSpellDatas[spell].mana_per_skill[mastery]);
    EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    if (dispel) {
        const auto empty = actor_extension_lifecycle::state(SpellBuff{});
        for (int id : {visible, immune})
            for (const auto &state : bank(pActors[id]))
                EXPECT_EQ(state, empty); // Original42C100 resets all represented native primary and extension slots.
        EXPECT_EQ(bank(pActors[behind]), behindBefore);
        EXPECT_EQ(bank(pActors[far]), farBefore);
        EXPECT_EQ(pActors[visible].hp, 10000);
    } else {
        EXPECT_EQ(pActors[visible].hp, 10000 - 32); // Native Prismatic25+rank7 through actual Light receiving.
    }
    EXPECT_EQ(pActors[immune].hp, 10000);
    EXPECT_EQ(pActors[behind].hp, 10000);
    EXPECT_EQ(pActors[far].hp, 10000);
}
void fan(EngineController &game, Mastery mastery, int count, int *contacts, int *floorStops) {
    SCOPED_TRACE(fmt::format("native player fan mastery{} count{}", std::to_underlying(mastery), count));
    ASSERT_NO_FATAL_FAILURE(clear(game));
    ASSERT_NO_FATAL_FAILURE(prepare(game, SPELL_DARK_SHARPMETAL, mastery));
    const int actor = target(game, 2000);
    game.tick(2);
    const Vec3f center = pParty->pos;
    const int mana = pParty->pCharacters[0].mana;
    game.castSpell(0, SPELL_DARK_SHARPMETAL);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::point(game, actor));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    std::vector<SpriteObject> packets;
    for (const auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.uSpellID == SPELL_DARK_SHARPMETAL && sprite.spell_caster_pid == Pid::character(0))
            packets.push_back(sprite);
    ASSERT_EQ(packets.size(), count);
    std::string geometry = fmt::format("actor{} pos({},{},{}) radius{} height{}", actor, pActors[actor].pos.x,
        pActors[actor].pos.y, pActors[actor].pos.z, pActors[actor].radius, pActors[actor].height);
    for (const auto &sprite : packets) {
        EXPECT_EQ(sprite.spell_level, 7);
        EXPECT_EQ(sprite.spell_skill, mastery);
        EXPECT_EQ(sprite.spell_target_pid, Pid::actor(actor));
        EXPECT_EQ(sprite.containing_item.itemId, ITEM_NULL);
        EXPECT_NEAR(sprite.initialPosition.x, center.x, 0.1f);
        EXPECT_NEAR(sprite.initialPosition.y, center.y, 0.1f);
        EXPECT_NEAR(sprite.initialPosition.z, center.z + pParty->height / 2, 0.1f);
        ASSERT_GT(sprite.vVelocity.xy().length(), 0);
        const Vec2f direction = sprite.vVelocity.xy() / sprite.vVelocity.xy().length();
        const Vec3f facing = Vec3f::fromPolar(1, sprite.uFacing, 0);
        EXPECT_GT(direction.x * facing.x + direction.y * facing.y, 0.9999f); // Original42CD9B stores this blade's launch yaw.
        const Vec2f displacement = (sprite.vPosition - sprite.initialPosition).xy();
        EXPECT_NEAR(direction.x * displacement.y - direction.y * displacement.x, 24.0f, 1.0f); // Native first-portrait per-ray muzzle.
        const Vec2f relative = (pActors[actor].pos - sprite.vPosition).xy();
        const float along = direction.x * relative.x + direction.y * relative.y;
        const float across = direction.x * relative.y - direction.y * relative.x;
        const float zAtTarget = sprite.vPosition.z + sprite.vVelocity.z * along / sprite.vVelocity.xy().length();
        geometry += fmt::format(" [facing{} pos({},{},{}) vel({},{},{}) across{} targetZ{} boltRadius{} age{} lifetime{}]",
            sprite.uFacing, sprite.vPosition.x, sprite.vPosition.y, sprite.vPosition.z,
            sprite.vVelocity.x, sprite.vVelocity.y, sprite.vVelocity.z, across, zAtTarget,
            pObjectTable->pObjects[sprite.uObjectDescID].uRadius, sprite.timeSinceCreated.ticks(), pObjectTable->pObjects[sprite.uObjectDescID].uLifetime.ticks());
    }
    const Vec2f first = packets.front().vVelocity.xy() / packets.front().vVelocity.xy().length();
    const Vec2f last = packets.back().vVelocity.xy() / packets.back().vVelocity.xy().length();
    const float dot = first.x * last.x + first.y * last.y;
    EXPECT_GT(dot, 0.45f);
    EXPECT_LT(dot, 0.6f); // Native sixty-degree spread with integer step truncation.
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - pSpellDatas[SPELL_DARK_SHARPMETAL].mana_per_skill[mastery]);
    const auto middle = std::ranges::find_if(pSpriteObjects, [&](const SpriteObject &sprite) {
        return sprite.uObjectDescID && sprite.uSpellID == SPELL_DARK_SHARPMETAL && sprite.uFacing == packets[count / 2].uFacing;
    });
    ASSERT_NE(middle, pSpriteObjects.end());
    const size_t middleIndex = std::distance(pSpriteObjects.begin(), middle);
    float closest = 1e9f;
    bool terminal = false;
    bool nativeFloorStop = false;
    for (int frame = 0; frame < 200 && pActors[actor].hp == 10000; ++frame) {
        const auto &before = pSpriteObjects[middleIndex];
        const Vec3f priorPosition = before.vPosition;
        float sampledFloor = 0;
        bool reachesFloor = false;
        if (before.uObjectDescID && before.spriteId == SPRITE_SPELL_DARK_SHARPMETAL) {
            bool water = false;
            int face = -1;
            const float floor = ODM_GetFloorLevel(before.vPosition, &water, &face);
            sampledFloor = floor;
            reachesFloor = !water && before.vPosition.z <= floor;
            if (before.vPosition.z <= floor + 1)
                geometry += fmt::format(" [floor-before frame{} pos({},{},{}) floor{} water{} face{}]", frame,
                    before.vPosition.x, before.vPosition.y, before.vPosition.z, floor, water, face);
        }
        game.tick();
        const auto &sprite = pSpriteObjects[middleIndex];
        if (reachesFloor && sprite.spriteId == static_cast<SpriteId>(std::to_underlying(SPRITE_SPELL_DARK_SHARPMETAL) + 1)) {
            EXPECT_NEAR(sprite.vPosition.x, priorPosition.x, 0.001f);
            EXPECT_NEAR(sprite.vPosition.y, priorPosition.y, 0.001f);
            EXPECT_NEAR(sprite.vPosition.z, sampledFloor + 1, 0.001f);
            nativeFloorStop = true; // Original472426..489 stops at the sampled floor before forward motion.
        }
        const float distance = (sprite.vPosition - pActors[actor].pos).xy().length();
        if (distance < closest) {
            closest = distance;
            geometry += fmt::format(" [near frame{} distance{} pos({},{},{}) descriptor{} sprite{} targetHP{}]", frame, distance,
                sprite.vPosition.x, sprite.vPosition.y, sprite.vPosition.z, sprite.uObjectDescID, std::to_underlying(sprite.spriteId), pActors[actor].hp);
        }
        if (!terminal && (!sprite.uObjectDescID || sprite.spriteId != SPRITE_SPELL_DARK_SHARPMETAL)) {
            terminal = true;
            geometry += fmt::format(" [terminal frame{} descriptor{} sprite{} age{} pos({},{},{}) targetHP{} targetState{} darkRes{} stone{}]", frame,
                sprite.uObjectDescID, std::to_underlying(sprite.spriteId), sprite.timeSinceCreated.ticks(),
                sprite.vPosition.x, sprite.vPosition.y, sprite.vPosition.z, pActors[actor].hp, std::to_underlying(pActors[actor].aiState),
                pActors[actor].monsterInfo.resDark, pActors[actor].buffs[ACTOR_BUFF_STONED].Active());
        }
    }
    testing::Test::RecordProperty(fmt::format("actual_fan_geometry_mastery{}", std::to_underlying(mastery)), geometry);
    if (pActors[actor].hp < 10000) {
        ++*contacts; // Actual physical collision and damage, no injected damage call.
    } else {
        EXPECT_TRUE(nativeFloorStop); // This exact native terrain stop is a distinct observed outcome, not a universal hit promise.
        if (nativeFloorStop)
            ++*floorStops;
    }
}
void admission(EngineController &game, SpellId spell, Mastery mastery, bool allowed, int used = 0, bool pending = false, int hour = -1) {
    ASSERT_NO_FATAL_FAILURE(clear(game));
    pParty->armageddon_timer = 0_ticks; // Declared independent guard prerequisites between measured inputs.
    pParty->armageddonForceCount = 0;
    ASSERT_NO_FATAL_FAILURE(prepare(game, spell, mastery));
    auto &hero = pParty->pCharacters[0];
    hero.uNumArmageddonCasts = used;
    if (hour >= 0) {
        const int day = pParty->GetPlayingTime().toDays() + 1;
        pParty->playing_time = Time::fromDays(day) + Duration::fromHours(hour); // Declared clock, not natural wait credit.
        game.tick(2);
        ASSERT_EQ(pParty->uCurrentHour, hour);
    }
    if (pending)
        pParty->armageddon_timer = 256_ticks;
    const int actor = spell == SPELL_LIGHT_SUNRAY ? target(game, uCurrentlyLoadedLevelType == LEVEL_INDOOR ? 150 : 2000) : -1;
    game.tick(2);
    const int mana = hero.mana;
    const auto owned = ore_test::ownedItems(*pParty);
    game.castSpell(0, spell);
    game.tick();
    if (pGUIWindow_CastTargetedSpell) {
        ASSERT_GE(actor, 0);
        ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::point(game, actor));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
    }
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    if (hour >= 0)
        ASSERT_EQ(pParty->uCurrentHour, hour); // The actual source guard stayed in the declared partition.
    EXPECT_EQ(hero.mana, mana - (allowed ? pSpellDatas[spell].mana_per_skill[mastery] : 0));
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    if (spell == SPELL_DARK_ARMAGEDDON) {
        EXPECT_EQ(hero.uNumArmageddonCasts, used + allowed);
        EXPECT_EQ(pParty->armageddon_timer > 0_ticks, allowed || pending);
    } else {
        const bool emitted = std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.uSpellID == SPELL_LIGHT_SUNRAY && sprite.spell_caster_pid == Pid::character(0);
        });
        EXPECT_EQ(emitted, allowed);
    }
    pParty->armageddon_timer = 0_ticks; // Teardown only, accepted existing impact test owns ordinary completion.
    pParty->armageddonForceCount = 0;
}
void incoming(EngineController &game, bool reflected, bool immune) {
    ASSERT_NO_FATAL_FAILURE(clear(game));
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, 0));
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.health = 1000; // Declared wound reserve for the measured actual contact.
    hero.timeToRecovery = 0_ticks;
    const int mana = hero.mana;
    Actor *source = game.spawnMonster(pParty->pos + Vec3f(200, 0, 0), static_cast<MonsterId>(4), SPAWN_STATIONARY);
    const int actor = source->id;
    source->hp = source->monsterInfo.hp = 10000;
    source->monsterInfo.level = 100;
    source->monsterInfo.aiType = MONSTER_AI_SUICIDE;
    source->monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
    source->monsterInfo.attack1Type = DAMAGE_PHYSICAL;
    source->monsterInfo.attack1DamageDiceRolls = source->monsterInfo.attack1DamageDiceSides = 1;
    source->monsterInfo.attack1DamageBonus = 63; // Native minimum-dice rule and port both produce the same declared64 contact.
    source->monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
    source->monsterInfo.attack2Chance = source->monsterInfo.spell1UseChance = source->monsterInfo.spell2UseChance = 0;
    source->monsterInfo.resPhysical = immune ? 200 : 0;
    joined_school_consumers::UpperRolls rolls;
    ScopedRollback<RandomEngine *> random(&grng, &rolls);
    bool windup = false;
    for (int frame = 0; frame < 1500 && hero.health == 1000; ++frame) {
        game.tick();
        windup |= pActors[actor].aiState == AttackingMelee;
    }
    ASSERT_TRUE(windup);
    EXPECT_EQ(hero.health, 936);
    EXPECT_EQ(pActors[actor].hp, reflected && !immune ? 9936 : 10000);
    EXPECT_EQ(hero.mana, mana);
    pActors[actor].aiState = Removed;
    engine->config->debug.NoActors.setValue(true);
}
void primary(EngineController &game, SpellId effect, int rolls, int sides, int bonus, int expected, bool projectile = false) {
    SCOPED_TRACE(fmt::format("actual primary effect{} dice{}d{} bonus{} projectile{}", std::to_underlying(effect), rolls, sides, bonus, projectile));
    ASSERT_NO_FATAL_FAILURE(clear(game));
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(prepare(game, effect == SPELL_NONE ? SPELL_DARK_DARK_GRASP : effect, MASTERY_MASTER));
    auto &hero = pParty->pCharacters[0];
    ASSERT_FALSE(hero.pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].Active());
    Actor *source = game.spawnMonster(pParty->pos + Vec3f(projectile ? 1200 : 300, 0, 0), static_cast<MonsterId>(4), SPAWN_STATIONARY);
    const int actor = source->id;
    source->hp = source->monsterInfo.hp = 10000;
    source->monsterInfo.level = 1; // Level1 plus zeroDarkres makes the declared upper effect roll29 pass native30 threshold.
    source->monsterInfo.aiType = MONSTER_AI_SUICIDE;
    source->monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
    source->monsterInfo.attack1Type = DAMAGE_PHYSICAL;
    source->monsterInfo.attack1DamageDiceRolls = rolls;
    source->monsterInfo.attack1DamageDiceSides = sides;
    source->monsterInfo.attack1DamageBonus = bonus;
    source->monsterInfo.attack1MissileType = projectile ? MONSTER_PROJECTILE_ARROW : MONSTER_PROJECTILE_NONE;
    source->monsterInfo.attack2Chance = source->monsterInfo.spell1UseChance = source->monsterInfo.spell2UseChance = 0;
    source->monsterInfo.resDark = 0;
    joined_school_consumers::UpperRolls upper;
    ScopedRollback<RandomEngine *> random(&grng, &upper);
    if (effect != SPELL_NONE) {
        const int mana = hero.mana;
        game.castSpell(0, effect);
        game.tick();
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::point(game, actor));
        game.pressAndReleaseButton(BUTTON_LEFT);
        const auto applied = [&] {
            return effect == SPELL_DARK_DARK_GRASP ? pActors[actor].mm8Buffs[ACTOR_BUFF_MM8_DAMAGE_HALVED].Active() :
                pActors[actor].buffs[ACTOR_BUFF_SHRINK].Active();
        };
        for (int frame = 0; frame < 120 && !applied(); ++frame)
            game.tick();
        ASSERT_TRUE(applied());
        if (effect == SPELL_DARK_SHRINKING_RAY)
            ASSERT_EQ(pActors[actor].buffs[ACTOR_BUFF_SHRINK].power, 4);
        EXPECT_EQ(hero.mana, mana - pSpellDatas[effect].mana_per_skill[MASTERY_MASTER]);
        ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, 0)); // Cast recovery cannot masquerade as the next physical hit.
    }
    hero.health = 1000;
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    const int mana = hero.mana;
    engine->config->debug.NoDamage.setValue(false);
    engine->config->debug.NoActors.setValue(false);
    bool windup = false;
    bool packet = !projectile;
    for (int frame = 0; frame < 1500 && !hero.timeToRecovery; ++frame) {
        game.tick();
        windup |= pActors[actor].aiState == (projectile ? AttackingRanged1 : AttackingMelee);
        if (projectile) {
            for (const auto &sprite : pSpriteObjects) {
                if (sprite.uObjectDescID && sprite.spell_caster_pid == Pid::actor(actor) && sprite.spellCasterAbility == ABILITY_ATTACK1)
                    packet = true;
            }
        }
    }
    ASSERT_TRUE(windup);
    ASSERT_TRUE(packet);
    ASSERT_GT(hero.timeToRecovery, 0_ticks); // Native hit recovery is issued even when incorrect zero damage loses no HP.
    EXPECT_EQ(hero.health, 1000 - expected);
    EXPECT_EQ(hero.mana, mana);
    pActors[actor].aiState = Removed;
    engine->config->debug.NoActors.setValue(true);
}
} // namespace light_dark_consumers

GAME_TEST(MM8SchoolEffectConsumers, PaidLightAndDarkRemainderUsesVisibleBanksNativeFansAndActualReflectionFromOneGame) {
    namespace ld = light_dark_consumers;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(clearMonsters(game));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    const int originalDepth = engine->config->gameplay.MassSpellDepth.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.MassSpellDepth.setValue(originalDepth));
    engine->config->gameplay.MassSpellDepth.setValue(4096); // Original selector depth, existing uncapped capacity policy retained.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_NO_FATAL_FAILURE(ld::area(game, true));
    ASSERT_NO_FATAL_FAILURE(ld::area(game, false));
    ASSERT_NO_FATAL_FAILURE(ld::admission(game, SPELL_LIGHT_SUNRAY, MASTERY_MASTER, false));
    ASSERT_NO_FATAL_FAILURE(ld::admission(game, SPELL_DARK_ARMAGEDDON, MASTERY_MASTER, false));
    ASSERT_NO_FATAL_FAILURE(ld::clear(game));
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 0);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero._stats.fill(13);
    hero._stats[ATTRIBUTE_ACCURACY] = 2000;
    hero._stats[ATTRIBUTE_LUCK] = 1;
    hero._statBonuses.fill(0);
    hero._melee_dmg_bonus = hero._some_attack_bonus = hero._ranged_dmg_bonus = hero._ranged_atk_bonus = 0;
    hero.uLevel = 50;
    hero.uBirthYear = pParty->uCurrentYear - 25;
    hero.sAgeModifier = 0;
    for (Skill skill : allSkills())
        hero.setSkillValue(skill, CombinedSkillValue::none());
    for (int hour : {4, 5, 20, 21})
        ASSERT_NO_FATAL_FAILURE(ld::admission(game, SPELL_LIGHT_SUNRAY, MASTERY_MASTER, hour >= 5 && hour < 21, 0, false, hour));
    ASSERT_NO_FATAL_FAILURE(ld::admission(game, SPELL_DARK_ARMAGEDDON, MASTERY_MASTER, false, 0, true));
    for (const auto [mastery, used] : {std::pair{MASTERY_MASTER, 2}, std::pair{MASTERY_MASTER, 3},
            std::pair{MASTERY_GRANDMASTER, 3}, std::pair{MASTERY_GRANDMASTER, 4}})
        ASSERT_NO_FATAL_FAILURE(ld::admission(game, SPELL_DARK_ARMAGEDDON, mastery, used < (mastery == MASTERY_GRANDMASTER ? 4 : 3), used));
    int fanContacts = 0, fanFloorStops = 0;
    for (const auto [mastery, count] : {std::pair{MASTERY_EXPERT, 5}, std::pair{MASTERY_MASTER, 7}, std::pair{MASTERY_GRANDMASTER, 9}})
        ASSERT_NO_FATAL_FAILURE(ld::fan(game, mastery, count, &fanContacts, &fanFloorStops));
    EXPECT_EQ(fanContacts, 3);
    EXPECT_EQ(fanFloorStops, 0);
    ASSERT_NO_FATAL_FAILURE(ld::clear(game));
    ASSERT_NO_FATAL_FAILURE(ld::prepare(game, SPELL_DARK_PAIN_REFLECTION, MASTERY_EXPERT));
    hero.setSkillValue(SKILL_DARK, CombinedSkillValue(1, MASTERY_EXPERT)); // Short native65-minute expiry, still a legal paid source.
    ASSERT_NO_FATAL_FAILURE(ld::incoming(game, false, false));
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, 0));
    const int mana = hero.mana;
    game.castSpell(0, SPELL_DARK_PAIN_REFLECTION);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressGuiButton("CastSpell_Character1");
    game.tick();
    EXPECT_EQ(hero.mana, mana - pSpellDatas[SPELL_DARK_PAIN_REFLECTION].mana_per_skill[MASTERY_EXPERT]);
    const auto &reflection = hero.pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION];
    ASSERT_TRUE(reflection.Active());
    ASSERT_NO_FATAL_FAILURE(ld::incoming(game, true, false));
    ASSERT_NO_FATAL_FAILURE(ld::incoming(game, true, true));
    ASSERT_NO_FATAL_FAILURE(joined_school_consumers::expire(game, reflection.expireTime));
    ASSERT_FALSE(reflection.Active());
    ASSERT_NO_FATAL_FAILURE(ld::incoming(game, false, false));
    ASSERT_NO_FATAL_FAILURE(ld::primary(game, SPELL_NONE, 3, 5, 7, 22));
    ASSERT_NO_FATAL_FAILURE(ld::primary(game, SPELL_DARK_DARK_GRASP, 3, 5, 7, 14));
    ASSERT_NO_FATAL_FAILURE(ld::primary(game, SPELL_NONE, 1, 1, 0, 1));
    ASSERT_NO_FATAL_FAILURE(ld::primary(game, SPELL_DARK_DARK_GRASP, 1, 1, 0, 1));
    ASSERT_NO_FATAL_FAILURE(ld::primary(game, SPELL_DARK_SHRINKING_RAY, 3, 5, 7, 2)); // Original melee applies Shrink a second time after the native calculator.
    ASSERT_NO_FATAL_FAILURE(ld::primary(game, SPELL_NONE, 3, 5, 7, 22, true));
    ASSERT_NO_FATAL_FAILURE(ld::primary(game, SPELL_DARK_SHRINKING_RAY, 3, 5, 7, 10, true)); // Original projectile caller has no second Shrink division.
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(false);
    ASSERT_NO_FATAL_FAILURE(ld::clear(game));
    Actor *source = game.spawnMonster(pParty->pos + Vec3f(300, 0, 0), static_cast<MonsterId>(57), SPAWN_STATIONARY);
    const int actor = source->id;
    ASSERT_EQ(source->monsterInfo.spell2Id, SPELL_DARK_PAIN_REFLECTION);
    ASSERT_EQ(source->monsterInfo.spell2SkillMastery, CombinedSkillValue(10, MASTERY_MASTER));
    ASSERT_EQ(source->monsterInfo.spell2UseChance, 10);
    bool windup = false;
    for (int frame = 0; frame < 6000 && pActors[actor].buffs[ACTOR_BUFF_PAIN_REFLECTION].Inactive(); ++frame) {
        game.tick();
        windup |= pActors[actor].aiState == AttackingRanged4;
    }
    ASSERT_TRUE(windup);
    ASSERT_TRUE(pActors[actor].buffs[ACTOR_BUFF_PAIN_REFLECTION].Active());
    engine->config->debug.NoActors.setValue(true);
    pSpriteObjects.clear(); // Isolate the next contact after the genuine native self-buff acquisition.
    attackList.clear();
    engine->config->debug.NoDamage.setValue(false);
    pActors[actor].monsterInfo.resPhysical = 0;
    hero.health = 1000;
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, 0));
    const int hp = pActors[actor].hp;
    joined_school_consumers::UpperRolls rolls;
    ScopedRollback<RandomEngine *> random(&grng, &rolls);
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::point(game, actor));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(2);
    EXPECT_EQ(pActors[actor].hp, hp - 3); // Native unarmed1d3 at neutral Might and fixed upper roll.
    EXPECT_EQ(hero.health, 997); // Original acquired actor reflection returns the resolved physical contact.
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("paid_visible_area_bank_and_damage_casts", 2);
    testing::Test::RecordProperty("native_Sunray_location_hour_admission_inputs", 5);
    testing::Test::RecordProperty("native_Armageddon_location_pending_daily_admission_inputs", 6);
    testing::Test::RecordProperty("paid_player_Shrapmetal_legal_fans", 3);
    testing::Test::RecordProperty("actual_player_Shrapmetal_blades", 21);
    testing::Test::RecordProperty("actual_player_Shrapmetal_damage_contacts", fanContacts);
    testing::Test::RecordProperty("actual_player_Shrapmetal_native_floor_stops", fanFloorStops);
    testing::Test::RecordProperty("actual_incoming_reflection_contacts", 4);
    testing::Test::RecordProperty("actual_primary_Grasp_baseline_odd_and_minimum_contacts", 4);
    testing::Test::RecordProperty("actual_primary_Shrink_positive_bonus_contacts", 1);
    testing::Test::RecordProperty("actual_projectile_primary_Shrink_and_baseline_contacts", 2);
    testing::Test::RecordProperty("actual_authored_actor_reflection_acquisitions_and_strikes", 1);
}


namespace composed_combat {
constexpr size_t sourceRoster = 49;
constexpr ItemId weaponId = static_cast<ItemId>(1);
constexpr Vec3f site(3766, 7649, 545);

using Bank = std::vector<actor_extension_lifecycle::State>;
using Identity = std::tuple<std::string, std::string, uint32_t, size_t>;
struct Owner {
    Identity identity;
    int hp = 0;
    int mp = 0;
    uint64_t xp = 0;
    std::array<int64_t, 18> conditions{};
    Bank buffs;
    bool operator==(const Owner &) const = default;
};
std::vector<Owner> owners() {
    std::vector<Owner> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
        Owner state;
        state.identity = {binding.instanceId, binding.definitionId, binding.definitionVersion, binding.rosterIndex};
        state.hp = body.health;
        state.mp = body.mana;
        state.xp = body.experience;
        for (int condition = 0; condition < 18; ++condition)
            state.conditions[condition] = body.conditions.get(static_cast<Condition>(condition)).ticks();
        for (const auto &buff : body.pCharacterBuffs)
            state.buffs.push_back(actor_extension_lifecycle::state(buff));
        for (const auto &buff : body.mm8CharacterBuffs)
            state.buffs.push_back(actor_extension_lifecycle::state(buff));
        result.push_back(std::move(state));
    }
    return result;
}
std::vector<Owner> inactive(std::vector<Owner> values) {
    values[0] = {};
    values[7] = {};
    return values;
}
std::vector<Identity> identities(const std::vector<Owner> &values) {
    std::vector<Identity> result;
    for (const auto &body : values)
        result.push_back(body.identity);
    return result;
}
std::vector<Bank> personal(const std::vector<Owner> &values) {
    std::vector<Bank> result;
    for (const auto &body : values)
        result.push_back(body.buffs);
    return result;
}
std::vector<uint64_t> experience(const std::vector<Owner> &values) {
    std::vector<uint64_t> result;
    for (const auto &body : values)
        result.push_back(body.xp);
    return result;
}
Bank party() {
    Bank result;
    for (const auto &buff : pParty->pPartyBuffs)
        result.push_back(actor_extension_lifecycle::state(buff));
    return result;
}
std::vector<size_t> order() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

void ready(EngineController &game, size_t roster) {
    game.goToGame();
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::ready(game, *slot));
}

void cast(EngineController &game, SpellId spell) {
    ASSERT_NO_FATAL_FAILURE(ready(game, sourceRoster));
    const int slot = *pParty->pCharacters.activeIndexForRoster(sourceRoster);
    game.castSpell(slot, spell);
    game.tick(2);
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
}

int target(EngineController &game, float side = 0) {
    Actor *actor = game.spawnMonster(pParty->pos + Vec3f(200, side, 0), static_cast<MonsterId>(4), SPAWN_DUMMY);
    if (!actor)
        throw Exception("Missing composed combat native actor");
    actor->hp = actor->monsterInfo.hp = 1; // Explicit actual-overkill prerequisite, never a seeded death.
    actor->monsterInfo.resPhysical = 200;
    actor->monsterInfo.resFire = 0; // A physical-immune receiver makes the acquired Flame necessary for the player kill.
    actor->monsterInfo.ac = 0;
    actor->monsterInfo.exp = 56;
    actor->monsterInfo.goldDiceRolls = 0;
    actor->monsterInfo.treasureDropChance = 0;
    actor->carriedItemId = ITEM_NULL;
    return actor->id;
}

void swing(EngineController &game, int actor) {
    ASSERT_NO_FATAL_FAILURE(ready(game, 0));
    if (pParty->activeCharacterIndex() != *pParty->pCharacters.activeIndexForRoster(0)) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_EQ(pParty->activeCharacterIndex(), *pParty->pCharacters.activeIndexForRoster(0));
    ASSERT_NO_FATAL_FAILURE(actor_extension_lifecycle::point(game, actor));
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(2);
    ASSERT_GT(pParty->pCharacters.rosterAt(0).timeToRecovery, 0_ticks);
}
} // namespace composed_combat

GAME_TEST(MM8ComposedCombat, AcquiredWispBuffsTemporaryWeaponAndDismissedSourceSurviveVictoryThenNativeDefeatFromOneGame) {
    namespace cc = composed_combat;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(clearMonsters(game));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    const std::array<size_t, 3> order = {0, cc::sourceRoster, 7};
    pack_test::setOrder(order, 0); // Legal original retained bodies and funding are declared, not earned recruitment.
    for (auto &body : pParty->pCharacters) {
        body.classType = CLASS_MM8_KNIGHT;
        body.mm8ClassForm.reset();
        body.inventory.clear();
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        for (Skill skill : allSkills())
            body.setSkillValue(skill, CombinedSkillValue::none());
        body._stats.fill(30);
        body._stats[ATTRIBUTE_ACCURACY] = 2000;
        body._statBonuses.fill(0);
        body.health = 1000;
        body.mana = 1000;
        body.timeToRecovery = 0_ticks;
        body.uLevel = 40;
    }
    auto &source = pParty->pCharacters.rosterAt(cc::sourceRoster);
    source.classType = CLASS_MM8_PRIEST_OF_LIGHT;
    for (Skill skill : {SKILL_LIGHT, SKILL_SPIRIT}) {
        ASSERT_GE(source.maxSkillMastery(skill), MASTERY_MASTER);
        source.setSkillValue(skill, CombinedSkillValue(10, MASTERY_MASTER));
    }
    for (SpellId spell : {SPELL_LIGHT_SUMMON_WISP, SPELL_SPIRIT_HEROISM, SPELL_SPIRIT_BLESS})
        source.setSpellKnown(spell); // Existing learned-source matrix owns acquisition and class progression.
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    game.goToGame();
    const auto binding = pParty->pCharacters.mm8BindingForRoster(cc::sourceRoster);
    const Pid sourcePid(OBJECT_Character, cc::sourceRoster);
    auto sourceMana = tapes.custom([&] { return source.mana; });
    auto sourceRecovery = tapes.custom([&] { return source.timeToRecovery > 0_ticks; });
    auto heroism = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Active(); });
    auto bless = charTapes.custom([](const Character &body) { return body.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active(); });
    auto acquired = tapes.custom([sourcePid] {
        std::vector<std::pair<MonsterId, Pid>> result;
        for (const auto &actor : pActors)
            if (actor.summonerId == sourcePid && actor.buffs[ACTOR_BUFF_SUMMONED].Active())
                result.emplace_back(actor.monsterInfo.id, actor.summonerId);
        return result;
    });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(cc::cast(game, SPELL_LIGHT_SUMMON_WISP));
    int pet = -1;
    for (const auto &actor : pActors)
        if (actor.summonerId == sourcePid && actor.buffs[ACTOR_BUFF_SUMMONED].Active()) {
            ASSERT_EQ(pet, -1);
            pet = actor.id;
        }
    ASSERT_GE(pet, 0);
    ASSERT_EQ(pActors[pet].monsterInfo.id, static_cast<MonsterId>(98));
    ASSERT_EQ(pActors[pet].buffs[ACTOR_BUFF_SUMMONED].power, cc::sourceRoster);
    const auto petBuff = actor_extension_lifecycle::state(pActors[pet].buffs[ACTOR_BUFF_SUMMONED]);
    const Time petExpiry = pActors[pet].buffs[ACTOR_BUFF_SUMMONED].expireTime;
    ASSERT_NO_FATAL_FAILURE(cc::cast(game, SPELL_SPIRIT_HEROISM));
    ASSERT_NO_FATAL_FAILURE(cc::cast(game, SPELL_SPIRIT_BLESS));
    EXPECT_EQ(sourceMana, tape(1000, 975, 965, 963)); // Native Master source costs25,10,2.
    EXPECT_EQ(sourceRecovery, tape(false, true, false, true, false, true));
    EXPECT_EQ(heroism, tape(false, true));
    EXPECT_EQ(bless, tape({false, false, false}, {true, true, true}));
    const std::vector<std::pair<MonsterId, Pid>> onePet = {{static_cast<MonsterId>(98), sourcePid}};
    EXPECT_EQ(acquired, tape(std::vector<std::pair<MonsterId, Pid>>{}, onePet));
    test.stopTaping();
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Active());
    for (const auto &body : pParty->pCharacters)
        ASSERT_TRUE(body.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
    auto &hero = pParty->pCharacters.rosterAt(0);
    game.goToInventory(0);
    hero.setSkillValue(pItemTable->items[cc::weaponId].skill, CombinedSkillValue::novice());
    const auto weapon = hero.inventory.tryAdd(effect_test::nativeItem(cc::weaponId)); // Explicit physical acquisition fixture.
    ASSERT_TRUE(weapon);
    effect_test::holdPotion(ITEM_POTION_FLAMING);
    const Time potionAt = pParty->GetPlayingTime();
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(weapon)));
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(weapon->specialEnchantment, ITEM_ENCHANTMENT_OF_FLAME);
    ASSERT_EQ(weapon->enchantmentExpirationTime, potionAt + Duration::fromHours(1));
    ASSERT_TRUE(weapon->flags & ITEM_TEMP_BONUS);
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(weapon));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, cc::weaponId);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(hero.inventory.functionalEntry(ITEM_SLOT_MAIN_HAND));
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    pParty->SetGold(123); // Independent penalty canary before the measured journey.
    auto retained = tapes.custom(&cc::owners);
    auto membership = tapes.custom(&cc::order);
    auto itemOwners = tapes.custom([] { return ore_test::ownedItems(*pParty); });
    auto partyBanks = tapes.custom(&cc::party);
    auto petState = actorTapes.aiState(pet);
    auto petProjectiles = tapes.custom([pet] {
        return std::ranges::count_if(pSpriteObjects, [pet](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.spell_caster_pid == Pid::actor(pet);
        });
    });
    auto petOwner = actorTapes.custom(pet, [](const Actor &actor) { return actor.summonerId; });
    auto petBank = actorTapes.custom(pet, [](const Actor &actor) {
        return actor_extension_lifecycle::state(actor.buffs[ACTOR_BUFF_SUMMONED]);
    });
    auto hp0 = tapes.custom([&] { return hero.health; });
    auto hp7 = tapes.custom([] { return pParty->pCharacters.rosterAt(7).health; });
    auto mp0 = tapes.custom([&] { return hero.mana; });
    auto mp7 = tapes.custom([] { return pParty->pCharacters.rosterAt(7).mana; });
    auto gold = tapes.goldWord();
    auto deathCount = tapes.deaths();
    auto clock = tapes.custom([] { return pParty->GetPlayingTime().ticks(); });
    test.startTaping();
    game.tick();
    ASSERT_EQ(retained.front().size(), 50u);
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    game.pressGuiButton("Game_Character2");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(cc::sourceRoster));
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(1), 7u);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(cc::sourceRoster).instanceId, binding.instanceId);
    EXPECT_EQ(&mm8::resolveWorldCharacterSource(pParty->pCharacters, sourcePid), &source);
    EXPECT_EQ(pActors[pet].summonerId, sourcePid);
    EXPECT_EQ(actor_extension_lifecycle::state(pActors[pet].buffs[ACTOR_BUFF_SUMMONED]), petBuff);
    EXPECT_EQ(itemOwners, tape(itemOwners.front()));
    const int dormantMana = source.mana;
    const auto dormantBless = actor_extension_lifecycle::state(source.pCharacterBuffs[CHARACTER_BUFF_BLESS]);
    game.goToGame();
    game.teleportTo(engine->_currentLoadedMapId, cc::site, 0);
    pActors[pet].pos = pActors[pet].initialPosition = cc::site - Vec3f(1000, 0, 0);
    pActors[pet].hp = pActors[pet].monsterInfo.hp = 32767;
    pActors[pet].monsterInfo.resPhysical = 200;
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false);
    const auto xp = cc::experience(retained.front());
    auto earned = xp;
    earned[0] += 28;
    earned[7] += 28;
    const int victim = cc::target(game);
    auto victimHp = actorTapes.hp(victim);
    auto victimState = actorTapes.aiState(victim);
    game.tick();
    joined_school_consumers::UpperRolls rolls;
    ScopedRollback<RandomEngine *> random(&grng, &rolls);
    ASSERT_NO_FATAL_FAILURE(cc::swing(game, victim));
    ASSERT_LE(pActors[victim].hp, 0);
    for (int frame = 0; frame < 100 && pActors[victim].aiState != Dead; ++frame)
        game.tick();
    ASSERT_EQ(pActors[victim].aiState, Dead);
    const int competingStates = petState.count([](AIState state) {
        return state == AttackingMelee || state == AttackingRanged1 || state == AttackingRanged2 ||
            state == AttackingRanged3 || state == AttackingRanged4;
    });
    EXPECT_EQ(competingStates, 0);
    EXPECT_EQ(petProjectiles, tape(std::ptrdiff_t(0)));
    std::string priorPetStates;
    for (AIState state : petState)
        priorPetStates += fmt::format("{} ", std::to_underlying(state));
    testing::Test::RecordProperty("pre_victory_pet_ai_states", priorPetStates);
    testing::Test::RecordProperty("pre_victory_pet_attack_or_cast_states", competingStates);
    testing::Test::RecordProperty("pre_victory_pet_projectile_max", petProjectiles.max());
    EXPECT_EQ(retained.map(cc::experience).unique(), tape(xp, earned));
    ASSERT_EQ(pActors[pet].summonerId, sourcePid);
    ASSERT_TRUE(pActors[pet].buffs[ACTOR_BUFF_SUMMONED].Active());
    ASSERT_GT(petExpiry, pParty->GetPlayingTime());
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Active());
    ASSERT_TRUE(hero.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
    ASSERT_GT(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->enchantmentExpirationTime, pParty->GetPlayingTime());
    EXPECT_EQ(ore_test::nativeItem(*hero.inventory.entry(ITEM_SLOT_MAIN_HAND)), itemOwners.front()[0].front());
    EXPECT_EQ(itemOwners, tape(itemOwners.front()));
    game.tick(40); // A completed dead actor must not award the same victory a second time.
    EXPECT_EQ(retained.map(cc::experience).unique(), tape(xp, earned));
    EXPECT_EQ(source.mana, dormantMana);
    EXPECT_EQ(actor_extension_lifecycle::state(source.pCharacterBuffs[CHARACTER_BUFF_BLESS]), dormantBless);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(93)]);
    const int deaths = pParty->uNumDeaths;
    const Time beforeDefeat = pParty->GetPlayingTime();
    ASSERT_NO_FATAL_FAILURE(combatDefeat(game)); // Ordinary strong native actor melee, no health/condition/result seeding.
    EXPECT_EQ(pParty->uNumDeaths, deaths + 1);
    EXPECT_GE(pParty->GetPlayingTime(), beforeDefeat + Duration::fromDays(7));
    EXPECT_LT(pParty->GetPlayingTime(), beforeDefeat + Duration::fromDays(8));
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(pParty->pCharacters.size(), 2u);
    for (const auto &body : pParty->pCharacters) {
        EXPECT_EQ(body.health, body.GetMaxHealth());
        EXPECT_EQ(body.mana, body.GetMaxMana());
        EXPECT_EQ(body.GetMajorConditionIdx(), CONDITION_GOOD);
        EXPECT_TRUE(body._achievedAwardsBits[static_cast<AwardId>(43)]);
        for (const auto &buff : body.pCharacterBuffs)
            EXPECT_EQ(actor_extension_lifecycle::state(buff), actor_extension_lifecycle::state(SpellBuff{}));
        for (const auto &buff : body.mm8CharacterBuffs)
            EXPECT_EQ(actor_extension_lifecycle::state(buff), actor_extension_lifecycle::state(SpellBuff{}));
    }
    for (const auto &buff : pParty->pPartyBuffs)
        EXPECT_EQ(actor_extension_lifecycle::state(buff), actor_extension_lifecycle::state(SpellBuff{}));
    EXPECT_EQ(source.mana, dormantMana);
    EXPECT_EQ(source.experience, xp[cc::sourceRoster]);
    EXPECT_EQ(actor_extension_lifecycle::state(source.pCharacterBuffs[CHARACTER_BUFF_BLESS]), dormantBless);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(cc::sourceRoster).instanceId, binding.instanceId);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(cc::sourceRoster));
    EXPECT_EQ(ore_test::nativeItem(*hero.inventory.entry(ITEM_SLOT_MAIN_HAND)), itemOwners.front()[0].front());
    EXPECT_EQ(itemOwners, tape(itemOwners.front())); // Defeat resets buff banks, never the separately owned inventory.
    EXPECT_LT(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->enchantmentExpirationTime, pParty->GetPlayingTime());
    for (int frame = 0; frame < 120 && pActors[pet].aiState != Removed; ++frame)
        game.tick();
    EXPECT_EQ(pActors[pet].aiState, Removed); // Native full-AI expiry consumes the skipped week, separate from sprite cleanup.
    EXPECT_EQ(pActors[pet].summonerId, sourcePid);
    EXPECT_TRUE(attackList.empty());
    EXPECT_EQ(pParty->_viewYaw, 1248);
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 0); // Explicit view prerequisite after native revival yaw.
    const int afterExpiry = cc::target(game, 150); // Separate physical pixel from the first earned corpse.
    auto expiredContact = actorTapes.hp(afterExpiry);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(cc::swing(game, afterExpiry));
    EXPECT_EQ(pActors[afterExpiry].hp, 1); // Physical immunity isolates the expired Flame's zero additional damage.
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->specialEnchantment, ITEM_ENCHANTMENT_NULL);
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->flags & ITEM_TEMP_BONUS);
    EXPECT_EQ(source.mana, dormantMana);
    test.stopTaping();
    EXPECT_EQ(victimHp.front(), 1);
    EXPECT_LT(victimHp.delta(), 0);
    EXPECT_TRUE(victimState.contains(Dying));
    EXPECT_EQ(victimState.back(), Dead);
    EXPECT_EQ(expiredContact, tape(1));
    EXPECT_EQ(membership, tape(std::vector<size_t>{0, cc::sourceRoster, 7}, std::vector<size_t>{0, 7}));
    EXPECT_EQ(retained.map(cc::identities).unique(), tape(cc::identities(retained.front())));
    EXPECT_EQ(retained.map(cc::inactive).unique(), tape(cc::inactive(retained.front())));
    EXPECT_EQ(retained.map(cc::experience).unique(), tape(xp, earned));
    auto cleared = cc::personal(retained.front());
    for (size_t roster : {0u, 7u})
        std::ranges::fill(cleared[roster], actor_extension_lifecycle::state(SpellBuff{}));
    EXPECT_EQ(retained.map(cc::personal).unique(), tape(cc::personal(retained.front()), cleared));
    EXPECT_TRUE(retained.contains([](const auto &frame) {
        for (size_t roster : {0u, 7u}) {
            const bool conditioned = std::ranges::any_of(frame[roster].conditions, [](int64_t onset) { return onset != 0; });
            if (conditioned)
                return true;
        }
        return false;
    }));
    EXPECT_EQ(retained.back()[0].conditions, retained.front()[0].conditions);
    EXPECT_EQ(retained.back()[7].conditions, retained.front()[7].conditions);
    EXPECT_EQ(partyBanks, tape(partyBanks.front(), cc::Bank(partyBanks.front().size(), actor_extension_lifecycle::state(SpellBuff{}))));
    EXPECT_EQ(petOwner, tape(sourcePid));
    EXPECT_EQ(petBank, tape(petBuff, actor_extension_lifecycle::State(-1, 0, std::to_underlying(MASTERY_NONE), 0, -1, false)));
    EXPECT_EQ(petState.back(), Removed);
    EXPECT_FALSE(petState.contains(Dead));
    EXPECT_FALSE(petState.contains(Dying));
    EXPECT_EQ(gold, tape(uint32_t(123), uint32_t(0)));
    EXPECT_EQ(deathCount, tape(deathCount.front(), deathCount.front() + 1));
    EXPECT_EQ(hp0.front(), 1000);
    EXPECT_EQ(hp7.front(), 1000);
    EXPECT_LT(hp0.min(), 0);
    EXPECT_LT(hp7.min(), 0);
    EXPECT_EQ(hp0.back(), hero.GetMaxHealth());
    EXPECT_EQ(hp7.back(), pParty->pCharacters.rosterAt(7).GetMaxHealth());
    EXPECT_EQ(mp0, tape(1000, hero.GetMaxMana()));
    EXPECT_EQ(mp7, tape(1000, pParty->pCharacters.rosterAt(7).GetMaxMana()));
    EXPECT_GE(clock.delta(), Duration::fromDays(7).ticks());
    EXPECT_LT(clock.delta(), Duration::fromDays(8).ticks());
    EXPECT_GE(clock.adjacentDeltas().min(), 0);
    EXPECT_GE(clock.adjacentDeltas().max(), Duration::fromDays(7).ticks());
    auto cleanedItems = itemOwners.front();
    auto &cleanedWeapon = cleanedItems[0].front();
    cleanedWeapon.setRawDword(MM8ItemDword::ENCHANTMENT, 0);
    cleanedWeapon.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 0);
    cleanedWeapon.setRawDword(MM8ItemDword::FLAGS, cleanedWeapon.rawDword(MM8ItemDword::FLAGS) & ~std::to_underlying(ITEM_TEMP_BONUS));
    EXPECT_EQ(itemOwners, tape(itemOwners.front(), cleanedItems));
    testing::Test::RecordProperty("passively_observed_retained_owners", 50);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_paid_wisp_party_and_personal_sources", 3);
    testing::Test::RecordProperty("actual_targeted_temporary_potions_and_equips", 1);
    testing::Test::RecordProperty("actual_native_Inn_source_dismissals", 1);
    testing::Test::RecordProperty("actual_temporary_weapon_earned_victories", 1);
    testing::Test::RecordProperty("actual_composed_combat_defeats", 1);
    testing::Test::RecordProperty("ordinary_post_week_pet_and_weapon_expiry_consumers", 2);
}
