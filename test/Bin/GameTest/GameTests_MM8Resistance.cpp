#include <array>
#include <cstdint>

#include "Testing/Game/GameTest.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtVariables.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

static void createHero(EngineController &game) {
    // Creates the MM8 hero with the default class and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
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
}


GAME_TEST(MM8Resistance, PublicEvtOperationsPreserveFullNativeWordsAcrossCapture) {
    createHero(game);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        const auto original = retainMM8NewSessionBacking(*pParty).character(0);
        for (const auto &pair : mm8::resistanceStorageBindings()) {
            for (EvtVariable variable : {pair.baseVariable, pair.bonusVariable}) {
                setEvtVariable(hero, variable, 0);
                ASSERT_TRUE(subtractEvtVariable(hero, variable, 1));
                EXPECT_TRUE(compareEvtVariable(hero, variable, 65535));
                EXPECT_FALSE(compareEvtVariable(hero, variable, 65536));
                EXPECT_TRUE(compareEvtVariable(hero, variable, INT32_MIN));
                addEvtVariable(hero, variable, 1); // Wrap65535+1 before the native unsigned255 cap.
                EXPECT_TRUE(compareEvtVariable(hero, variable, 0));
                EXPECT_FALSE(compareEvtVariable(hero, variable, 1));
                addEvtVariable(hero, variable, -1); // Wrapped65535 is capped to255.
                EXPECT_TRUE(compareEvtVariable(hero, variable, 255));
                EXPECT_FALSE(compareEvtVariable(hero, variable, 256));
                setEvtVariable(hero, variable, 257); // Native Set stores only the low byte.
                ASSERT_TRUE(subtractEvtVariable(hero, variable, 2));
                EXPECT_TRUE(compareEvtVariable(hero, variable, 65535));
            }
        }
        hero.sResPhysicalBase = 123;
        hero.sResPhysicalBonus = 124;
        for (EvtVariable variable : {VAR_PhysicalResistance, VAR_PhysicalResistanceBonus}) {
            EXPECT_FALSE(compareEvtVariable(hero, variable, 0));
            EXPECT_TRUE(compareEvtVariable(hero, variable, -1));
            setEvtVariable(hero, variable, 99);
            addEvtVariable(hero, variable, 100);
            ASSERT_TRUE(subtractEvtVariable(hero, variable, 100));
        }
        EXPECT_EQ(hero.sResPhysicalBase, 123);
        EXPECT_EQ(hero.sResPhysicalBonus, 124);
        auto captured = original;
        captureMM8CharacterResistances(hero, original, &captured);
        const auto fields = readMM8CharacterResistances(captured);
        for (const auto &pair : mm8::resistanceStorageBindings()) {
            EXPECT_EQ(fields.base[pair.nativeIndex], 65535);
            EXPECT_EQ(fields.bonus[pair.nativeIndex], 65535);
        }
        Character restored = hero;
        applyMM8CharacterResistances(captured, &restored);
        for (const auto &pair : mm8::resistanceStorageBindings()) {
            EXPECT_TRUE(compareEvtVariable(restored, pair.baseVariable, 65535));
            EXPECT_TRUE(compareEvtVariable(restored, pair.bonusVariable, 65535));
        }
    });
}

GAME_TEST(MM8Resistance, NativeGettersSeparateSpiritFromBodyAndOnlyLichHasAbsoluteDamageImmunity) {
    const bool nativeMindFix = engine->config->gameplay.FixMM8VampireMindImmunity.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8VampireMindImmunity.setValue(nativeMindFix));
    engine->config->gameplay.FixMM8VampireMindImmunity.setValue(false); // Explicit native-off resistance and immunity oracle.
    const bool fixed = engine->config->gameplay.FixMM8TemporaryResistance.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TemporaryResistance.setValue(fixed));
    engine->config->gameplay.FixMM8TemporaryResistance.setValue(false); // This existing control pins the native ignored bonus bank.
    createHero(game);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        hero.inventory.clear();
        hero.classType = CLASS_MM8_KNIGHT;
        hero.sResSpiritBase = mm8::resistanceStorage(65535);
        hero.sResBodyBase = 0;
        hero.sResSpiritBonus = mm8::resistanceStorage(65535);
        hero.sResBodyBonus = 100;
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_SPIRIT), 65540); // Knight's native innate5.
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_SPIRIT), 65540); // No native Spirit buff/bonus term.
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_BODY), 0);
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_BODY), 0); // EVT bonus bank is not a combat term.
        ItemId leatherId = ITEM_NULL;
        for (ItemId id : pItemTable->items.indices()) {
            const auto &definition = pItemTable->items[id];
            if (definition.type == ITEM_TYPE_ARMOUR && definition.skill == SKILL_LEATHER && definition.rarity == RARITY_COMMON) {
                leatherId = id;
                break;
            }
        }
        ASSERT_NE(leatherId, ITEM_NULL);
        Item armour;
        mm8::setItemIdIntoNull(&armour, leatherId, std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_ARMOUR, armour));
        hero.setSkillValue(SKILL_LEATHER, CombinedSkillValue(63, MASTERY_GRANDMASTER));
        hero.sResFireBase = mm8::resistanceStorage(32768);
        hero.sResFireBonus = mm8::resistanceStorage(65535);
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_FIRE), 32768);
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 32768 + 63); // Native stored level is not capped to60.
        hero.setSkillValue(SKILL_LEATHER, CombinedSkillValue(12, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 32768 + 12);
        Item ring(ITEM_MM8_WARLORDS_RING);
        ring.SetIdentified();
        ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_RING1, ring));
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 32768 + 17);
        EXPECT_EQ(hero.getSkillValue(SKILL_LEATHER), CombinedSkillValue(12, MASTERY_GRANDMASTER));
        hero.inventory.entry(ITEM_SLOT_RING1)->flags |= ITEM_BROKEN;
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 32768 + 12);
        hero.inventory.entry(ITEM_SLOT_RING1)->flags &= ~ITEM_BROKEN;
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 32768 + 17);
        hero.inventory.take(hero.inventory.entry(ITEM_SLOT_RING1));
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 32768 + 12);
        hero.inventory.clear();
        hero.classType = CLASS_MM8_LICH;
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_MIND), 65000);
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_BODY), 65000);
        auto *random = application->component<EngineRandomComponent>();
        const auto before = random->captureGameplayState();
        EXPECT_EQ(hero.CalculateIncommingDamage(DAMAGE_MIND, 64), 0);
        EXPECT_EQ(hero.CalculateIncommingDamage(DAMAGE_BODY, 64), 0);
        EXPECT_EQ(random->captureGameplayState(), before); // Absolute Lich immunity precedes luck and RNG.
        hero.classType = CLASS_MM8_VAMPIRE;
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_MIND), 65000);
        EXPECT_GT(hero.CalculateIncommingDamage(DAMAGE_MIND, 64), 0); // At most four ordinary halvings.
    });
}
