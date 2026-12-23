#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Arcomage/Arcomage.h"
#include "Application/GameConfig.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/Tables/HistoryTable.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "Utility/ScopeGuard.h"

namespace {
constexpr std::array<std::string_view, 4> tabIds = {"MM8Book_Maps", "MM8Book_Quests", "MM8Book_History", "MM8Book_Notes"};
constexpr std::array<WindowType, 4> bookTypes = {WINDOW_MAPS_BOOK, WINDOW_QUEST_BOOK, WINDOW_JOURNAL_BOOK, WINDOW_AUTONOTES_BOOK};
constexpr std::array<LstrId, 4> tabNames = {LSTR_MAPS, LSTR_CURRENT_QUESTS, LSTR_HISTORY, LSTR_AUTO_NOTES};
constexpr Pointi nativeQuestTitleOrigin(175, 60); // MM8-Rel.exe0x4CF9AC..0x4CF9D8, independently pinned draw call.
constexpr Recti nativeQuestBody(90, 90, 360, 300); // MM8-Rel.exe0x4CF9E3..0x4CFA01.
constexpr int nativeQuestDividerX = 150; // MM8-Rel.exe0x4CFB3E.

WindowType openBook() {
    return pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL;
}

std::vector<std::string> bookTabs() {
    std::vector<std::string> result;
    if (pGUIWindow_CurrentMenu)
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
            if (button->id.starts_with("MM8Book_"))
                result.push_back(button->id);
    return result;
}
constexpr std::array<std::string_view, 6> noteTabs = {
    "NotesBook_Potion", "NotesBook_Fountain", "NotesBook_Obelisk", "NotesBook_Seer", "NotesBook_Misc", "NotesBook_Instructors"
};

std::string populateNativeBookFixture() {
    // Declared journal visibility, not earned campaign progress. The original localized text stays unchanged.
    std::string firstQuest;
    for (QuestBit bit : pQuestTable.indices()) {
        if (pQuestTable[bit].empty() || bit == static_cast<QuestBit>(mm8::kArcomageActiveQuest))
            continue;
        pParty->_questBits.set(bit);
        if (firstQuest.empty())
            firstQuest = pQuestTable[bit];
    }
    for (size_t index = 0; index + 1 < pHistoryTable->historyLines.size(); ++index)
        if (!pHistoryTable->historyLines[index + 1].pText.empty())
            pParty->PartyTimes.HistoryEventTimes[index] = pParty->GetPlayingTime();
    for (int note : pParty->autonoteIndices())
        if (!pAutonoteTxt[note].pText.empty())
            pParty->setAutonote(note);
    return firstQuest;
}
} // namespace

GAME_TEST(MM8CodexBooks, AnimatedSideTabsTurnEveryBookAndKeepTheSelectedBookOpen) {
    // MM8's four animated side tabs were missing, leaving book switching available only through keys.
    test.prepareForNextTest(20, RANDOM_ENGINE_MERSENNE_TWISTER);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_TRUE(engine->config->gameplay.FixMM8BookTabs.value());
    auto book = tapes.custom(openBook);
    auto tabs = tapes.custom(bookTabs);
    auto textures = tapes.hudTextures();
    auto titles = tapes.titleLines();
    auto milliseconds = tapes.custom([] { return animTimer->time().realtimeMilliseconds(); });
    auto gold = tapes.gold();
    auto health = charTapes.hp(0);
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(book.back(), WINDOW_MAPS_BOOK);
    ASSERT_EQ(tabs.back(), std::vector<std::string>(tabIds.begin(), tabIds.end()));
    EXPECT_TRUE(textures.back().containsAll("ira-1_01", "ira-2_01", "ira-3_01", "ira-4_01"));
    const int64_t openedAt = milliseconds.back();
    constexpr std::array<std::array<int, 4>, 11> nativeFrames = {{
        {1, 1, 1, 1}, {2, 2, 2, 2}, {3, 3, 3, 3}, {4, 4, 4, 4}, {5, 5, 5, 5}, {6, 6, 6, 6},
        {7, 7, 7, 7}, {8, 8, 8, 8}, {9, 9, 9, 9}, {10, 10, 1, 10}, {1, 1, 2, 1}
    }};
    for (size_t sample = 0; sample < nativeFrames.size(); ++sample) {
        const int64_t midpoint = 50 + 100 * sample;
        for (int frame = 0; frame < 6 && milliseconds.back() - openedAt < midpoint; ++frame)
            game.tick();
        ASSERT_GE(milliseconds.back() - openedAt, midpoint);
        ASSERT_LT(milliseconds.back() - openedAt, midpoint + 25);
        for (int tab = 0; tab < 4; ++tab)
            EXPECT_CONTAINS(textures.back(), fmt::format("ira-{}_{:02}", tab + 1, nativeFrames[sample][tab]));
    }
    const auto drawn = textures.flatten();
    for (int tab = 1; tab <= 4; ++tab)
        for (int frame = 1; frame <= (tab == 3 ? 9 : 10); ++frame)
            EXPECT_CONTAINS(drawn, fmt::format("ira-{}_{:02}", tab, frame));
    EXPECT_MISSES(drawn, "ira-4_11"); // The archive has an extra Notes frame, but MM8-Rel.exe loads ten.
    for (size_t tab : {1, 2, 3, 0}) {
        SCOPED_TRACE(tab);
        game.pressGuiButton(tabIds[tab]);
        game.tick();
        ASSERT_EQ(book.back(), bookTypes[tab]);
        EXPECT_EQ(tabs.back(), std::vector<std::string>(tabIds.begin(), tabIds.end()));
        game.pressGuiButton(tabIds[tab]);
        game.tick();
        ASSERT_EQ(book.back(), bookTypes[tab]);
        game.hoverGuiButton(tabIds[tab]);
        game.pressButton(BUTTON_RIGHT);
        game.tick();
        ASSERT_GT(titles.size(), 0u);
        EXPECT_TRUE(titles.back().contains([&](const DrawnLine &line) {
            return line.position.y == 52 + assets->pFontCreate->GetHeight() && line.color == colorTable.White &&
                line.text == localization->str(tabNames[tab]);
        }));
        game.releaseButton(BUTTON_RIGHT);
        game.tick();
    }
    EXPECT_EQ(gold, tape(gold.front()));
    EXPECT_EQ(health, tape(health.front()));
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    EXPECT_EQ(book.back(), WINDOW_NULL); // The key retains its usual toggle while the selected tab stays open.
}

GAME_TEST(MM8CodexBooks, DisabledSideTabsKeepKeyNavigationWithoutDrawingOrClickTargets) {
    // The optional book tabs must leave the original port's key navigation intact when disabled.
    engine->config->gameplay.FixMM8BookTabs.setValue(false);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto book = tapes.custom(openBook);
    auto tabs = tapes.custom(bookTabs);
    auto textures = tapes.hudTextures();
    test.startTaping();
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_M, PlatformKey::KEY_Q, PlatformKey::KEY_T, PlatformKey::KEY_N}) {
        game.pressAndReleaseKey(key);
        game.tick();
        EXPECT_TRUE(tabs.back().empty());
    }
    EXPECT_EQ(book, tape(WINDOW_NULL, WINDOW_MAPS_BOOK, WINDOW_QUEST_BOOK, WINDOW_JOURNAL_BOOK, WINDOW_AUTONOTES_BOOK));
    for (const std::string &image : textures.flatten())
        EXPECT_FALSE(image.starts_with("ira-"));
}

GAME_TEST(MM8CodexBooks, NativeQuestTextUsesItsOwnScrollCoordinatesAndHeader) {
    // MM7's quest coordinates wrote across MM8's left scroll and omitted its native header.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const std::string firstQuest = populateNativeBookFixture();
    ASSERT_FALSE(firstQuest.empty());
    ASSERT_TRUE(arcomageChampionshipJournalEntries().empty());
    auto text = tapes.drawnTexts();
    auto bounds = tapes.textBounds();
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_EQ(openBook(), WINDOW_QUEST_BOOK);
    EXPECT_TRUE(text.back().contains([](const DrawnText &line) {
        return line.text == localization->str(LSTR_CURRENT_QUESTS) && line.position == nativeQuestTitleOrigin && line.color == colorTable.Black;
    }));
    const auto first = std::ranges::find(bounds.back(), firstQuest, &DrawnTextBounds::text);
    ASSERT_NE(first, bounds.back().end());
    EXPECT_EQ(first->frame, nativeQuestBody);
    EXPECT_TRUE(nativeQuestBody.contains(first->bounds));
    EXPECT_TRUE(quads.back().contains([](const DrawnQuad &quad) { return quad.texture == "irb-2" && quad.position == Pointi(0, 0); }));
    EXPECT_TRUE(quads.back().contains([](const DrawnQuad &quad) { return quad.texture == "divbar" && quad.position.x == nativeQuestDividerX; }));
    game.pressGuiButton("QuestBook_NextPage");
    game.tick();
    game.pressGuiButton("QuestBook_PreviousPage");
    game.tick();
    EXPECT_TRUE(bounds.back().contains([&](const DrawnTextBounds &entry) { return entry.text == firstQuest && entry.frame == nativeQuestBody; }));
    testing::Test::RecordProperty("declared_native_book_visibility_not_earned_progress", true);
}

GAME_TEST(MM8CodexBooks, PopulatedParagraphsStayOnNativePaperAcrossEveryQuestHistoryAndNotesPage) {
    // A late long paragraph could cross the paper edge when it was drawn before the page-fit check.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_FALSE(populateNativeBookFixture().empty());
    auto bounds = tapes.textBounds();
    test.startTaping();
    game.tick();
    const auto reviewPages = [&](std::string_view next) {
        AccessibleVector<std::string> previous;
        for (int page = 0; page < 301; ++page) {
            AccessibleVector<std::string> shown;
            for (const auto &entry : bounds.back()) {
                if (entry.frame.x != 90 || entry.frame.w != 360)
                    continue;
                shown.push_back(entry.text);
                EXPECT_TRUE(nativeQuestBody.contains(entry.bounds)) << "page " << page << " glyph bottom " << entry.bounds.y + entry.bounds.h;
            }
            ASSERT_FALSE(shown.empty());
            if (shown == previous)
                return;
            previous = shown;
            game.pressGuiButton(next);
            game.tick();
        }
        FAIL() << "Native populated book paging did not reach its final page";
    };
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(reviewPages("QuestBook_NextPage"));
    game.pressGuiButton("MM8Book_History");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(reviewPages("HistoryBook_NextPage"));
    const bool previousFit = engine->config->gameplay.FixMM8NotesPageFit.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8NotesPageFit.setValue(previousFit));
    int legacyOverflows = 0;
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixMM8NotesPageFit.setValue(fixed);
        game.pressGuiButton("MM8Book_Notes");
        game.tick();
        for (size_t category = 0; category < noteTabs.size(); ++category) {
            SCOPED_TRACE(category);
            SCOPED_TRACE(fixed);
            std::vector<std::string> expected;
            for (int note : pParty->autonoteIndices())
                if (pAutonoteTxt[note].eType == static_cast<AutonoteType>(category) && !pAutonoteTxt[note].pText.empty())
                    expected.push_back(pAutonoteTxt[note].pText);
            ASSERT_FALSE(expected.empty());
            game.pressGuiButton(noteTabs[category]);
            game.tick();
            std::vector<std::string> shown;
            for (int page = 0; page < 301 && shown.size() < expected.size(); ++page) {
                const size_t before = shown.size();
                for (const auto &entry : bounds.back()) {
                    if (entry.frame.x != 90 || entry.frame.w != 360)
                        continue;
                    shown.push_back(entry.text);
                    if (fixed) {
                        EXPECT_TRUE(nativeQuestBody.contains(entry.bounds)) << "category " << category << " page " << page;
                    } else if (!nativeQuestBody.contains(entry.bounds)) {
                        ++legacyOverflows;
                        EXPECT_EQ(entry.text, pAutonoteTxt[283].pText);
                        EXPECT_EQ(entry.bounds.y + entry.bounds.h, 405);
                    }
                }
                ASSERT_GT(shown.size(), before);
                if (shown.size() < expected.size()) {
                    game.pressGuiButton("NotesBook_NextPage");
                    game.tick();
                }
            }
            EXPECT_EQ(shown, expected); // Every original paragraph and duplicate occurrence retains source order and words.
        }
        game.pressGuiButton("MM8Book_Maps");
        game.tick();
    }
    EXPECT_GT(legacyOverflows, 0);
    testing::Test::RecordProperty("declared_native_book_visibility_not_earned_progress", true);
}

GAME_TEST(MM8CodexBooks, DISABLED_CaptureAnimatedBookTabs) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capturePath = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    std::string stem(capturePath);
    if (stem.ends_with(".png"))
        stem.resize(stem.size() - 4);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_FALSE(populateNativeBookFixture().empty());
    testing::Test::RecordProperty("declared_native_book_visibility_not_earned_progress", true);
    const auto capture = [&](std::string_view name) {
        game.moveMouse({540, 430});
        game.tick();
        const std::string path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(openBook(), WINDOW_MAPS_BOOK);
    capture("maps");
    for (size_t tab : {1, 2}) {
        game.pressGuiButton(tabIds[tab]);
        game.tick();
        ASSERT_EQ(openBook(), bookTypes[tab]);
        capture(tab == 1 ? "quests" : "history");
        game.pressGuiButton(tab == 1 ? "QuestBook_NextPage" : "HistoryBook_NextPage");
        game.tick();
        capture(tab == 1 ? "quests-page2" : "history-page2");
    }
    game.pressGuiButton("MM8Book_Notes");
    game.tick();
    ASSERT_EQ(openBook(), WINDOW_AUTONOTES_BOOK);
    for (size_t category = 0; category < noteTabs.size(); ++category) {
        game.pressGuiButton(noteTabs[category]);
        game.tick();
        capture(fmt::format("notes-{}", category + 1));
    }
    game.pressGuiButton(noteTabs.front());
    game.tick();
    game.pressGuiButton("NotesBook_NextPage");
    game.tick();
    capture("notes-1-page2");
    game.pressGuiButton("NotesBook_Seer");
    game.tick();
    for (int page = 2; page <= 5; ++page) {
        game.pressGuiButton("NotesBook_NextPage");
        game.tick();
        capture(fmt::format("notes-4-page{}", page));
    }
}
