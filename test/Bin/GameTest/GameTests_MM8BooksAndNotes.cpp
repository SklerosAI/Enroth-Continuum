#include <algorithm>
#include <ranges>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"

#include "Arcomage/Arcomage.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/Party.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIWindow.h"

#include "Media/Audio/AudioPlayer.h"

static constexpr SoundId kMM8OpenBook = static_cast<SoundId>(163); // MM8's "openbook", which also turns the pages.
static constexpr SoundId kMM8CloseBook = static_cast<SoundId>(164); // MM8's "closebook".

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
    EXPECT_EQ(sounds.flatten().count(kMM8OpenBook), turns.size()); // Opening the book, then every turn there and back.
    EXPECT_EQ(sounds.flatten().count(kMM8CloseBook), 1u);
    EXPECT_TRUE(textures.contains([](const AccessibleVector<std::string> &frame) {
        return frame.containsAll("irbgrnd", "irt01b", "irt02r");
    }));
    EXPECT_TRUE(textures.contains([](const AccessibleVector<std::string> &frame) {
        return frame.containsAll("irbgrnd", "irt01r", "irt02b");
    }));
}
