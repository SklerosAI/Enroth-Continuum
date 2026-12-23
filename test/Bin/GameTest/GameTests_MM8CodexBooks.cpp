#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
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
#include "Engine/Tables/NPCTable.h"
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
constexpr Recti nativeHistoryGlyphCells(90, 90, 360, 303); // Native DrawText permits its last cell three pixels past maxY.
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
    const auto reviewPages = [&](std::string_view next, Recti glyphCells) {
        AccessibleVector<std::string> previous;
        for (int page = 0; page < 301; ++page) {
            AccessibleVector<std::string> shown;
            for (const auto &entry : bounds.back()) {
                if (entry.frame.x != 90 || entry.frame.w != 360)
                    continue;
                shown.push_back(entry.text);
                EXPECT_TRUE(glyphCells.contains(entry.bounds)) << "page " << page << " glyph bottom " << entry.bounds.y + entry.bounds.h;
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
    ASSERT_NO_FATAL_FAILURE(reviewPages("QuestBook_NextPage", nativeQuestBody));
    game.pressGuiButton("MM8Book_History");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(reviewPages("HistoryBook_NextPage", nativeHistoryGlyphCells));
    const bool previousFit = engine->config->gameplay.FixMM8NotesPageFit.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8NotesPageFit.setValue(previousFit));
    int legacyOverflows = 0;
    const auto currentParagraphs = [&] {
        std::vector<std::string> result;
        for (const auto &entry : bounds.back())
            if (entry.frame.x == 90 && entry.frame.w == 360)
                result.push_back(entry.text);
        return result;
    };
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
            const auto firstPage = currentParagraphs();
            game.pressGuiButton("NotesBook_PreviousPage");
            game.tick();
            EXPECT_EQ(currentParagraphs(), firstPage);
            std::vector<std::string> shown;
            std::vector<std::vector<std::string>> reviewedPages;
            for (int page = 0; page < 301 && shown.size() < expected.size(); ++page) {
                const size_t before = shown.size();
                reviewedPages.push_back(currentParagraphs());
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
            ASSERT_FALSE(reviewedPages.empty());
            game.pressGuiButton("NotesBook_NextPage");
            game.tick();
            EXPECT_EQ(currentParagraphs(), reviewedPages.back());
            for (size_t page = reviewedPages.size() - 1; page > 0; --page) {
                game.pressGuiButton("NotesBook_PreviousPage");
                game.tick();
                EXPECT_EQ(currentParagraphs(), reviewedPages[page - 1]);
            }
            game.pressGuiButton("NotesBook_PreviousPage");
            game.tick();
            EXPECT_EQ(currentParagraphs(), reviewedPages.front());
        }
        game.pressGuiButton("MM8Book_Maps");
        game.tick();
    }
    EXPECT_GT(legacyOverflows, 0);
    testing::Test::RecordProperty("declared_native_book_visibility_not_earned_progress", true);
}

GAME_TEST(MM8CodexBooks, HistoryContinuationPreservesEveryRenderedLineWithoutRepeatingTheBoundary) {
    // Continuations must retain every paragraph separator as well as each word and duplicate occurrence.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    pParty->PartyTimes.HistoryEventTimes.fill(Time());
    const auto lines = [](const std::string &text) {
        std::vector<std::string> result;
        size_t start = 0;
        for (;;) {
            const size_t newline = text.find('\n', start);
            result.push_back(text.substr(start, newline - start));
            if (newline == std::string::npos)
                return result;
            start = newline + 1;
        }
    };
    struct ExpectedPage {
        std::string suffix;
        int firstRow;
        int lastRow;
    };
    std::vector<ExpectedPage> expectedPages;
    std::vector<std::string> expectedRows;
    const std::unique_ptr<GUIFont> bookFont = GUIFont::LoadFont("autonote.fnt"); // The history book's font.
    for (size_t history = 1; history < pHistoryTable->historyLines.size(); ++history) {
        if (pHistoryTable->historyLines[history].pText.empty())
            continue;
        pParty->PartyTimes.HistoryEventTimes[history - 1] = pParty->GetPlayingTime();
        NPCData dummyNpc;
        const std::string formatted = BuildDialogueString(pHistoryTable->historyLines[history].pText, 0, &dummyNpc, 0,
            HOUSE_INVALID, SHOP_SCREEN_INVALID, &pParty->PartyTimes.HistoryEventTimes[history - 1]);
        const auto wrapped = lines(bookFont->WrapText(formatted, 360, 1));
        expectedRows.insert(expectedRows.end(), wrapped.begin(), wrapped.end());
        for (size_t start = 0; start < wrapped.size(); start += 20) { // Native 300-pixel paper advances exactly 20 rows.
            ExpectedPage page;
            const size_t end = std::min(start + 20, wrapped.size());
            const auto first = std::find_if(wrapped.begin() + start, wrapped.begin() + end, [](const std::string &row) { return !row.empty(); });
            ASSERT_NE(first, wrapped.begin() + end); // Every populated native page has visible text.
            auto last = wrapped.begin() + end;
            do {
                --last;
            } while (last->empty());
            page.firstRow = first - (wrapped.begin() + start);
            page.lastRow = last - (wrapped.begin() + start);
            for (size_t row = start; row < wrapped.size(); ++row) {
                if (row != start)
                    page.suffix += '\n';
                page.suffix += wrapped[row];
            }
            expectedPages.push_back(std::move(page));
        }
    }
    ASSERT_GT(expectedPages.size(), 18u);
    ASSERT_LE(expectedPages.size(), 301u);
    ASSERT_GT(std::ranges::count(expectedRows, std::string()), 0); // Real native paragraph breaks are in scope.
    auto bounds = tapes.textBounds();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick();
    const auto currentBody = [&]() -> const DrawnTextBounds * {
        if (!bounds.size())
            return nullptr;
        const auto body = std::ranges::find_if(bounds.back(), [](const DrawnTextBounds &entry) { return entry.frame.x == 90 && entry.frame.w == 360; });
        return body == bounds.back().end() ? nullptr : &*body;
    };
    game.pressGuiButton("HistoryBook_PreviousPage");
    game.tick();
    ASSERT_NE(currentBody(), nullptr);
    EXPECT_EQ(currentBody()->text, expectedPages.front().suffix);
    std::vector<std::string> shownRows;
    for (size_t page = 0; page < expectedPages.size(); ++page) {
        SCOPED_TRACE(page);
        const DrawnTextBounds *body = currentBody();
        ASSERT_NE(body, nullptr);
        EXPECT_EQ(body->text, expectedPages[page].suffix);
        EXPECT_TRUE(nativeHistoryGlyphCells.contains(body->bounds));
        EXPECT_EQ(body->bounds.y, 90 + 15 * expectedPages[page].firstRow);
        EXPECT_EQ(body->bounds.y + body->bounds.h, 108 + 15 * expectedPages[page].lastRow);
        const auto visible = lines(body->text);
        shownRows.insert(shownRows.end(), visible.begin(), visible.begin() + std::min<size_t>(20, visible.size()));
        game.pressGuiButton("HistoryBook_NextPage");
        game.tick();
    }
    EXPECT_EQ(shownRows, expectedRows); // Exact words, blank paragraph rows, order and duplicate occurrences survive.
    ASSERT_NE(currentBody(), nullptr);
    EXPECT_EQ(currentBody()->text, expectedPages.back().suffix); // Next at the last page stays put.
    for (size_t page = expectedPages.size() - 1; page > 0; --page) {
        game.pressGuiButton("HistoryBook_PreviousPage");
        game.tick();
        ASSERT_NE(currentBody(), nullptr);
        EXPECT_EQ(currentBody()->text, expectedPages[page - 1].suffix);
    }
    game.pressGuiButton("HistoryBook_PreviousPage");
    game.tick();
    ASSERT_NE(currentBody(), nullptr);
    EXPECT_EQ(currentBody()->text, expectedPages.front().suffix);
    testing::Test::RecordProperty("declared_history_dates_not_earned_progress", true);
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
