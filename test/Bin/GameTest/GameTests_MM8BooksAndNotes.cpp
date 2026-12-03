#include <algorithm>
#include <array>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"

#include "Arcomage/Arcomage.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Party.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/Tables/HistoryTable.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIWindow.h"

#include "Media/Audio/AudioPlayer.h"

static constexpr SoundId kMM8OpenBook = static_cast<SoundId>(163); // MM8's "openbook", which also turns the pages.
static constexpr SoundId kMM8CloseBook = static_cast<SoundId>(164); // MM8's "closebook".

static constexpr std::array<AutonoteType, 6> kNoteCategories = {
    AUTONOTE_POTION_RECIPE, AUTONOTE_STAT_HINT, AUTONOTE_OBELISK, AUTONOTE_SEER, AUTONOTE_MISC, AUTONOTE_TEACHER
};
static constexpr std::array<std::string_view, 6> kNoteTabs = {
    "NotesBook_Potion", "NotesBook_Fountain", "NotesBook_Obelisk", "NotesBook_Seer", "NotesBook_Misc", "NotesBook_Instructors"
};

static std::vector<std::string> notesOfCategory(AutonoteType type) {
    std::vector<std::string> result;
    for (int note : pParty->autonoteIndices())
        if (pAutonoteTxt[note].eType == type && !pAutonoteTxt[note].pText.empty())
            result.push_back(pAutonoteTxt[note].pText);
    return result;
}

static void grantNotesOfCategory(AutonoteType type, size_t count) {
    for (int note : pParty->autonoteIndices()) {
        if (count && pAutonoteTxt[note].eType == type && !pAutonoteTxt[note].pText.empty()) {
            pParty->setAutonote(note);
            count--;
        }
    }
}

static void expectTurnsThereAndBack(const std::vector<int> &turns) {
    // First entries of the pages a book showed while it turned to its last page and back, one page at a time.
    ASSERT_FALSE(turns.empty());
    const std::vector<int> outbound(turns.begin(), turns.begin() + (turns.size() + 1) / 2);
    EXPECT_TRUE(std::ranges::is_sorted(outbound));
    EXPECT_TRUE(std::ranges::equal(turns, turns | std::views::reverse));
}

static AccessibleVector<SoundId> bookSounds(const TestMultiTape<SoundId> &sounds) {
    // A tape keeps one entry for a run of frames that play the same sounds, so a run of page turns reads as one turn.
    return sounds.flatten().filter([](SoundId id) { return id == kMM8OpenBook || id == kMM8CloseBook; });
}

static WindowType openBook() {
    return current_screen_type == SCREEN_BOOKS && pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL;
}

static int firstEntryOnPage(const std::vector<std::string> &entries, const AccessibleVector<std::string> &frame) {
    for (const std::string &text : frame) {
        auto entry = std::ranges::find(entries, text);
        if (entry != entries.end())
            return static_cast<int>(entry - entries.begin());
    }
    return -1;
}

GAME_TEST(MM8BooksAndNotes, BookKeysAndTheMapButtonOpenTheirBooks) {
    // Book keys and the map button open their books. With no calendar book, MM8's calendar key opens history.
    createClassProfileHero(game);
    auto screen = tapes.screen();
    auto book = tapes.custom(openBook);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    for (PlatformKey key : {PlatformKey::KEY_Q, PlatformKey::KEY_N, PlatformKey::KEY_M, PlatformKey::KEY_T}) {
        game.pressAndReleaseKey(key);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    game.pressGuiButton("Game_MapBook");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(book, tape(WINDOW_NULL, WINDOW_QUEST_BOOK, WINDOW_NULL, WINDOW_AUTONOTES_BOOK, WINDOW_NULL, WINDOW_MAPS_BOOK, WINDOW_NULL,
                         WINDOW_JOURNAL_BOOK, WINDOW_NULL, WINDOW_MAPS_BOOK, WINDOW_NULL));
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME,
                           SCREEN_BOOKS, SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
    const auto bookSounds = sounds.flatten().filter([](SoundId id) { return id == kMM8OpenBook || id == kMM8CloseBook; });
    EXPECT_EQ(bookSounds, tape(kMM8OpenBook, kMM8CloseBook, kMM8OpenBook, kMM8CloseBook, kMM8OpenBook, kMM8CloseBook,
                               kMM8OpenBook, kMM8CloseBook, kMM8OpenBook, kMM8CloseBook));
}

GAME_TEST(MM8BooksAndNotes, QuestPagesStopAtTheFirstAndLastPage) {
    // The quest book turns to its last entry and back to its first, and its page tabs do nothing past either end.
    createClassProfileHero(game);
    const auto inBook = [](QuestBit bit) {
        return !pQuestTable[bit].empty() && bit != static_cast<QuestBit>(mm8::kArcomageActiveQuest); // The book shows the championship ledger in its place.
    };
    std::vector<std::string> entries;
    for (QuestBit bit : pQuestTable.indices())
        if (inBook(bit))
            entries.push_back(pQuestTable[bit]);
    game.runGameRoutine([&] {
        for (QuestBit bit : pQuestTable.indices())
            if (inBook(bit))
                pParty->_questBits.set(bit); // The rest of the journal, so that the book has several pages.
    });
    ASSERT_TRUE(arcomageChampionshipJournalEntries().empty());
    ASSERT_GT(entries.size(), 1u);

    auto screen = tapes.screen();
    auto text = tapes.allGUIWindowsText();
    auto textures = tapes.hudTextures();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_LEFT);
    game.tick();
    for (size_t press = 0; press < entries.size(); ++press) {
        game.pressGuiButton("QuestBook_NextPage");
        game.tick();
    }
    for (size_t press = 0; press < entries.size(); ++press) {
        game.pressGuiButton("QuestBook_PreviousPage");
        game.tick();
    }
    game.pressGuiButton("QuestBook_Close");
    game.tick();

    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
    const auto pages = text.map([&](const AccessibleVector<std::string> &frame) { return firstEntryOnPage(entries, frame); }).unique();
    ASSERT_GE(pages.size(), 5u);
    EXPECT_EQ(pages.front(), -1);
    EXPECT_EQ(pages.back(), -1);
    const std::vector<int> turns(pages.begin() + 1, pages.end() - 1);
    const std::vector<int> outbound(turns.begin(), turns.begin() + (turns.size() + 1) / 2);
    EXPECT_EQ(turns.front(), 0);
    EXPECT_TRUE(std::ranges::is_sorted(outbound));
    EXPECT_TRUE(std::ranges::equal(turns, turns | std::views::reverse));
    EXPECT_TRUE(text.flatten().contains(entries.back()));
    EXPECT_EQ(bookSounds(sounds), tape(kMM8OpenBook, kMM8OpenBook, kMM8OpenBook, kMM8CloseBook)); // Opening, the turns there and the turns back.
    EXPECT_TRUE(textures.contains([](const AccessibleVector<std::string> &frame) {
        return frame.containsAll("irbgrnd", "irt01b", "irt02r");
    }));
    EXPECT_TRUE(textures.contains([](const AccessibleVector<std::string> &frame) {
        return frame.containsAll("irbgrnd", "irt01r", "irt02b");
    }));
}

GAME_TEST(MM8BooksAndNotes, NoteTabsListOnlyTheirOwnCategory) {
    // Each notes tab lists its own category under MM8's name for it, and a single page has nothing to turn to.
    createClassProfileHero(game);
    std::vector<std::string> granted;
    for (AutonoteType type : kNoteCategories) {
        const std::vector<std::string> notes = notesOfCategory(type);
        ASSERT_FALSE(notes.empty());
        granted.push_back(notes.front());
    }
    game.runGameRoutine([] {
        for (AutonoteType type : kNoteCategories)
            grantNotesOfCategory(type, 1); // The first note of each category.
    });

    auto text = tapes.allGUIWindowsText();
    auto titles = tapes.titleLines();
    auto textures = tapes.hudTextures();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick();
    for (std::string_view tab : kNoteTabs) {
        game.pressGuiButton(tab);
        game.tick();
        game.pressGuiButton("NotesBook_NextPage");
        game.tick();
        game.pressGuiButton("NotesBook_PreviousPage");
        game.tick();
    }
    game.pressGuiButton("NotesBook_Close");
    game.tick();

    const auto shown = text.map([&](const AccessibleVector<std::string> &frame) {
        int category = -1;
        for (size_t i = 0; i < granted.size(); ++i)
            if (frame.contains(granted[i]))
                category = category == -1 ? static_cast<int>(i) : -2;
        return category;
    }).unique();
    ASSERT_GE(shown.size(), 8u);
    EXPECT_EQ(shown.front(), -1);
    EXPECT_FALSE(shown.contains(-2));
    EXPECT_EQ(std::vector<int>(shown.end() - 7, shown.end()), std::vector<int>({0, 1, 2, 3, 4, 5, -1}));
    const auto titleTexts = titles.flatten().map([](const DrawnLine &line) { return line.text; });
    for (size_t i = 0; i < kNoteCategories.size(); ++i)
        EXPECT_TRUE(titleTexts.contains(localization->str(static_cast<LstrId>(741 + i)))) << i; // MM8's global.txt names the categories from 741.
    EXPECT_FALSE(titleTexts.contains(localization->str(LSTR_AUTO_NOTES)));
    EXPECT_EQ(sounds.flatten().count(kMM8OpenBook), 1u);
    EXPECT_EQ(sounds.flatten().count(kMM8CloseBook), 1u);
    EXPECT_TRUE(textures.contains([](const AccessibleVector<std::string> &frame) {
        return frame.containsAll("irbgrnd", "irb-4", "irt01r", "irt02r", "irt03r", "irt04r", "irt05r", "irt06r", "irt07r", "irt08r");
    }));
    const auto drawn = textures.flatten();
    for (std::string_view down : {"irt01b", "irt02b", "irt03b", "irt04b", "irt05b", "irt06b", "irt07b", "irt08b"})
        EXPECT_TRUE(drawn.contains(std::string(down))) << down;
    EXPECT_FALSE(drawn.containsAny("sbautnot", "tab-an-1a", "tab-an-1b", "tab-an-6a", "tab-an-6b"));
}

GAME_TEST(MM8BooksAndNotes, NotePagesStopAtTheFirstAndLastPageOfEveryCategory) {
    // Every notes category turns to its last note and back to its first, and its page tabs do nothing past either end.
    createClassProfileHero(game);
    std::vector<std::string> entries;
    std::vector<int> firsts;
    for (AutonoteType type : kNoteCategories) {
        const std::vector<std::string> notes = notesOfCategory(type);
        ASSERT_FALSE(notes.empty());
        firsts.push_back(static_cast<int>(entries.size()));
        entries.insert(entries.end(), notes.begin(), notes.end());
    }
    firsts.push_back(static_cast<int>(entries.size()));
    game.runGameRoutine([] {
        for (AutonoteType type : kNoteCategories)
            grantNotesOfCategory(type, pAutonoteTxt.size()); // Every note, so that the categories have several pages.
    });
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick();
    game.pressGuiButton(kNoteTabs.front());
    game.tick();

    auto text = tapes.allGUIWindowsText();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    for (size_t category = 0; category < kNoteTabs.size(); ++category) {
        game.pressGuiButton(kNoteTabs[category]);
        game.tick();
        for (int press = firsts[category]; press < firsts[category + 1]; ++press) {
            game.pressGuiButton("NotesBook_NextPage");
            game.tick();
        }
        for (int press = firsts[category]; press < firsts[category + 1]; ++press) {
            game.pressGuiButton("NotesBook_PreviousPage");
            game.tick();
        }
    }
    game.pressGuiButton("NotesBook_Close");
    game.tick();

    const auto pages = text.map([&](const AccessibleVector<std::string> &frame) { return firstEntryOnPage(entries, frame); }).unique();
    const auto categoryOf = [&](int first) {
        return first < 0 ? -1 : static_cast<int>(std::ranges::upper_bound(firsts, first) - firsts.begin()) - 1;
    };
    EXPECT_EQ(pages.map(categoryOf).unique(), tape(0, 1, 2, 3, 4, 5, -1));
    AccessibleVector<SoundId> turnSounds;
    for (int category = 0; category < static_cast<int>(kNoteCategories.size()); ++category) {
        SCOPED_TRACE(kNoteTabs[category]);
        const auto turns = pages.filter([&](int first) { return categoryOf(first) == category; });
        ASSERT_FALSE(turns.empty());
        EXPECT_EQ(turns.front(), firsts[category]);
        expectTurnsThereAndBack(std::vector<int>(turns.begin(), turns.end()));
        EXPECT_TRUE(text.flatten().contains(entries[firsts[category + 1] - 1]));
        if (turns.size() > 1) {
            turnSounds.push_back(kMM8OpenBook); // The turns there.
            turnSounds.push_back(kMM8OpenBook); // The turns back.
        }
    }
    turnSounds.push_back(kMM8CloseBook);
    EXPECT_EQ(bookSounds(sounds), turnSounds); // The book was opened before taping.
}

GAME_TEST(MM8BooksAndNotes, HistoryPagesStopAtTheFirstAndLastPage) {
    // The history book turns to its last page and back to its first, and its page tabs do nothing past either end.
    createClassProfileHero(game);
    std::vector<std::string> titles;
    for (size_t i = 0; i + 1 < pHistoryTable->historyLines.size(); ++i) {
        const HistoryData &line = pHistoryTable->historyLines[i + 1]; // Event time i dates history line i + 1.
        if (!line.pText.empty()) {
            ASSERT_FALSE(line.pPageTitle.empty()) << i;
            titles.push_back(line.pPageTitle);
        }
    }
    ASSERT_GT(titles.size(), 1u);
    game.runGameRoutine([] {
        for (size_t i = 0; i + 1 < pHistoryTable->historyLines.size(); ++i)
            if (!pHistoryTable->historyLines[i + 1].pText.empty())
                pParty->PartyTimes.HistoryEventTimes[i] = pParty->GetPlayingTime(); // Every entry, so that the book has several pages.
    });

    auto book = tapes.custom(openBook);
    auto drawn = tapes.drawnTexts();
    auto titleLines = tapes.titleLines();
    auto textures = tapes.hudTextures();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick();
    game.pressGuiButton("HistoryBook_PreviousPage");
    game.tick();
    size_t outbound = 0;
    while (true) {
        const size_t frames = drawn.size();
        game.pressGuiButton("HistoryBook_NextPage");
        game.tick();
        if (drawn.size() == frames)
            break; // Nothing new was drawn, the book stayed on its last page.
        ASSERT_LT(++outbound, 100u);
    }
    for (size_t press = 0; press <= outbound; ++press) {
        game.pressGuiButton("HistoryBook_PreviousPage");
        game.tick();
    }
    game.pressGuiButton("HistoryBook_Close");
    game.tick();

    EXPECT_EQ(book, tape(WINDOW_NULL, WINDOW_JOURNAL_BOOK, WINDOW_NULL));
    const auto pages = drawn.map([](const AccessibleVector<DrawnText> &frame) {
        for (const DrawnText &text : frame)
            if (text.position == Pointi(1, 0)) // MM8 draws the page one pixel into its frame, 0x4CFD4C.
                return text.text;
        return std::string();
    }).unique();
    ASSERT_EQ(pages.size(), 2 * outbound + 3);
    EXPECT_EQ(pages.front(), "");
    EXPECT_EQ(pages.back(), "");
    const std::vector<std::string> turns(pages.begin() + 1, pages.end() - 1);
    const std::set<std::string> distinct(turns.begin(), turns.begin() + outbound + 1);
    EXPECT_EQ(distinct.size(), outbound + 1);
    EXPECT_FALSE(distinct.contains(""));
    EXPECT_TRUE(std::ranges::equal(turns, turns | std::views::reverse));

    const auto historyTitles = titleLines.flatten().filter([&](const DrawnLine &line) { return std::ranges::find(titles, line.text) != titles.end(); });
    std::vector<std::string> expectedTitles = titles;
    expectedTitles.insert(expectedTitles.end(), titles.rbegin() + 1, titles.rend());
    const auto shownTitles = historyTitles.map([](const DrawnLine &line) { return line.text; }).unique();
    EXPECT_EQ(std::vector<std::string>(shownTitles.begin(), shownTitles.end()), expectedTitles);
    EXPECT_FALSE(historyTitles.contains([](const DrawnLine &line) { return line.position.y != 55 || line.color != colorTable.Black; }));

    EXPECT_EQ(bookSounds(sounds), tape(kMM8OpenBook, kMM8OpenBook, kMM8OpenBook, kMM8CloseBook)); // Opening, the turns there and the turns back.
    EXPECT_TRUE(textures.contains([](const AccessibleVector<std::string> &frame) {
        return frame.containsAll("irbgrnd", "irb-3", "irt01r", "irt02r");
    }));
    const auto drawnTextures = textures.flatten();
    EXPECT_TRUE(drawnTextures.containsAll("irt01b", "irt02b"));
    EXPECT_FALSE(drawnTextures.containsAny("sbplayrnot", "tab-an-6a", "tab-an-6b", "tab-an-7a", "tab-an-7b"));
}
