#pragma once

#include <array>
#include <memory>
#include <utility>

#include "MM8ClassPackTestHelpers.h"
#include "MM8ScopedPromotionTestHelpers.h"

namespace creation_test {

inline mm8::ClassFormIdentity starting() { return {4, mm8::ClassFormRef{"test.creation:base", 1}}; }
inline mm8::ClassFormIdentity second() { return {2, mm8::ClassFormRef{"test.creation:second", 1}}; }

inline std::unique_ptr<MM8SessionResourceBundle> provider(bool masteryHelp = false) {
    const auto &native = engine->_mm8SessionResources->view();
    mm8::ClassFormDefinition source{starting(), native.classForms->resolve(0).rules};
    source.playerCreation = true;
    source.rules.name = "Runebinder";
    source.rules.description = "An independently authored starting class with its own stats and spell access.";
    for (auto &stat : source.rules.startingStats)
        stat = {11, 35, 1, 1};
    source.rules.startingStats[0] = {17, 35, 2, 1};
    source.rules.startingSkills.fill(0);
    source.rules.masteryCaps.fill(4);
    source.rules.effectiveRankCaps.fill(63);
    source.rules.startingSkills[3] = source.rules.startingSkills[12] = 2;
    for (int skill : {0, 2, 4, 5, 6, 8, 9, 10, 11, 13, 14})
        source.rules.startingSkills[skill] = 1;
    source.rules.masteryCaps[1] = 0; // Native shadow4 permits Sword, while this starting form refuses it.
    auto other = source;
    other.identity = second();
    other.rules.name = "Starseer";
    auto hidden = source;
    hidden.identity = {5, mm8::ClassFormRef{"test.creation:promoted", 1}};
    hidden.playerCreation = false;
    hidden.rules.name = "Hidden promoted form";
    if (masteryHelp) {
        source.rules.masteryCaps[3] = 2; // This starting form learns Expert Axe without promotion.
        hidden.rules.masteryCaps[3] = 3; // Its explicit promotion adds Master, but never Grandmaster.
        source.promotions.push_back({hidden.identity});
    }
    const std::array definitions = {hidden, other, source}; // Creation order comes from stable IDs, not this buffer.
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, copyProfileNativeClasses(*native.classForms), definitions);
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.forkContext = native.forkContext;
    inputs.customRecruits = native.customRecruits;
    inputs.classForms = &catalog;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

class Fixture {
 public:
    explicit Fixture(EngineController &game, bool masteryHelp = false) : _game(game) {
        game.goToMainMenu();
        auto replacement = provider(masteryHelp);
        _previous = std::move(engine->_mm8SessionResources);
        engine->_mm8SessionResources = std::move(replacement);
        game.pressGuiButton("MainMenu_NewGame");
        game.tick(2);
    }
    ~Fixture() {
        _game.goToMainMenu();
        engine->_mm8SessionResources = std::move(_previous);
    }
 private:
    EngineController &_game;
    std::unique_ptr<MM8SessionResourceBundle> _previous;
};

inline void chooseStarting(EngineController &game) {
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), starting());
}

inline void chooseSecond(EngineController &game) {
    // The class arrow passes the native class of the second form's shadow before the form itself.
    for (int i = 0; i < mm8::kClassCount && mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)) != second(); ++i) {
        game.pressGuiButton("PartyCreation_ClassNext");
        game.tick();
    }
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), second());
}

inline void finish(EngineController &game) {
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_SkillsNext");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 40 && CharacterCreation_GetUnspentAttributePointCount(); ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    ASSERT_EQ(hero.name, "a");
    ASSERT_EQ(hero.getSkillValue(*mm8::engineSkill(13)), CombinedSkillValue::novice());
    ASSERT_EQ(hero.getSkillValue(*mm8::engineSkill(14)), CombinedSkillValue::novice());
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(11);
    game.goToGame();
}

} // namespace creation_test
