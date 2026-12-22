#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISpellbook.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/Math/TrigLut.h"

static void createHero(EngineController &game, Class clazz) {
    // Creates the MM8 hero of the given race through the creation screen, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != clazz; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_H, PlatformKey::KEY_E, PlatformKey::KEY_R, PlatformKey::KEY_O}) {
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
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
}


// Independent MM8-Rel.exe rows: pictures 0x503638, Fire order 0x503AB8, tabs 0x4CCE84..0x4CD419.
static constexpr std::array<std::array<Pointi, 12>, 12> nativeBookPictures = {{
    {{{0, 0}, {330, 297}, {190, 165}, {341, 38}, {335, 192}, {47, 324}, {42, 163}, {468, 46}, {478, 176}, {172, 340}, {159, 22}, {442, 333}}},
    {{{0, 0}, {42, 149}, {443, 37}, {458, 194}, {173, 168}, {468, 333}, {183, 31}, {38, 268}, {326, 331}, {180, 327}, {322, 175}, {329, 36}}},
    {{{0, 0}, {452, 333}, {425, 218}, {186, 39}, {323, 36}, {323, 140}, {33, 249}, {138, 154}, {320, 270}, {40, 369}, {167, 294}, {472, 47}}},
    {{{0, 0}, {43, 152}, {56, 320}, {452, 181}, {472, 334}, {331, 322}, {336, 35}, {183, 73}, {458, 49}, {134, 404}, {338, 163}, {169, 234}}},
    {{{0, 0}, {327, 37}, {161, 34}, {463, 41}, {328, 183}, {461, 189}, {184, 168}, {498, 324}, {347, 346}, {40, 292}, {41, 149}, {85, 348}}},
    {{{0, 0}, {469, 114}, {338, 158}, {52, 162}, {323, 342}, {478, 336}, {176, 37}, {191, 172}, {342, 39}, {175, 313}, {440, 243}, {37, 314}}},
    {{{0, 0}, {163, 35}, {178, 180}, {40, 282}, {327, 322}, {139, 340}, {434, 44}, {356, 174}, {329, 37}, {441, 325}, {432, 174}, {39, 141}}},
    {{{0, 0}, {53, 245}, {340, 142}, {180, 315}, {170, 41}, {334, 291}, {451, 338}, {454, 132}, {382, 35}, {39, 332}, {39, 152}, {462, 214}}},
    {{{0, 0}, {408, 33}, {181, 39}, {474, 284}, {328, 324}, {48, 281}, {324, 22}, {323, 223}, {184, 176}, {35, 153}, {446, 142}, {110, 362}}},
    {{{0, 0}, {134, 110}, {355, 292}, {57, 241}, {344, 79}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}}},
    {{{0, 0}, {130, 132}, {399, 258}, {54, 318}, {350, 49}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}}},
    {{{0, 0}, {52, 294}, {123, 96}, {363, 261}, {344, 59}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}}},
}};
static constexpr std::array<const char *, 12> nativeBookArt = {"f", "a", "w", "e", "s", "m", "b", "l", "dk", "de", "v", "d"};
static constexpr std::array<const char *, 12> nativeBookTabArt = {"f", "a", "w", "e", "s", "m", "b", "l", "d", "de", "v", "dr"};
static constexpr std::array<int, 12> nativeBookTabY = {0, 40, 80, 120, 159, 198, 237, 276, 315, 354, 393, 432};
static constexpr std::array<Skill, 12> nativeBookSkills = {SKILL_FIRE, SKILL_AIR, SKILL_WATER, SKILL_EARTH,
    SKILL_SPIRIT, SKILL_MIND, SKILL_BODY, SKILL_LIGHT, SKILL_DARK, SKILL_DARK_ELF_ABILITY, SKILL_VAMPIRE_ABILITY, SKILL_DRAGON_ABILITY};

static GUIButton *bookButton(const std::string &id) {
    auto it = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, id, &GUIButton::id);
    return it == pGUIWindow_CurrentMenu->vButtons.end() ? nullptr : *it;
}

static void prepareNativeBookCaster(EngineController &game, int nativeBase) {
    ASSERT_NO_FATAL_FAILURE(createHero(game, static_cast<Class>(std::to_underlying(CLASS_MM8_NECROMANCER) + (nativeBase == 14 ? 0 : nativeBase))));
    game.runGameRoutine([nativeBase] {
        auto &hero = pParty->pCharacters[0];
        const size_t roster = pParty->pCharacters.rosterIdAt(0);
        if (nativeBase == 14) {
            // Dragons are recruits, not creation choices. Declare their legal native form through the checked class API.
            const std::array assignment = {mm8::CharacterClassTransitionRequest{
                pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
                mm8::characterClassIdentity(hero), {14, std::nullopt}}};
            auto dragon = mm8::prepareNativeCharacterClassAssignments(assignment);
            ASSERT_TRUE(dragon.commit());
        }
        const auto source = mm8::characterClassIdentity(hero);
        ASSERT_EQ(source, (mm8::ClassFormIdentity{nativeBase, std::nullopt}));
        const std::array requests = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {nativeBase + 1, std::nullopt}}};
        auto promotion = mm8::prepareCharacterClassPromotions(requests);
        ASSERT_TRUE(promotion.commit()); // Declared legal promoted form and learned skills, not a quest/training claim.
        ASSERT_TRUE(promotion.committedStillCurrent());
        ASSERT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{nativeBase + 1, std::nullopt}));
        for (Skill skill : nativeBookSkills)
            hero.setSkillValue(skill, CombinedSkillValue::none());
        for (int number = 1; number <= 132; ++number)
            if (auto spell = mm8::engineSpell(number))
                hero.setSpellKnown(*spell, false);
        hero.uQuickSpell = SPELL_NONE;
        hero.mana = 200;
    });
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
}

static void openNativeBook(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_C); // Configured default spellbook shortcut, alongside the button-driven controls.
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
}

GAME_TEST(MM8Spellbook, RacialPageCasts) {
    // MM8's spellbook had no Dark Elf, Vampire or Dragon page, so a racial ability couldn't be cast from it.
    createHero(game, CLASS_MM8_VAMPIRE);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // A mastery teacher's job, MM8 can't reach one yet.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE, true);
    hero.mana = 100;
    auto screenTape = tapes.screen();
    auto levitatesTape = tapes.custom([] { return mm8::partyLevitates(); });
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    game.castSpell(0, SPELL_VAMPIRE_LEVITATE);
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_SPELL_BOOK, SCREEN_GAME));
    EXPECT_EQ(levitatesTape, tape(false, true));
    EXPECT_EQ(mpTape, tape(100, 90));
}

GAME_TEST(MM8Spellbook, RacialSpellHelpUsesTheDisplayedSchoolInsteadOfTheLegacyMagicPage) {
    createHero(game, CLASS_MM8_VAMPIRE);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE);
    hero.mana = 100;
    const auto mana = hero.mana;
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton("SpellBook_School10");
    game.tick();
    const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "SpellBook_Spell1", &GUIButton::id);
    ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
    const auto point = (*button)->rect.center();
    auto titles = tapes.titleLines();
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.pressButton(BUTTON_RIGHT, point);
    game.tick();
    std::string heading;
    for (const auto &line : titles.back())
        heading += line.text + " ";
    EXPECT_NE(heading.find(localization->skillName(SKILL_VAMPIRE_ABILITY)), std::string::npos);
    EXPECT_TRUE(std::ranges::any_of(quads.back(), [](const DrawnQuad &quad) {
        return quad.texture == messagebox_corner_z->name() && quad.position.x == 550 - messagebox_corner_z->width();
    }));
    EXPECT_EQ(hero.mana, mana);
    game.releaseButton(BUTTON_RIGHT, point);
    game.tick();
}

GAME_TEST(MM8Spellbook, TwelveNativePagesKeepTheirPicturesTabsAndKnownSpellButtons) {
    // Five legal native forms cover all twelve pages, including all 21 unused racial cells.
    struct FormPages { int base; std::array<int, 5> pages; int count; };
    const std::array forms = {FormPages{0, {0, 1, 2, 3, 8}, 5}, FormPages{2, {4, 5, 6, 7}, 4},
        FormPages{10, {9}, 1}, FormPages{12, {10}, 1}, FormPages{14, {11}, 1}};
    for (const auto &form : forms) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(prepareNativeBookCaster(game, form.base));
        auto &hero = pParty->pCharacters[0];
        for (int i = 0; i < form.count; ++i) {
            const int page = form.pages[i];
            ASSERT_EQ(hero.maxSkillMastery(nativeBookSkills[page]), MASTERY_GRANDMASTER);
            hero.setSkillValue(nativeBookSkills[page], CombinedSkillValue(10, MASTERY_GRANDMASTER));
            for (int slot = 1; slot <= (page < 9 ? 11 : 4); ++slot)
                hero.setSpellKnown(mm8::engineSpell(11 * page + slot).value());
        }
        hero.mm8SpellbookPage = form.pages[0];
        auto quads = tapes.hudQuads();
        auto pages = charTapes.custom(0, [](const Character &c) { return c.mm8SpellbookPage; });
        auto mana = charTapes.mp(0);
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
        game.moveMouse({580, 470}); // Keep hover from selecting a spell picture.
        game.tick();
        for (int i = 0; i < form.count; ++i) {
            const int page = form.pages[i];
            SCOPED_TRACE(fmt::format("native class={} page={}", form.base + 1, page));
            game.pressGuiButton(fmt::format("SpellBook_School{}", page));
            game.tick();
            EXPECT_EQ(pages.back(), page);
            EXPECT_CONTAINS(quads.back(), (DrawnQuad{fmt::format("sb{}000", nativeBookArt[page]), {0, 0}}));
            EXPECT_FALSE(std::ranges::any_of(quads.back(), [](const DrawnQuad &quad) {
                return quad.position == Pointi(82, 2); // The late food/gold panel must not cover a full-screen book.
            }));
            for (int tab = 0; tab < 12; ++tab) {
                auto *button = bookButton(fmt::format("SpellBook_School{}", tab));
                const bool owned = std::ranges::find(form.pages.begin(), form.pages.begin() + form.count, tab) != form.pages.begin() + form.count;
                ASSERT_EQ(button != nullptr, owned) << tab;
                if (button) {
                    EXPECT_EQ(button->rect.topLeft(), (Pointi{591, nativeBookTabY[tab]}));
                    EXPECT_EQ(button->msg_param, tab);
                    EXPECT_EQ(button->msg, UIMSG_OpenSpellbookPage);
                    EXPECT_CONTAINS(quads.back(), (DrawnQuad{fmt::format("st{}{}", nativeBookTabArt[tab], tab == page ? "u" : "d"),
                        {591, nativeBookTabY[tab]}}));
                } else {
                    EXPECT_MISSES(quads.back(), (DrawnQuad{fmt::format("st{}u", nativeBookTabArt[tab]), {591, nativeBookTabY[tab]}}));
                    EXPECT_MISSES(quads.back(), (DrawnQuad{fmt::format("st{}d", nativeBookTabArt[tab]), {591, nativeBookTabY[tab]}}));
                }
            }
            ASSERT_NE(bookButton("SpellBook_SetQuickSpell"), nullptr);
            ASSERT_NE(bookButton("SpellBook_Exit"), nullptr);
            EXPECT_EQ(bookButton("SpellBook_SetQuickSpell")->rect.topLeft(), (Pointi{0, 380}));
            EXPECT_EQ(bookButton("SpellBook_Exit")->rect.topLeft(), (Pointi{0, 430}));
            EXPECT_CONTAINS(quads.back(), (DrawnQuad{"stssu", {0, 380}}));
            EXPECT_CONTAINS(quads.back(), (DrawnQuad{"stxtu", {0, 430}}));
            for (int slot = 1; slot <= 11; ++slot) {
                auto *button = bookButton(fmt::format("SpellBook_Spell{}", slot - 1));
                if (page >= 9 && slot > 4) {
                    EXPECT_EQ(button, nullptr);
                    continue;
                }
                ASSERT_NE(button, nullptr);
                const int picture = page == 0 && (slot == 2 || slot == 4) ? 6 - slot : slot;
                EXPECT_EQ(button->rect.topLeft(), nativeBookPictures[page][picture]);
                EXPECT_EQ(button->msg, UIMSG_SelectSpell);
                EXPECT_EQ(button->msg_param, std::to_underlying(mm8::engineSpell(11 * page + slot).value()));
                EXPECT_CONTAINS(quads.back(), (DrawnQuad{fmt::format("sb{}{:02}b", nativeBookArt[page], picture), nativeBookPictures[page][picture]}));
            }
            // A learned school with a missing spell retains its tab but omits that spell's input and picture.
            const auto first = mm8::engineSpell(11 * page + 1).value();
            game.pressGuiButton("SpellBook_Exit");
            game.tick();
            hero.setSpellKnown(first, false);
            ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
            EXPECT_EQ(bookButton("SpellBook_Spell0"), nullptr);
            EXPECT_NE(bookButton(fmt::format("SpellBook_School{}", page)), nullptr);
            const auto point = nativeBookPictures[page][1];
            EXPECT_MISSES(quads.back(), (DrawnQuad{fmt::format("sb{}01b", nativeBookArt[page]), point}));
            game.pressGuiButton("SpellBook_Exit");
            game.tick();
            hero.setSpellKnown(first);
            ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
        }
        EXPECT_EQ(mana, tape(200));
    }
}

GAME_TEST(MM8Spellbook, TabAndShiftTabCycleOnlyLearnedSchoolsAndWrap) {
    ASSERT_NO_FATAL_FAILURE(prepareNativeBookCaster(game, 0));
    auto &hero = pParty->pCharacters[0];
    for (int page : {0, 2, 8})
        hero.setSkillValue(nativeBookSkills[page], CombinedSkillValue::novice());
    hero.mm8SpellbookPage = 0;
    auto pages = charTapes.custom(0, [](const Character &c) { return c.mm8SpellbookPage; });
    auto mana = charTapes.mp(0);
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    for (int expected : {2, 8, 0}) {
        game.pressAndReleaseKey(PlatformKey::KEY_TAB);
        game.tick();
        EXPECT_EQ(pages.back(), expected);
    }
    game.pressKey(PlatformKey::KEY_SHIFT);
    for (int expected : {8, 2, 0}) {
        game.pressAndReleaseKey(PlatformKey::KEY_TAB);
        game.tick();
        EXPECT_EQ(pages.back(), expected);
    }
    game.releaseKey(PlatformKey::KEY_SHIFT);
    game.tick();
    EXPECT_EQ(pages, tape(0, 2, 8, 0, 8, 2, 0));
    game.pressGuiButton("SpellBook_Exit");
    game.tick();
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue::none());
    hero.setSkillValue(SKILL_DARK, CombinedSkillValue::none());
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    game.pressAndReleaseKey(PlatformKey::KEY_TAB);
    game.tick();
    EXPECT_EQ(pages.back(), 0); // A one-page book wraps to itself.
    game.pressGuiButton("SpellBook_Exit");
    game.tick();
    hero.setSkillValue(SKILL_FIRE, CombinedSkillValue::none());
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    EXPECT_EQ(pages.back(), 0); // An empty book retains its valid remembered page.
    for (int page = 0; page < 12; ++page)
        EXPECT_EQ(bookButton(fmt::format("SpellBook_School{}", page)), nullptr);
    for (int slot = 0; slot < 11; ++slot)
        EXPECT_EQ(bookButton(fmt::format("SpellBook_Spell{}", slot)), nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_TAB);
    game.tick();
    EXPECT_EQ(pages.back(), 0);
    game.pressKey(PlatformKey::KEY_SHIFT);
    game.pressAndReleaseKey(PlatformKey::KEY_TAB);
    game.tick();
    game.releaseKey(PlatformKey::KEY_SHIFT);
    game.tick();
    EXPECT_EQ(pages.back(), 0);
    game.pressGuiButton("SpellBook_Exit");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(mana, tape(200));
}

GAME_TEST(MM8Spellbook, PageRequestsRefuseUnavailableAndInvalidNumbersWithoutChangingTheBook) {
    ASSERT_NO_FATAL_FAILURE(prepareNativeBookCaster(game, 0));
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue::novice());
    hero.setSpellKnown(SPELL_WATER_AWAKEN);
    hero.mm8SpellbookPage = 0; // Native constructor preserves an in-range remembered page even if its skill is absent.
    auto pages = charTapes.custom(0, [](const Character &c) { return c.mm8SpellbookPage; });
    auto selected = tapes.custom([] { return spellbookSelectedSpell; });
    auto mana = charTapes.mp(0);
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    EXPECT_EQ(pages.back(), 0);
    EXPECT_EQ(bookButton("SpellBook_School0"), nullptr);
    game.pressGuiButton("SpellBook_School2");
    game.tick();
    game.pressGuiButton("SpellBook_Spell0");
    game.tick();
    ASSERT_EQ(selected.back(), SPELL_WATER_AWAKEN);
    for (int page : {0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1, 12, std::numeric_limits<int>::max()}) {
        SCOPED_TRACE(page);
        // These injected requests exercise port atomic refusal, not the native outer message's raw-page side effect.
        game.runGameRoutine([page] {
            auto *book = dynamic_cast<GUIWindow_Spellbook *>(pGUIWindow_CurrentMenu.get());
            ASSERT_NE(book, nullptr);
            book->openMM8SpellbookPage(page);
        });
        game.tick();
        EXPECT_EQ(pages.back(), 2);
        EXPECT_EQ(selected.back(), SPELL_WATER_AWAKEN);
        EXPECT_NE(bookButton("SpellBook_Spell0"), nullptr);
        EXPECT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_OpenSpellbookPage, page, 0);
        game.tick(); // The public queue path must retain the same atomic rejection policy.
        EXPECT_EQ(pages.back(), 2);
        EXPECT_EQ(selected.back(), SPELL_WATER_AWAKEN);
        EXPECT_NE(bookButton("SpellBook_Spell0"), nullptr);
    }
    game.pressGuiButton("SpellBook_Exit");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    for (UIMessageType message : {UIMSG_OpenSpellbookPage, UIMSG_SpellBook_PressTab}) {
        engine->_messageQueue->addMessageCurrentFrame(message, 2, 0);
        game.tick(); // A stale book event must not cast a null/unrelated window to GUIWindow_Spellbook.
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(pages.back(), 2);
    }
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_CHARACTER_RECORD);
    for (UIMessageType message : {UIMSG_OpenSpellbookPage, UIMSG_SpellBook_PressTab}) {
        engine->_messageQueue->addMessageCurrentFrame(message, 0, 0);
        game.tick();
        EXPECT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_CHARACTER_RECORD);
        EXPECT_EQ(pages.back(), 2);
    }
    EXPECT_EQ(pages, tape(0, 2));
    EXPECT_EQ(mana, tape(200));
}

GAME_TEST(MM8Spellbook, InstalledRacialQuickSpellCastsThroughTheConfiguredKey) {
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_VAMPIRE));
    Character &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_VAMPIRE_ABILITY), MASTERY_EXPERT);
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // Declared legal learned-skill fixture, not a trainer/acquisition claim.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE, true);
    ASSERT_GE(hero.maxSkillMastery(SKILL_BODY), MASTERY_NOVICE);
    hero.setSkillValue(SKILL_BODY, CombinedSkillValue::novice());
    hero.mana = 100;
    hero.timeToRecovery = 0_ticks;
    ASSERT_EQ(hero.getActualSkillValue(SKILL_VAMPIRE_ABILITY), CombinedSkillValue(2, MASTERY_EXPERT));
    ASSERT_TRUE(hero.knowsSpell(SPELL_VAMPIRE_LEVITATE));
    ASSERT_EQ(hero.uQuickSpell, SPELL_NONE);
    ASSERT_FALSE(mm8::partyLevitates());
    auto selected = tapes.custom([] { return spellbookSelectedSpell; });
    auto quads = tapes.hudQuads();
    auto quick = charTapes.custom(0, [](const Character &character) { return character.uQuickSpell; });
    auto mana = charTapes.mp(0);
    auto recovery = charTapes.isRecovering(0);
    auto levitates = tapes.custom([] { return mm8::partyLevitates(); });
    test.startTaping();
    game.tick();

    game.pressGuiButton("Game_CastSpell");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton("SpellBook_School10");
    game.tick();
    ASSERT_EQ(hero.mm8SpellbookPage, 10);
    game.pressGuiButton("SpellBook_Spell1"); // One click selects native Levitate; it must not cast yet.
    game.tick();
    game.moveMouse({580, 470});
    game.tick();
    EXPECT_EQ(selected.back(), SPELL_VAMPIRE_LEVITATE);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"sbv02a", {399, 258}}));
    EXPECT_EQ(recovery, tape(false));
    EXPECT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    EXPECT_EQ(hero.mana, 100);
    EXPECT_FALSE(mm8::partyLevitates());
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    EXPECT_EQ(hero.uQuickSpell, SPELL_VAMPIRE_LEVITATE);
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(hero.mana, 100);
    EXPECT_FALSE(mm8::partyLevitates());

    // The installed quick spell is preselected when its remembered page reopens; removing it clears selection too.
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    game.moveMouse({580, 470});
    game.tick();
    EXPECT_EQ(selected.back(), SPELL_VAMPIRE_LEVITATE);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"sbv02a", {399, 258}}));
    game.pressGuiButton("SpellBook_School6");
    game.tick();
    EXPECT_EQ(selected.back(), SPELL_NONE); // A quick spell from another school is not selected on this page.
    EXPECT_EQ(quick.back(), SPELL_VAMPIRE_LEVITATE);
    game.pressGuiButton("SpellBook_School10");
    game.tick();
    EXPECT_EQ(selected.back(), SPELL_VAMPIRE_LEVITATE);
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    EXPECT_EQ(quick.back(), SPELL_NONE);
    EXPECT_EQ(selected.back(), SPELL_NONE);
    game.pressGuiButton("SpellBook_Spell1");
    game.tick();
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);

    game.pressAndReleaseKey(PlatformKey::KEY_S); // Actual configured quick-cast input, not the spell helper's override.
    game.tick(2); // The quick-cast message is queued for the next frame.
    EXPECT_EQ(quick, tape(SPELL_NONE, SPELL_VAMPIRE_LEVITATE, SPELL_NONE, SPELL_VAMPIRE_LEVITATE));
    EXPECT_EQ(mana, tape(100, 90));
    EXPECT_EQ(levitates, tape(false, true));
    EXPECT_EQ(recovery.frontBack(), tape(false, true));
    EXPECT_EQ(hero.uQuickSpell, SPELL_VAMPIRE_LEVITATE);
}

GAME_TEST(MM8Spellbook, NewCasterBooksStartOnTheirFirstLearnedSchool) {
    // Native creation 0x495ED5 scans school skills in native page order. No remembered page is overwritten on reopen.
    for (const auto &[clazz, expectedPage] : std::array{std::pair{CLASS_MM8_CLERIC, 6}, std::pair{CLASS_MM8_DARK_ELF, 9}, std::pair{CLASS_MM8_VAMPIRE, 10}}) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createHero(game, clazz));
        const auto &hero = pParty->pCharacters[0];
        ASSERT_FALSE(engine->config->debug.AllMagic.value());
        ASSERT_TRUE(hero.getSkillValue(nativeBookSkills[expectedPage]));
        for (int page = 0; page < expectedPage; ++page)
            ASSERT_FALSE(hero.getSkillValue(nativeBookSkills[page]));
        auto pages = charTapes.custom(0, [](const Character &c) { return c.mm8SpellbookPage; });
        auto screens = tapes.screen();
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
        EXPECT_EQ(pages, tape(expectedPage));
        EXPECT_NE(bookButton(fmt::format("SpellBook_School{}", expectedPage)), nullptr);
        EXPECT_EQ(screens, tape(SCREEN_SPELL_BOOK));
    }
}


GAME_TEST(MM8Spellbook, QuickCastKeyInTheOpenBookKeepsTheQuickSpell) {
    // Spellbook quick-spell clearing could publish -1 and crash the character screen.
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_VAMPIRE));
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // A mastery teacher's job, MM8 can't reach one yet.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE, true);
    hero.mana = 100;
    auto quick = charTapes.quickSpell(0);
    auto mana = charTapes.mp(0);
    auto screen = tapes.screen();
    test.startTaping();
    game.tick();

    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    game.pressGuiButton("SpellBook_School10");
    game.tick();
    game.pressGuiButton("SpellBook_Spell1");
    game.tick();
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick();
    EXPECT_EQ(quick, tape(SPELL_NONE, SPELL_VAMPIRE_LEVITATE));
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    EXPECT_EQ(quick.back(), SPELL_NONE);
    game.pressGuiButton("SpellBook_Spell1");
    game.tick();
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    ASSERT_EQ(quick.back(), SPELL_VAMPIRE_LEVITATE);
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2); // The exit button queues the close for the next frame.
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2); // The key queues the Inventory for the next frame.

    EXPECT_EQ(quick, tape(SPELL_NONE, SPELL_VAMPIRE_LEVITATE, SPELL_NONE, SPELL_VAMPIRE_LEVITATE));
    EXPECT_EQ(mana, tape(100));
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_SPELL_BOOK, SCREEN_GAME, SCREEN_CHARACTERS));
}

GAME_TEST(MM8Spellbook, InstalledDarkElfAndDragonQuickSpellsUseTheirRacialSchools) {
    struct Ability { int base; int page; int slot; Skill skill; SpellId spell; int cost; };
    const std::array abilities = {Ability{10, 9, 0, SKILL_DARK_ELF_ABILITY, SPELL_DARK_ELF_GLAMOUR, 5},
        Ability{14, 11, 2, SKILL_DRAGON_ABILITY, SPELL_DRAGON_FLIGHT, 15}};
    for (const auto &ability : abilities) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(prepareNativeBookCaster(game, ability.base));
        auto &hero = pParty->pCharacters[0];
        ASSERT_EQ(hero.maxSkillMastery(ability.skill), MASTERY_GRANDMASTER);
        hero.setSkillValue(ability.skill, CombinedSkillValue(10, MASTERY_GRANDMASTER));
        hero.setSpellKnown(ability.spell);
        hero.mm8SpellbookPage = ability.page;
        hero.timeToRecovery = 0_ticks;
        ASSERT_GT(hero.GetMaxMana(), 0);
        ASSERT_TRUE(hero.knowsSpell(ability.spell));
        ASSERT_EQ(hero.getActualSkillValue(ability.skill), CombinedSkillValue(10, MASTERY_GRANDMASTER));
        auto mana = charTapes.mp(0);
        auto quick = charTapes.quickSpell(0);
        auto recovery = charTapes.isRecovering(0);
        auto active = tapes.custom([spell = ability.spell] {
            return spell == SPELL_DARK_ELF_GLAMOUR
                ? pParty->pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Active()
                : pParty->pPartyBuffs[PARTY_BUFF_FLY].Active();
        });
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
        game.pressGuiButton(fmt::format("SpellBook_Spell{}", ability.slot));
        game.tick();
        EXPECT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
        EXPECT_EQ(mana, tape(200));
        EXPECT_EQ(active, tape(false));
        game.pressGuiButton("SpellBook_SetQuickSpell");
        game.tick();
        game.pressGuiButton("SpellBook_Exit");
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        game.pressAndReleaseKey(PlatformKey::KEY_S);
        game.tick(2);
        EXPECT_EQ(quick, tape(SPELL_NONE, ability.spell));
        EXPECT_EQ(mana, tape(200, 200 - ability.cost)); // Native rows100/124 charge5/15, including GM.
        EXPECT_EQ(active, tape(false, true));
        EXPECT_EQ(recovery.frontBack(), tape(false, true));
    }
}


GAME_TEST(MM8Spellbook, StoredRacialQuickSpellWithALostSkillFallsBackWithoutSpendingMana) {
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_VAMPIRE));
    auto &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_VAMPIRE_ABILITY), MASTERY_EXPERT);
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE);
    hero.mana = 100;
    hero.timeToRecovery = 0_ticks;
    auto quick = charTapes.quickSpell(0);
    auto skill = charTapes.custom(0, [](const Character &c) { return c.getActualSkillValue(SKILL_VAMPIRE_ABILITY); });
    auto known = charTapes.custom(0, [](const Character &c) { return c.knowsSpell(SPELL_VAMPIRE_LEVITATE); });
    auto mana = charTapes.mp(0);
    auto levitates = tapes.custom([] { return mm8::partyLevitates(); });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    game.pressGuiButton("SpellBook_School10");
    game.tick();
    game.pressGuiButton("SpellBook_Spell1");
    game.tick();
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(quick.back(), SPELL_VAMPIRE_LEVITATE);
    game.runGameRoutine([] {
        // Declared learned-skill loss after ordinary quick installation; the known flag and stored selection survive.
        pParty->pCharacters[0].setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue::none());
    });
    game.tick();
    ASSERT_EQ(skill.back(), CombinedSkillValue::none());
    ASSERT_TRUE(known.back());
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick(2);
    EXPECT_EQ(quick, tape(SPELL_NONE, SPELL_VAMPIRE_LEVITATE));
    EXPECT_EQ(skill, tape(CombinedSkillValue(2, MASTERY_EXPERT), CombinedSkillValue::none()));
    EXPECT_EQ(known, tape(true));
    EXPECT_EQ(mana, tape(100));
    EXPECT_EQ(levitates, tape(false));
    // Fallback attack may add weapon recovery; it must not erase or charge the stored racial spell.
}

GAME_TEST(MM8Spellbook, AQueuedLearnedSpellCancelsWhenItsSchoolBecomesIneffective) {
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_NECROMANCER));
    Character &hero = pParty->pCharacters[0];
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    hero.setSkillValue(SKILL_FIRE, CombinedSkillValue(4, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_FIRE_FIRE_BOLT);
    hero.mana = 100;
    hero.timeToRecovery = 0_ticks;
    ASSERT_GE(hero.maxSkillMastery(SKILL_FIRE), MASTERY_NOVICE);
    ASSERT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_NOVICE));
    ASSERT_EQ(hero.uQuickSpell, SPELL_NONE);

    // A declared stationary target, not a campaign encounter or an injected cast message.
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int actor = game.spawnMonster(pParty->pos + forward * 600, static_cast<MonsterId>(91),
                                       SPAWN_DUMMY | SPAWN_FRIENDLY)->id; // Native Cyclops.
    const Pid caster(OBJECT_Character, static_cast<int>(pParty->pCharacters.rosterIdAt(0)));
    const auto fireSprites = [caster] {
        return std::ranges::count_if(pSpriteObjects, [caster](const SpriteObject &sprite) {
            return sprite.uObjectDescID != 0 && sprite.spell_caster_pid == caster && sprite.uSpellID == SPELL_FIRE_FIRE_BOLT;
        });
    };
    ASSERT_EQ(fireSprites(), 0);
    auto health = actorTapes.hp(actor);
    auto mana = charTapes.mp(0);
    auto recovery = charTapes.isRecovering(0);
    auto quick = charTapes.quickSpell(0);
    auto known = charTapes.custom(0, [](const Character &c) { return c.knowsSpell(SPELL_FIRE_FIRE_BOLT); });
    auto skill = charTapes.custom(0, [](const Character &c) { return c.getActualSkillValue(SKILL_FIRE); });
    auto pending = tapes.custom([] { return CastSpellInfoHelpers::hasPendingSpellCastForSave(); });
    auto targeted = tapes.custom([] { return pGUIWindow_CastTargetedSpell != nullptr; });
    auto sprites = tapes.custom([fireSprites] { return static_cast<int>(fireSprites()); });
    test.startTaping();
    game.tick();

    // Select and install with real book controls; then confirm the already selected spell.
    // Do not call game.castSpell here: a quick-preselected spell would make its first click cast.
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton("SpellBook_School0");
    game.tick();
    game.pressGuiButton("SpellBook_Spell1");
    game.tick();
    ASSERT_EQ(spellbookSelectedSpell, SPELL_FIRE_FIRE_BOLT);
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    ASSERT_EQ(hero.uQuickSpell, SPELL_FIRE_FIRE_BOLT);
    game.pressGuiButton("SpellBook_Spell1");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    ASSERT_EQ(hero.mana, 100);
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    game.pointMouseAtActor(actor); // This ticks; settle the actual picked pixel while the school is still legal.
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));

    hero.setSkillValue(SKILL_FIRE, CombinedSkillValue::none()); // Declared loss after ordinary admission.
    ASSERT_TRUE(hero.knowsSpell(SPELL_FIRE_FIRE_BOLT));
    ASSERT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue::none());
    game.pressAndReleaseButton(BUTTON_LEFT); // No intervening tick after the loss.
    game.tick(2);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(mana, tape(100));
    EXPECT_EQ(recovery, tape(false));
    EXPECT_EQ(health.delta(), 0);
    EXPECT_EQ(sprites, tape(0));
    EXPECT_EQ(known, tape(true));
    EXPECT_EQ(quick, tape(SPELL_NONE, SPELL_FIRE_FIRE_BOLT));
    EXPECT_EQ(skill, tape(CombinedSkillValue(4, MASTERY_NOVICE), CombinedSkillValue::none()));
    EXPECT_EQ(pending, tape(false, true, false));
    EXPECT_EQ(targeted, tape(false, true, false));
}

GAME_TEST(MM8Spellbook, DISABLED_CaptureNativeSpellbook) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_SPELLBOOK_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string prefix(stem);
    const auto capture = [&](const std::string &suffix) {
        const std::string target = prefix + "-" + suffix + ".png";
        ASSERT_TRUE(isOffscreenCapturePath(target.c_str()));
        RgbaImage frame;
        game.runGameRoutine([&] {
            uGameState = GAME_STATE_PLAYING;
            render->ClearTarget(Color(0, 0, 0));
            pMediaPlayer->HouseMovieLoop();
            engine->drawWorld();
            // Spell help consumes its hint during drawing. Refresh from the actual held mouse before this extra frame.
            GameUI_WritePointedObjectStatusString();
            engine->drawHUD();
            render->flushAndScale();
            engine->drawOverlay();
            frame = render->MakeFullScreenshot();
            for (Color &pixel : frame.pixels())
                pixel.a = 255;
        });
        ASSERT_EQ(frame.size(), Sizei(640, 480));
        ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        writeOffscreenCapture(target.c_str(), frame);
    };
    struct CapturePage { int base; int page; const char *name; };
    // The same legal native forms as TwelveNativePagesKeepTheirPicturesTabsAndKnownSpellButtons.
    const std::array pages = {CapturePage{0, 0, "fire-selected"}, CapturePage{0, 1, "air-page"},
        CapturePage{0, 2, "water-page"}, CapturePage{0, 3, "earth-page"}, CapturePage{2, 4, "spirit-page"},
        CapturePage{2, 5, "mind-page"}, CapturePage{2, 6, "body-page"}, CapturePage{2, 7, "light-page"},
        CapturePage{0, 8, "dark-page"}, CapturePage{10, 9, "dark-elf-page"}, CapturePage{12, 10, "vampire-page"},
        CapturePage{14, 11, "dragon-page"}};
    const char *selectedPage = std::getenv("MM8_SPELLBOOK_CAPTURE_PAGE");
    ASSERT_TRUE(!selectedPage || std::ranges::any_of(pages, [selectedPage](const auto &entry) {
        return std::string_view(selectedPage) == entry.name;
    }));
    for (const auto &entry : pages) {
        if (selectedPage && std::string_view(selectedPage) != entry.name)
            continue;
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(prepareNativeBookCaster(game, entry.base));
        auto &hero = pParty->pCharacters[0];
        ASSERT_EQ(hero.maxSkillMastery(nativeBookSkills[entry.page]), MASTERY_GRANDMASTER);
        hero.setSkillValue(nativeBookSkills[entry.page], CombinedSkillValue(10, MASTERY_GRANDMASTER));
        for (int slot = 1; slot <= (entry.page < 9 ? 11 : 4); ++slot)
            hero.setSpellKnown(mm8::engineSpell(11 * entry.page + slot).value());
        hero.mm8SpellbookPage = entry.page;
        ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
        ASSERT_EQ(hero.mm8SpellbookPage, entry.page);
        for (int page = 0; page < 12; ++page) {
            const auto *school = bookButton(fmt::format("SpellBook_School{}", page));
            ASSERT_EQ(school != nullptr, page == entry.page) << page;
            if (school) {
                ASSERT_EQ(school->msg, UIMSG_OpenSpellbookPage);
                ASSERT_EQ(school->msg_param, entry.page);
            }
        }
        ASSERT_NE(bookButton("SpellBook_SetQuickSpell"), nullptr);
        ASSERT_NE(bookButton("SpellBook_Exit"), nullptr);
        for (int slot = 1; slot <= 11; ++slot) {
            const auto *spell = bookButton(fmt::format("SpellBook_Spell{}", slot - 1));
            if (entry.page >= 9 && slot > 4) {
                ASSERT_EQ(spell, nullptr);
                continue;
            }
            const auto expected = mm8::engineSpell(11 * entry.page + slot).value();
            ASSERT_TRUE(hero.knowsSpell(expected));
            ASSERT_NE(spell, nullptr);
            ASSERT_EQ(spell->msg, UIMSG_SelectSpell);
            ASSERT_EQ(spell->msg_param, std::to_underlying(expected));
        }
        if (entry.page == 0) {
            game.pressGuiButton("SpellBook_Spell1");
            game.tick();
            ASSERT_EQ(spellbookSelectedSpell, SPELL_FIRE_FIRE_BOLT);
        }
        game.moveMouse({580, 470});
        game.tick();
        ASSERT_NO_FATAL_FAILURE(capture(entry.name));
        if (entry.page == 0) {
            game.pressGuiButton("SpellBook_SetQuickSpell");
            game.tick();
            ASSERT_EQ(hero.uQuickSpell, SPELL_FIRE_FIRE_BOLT);
            game.moveMouse({580, 470});
            game.tick();
            ASSERT_NO_FATAL_FAILURE(capture("quick-installed"));
        }
        if (entry.page == 1) {
            game.pressGuiButton("SpellBook_Exit");
            game.tick();
            for (int slot = 1; slot <= 11; ++slot)
                hero.setSpellKnown(mm8::engineSpell(11 * entry.page + slot).value(), false);
            ASSERT_EQ(hero.getActualSkillValue(SKILL_AIR), CombinedSkillValue(10, MASTERY_GRANDMASTER));
            ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
            ASSERT_EQ(hero.mm8SpellbookPage, entry.page);
            ASSERT_NE(bookButton("SpellBook_School1"), nullptr);
            ASSERT_NE(bookButton("SpellBook_SetQuickSpell"), nullptr);
            ASSERT_NE(bookButton("SpellBook_Exit"), nullptr);
            ASSERT_EQ(spellbookSelectedSpell, SPELL_NONE);
            for (int slot = 1; slot <= 11; ++slot) {
                ASSERT_FALSE(hero.knowsSpell(mm8::engineSpell(11 * entry.page + slot).value()));
                ASSERT_EQ(bookButton(fmt::format("SpellBook_Spell{}", slot - 1)), nullptr);
            }
            game.moveMouse({580, 470});
            game.tick();
            ASSERT_NO_FATAL_FAILURE(capture("air-empty"));
        }
        if (entry.page == 10) {
            auto *button = bookButton("SpellBook_Spell1");
            ASSERT_NE(button, nullptr);
            const auto point = button->rect.center();
            game.pressButton(BUTTON_RIGHT, point);
            game.tick();
            ASSERT_NO_FATAL_FAILURE(capture("racial-help"));
            game.releaseButton(BUTTON_RIGHT, point);
            game.tick();
            game.pressGuiButton("SpellBook_Exit");
            game.tick();
            hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue::none()); // Declared retained knowledge without a school.
            ASSERT_EQ(hero.getActualSkillValue(SKILL_VAMPIRE_ABILITY), CombinedSkillValue::none());
            ASSERT_NO_FATAL_FAILURE(openNativeBook(game)); // Preserve native remembered-page behavior.
            ASSERT_EQ(bookButton("SpellBook_School10"), nullptr);
            ASSERT_NE(bookButton("SpellBook_Spell1"), nullptr);
            const auto unavailablePoint = bookButton("SpellBook_Spell1")->rect.center();
            game.pressButton(BUTTON_RIGHT, unavailablePoint);
            game.tick();
            ASSERT_NO_FATAL_FAILURE(capture("unavailable-racial-help"));
            game.releaseButton(BUTTON_RIGHT, unavailablePoint);
            game.tick();
        }
    }
}

GAME_TEST(MM8Spellbook, InstalledQuickSpellShiftClickUsesKnownOwnershipAfterAllMagicIsDisabled) {
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_NECROMANCER));
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{0, std::nullopt}));
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    hero.setSkillValue(SKILL_FIRE, CombinedSkillValue(4, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_FIRE_FIRE_BOLT);
    hero.mana = 100;
    hero.timeToRecovery = 0_ticks;
    ASSERT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_NOVICE));
    ASSERT_EQ(hero.uQuickSpell, SPELL_NONE);
    ASSERT_FALSE(hero.inventory.entry(ITEM_SLOT_BOW));
    if (auto hand = hero.inventory.entry(ITEM_SLOT_MAIN_HAND))
        ASSERT_FALSE(hand->isWand()); // A refused S input can fall back to a melee attack, not another ranged source.
    ASSERT_TRUE(IsSpellQuickCastableOnShiftClick(SPELL_FIRE_FIRE_BOLT)); // Native row2 flags PMEC.
    for (int spell = std::to_underlying(SPELL_DARK_ELF_GLAMOUR); spell <= std::to_underlying(SPELL_DRAGON_WING_BUFFET); ++spell)
        EXPECT_FALSE(IsSpellQuickCastableOnShiftClick(static_cast<SpellId>(spell))); // All12 racial native rows lack C/X.

    // Isolate a living friendly target outside melee reach, with no other actor able to supply its HP delta.
    for (auto &actor : pActors)
        actor.aiState = Removed;
    game.tick();
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int actor = game.spawnMonster(pParty->pos + forward * 1200, static_cast<MonsterId>(91),
                                       SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    ASSERT_TRUE(pActors[actor].CanAct());
    ASSERT_EQ(pActors[actor].GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
    const Pid caster(OBJECT_Character, static_cast<int>(pParty->pCharacters.rosterIdAt(0)));
    // Remove releases the descriptor but retains spell/source history in the reusable slot.
    const auto isActiveFireSprite = [caster](const SpriteObject &sprite) {
        return sprite.uObjectDescID != 0 && sprite.spell_caster_pid == caster && sprite.uSpellID == SPELL_FIRE_FIRE_BOLT;
    };
    const auto activeFireSprites = [isActiveFireSprite] {
        return static_cast<int>(std::ranges::count_if(pSpriteObjects, isActiveFireSprite));
    };
    ASSERT_EQ(activeFireSprites(), 0);
    auto health = actorTapes.hp(actor);
    auto mana = charTapes.mp(0);
    auto recovery = charTapes.isRecovering(0);
    auto quick = charTapes.quickSpell(0);
    auto known = charTapes.custom(0, [](const Character &c) { return c.knowsSpell(SPELL_FIRE_FIRE_BOLT); });
    auto allMagic = tapes.custom([] { return engine->config->debug.AllMagic.value(); });
    auto sprites = tapes.custom([isActiveFireSprite] {
        AccessibleVector<SpriteId> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (isActiveFireSprite(sprite))
                result.push_back(sprite.spriteId);
        return result;
    });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    game.pressGuiButton("SpellBook_School0");
    game.tick();
    game.pressGuiButton("SpellBook_Spell1");
    game.tick();
    ASSERT_EQ(spellbookSelectedSpell, SPELL_FIRE_FIRE_BOLT);
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(hero.uQuickSpell, SPELL_FIRE_FIRE_BOLT);
    game.pointMouseAtActor(actor);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));
    game.pressKey(PlatformKey::KEY_SHIFT);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    game.releaseKey(PlatformKey::KEY_SHIFT);
    for (int frame = 0; frame < 300 && (health.delta() == 0 || hero.timeToRecovery > 0_ticks || activeFireSprites()); ++frame)
        game.tick();
    ASSERT_LT(health.delta(), 0);
    ASSERT_GT(health.back(), 0);
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    ASSERT_EQ(activeFireSprites(), 0);
    EXPECT_EQ(mana, tape(100, 98)); // Owned executable native Fire Bolt row2 charges2 at every mastery.
    EXPECT_EQ(quick, tape(SPELL_NONE, SPELL_FIRE_FIRE_BOLT));
    EXPECT_EQ(known, tape(true));
    EXPECT_EQ(recovery, tape(false, true, false));
    EXPECT_CONTAINS(sprites.flatten(), SPRITE_SPELL_FIRE_FIRE_BOLT);

    // Reinstall an unlearned choice through All Magic's real book buttons, then disable that diagnostic mode.
    // The effective school stays Novice4, isolating learned ownership from the separate zero-school guard.
    hero.setSpellKnown(SPELL_FIRE_FIRE_BOLT, false);
    engine->config->debug.AllMagic.setValue(true);
    ASSERT_NO_FATAL_FAILURE(openNativeBook(game));
    ASSERT_EQ(spellbookSelectedSpell, SPELL_FIRE_FIRE_BOLT); // Existing quick choice is preselected on reopening.
    game.pressGuiButton("SpellBook_SetQuickSpell"); // Clear quick/selection, so the next spell click selects only.
    game.tick();
    game.pressGuiButton("SpellBook_Spell1");
    game.tick();
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2);
    engine->config->debug.AllMagic.setValue(false);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_FALSE(hero.knowsSpell(SPELL_FIRE_FIRE_BOLT));
    ASSERT_EQ(hero.uQuickSpell, SPELL_FIRE_FIRE_BOLT);
    ASSERT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_NOVICE));
    auto refusedHealth = actorTapes.hp(actor);
    auto refusedMana = charTapes.mp(0);
    auto refusedQuick = charTapes.quickSpell(0);
    auto refusedKnown = charTapes.custom(0, [](const Character &c) { return c.knowsSpell(SPELL_FIRE_FIRE_BOLT); });
    auto refusedSprites = tapes.custom(activeFireSprites);
    auto refusedPending = tapes.custom([] { return CastSpellInfoHelpers::hasPendingSpellCastForSave(); });
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick(2);
    for (int frame = 0; frame < 300 && hero.timeToRecovery > 0_ticks; ++frame)
        game.tick(); // The quick-key fallback may apply ordinary weapon recovery.
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    game.pointMouseAtActor(actor);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));
    game.pressKey(PlatformKey::KEY_SHIFT);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    game.releaseKey(PlatformKey::KEY_SHIFT);
    game.tick(10);
    EXPECT_EQ(refusedHealth.delta(), 0);
    EXPECT_EQ(refusedMana, tape(98));
    EXPECT_EQ(refusedQuick, tape(SPELL_FIRE_FIRE_BOLT));
    EXPECT_EQ(refusedKnown, tape(false));
    EXPECT_EQ(refusedSprites, tape(0));
    EXPECT_EQ(refusedPending, tape(false));
    EXPECT_EQ(quick, tape(SPELL_NONE, SPELL_FIRE_FIRE_BOLT, SPELL_NONE, SPELL_FIRE_FIRE_BOLT));
    EXPECT_EQ(known, tape(true, false));
    EXPECT_EQ(allMagic, tape(false, true, false));
}
