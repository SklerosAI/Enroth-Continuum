#pragma once

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8ForkState.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Spells/Spells.h"
#include "GUI/UI/UIInventory.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

namespace fortune_test {
inline void createHero(EngineController &game, Class clazz = CLASS_MM8_KNIGHT) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != clazz; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F);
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
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(true);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(true);
}

inline int prepareEnchantFixture(EngineController &game) {
    int index = -1;
    game.runGameRoutine([&] {
        auto &caster = pParty->pCharacters[0];
        ASSERT_EQ(caster.classType, CLASS_MM8_NECROMANCER);
        ASSERT_GE(caster.maxSkillMastery(SKILL_WATER), MASTERY_MASTER);
        // Declared skill/spell/weapon fixture. This route does not claim trainer or item acquisition.
        caster.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_MASTER));
        caster.setSpellKnown(SPELL_WATER_ENCHANT_ITEM);
        caster.mana = 100;
        caster.timeToRecovery = 0_ticks;
        caster.inventory.clear();
        for (int id = 1; id <= 151; ++id) {
            Item weapon;
            mm8::setItemIdIntoNull(&weapon, static_cast<ItemId>(id));
            if (isWeapon(weapon.type()) && weapon.GetValue() >= 250) {
                const auto entry = caster.inventory.add(Pointi(0, 0), weapon);
                ASSERT_TRUE(entry);
                index = entry.index();
                break;
            }
        }
    });
    if (index < 0)
        throw Exception("Native enchantment fixture found no legal valuable weapon");
    return index;
}

inline void castEnchant(EngineController &game) {
    game.castSpell(0, SPELL_WATER_ENCHANT_ITEM);
    game.tick();
    ASSERT_NE(dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    EXPECT_EQ(pParty->pCharacters[0].mana, 100);
    EXPECT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    game.pressAndReleaseButton(BUTTON_LEFT, {22, 48});
    for (int frame = 0; frame < 100 && !monsterLootPopupOpen(); ++frame)
        game.tick();
    ASSERT_NE(ore_test::popup(), nullptr);
    ASSERT_EQ(ore_test::popup()->kind(), GUIWindow_MonsterLoot::Kind::Enchantment);
    EXPECT_EQ(pParty->pCharacters[0].mana, 100 - pSpellDatas[SPELL_WATER_ENCHANT_ITEM].mana_per_skill[MASTERY_MASTER]);
    EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

inline MM8ForkState forkOf(const Party &party) {
    auto result = captureMM8ForkState(party, MM8ForkContext(GameTitle::MM8, party.pCharacters.mm8Bindings()));
    std::ranges::sort(result.characters, {}, &MM8ForkCharacterState::instanceId);
    return result;
}

inline std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    const auto profile = mm8::startupSessionProfile();
    if (!profile)
        throw Exception("Fortune continuation requires its admitted disposable native profile");
    auto result = mm8::readSessionFile(GameTitle::MM8, *profile, name, engine->_mm8SessionResources->view());
    if (!result || result->fromBackup)
        throw Exception("Fortune continuation requires its valid primary checkpoint");
    return std::move(result->session);
}

inline void load(EngineController &game, std::string_view name, const MM8StagedSession &expected) {
    bool observed = false;
    MM_AT_SCOPE_EXIT(mm8::testing::setRestorePreEventCheckpoint({}));
    game.runGameRoutine([&] {
        mm8::testing::setRestorePreEventCheckpoint([&] {
            EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), expected.rng());
            EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
            EXPECT_EQ(ore_test::ownedItems(*pParty), ore_test::ownedItems(expected.party()));
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), ore_test::nativeItem(expected.party().pPickedItem));
            EXPECT_EQ(pParty->uNumGold, expected.party().uNumGold);
            EXPECT_EQ(pParty->mm8GeneratedArtifacts, expected.party().mm8GeneratedArtifacts);
            EXPECT_EQ(pParty->mm8BountyBoards, expected.party().mm8BountyBoards);
            EXPECT_EQ(pParty->uNumBountiesCollected, expected.party().uNumBountiesCollected);
            ASSERT_EQ(pParty->pCharacters.rosterSize(), expected.party().pCharacters.rosterSize());
            for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
                const auto &live = pParty->pCharacters.rosterAt(roster);
                const auto &frozen = expected.party().pCharacters.rosterAt(roster);
                EXPECT_EQ(live.mana, frozen.mana);
                EXPECT_EQ(live.timeToRecovery, frozen.timeToRecovery);
            }
            observed = true;
        });
    });
    loadClassProfile(game, name);
    ASSERT_TRUE(observed);
    EXPECT_EQ(forkOf(*pParty), forkOf(expected.party()));
    EXPECT_EQ(ore_test::ownedItems(*pParty), ore_test::ownedItems(expected.party()));
}

inline void quicksave(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 24 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}
} // namespace fortune_test
