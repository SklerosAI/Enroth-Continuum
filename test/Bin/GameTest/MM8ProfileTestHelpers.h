#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Extensions/ThrowingAssertions.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/SaveLoad.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISaveLoad.h"
#include "Utility/Exception.h"

// Test-only ordinary creation and Save/Load UI flows. Callers select their exact disposable-profile provider
// before entry and assert their own retained roster domain. These helpers do not admit profiles or class files.
inline void createClassProfileHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_KNIGHT; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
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
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void finishClassProfileLoad(EngineController &game) {
    bool observed = false;
    for (int frame = 0; frame < 600; ++frame) {
        observed |= pGameLoadingUI_ProgressBar->IsActive();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            observed = true;
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        }
        if (observed && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT)) {
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            return;
        }
        game.tick();
    }
    throw Exception("Registered-class MM8 profile did not reach settled loaded input");
}

inline void loadClassProfile(EngineController &game, std::string_view name) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, name, &SavegameSlot::fileName);
    ASSERT_NE(found, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", found - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    finishClassProfileLoad(game);
    EXPECT_EQ(engine->_lastLoadedSaveFileName, name);
}

inline void saveClassProfile(EngineController &game, bool firstSave) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    if (!firstSave) {
        // Starting another ordinary hero clears the remembered slot. Select the intended existing file through
        // its visible row, preserving the same overwrite and exact-backup path as a continued hero.
        if (saveLoadMenu()->selectedSlot().fileName != "save000.mm8") {
            const auto &slots = saveLoadMenu()->slots();
            const auto found = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
            ASSERT_NE(found, slots.end());
            game.pressGuiButton(fmt::format("SaveMenu_Slot{}", found - slots.begin()));
            game.tick(2);
        }
        ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    }
    game.pressGuiButton("SaveMenu_Save");
    if (firstSave) {
        game.tick(3);
        for (PlatformKey key : {PlatformKey::KEY_C, PlatformKey::KEY_U, PlatformKey::KEY_S, PlatformKey::KEY_T}) {
            game.pressAndReleaseKey(key);
            game.tick();
        }
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    }
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    EXPECT_EQ(engine->_lastLoadedSaveFileName, "save000.mm8");
}

inline std::map<std::string, std::string> profileSaveFiles() {
    std::map<std::string, std::string> result;
    for (const auto &entry : ufs->ls("saves"))
        result.emplace(entry.name, std::string(ufs->read(fmt::format("saves/{}", entry.name)).str()));
    return result;
}

inline std::string profileSlotRefusal(std::string_view slot) {
    // Empty when the slot loads with the providers this process selected.
    try {
        (void)mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot, engine->_mm8SessionResources->view());
    } catch (const mm8::SessionCompatibilityError &error) {
        return error.what();
    }
    return {};
}

inline std::optional<std::string> loadMenuRefusal(std::string_view slot) {
    // The refusal the open Load menu lists a slot with, empty for a loadable slot. Nothing when the menu doesn't list it.
    const auto &slots = saveLoadMenu()->slots();
    const auto found = std::ranges::find(slots, slot, &SavegameSlot::fileName);
    if (found == slots.end())
        return std::nullopt;
    return found->refusal;
}

inline mm8::ClassFormNativeContext copyProfileNativeClasses(const mm8::ClassFormCatalog &catalog) {
    mm8::ClassFormNativeContext result;
    result.combat = catalog.combatRules();
    result.effectiveRankCaps = catalog.resolve(0).rules.effectiveRankCaps;
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        const auto &rules = catalog.resolve(cls).rules;
        result.classes.hpBase[cls] = rules.hpBase;
        result.classes.hpPerLevel[cls] = rules.hpPerLevel;
        result.classes.spBase[cls] = rules.spBase;
        result.classes.spPerLevel[cls] = rules.spPerLevel;
        result.classes.manaAttribute[cls] = rules.manaAttribute;
        result.classes.startingStats[cls] = rules.startingStats;
        result.classes.masteryCaps[cls] = rules.masteryCaps;
        if (cls % 2 == 0)
            result.classes.startingSkills[cls / 2] = rules.startingSkills;
        result.names[cls] = rules.name;
        result.descriptions[cls] = rules.description;
    }
    return result;
}

