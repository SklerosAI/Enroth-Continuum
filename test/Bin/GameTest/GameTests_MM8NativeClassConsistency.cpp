#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/MM8CharacterLayout.h"
#include "GUI/UI/MM8SkillScreen.h"
#include "GUI/UI/MM8Spellbook.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UISpellbook.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace native_consistency {

constexpr std::array<int, 16> pages = {0, 0, 4, 4, 0, 0, 0, 0, 4, 4, 9, 9, 10, 10, 11, 11};

int cap(int cls, int skill) {
    return mm8::executable().u8(0x4FFD24 + cls * 39 + skill);
}

Skill rankSkill(int cls) {
    const auto school = skillForMM8SpellbookPage(pages[cls]);
    if (cap(cls, *mm8::nativeSkill(school)))
        return school;
    for (int native = 0; native < 39; ++native)
        if (cap(cls, native))
            return *mm8::engineSkill(native);
    throw Exception("No native skill rank fixture for class{}", cls);
}

SpellId spell(int cls) {
    return *mm8::engineSpell(11 * pages[cls] + 1);
}

struct Progress {
    std::string instance;
    std::string name;
    Class clazz;
    uint64_t xp;
    int level;
    int points;
    int hp;
    int sp;
    int page;
    SpellId quick;
    std::array<CombinedSkillValue, 39> skills;
    std::array<bool, 132> spells;
    bool operator==(const Progress &) const = default;
};

std::vector<Progress> progress(const Party &party) {
    std::vector<Progress> result;
    for (size_t roster = 0; roster < 50; ++roster) {
        const auto &hero = party.pCharacters.rosterAt(roster);
        Progress row{party.pCharacters.mm8BindingForRoster(roster).instanceId, hero.name, hero.classType,
            hero.experience, hero.uLevel, hero.uSkillPoints, hero.health, hero.mana, hero.mm8SpellbookPage, hero.uQuickSpell, {}, {}};
        for (int native = 0; native < 39; ++native)
            row.skills[native] = hero.getSkillValue(*mm8::engineSkill(native));
        for (int number = 1; number <= 132; ++number)
            if (auto id = mm8::engineSpell(number))
                row.spells[number - 1] = hero.knowsSpell(*id);
        result.push_back(std::move(row));
    }
    return result;
}

void select(EngineController &game, size_t roster) {
    game.goToGame();
    pParty->pCharacters.setActiveRosterIds(std::array{roster});
    pParty->setActiveCharacterIndex(0);
    GameUI_ReloadPlayerPortraits(0, pParty->pCharacters[0].uCurrentFace);
}

void prepare(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    for (int cls = 0; cls < 16; ++cls) {
        auto &hero = pParty->pCharacters.rosterAt(cls);
        hero.classType = *mm8::engineClass(cls);
        hero.mm8ClassForm.reset();
        hero.mm8Appearance.reset();
        hero.name = fmt::format("N{}", cls);
        hero.inventory.clear();
        hero.conditions.resetAll();
        hero.pCharacterBuffs.fill(SpellBuff{});
        hero.mm8CharacterBuffs.fill(SpellBuff{});
        hero._stats.fill(13);
        hero._statBonuses.fill(0);
        hero.uLevel = 10;
        hero.sLevelModifier = 0;
        hero.uBirthYear = pParty->uCurrentYear - 20;
        hero.sAgeModifier = 0;
        hero.experience = 45000 + cls;
        hero.uSkillPoints = 3;
        hero.health = 17;
        hero.mana = hero.GetMaxMana() ? 1 : 0;
        hero.timeToRecovery = 0_ticks;
        for (int native = 0; native < 39; ++native)
            hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
        hero.bHaveSpell.fill(false);
        hero.mm8KnownSpells.fill(false);
        hero.setSkillValue(rankSkill(cls), CombinedSkillValue::novice(1));
        // Knight/Troll Fire is historical learned-state input, independent of the native acquisition ceiling.
        hero.setSkillValue(skillForMM8SpellbookPage(pages[cls]), CombinedSkillValue::novice(1));
        hero.setSpellKnown(spell(cls));
        hero.mm8SpellbookPage = pages[cls];
        hero.uQuickSpell = spell(cls);
    }
    pParty->pPartyBuffs.fill(SpellBuff{});
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 1, 2, 3, 4});
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
}

void verify(int phase) {
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        const auto &hero = pParty->pCharacters.rosterAt(cls);
        EXPECT_EQ(hero.classType, *mm8::engineClass(cls));
        EXPECT_EQ(hero.name, fmt::format("N{}", cls));
        EXPECT_EQ(hero.uLevel, 10);
        EXPECT_EQ(hero.experience, 45000 + cls);
        EXPECT_EQ(hero.uSkillPoints, phase ? 1 : 3);
        EXPECT_EQ(hero.health, 17);
        EXPECT_EQ(hero.mana, hero.GetMaxMana() ? 1 : 0);
        EXPECT_EQ(hero.mm8SpellbookPage, pages[cls]);
        EXPECT_EQ(hero.uQuickSpell, spell(cls));
        for (int native = 0; native < 39; ++native) {
            const Skill skill = *mm8::engineSkill(native);
            const bool ranking = skill == rankSkill(cls);
            const bool school = skill == skillForMM8SpellbookPage(pages[cls]);
            EXPECT_EQ(hero.getSkillValue(skill), ranking || school ? CombinedSkillValue::novice(ranking && phase ? 2 : 1) : CombinedSkillValue::none());
            EXPECT_EQ(std::to_underlying(hero.maxSkillMastery(skill)), cap(cls, native));
        }
        for (int number = 1; number <= 132; ++number)
            if (auto id = mm8::engineSpell(number))
                EXPECT_EQ(hero.knowsSpell(*id), *id == spell(cls));
    }
}

Color expectedColor(int cls, int native, Mastery mastery) {
    const int level = std::to_underlying(mastery);
    return cap(cls, native) >= level ? ui_character_skillinfo_can_learn :
        cls % 2 == 0 && cap(cls + 1, native) >= level ? ui_character_skillinfo_can_learn_gm : ui_character_skillinfo_cant_learn;
}

void inspect(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool buyRank) {
    auto texts = tapes.drawnTexts();
    auto titles = tapes.titleLines();
    auto owners = tapes.custom([] { return progress(*pParty); });
    auto expected = progress(*pParty);
    std::vector<std::vector<Progress>> expectedHistory = {expected};
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        ASSERT_NO_FATAL_FAILURE(select(game, cls));
        auto &hero = pParty->pCharacters[0];
        const auto &label = localization->className(hero.classType);
        const auto &description = localization->classDescription(hero.classType);
        EXPECT_EQ(localization->className(hero), label);
        EXPECT_EQ(localization->classDescription(hero), description);
        for (int native = 0; native < 39; ++native)
            for (Mastery mastery : allSkillMasteries())
                EXPECT_EQ(GetSkillColor(hero, *mm8::engineSkill(native), mastery), expectedColor(cls, native, mastery));
        game.goToInventory(0);
        game.pressGuiButton("CharacterWindow_Stats");
        test.startTaping();
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(texts.back(), [&](const DrawnText &text) {
            return text.position == mm8StatsHeaderPosition && text.text.find(label) != std::string::npos && text.text.find(hero.name) != std::string::npos;
        }));
        game.pressButton(BUTTON_RIGHT, mm8StatsClassHintRect.center());
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(texts.back(), [&](const DrawnText &text) { return text.text == description; }));
        game.releaseButton(BUTTON_RIGHT, mm8StatsClassHintRect.center());
        game.tick();
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        const auto native = *mm8::nativeSkill(rankSkill(cls));
        const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("CharacterSkill_{}", native), &GUIButton::id);
        ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
        const auto point = (*button)->rect.center();
        game.pressButton(BUTTON_RIGHT, point);
        game.tick();
        for (Mastery mastery : allSkillMasteries()) {
            const auto prefix = fmt::format("{::}{}", expectedColor(cls, native, mastery).tag(), localization->masteryName(mastery));
            EXPECT_TRUE(std::ranges::any_of(texts.back(), [&](const DrawnText &text) { return text.text.find(prefix) != std::string::npos; }));
        }
        game.releaseButton(BUTTON_RIGHT, point);
        game.tick();
        EXPECT_EQ(std::vector(owners.begin(), owners.end()), expectedHistory);
        if (buyRank) {
            expected[cls].skills[native] = CombinedSkillValue::novice(2);
            expected[cls].points = 1;
            expectedHistory.push_back(expected);
            game.pressGuiButton(fmt::format("CharacterSkill_{}", native));
            game.tick();
            EXPECT_EQ(owners.back(), expected);
        }
        game.goToGame();
        game.pressGuiButton("Game_CastSpell");
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
        EXPECT_EQ(hero.mm8SpellbookPage, pages[cls]);
        const auto known = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "SpellBook_Spell0", &GUIButton::id);
        ASSERT_NE(known, pGUIWindow_CurrentMenu->vButtons.end());
        EXPECT_EQ((*known)->msg_param, std::to_underlying(spell(cls)));
        game.pressButton(BUTTON_RIGHT, (*known)->rect.center());
        game.tick();
        std::string heading;
        for (const auto &line : titles.back())
            heading += line.text + " ";
        EXPECT_NE(heading.find(localization->skillName(skillForMM8SpellbookPage(pages[cls]))), std::string::npos);
        game.releaseButton(BUTTON_RIGHT, (*known)->rect.center());
        game.tick();
        game.pressGuiButton("SpellBook_Exit");
        game.tick();
        EXPECT_EQ(std::vector(owners.begin(), owners.end()), expectedHistory);
        test.stopTaping();
    }
    ::testing::Test::RecordProperty("native_class_ui_cases", 16);
    ::testing::Test::RecordProperty("native_skill_color_queries", 16 * 39 * 4);
}

void load(EngineController &game, int phase) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    const MM8StagedSession staged(ufs->read("saves/save000.mm8"), engine->_mm8SessionResources->view());
    const auto expected = progress(staged.party());
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(progress(*pParty), expected);
    ASSERT_NO_FATAL_FAILURE(verify(phase));
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
}

} // namespace native_consistency

GAME_TEST(MM8NativeClassConsistency, EveryNativeClassKeepsItsHeaderTooltipSkillHelpAndStoredSpellbookOwnership) {
    // Native class metadata and acquisition ceilings remain separate from historical learned spellbook state.
    ASSERT_NO_FATAL_FAILURE(native_consistency::prepare(game));
    ASSERT_NO_FATAL_FAILURE(native_consistency::verify(0));
    ASSERT_NO_FATAL_FAILURE(native_consistency::inspect(game, test, tapes, false));
}

GAME_TEST(MM8NativeClassConsistencyProfile, DISABLED_WriteProfile) {
    // Every native class saves its own progression and historical learned state without rewriting it to class ceilings.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(native_consistency::prepare(game));
    ASSERT_NO_FATAL_FAILURE(native_consistency::verify(0));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
}

GAME_TEST(MM8NativeClassConsistencyProfile, DISABLED_ContinueProfile) {
    // Loaded class metadata and spellbooks agree while actual skill-row input advances only the selected owner.
    ASSERT_NO_FATAL_FAILURE(native_consistency::load(game, 0));
    const std::string primary(ufs->read("saves/save000.mm8").str());
    ASSERT_NO_FATAL_FAILURE(native_consistency::inspect(game, test, tapes, true));
    ASSERT_NO_FATAL_FAILURE(native_consistency::verify(1));
    game.goToGame();
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 1, 2, 3, 4});
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), primary);
}

GAME_TEST(MM8NativeClassConsistencyProfile, DISABLED_VerifyRetainedProfile) {
    // A fresh read preserves paid native ranks, class eligibility, remembered pages, quickspells and known ownership.
    ASSERT_NO_FATAL_FAILURE(native_consistency::load(game, 1));
    const std::string primary(ufs->read("saves/save000.mm8").str());
    const std::string backup(ufs->read("saves/save000.mm8.bak").str());
    ASSERT_NO_FATAL_FAILURE(native_consistency::inspect(game, test, tapes, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup);
}

GAME_TEST(MM8NativeClassConsistency, DISABLED_CaptureNativeClassHelp) {
    // The hidden native skill popup displays current, promotion and unavailable mastery colors.
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(native_consistency::prepare(game));
    ASSERT_NO_FATAL_FAILURE(native_consistency::select(game, 4));
    game.goToInventory(0);
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    const auto native = *mm8::nativeSkill(SKILL_FIRE);
    const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("CharacterSkill_{}", native), &GUIButton::id);
    ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
    game.pressButton(BUTTON_RIGHT, (*button)->rect.center());
    game.tick();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    game.releaseButton(BUTTON_RIGHT, (*button)->rect.center());
}
