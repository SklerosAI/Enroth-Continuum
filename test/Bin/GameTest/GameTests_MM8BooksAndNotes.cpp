#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "OffscreenCaptureForTest.h"
#include "MM8ProfileTestHelpers.h"
#include "WorldMapForTest.h"

#include "Arcomage/Arcomage.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/OutdoorTerrain.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/MM8/MM8MapNotes.h"
#include "Engine/Party.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/Tables/HistoryTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/Books/AutonotesBook.h"

#include "Library/Color/ColorTable.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/ScopedRollback.h"
#include "Utility/String/Transformations.h"

static constexpr SoundId kMM8OpenBook = static_cast<SoundId>(163); // MM8's "openbook", which also turns the pages.
static constexpr SoundId kMM8CloseBook = static_cast<SoundId>(164); // MM8's "closebook".
static constexpr SoundId kMM8MapButton = static_cast<SoundId>(74); // MM8's "StartMainChoice01".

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

struct MapBookBuilding {
    Pointi point; // Where the widest map book draws the model's center.
    std::string hint;
};

static std::optional<MapBookBuilding> mapBookBuilding(bool uncovered) {
    // An island model that the widest map book draws where a right click shows hints, that no other hint overlaps,
    // and whose map cells around its center are all uncovered, or all still black.
    for (const BSPModel &model : pOutdoor->pBModels) {
        if (model.boundingRadius < 256)
            continue; // A pixel of the widest map spans 171 world units.
        std::set<std::string> hints;
        for (const BSPModel &other : pOutdoor->pBModels) {
            if ((other.boundingCenter.xy() - model.boundingCenter.xy()).length() >= other.boundingRadius + 256)
                continue;
            for (int faceId : other.faces) {
                const BLVFace &face = pOutdoor->faces[faceId];
                if (!face.eventId || (face.attributes & FACE_EVENT_IS_HINT))
                    continue;
                if (std::string hint = getEventHintString(face.eventId); !hint.empty())
                    hints.insert(hint);
            }
        }
        if (hints.size() != 1)
            continue;
        const Pointi cell = worldToGrid(model.boundingCenter) - Pointi(20, 20); // The map's cells start 20 grid cells in.
        bool cellsMatch = true;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                cellsMatch &= uncovered ? pOutdoor->IsMapCellFullyRevealed(cell.x + dx, cell.y + dy) :
                    !pOutdoor->IsMapCellPartiallyRevealed(cell.x + dx, cell.y + dy);
        if (!cellsMatch)
            continue;
        const Vec2i center = model.boundingCenter.xy().toInt();
        const auto screen = mm8::mapNoteToScreen(center.x, center.y, viewparams->indoor_center_x, viewparams->indoor_center_y, 384, false);
        const Pointi point(screen.x, screen.y);
        if (Recti(151, 128, 264, 264).contains(point) && pViewport.contains(point)) // The map page, cut at the world view's bottom.
            return MapBookBuilding{point, *hints.begin()};
    }
    return std::nullopt;
}

struct OverlappingHints {
    Pointi point; // Where the widest map book draws the spot.
    Vec2f spot;
    std::string first; // The hint of the first model there, in the map's model order.
    std::string last;
};

static std::string modelHint(const BSPModel &model) {
    // The hint the map book shows for a model, the last one among its faces.
    std::string result;
    for (int faceId : model.faces) {
        const BLVFace &face = pOutdoor->faces[faceId];
        if (!face.eventId || (face.attributes & FACE_EVENT_IS_HINT))
            continue;
        if (std::string hint = getEventHintString(face.eventId); !hint.empty())
            result = hint;
    }
    return result;
}

static std::optional<OverlappingHints> overlappingMapBookHints() {
    // A spot that the widest map book draws where a right click shows hints, inside island models whose hints differ,
    // and well inside or well outside every model with a hint.
    std::vector<std::string> hints;
    for (const BSPModel &model : pOutdoor->pBModels)
        hints.push_back(modelHint(model));
    for (int y = 128; y < 392; ++y) {
        for (int x = 151; x < 415; ++x) {
            const Pointi point(x, y);
            if (!pViewport.contains(point))
                continue; // Hints show only inside the world view.
            const auto world = mm8::mapNoteFromScreen(x, y, viewparams->indoor_center_x, viewparams->indoor_center_y, 384, false);
            const Vec2f spot(world.x, world.y);
            std::vector<std::string> under;
            bool clear = true;
            for (size_t i = 0; i < pOutdoor->pBModels.size(); ++i) {
                const BSPModel &model = pOutdoor->pBModels[i];
                const float distance = (model.boundingCenter.xy() - spot).length();
                if (hints[i].empty())
                    continue;
                if (std::abs(distance - model.boundingRadius) < 256)
                    clear = false; // A pixel of the widest map spans 171 world units.
                else if (distance < model.boundingRadius)
                    under.push_back(hints[i]);
            }
            if (clear && under.size() >= 2 && under.front() != under.back())
                return OverlappingHints{point, spot, under.front(), under.back()};
        }
    }
    return std::nullopt;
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

GAME_TEST(MM8BooksAndNotes, MapKeyTurnsAnotherBookToTheMap) {
    // The map key in another open book turns it to the map book, a book key in the map book turns it to that book,
    // and the map key in the map book closes it.
    createClassProfileHero(game);
    auto screen = tapes.screen();
    auto book = tapes.custom(openBook);
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    for (PlatformKey key : {PlatformKey::KEY_Q, PlatformKey::KEY_M, PlatformKey::KEY_N, PlatformKey::KEY_M, PlatformKey::KEY_M}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    EXPECT_EQ(book, tape(WINDOW_NULL, WINDOW_QUEST_BOOK, WINDOW_MAPS_BOOK, WINDOW_AUTONOTES_BOOK, WINDOW_MAPS_BOOK, WINDOW_NULL));
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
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
    auto originalText = tapes.allGUIWindowsText();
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

    const auto historyTitles = originalText.flatten().filter([&](const std::string &text) {
        return std::ranges::find(titles, text) != titles.end();
    }).unique();
    std::vector<std::string> expectedTitles = titles;
    expectedTitles.insert(expectedTitles.end(), titles.rbegin() + 1, titles.rend());
    EXPECT_EQ(std::vector<std::string>(historyTitles.begin(), historyTitles.end()), expectedTitles);
    // A native title may wrap. Its original call retains the full title; its first rendered line stays at y=55.
    for (const std::string &title : titles)
        EXPECT_TRUE(titleLines.flatten().contains([&](const DrawnLine &line) {
            return !line.text.empty() && title.starts_with(line.text) && line.position.y == 55 && line.color == colorTable.Black;
        })) << title;

    EXPECT_EQ(bookSounds(sounds), tape(kMM8OpenBook, kMM8OpenBook, kMM8OpenBook, kMM8CloseBook)); // Opening, the turns there and the turns back.
    EXPECT_TRUE(textures.contains([](const AccessibleVector<std::string> &frame) {
        return frame.containsAll("irbgrnd", "irb-3", "irt01r", "irt02r");
    }));
    const auto drawnTextures = textures.flatten();
    EXPECT_TRUE(drawnTextures.containsAll("irt01b", "irt02b"));
    EXPECT_FALSE(drawnTextures.containsAny("sbplayrnot", "tab-an-6a", "tab-an-6b", "tab-an-7a", "tab-an-7b"));
}

GAME_TEST(MM8BooksAndNotes, MapZoomStopsAtTheNativeRange) {
    // The map book zooms between MM8's widest view and its outdoor limit, and a press past either end changes nothing.
    createClassProfileHero(game);
    auto zoom = tapes.custom([] { return viewparams->uMapBookMapZoom; });
    auto quads = tapes.hudQuads();
    auto titleLines = tapes.titleLines();
    auto allText = tapes.allGUIWindowsText();
    auto drawn = tapes.drawnTexts();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    for (int press = 0; press < 3; ++press) {
        game.pressGuiButton("MapBook_ZoomIn");
        game.tick();
    }
    for (int press = 0; press < 3; ++press) {
        game.pressGuiButton("MapBook_ZoomOut");
        game.tick();
    }
    game.pressGuiButton("MapBook_Close");
    game.tick();

    EXPECT_EQ(zoom, tape(384u, 768u, 1536u, 768u, 384u));
    EXPECT_CONTAINS(sounds.flatten(), kMM8MapButton);
    EXPECT_MISSES(sounds.flatten(), SOUND_StartMainChoice02);
    const auto drawnQuads = quads.flatten();
    for (const DrawnQuad &quad : {DrawnQuad{"irbgrnd", {0, 0}}, DrawnQuad{"irb-1", {0, 0}}, DrawnQuad{"irt09r", {483, 39}}, DrawnQuad{"irt09b", {483, 39}},
                                  DrawnQuad{"irt10r", {483, 91}}, DrawnQuad{"irt10b", {483, 91}}})
        EXPECT_TRUE(drawnQuads.contains(quad)) << quad.texture;
    EXPECT_FALSE(drawnQuads.contains([](const DrawnQuad &quad) {
        return quad.texture == "sbmap" || quad.texture == "mapbordr" || quad.texture.starts_with("zoom") || quad.texture.starts_with("zoot") || quad.texture.starts_with("tab");
    }));
    const std::string &mapName = pMapTable->pInfos[engine->_currentLoadedMapId].name;
    EXPECT_CONTAINS(allText.flatten(), mapName);
    EXPECT_TRUE(titleLines.flatten().contains([&](const DrawnLine &line) {
        return !line.text.empty() && mapName.starts_with(line.text) && line.position.y == 45;
    })); // Native title width can wrap the map name; the first rendered line still starts at the original Y.
    EXPECT_TRUE(drawn.flatten().contains([](const DrawnText &text) { return text.position == Pointi(220, 460); })); // The party's coordinates.
}

GAME_TEST(MM8BooksAndNotes, MapHintNamesOnlyUncoveredBuildings) {
    // Right-clicking a building in the map book named nothing, or a place above and to the right of it, because the
    // book looked under the pointer as if its map sat where MM7 draws it.
    createClassProfileHero(game);
    const auto uncovered = mapBookBuilding(true);
    const auto hidden = mapBookBuilding(false);
    ASSERT_TRUE(uncovered);
    ASSERT_TRUE(hidden);
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(viewparams->uMapBookMapZoom, 384u);
    auto boxes = tapes.messageBoxes();
    for (bool shown : {true, false}) {
        const MapBookBuilding &building = shown ? *uncovered : *hidden;
        const size_t from = boxes.size();
        test.startTaping();
        game.pressButton(BUTTON_RIGHT, building.point);
        game.tick();
        game.releaseButton(BUTTON_RIGHT, building.point);
        game.tick();
        test.stopTaping();
        AccessibleVector<std::string> drawn;
        for (size_t entry = from; entry < boxes.size(); ++entry)
            for (const std::string &box : boxes[entry])
                drawn.push_back(box);
        EXPECT_EQ(drawn, shown ? tape(building.hint) : AccessibleVector<std::string>()) << building.point.x << "," << building.point.y;
    }
}

GAME_TEST(MM8BooksAndNotes, MapHintNamesTheFirstOfOverlappingBuildings) {
    // Right-clicking the map book where two buildings overlap named the one later in the map's model order. MM8 names
    // the first.
    createClassProfileHero(game);
    const auto overlap = overlappingMapBookHints();
    ASSERT_TRUE(overlap);
    const Vec3f spot(overlap->spot.x, overlap->spot.y, 0);
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(spot.x, spot.y, pOutdoor->pTerrain.heightByPos(spot)), 0); // Uncovers the map around the spot.
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(viewparams->uMapBookMapZoom, 384u);
    auto boxes = tapes.messageBoxes();
    test.startTaping();
    game.pressButton(BUTTON_RIGHT, overlap->point);
    game.tick();
    game.releaseButton(BUTTON_RIGHT, overlap->point);
    game.tick();
    EXPECT_EQ(boxes.flatten(), tape(overlap->first)) << overlap->point.x << "," << overlap->point.y << " " << overlap->last;
}

GAME_TEST(MM8BooksAndNotes, MapCompassScrollsByNativeSteps) {
    // The map book's compass scrolls the view one step north, south, east and west, and lights up where MM8 draws it.
    createClassProfileHero(game);
    auto center = tapes.custom([] { return Pointi(viewparams->sViewCenterX, viewparams->sViewCenterY); });
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    game.pressGuiButton("MapBook_ZoomIn"); // At the widest zoom the whole map fits and there is nothing to scroll.
    game.tick();
    game.hoverGuiButton("MapBook_North");
    game.tick();
    for (std::string_view button : {"MapBook_North", "MapBook_South", "MapBook_East", "MapBook_West"}) {
        game.pressGuiButton(button);
        game.tick();
    }
    game.pressGuiButton("MapBook_Close");
    game.tick();

    const auto steps = center.adjacentDeltas();
    ASSERT_GE(steps.size(), 4u);
    EXPECT_EQ(std::vector<Pointi>(steps.end() - 4, steps.end()), std::vector<Pointi>({{0, 512}, {0, -512}, {512, 0}, {-512, 0}}));
    const auto drawnQuads = quads.flatten();
    for (const DrawnQuad &quad : {DrawnQuad{"irb-1_nh", {122, 14}}, DrawnQuad{"irb-1_nd", {122, 14}}, DrawnQuad{"irb-1_sd", {122, 75}},
                                  DrawnQuad{"irb-1_ed", {155, 45}}, DrawnQuad{"irb-1_wd", {90, 45}}})
        EXPECT_TRUE(drawnQuads.contains(quad)) << quad.texture;
    EXPECT_TRUE(quads.contains([](const AccessibleVector<DrawnQuad> &frame) {
        return frame.contains(DrawnQuad{"irb-1", {0, 0}}) && !frame.contains([](const DrawnQuad &quad) { return quad.texture.starts_with("irb-1_"); });
    }));
}

GAME_TEST(MM8BooksAndNotes, WorldMapMarksThePartysIsland) {
    // The obelisk tab toggles the compass-framed world map with the party's island lit and its arrow on the island.
    createClassProfileHero(game);
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 0);
    auto quads = tapes.hudQuads();
    auto book = tapes.custom(openBook);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    for (int press = 0; press < 3; ++press) {
        game.pressGuiButton("MapBook_WorldMap");
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();

    EXPECT_EQ(book, tape(WINDOW_NULL, WINDOW_MAPS_BOOK, WINDOW_NULL));
    EXPECT_EQ(mapBookPages(quads, "irbgrnd"), "-lwlw-");
    for (const auto &frame : quads) {
        const auto layers = frame.filter([](const DrawnQuad &quad) {
            return quad.texture == "townport" || quad.texture == "tphell" || quad.texture == "wormap";
        });
        if (drawsTexture(frame, "townport")) {
            EXPECT_EQ(layers, tape(DrawnQuad{"townport", {151, 165}}, DrawnQuad{"tphell", {340, 289}}, DrawnQuad{"wormap", {129, 143}}));
        } else {
            EXPECT_TRUE(layers.empty());
        }
    }
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"mapdir8", {350, 296}, colorTable.Red}));
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"irt05b", {483, 192}}));
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"c_close_up", {555, 445}}));
    EXPECT_TRUE(quads.flatten().contains(DrawnQuad{"irt05r", {483, 192}})); // The button at rest on the local map.
    EXPECT_CONTAINS(sounds.flatten(), kMM8MapButton);

    engine->config->gameplay.FixMM8WorldMapFrame.setValue(false);
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    game.pressGuiButton("MapBook_WorldMap");
    game.tick();
    EXPECT_TRUE(quads.back().containsAll(DrawnQuad{"townport", {0, 0}}, DrawnQuad{"tphell", {460, 303}}, DrawnQuad{"mapdir8", {487, 324}, colorTable.Red}));
    EXPECT_FALSE(drawsTexture(quads.back(), "wormap"));
}

GAME_TEST(MM8BooksAndNotes, WorldMapMarksTheIslandADungeonOpensOnto) {
    // In a dungeon the world map lights the region that the dungeon's exit leads to, and puts the party's arrow there.
    createClassProfileHero(game);
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), Vec3f(-1752, 1402, 449), 0);
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    game.pressGuiButton("MapBook_WorldMap");
    game.tick();

    EXPECT_EQ(mapBookPages(quads, "irbgrnd"), "-lw");
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"tpelf", {264, 236}})); // Ravenshore's town.
    EXPECT_TRUE(everyWorldMapFrameDraws(quads, {"mapdir8", {273, 242}, colorTable.Red}));
    EXPECT_FALSE(quads.flatten().contains([](const DrawnQuad &quad) { return quad.texture.starts_with("tp") && quad.texture != "tpelf"; }));
}

GAME_TEST(MM8BooksAndNotes, RemovedLastNoteReopensItsSelectedCategoryEmpty) {
    createClassProfileHero(game);
    constexpr int note = 295;
    ASSERT_FALSE(pAutonoteTxt[note].pText.empty());
    const std::string removedText = pAutonoteTxt[note].pText;
    const AutonoteType category = pAutonoteTxt[note].eType;
    const auto tab = std::ranges::find(kNoteCategories, category);
    ASSERT_NE(tab, kNoteCategories.end());
    const size_t categoryIndex = tab - kNoteCategories.begin();
    const std::string title = localization->str(static_cast<LstrId>(741 + std::to_underlying(category)));
    // A declared single-note fixture; award and removal still use the title's actual EVT variable path.
    for (int index : pParty->autonoteIndices())
        pParty->setAutonote(index, false);
    const auto instruction = [](EvtOpcode opcode) {
        EvtInstruction result(opcode);
        result.data.variable_descr.type = VAR_AutoNotes;
        result.data.variable_descr.value = note;
        return result;
    };
    EvtInterpreter interpreter;
    ASSERT_EQ(interpreter.executeInstruction(instruction(EVENT_Add)).type, EVT_FLOW_NEXT);
    auto before = tapes.allGUIWindowsText();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick(2);
    game.pressGuiButton(kNoteTabs[categoryIndex]);
    game.tick(2);
    EXPECT_TRUE(before.back().contains(removedText));
    game.pressGuiButton("NotesBook_Close");
    game.tick(2);
    test.stopTaping();
    ASSERT_EQ(interpreter.executeInstruction(instruction(EVENT_Subtract)).type, EVT_FLOW_NEXT);
    ASSERT_FALSE(pParty->hasAutonote(note));

    auto text = before;
    auto drawn = tapes.drawnTexts();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick(2);
    const auto expectEmpty = [&] {
        ASSERT_EQ(openBook(), WINDOW_AUTONOTES_BOOK);
        EXPECT_EQ(autonoteBookDisplayType, category);
        EXPECT_TRUE(text.back().contains(title));
        EXPECT_FALSE(text.back().contains(removedText));
        EXPECT_FALSE(drawn.back().contains([](const DrawnText &entry) { return entry.position == Pointi(1, 0); }));
    };
    expectEmpty();
    game.pressGuiButton("NotesBook_PreviousPage");
    game.tick(4);
    expectEmpty();
    game.pressGuiButton("NotesBook_NextPage");
    game.tick(4);
    expectEmpty();
    game.pressGuiButton("NotesBook_Close");
    game.tick(2);
    EXPECT_EQ(openBook(), WINDOW_NULL);
    EXPECT_EQ(bookSounds(sounds), tape(kMM8OpenBook, kMM8CloseBook));
}

GAME_TEST(MM8BooksAndNotes, UnrepresentedHistoryTimeDoesNotCreateAPage) {
    createClassProfileHero(game);
    const Time tailTime = pParty->GetPlayingTime();
    ASSERT_TRUE(tailTime.isValid());
    ASSERT_EQ(pParty->PartyTimes.HistoryEventTimes.size(), pHistoryTable->historyLines.size());
    game.runGameRoutine([&] {
        pParty->PartyTimes.HistoryEventTimes.fill(Time());
        pParty->PartyTimes.HistoryEventTimes.back() = tailTime;
    });
    auto drawn = tapes.drawnTexts();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick(2);
    for (std::string_view button : {"HistoryBook_PreviousPage", "HistoryBook_NextPage"}) {
        ASSERT_EQ(openBook(), WINDOW_JOURNAL_BOOK);
        EXPECT_FALSE(drawn.back().contains([](const DrawnText &entry) { return entry.position == Pointi(1, 0); }));
        game.pressGuiButton(button);
        game.tick(4);
    }
    EXPECT_FALSE(drawn.back().contains([](const DrawnText &entry) { return entry.position == Pointi(1, 0); }));
    game.pressGuiButton("HistoryBook_Close");
    game.tick(2);
    EXPECT_EQ(openBook(), WINDOW_NULL);
    EXPECT_EQ(pParty->PartyTimes.HistoryEventTimes.back(), tailTime);
    EXPECT_EQ(bookSounds(sounds), tape(kMM8OpenBook, kMM8CloseBook));
}

GAME_TEST(MM8BooksAndNotes, NativeHistoryUsesFirstMemberNameAndFacePronouns) {
    createClassProfileHero(game);
    ASSERT_FALSE(pHistoryTable->historyLines[1].pText.empty());
    const Character starter = pParty->pCharacters.front();
    struct Fixture {
        std::vector<size_t> members;
        uint8_t face;
        const char *possessive;
        const char *subject;
        const char *object;
    };
    // Native portrait 0 is male and 1 female. Voice and cached sex intentionally disagree with the current face.
    const std::array<Fixture, 3> fixtures = {{
        {{0}, 0, "his", "he", "him"},
        {{0, 2, 3, 4, 5}, 1, "her", "she", "her"},
        {{7, 2}, 0, "his", "he", "him"}
    }};
    auto text = tapes.allGUIWindowsText();
    auto drawn = tapes.drawnTexts();
    for (const Fixture &fixture : fixtures) {
        SCOPED_TRACE(fixture.members.size());
        for (size_t roster : fixture.members) {
            pParty->pCharacters.rosterAt(roster) = starter;
            pParty->pCharacters.rosterAt(roster).name = fmt::format("HistoryRoster{}", roster);
        }
        pParty->pCharacters.setActiveRosterIds(fixture.members);
        pParty->setActiveCharacterIndex(static_cast<int>(fixture.members.size()) - 1);
        Character &first = pParty->pCharacters.front();
        first.uCurrentFace = fixture.face;
        first.uVoiceID = 1 - fixture.face;
        first.uSex = fixture.face ? SEX_MALE : SEX_FEMALE;
        for (size_t slot = 0; slot < fixture.members.size(); ++slot)
            GameUI_ReloadPlayerPortraits(static_cast<int>(slot), pParty->pCharacters[slot].uCurrentFace);
        pParty->PartyTimes.HistoryEventTimes.fill(Time());
        pParty->PartyTimes.HistoryEventTimes[0] = pParty->GetPlayingTime();
        const std::string title = pHistoryTable->historyLines[1].pPageTitle;
        std::string expected = pHistoryTable->historyLines[1].pText;
        expected = replaceAll(expected, "%31", first.name);
        expected = replaceAll(expected, "%32", fixture.possessive);
        expected = replaceAll(expected, "%33", fixture.subject);
        expected = replaceAll(expected, "%34", fixture.object);
        EXPECT_EQ(BuildDialogueString(pHistoryTable->historyLines[1].pText, static_cast<int>(fixture.members.size()) - 1,
                                     nullptr, nullptr, HOUSE_INVALID, SHOP_SCREEN_INVALID, nullptr), expected);
        EXPECT_EQ(BuildDialogueString("%31|%32|%33|%34", 0, nullptr, nullptr, HOUSE_INVALID, SHOP_SCREEN_INVALID, nullptr),
                  fmt::format("{}|{}|{}|{}", first.name, fixture.possessive, fixture.subject, fixture.object));
        EXPECT_EQ(BuildDialogueString("%35%31%32%33%34%99", static_cast<int>(fixture.members.size()) - 1,
                                     nullptr, nullptr, HOUSE_INVALID, SHOP_SCREEN_INVALID, nullptr),
                  fmt::format("35{}{}{}{}99", first.name, fixture.possessive, fixture.subject, fixture.object));
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_T);
        game.tick(2);
        ASSERT_EQ(openBook(), WINDOW_JOURNAL_BOOK);
        EXPECT_TRUE(text.back().contains(title));
        EXPECT_TRUE(drawn.back().contains([&](const DrawnText &entry) {
            return entry.position == Pointi(1, 0) && entry.text.find(first.name) != std::string::npos;
        }));
        for (const DrawnText &entry : drawn.back())
            if (entry.position == Pointi(1, 0))
                for (std::string_view token : {"%31", "%32", "%33", "%34"})
                    EXPECT_EQ(entry.text.find(token), std::string::npos);
        game.pressGuiButton("HistoryBook_Close");
        game.tick(2);
        test.stopTaping();
    }
}

GAME_TEST(MM8BooksAndNotes, UnknownNumericTokensPreserveDigitsAndFollowingText) {
    createClassProfileHero(game);
    const Character starter = pParty->pCharacters.front();
    pParty->pCharacters.rosterAt(0).name = "Token";
    pParty->pCharacters.rosterAt(0).uCurrentFace = 0; // Native male face; cached sex deliberately disagrees.
    pParty->pCharacters.rosterAt(0).uSex = SEX_FEMALE;
    pParty->pCharacters.rosterAt(7) = starter;
    pParty->pCharacters.rosterAt(7).name = "SelectedCaller";
    const std::array<size_t, 2> members = {0, 7};
    pParty->pCharacters.setActiveRosterIds(members);
    pParty->setActiveCharacterIndex(1);
    const auto format = [](std::string_view input) {
        return BuildDialogueString(input, 1, nullptr, nullptr, HOUSE_INVALID, SHOP_SCREEN_INVALID, nullptr);
    };
    int unknownCodes = 0;
    for (int code = 0; code <= 99; ++code) {
        if (code != 0 && !(code >= 35 && code <= 50) && !(code >= 71 && code <= 99))
            continue;
        SCOPED_TRACE(code);
        ++unknownCodes;
        const std::string token = fmt::format("%{:02}", code);
        const std::string digits = std::to_string(code); // Independent native numeric-value oracle, including00 ->0.
        EXPECT_EQ(format(token), digits);
        EXPECT_EQ(format("begin" + token + "XYtail"), "begin" + digits + "XYtail");
        EXPECT_EQ(format(token + "123"), digits + "123");
        EXPECT_EQ(format(token + "07"), digits + "07");
        EXPECT_EQ(format(token + "%99"), digits + "99");
        EXPECT_EQ(format("%00" + token), "0" + digits);
        EXPECT_EQ(format(token + "%31%32%33%34"), digits + "Tokenhishehim");
        EXPECT_EQ(format("%31%32%33%34" + token), "Tokenhishehim" + digits);
    }
    EXPECT_EQ(unknownCodes, 46);
}

GAME_TEST(MM8BooksAndNotes, HistoryBookFormatsAnExplicitUnknownNumericFixture) {
    createClassProfileHero(game);
    pParty->pCharacters.front().name = "Token";
    pParty->pCharacters.front().uCurrentFace = 0;
    pParty->pCharacters.front().uSex = SEX_FEMALE;
    // Synthetic formatter fixture: this does not claim owned history contains unknown numeric tokens.
    ScopedRollback<std::string> textFixture(&pHistoryTable->historyLines[1].pText,
                                           "%35X %00Y %99 %31 %32 %33 %34");
    pParty->PartyTimes.HistoryEventTimes.fill(Time());
    ASSERT_TRUE(pParty->GetPlayingTime().isValid());
    pParty->PartyTimes.HistoryEventTimes[0] = pParty->GetPlayingTime();
    auto drawn = tapes.drawnTexts();
    auto book = tapes.custom(openBook);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick(2);
    ASSERT_EQ(openBook(), WINDOW_JOURNAL_BOOK);
    EXPECT_TRUE(drawn.back().contains([](const DrawnText &entry) {
        return entry.position == Pointi(1, 0) && entry.text == "35X 0Y 99 Token his he him";
    }));
    if (const char *stem = std::getenv("MM8_NUMERIC_DIALOGUE_CAPTURE_STEM")) {
        // Opt-in progress image of this declared synthetic fixture, not shipped authored history text.
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
        const std::string path = fmt::format("{}-history-numeric.png", stem);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        test.stopTaping(); // The explicit unswapped redraw must not enter the ordinary frame tapes.
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
        test.startTaping();
    }
    game.pressGuiButton("HistoryBook_Close");
    game.tick(2);
    EXPECT_EQ(openBook(), WINDOW_NULL);
    EXPECT_EQ(book, tape(WINDOW_NULL, WINDOW_JOURNAL_BOOK, WINDOW_NULL));
    EXPECT_EQ(bookSounds(sounds), tape(kMM8OpenBook, kMM8CloseBook));
}

GAME_TEST(MM8BooksAndNotes, DISABLED_CaptureNativeBooks) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_BOOK_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto capture = [&](std::string_view name) {
        const std::string path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    };
    createClassProfileHero(game);
    // Explicit note/history fixtures, matching the regular provider tests. All navigation remains actual input.
    game.runGameRoutine([] {
        for (AutonoteType type : kNoteCategories)
            grantNotesOfCategory(type, 1);
        for (size_t i = 0; i + 1 < pHistoryTable->historyLines.size(); ++i)
            if (!pHistoryTable->historyLines[i + 1].pText.empty())
                pParty->PartyTimes.HistoryEventTimes[i] = pParty->GetPlayingTime();
    });
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick();
    constexpr std::array<std::string_view, 6> names = {"notes-potion", "notes-fountain", "notes-obelisk", "notes-seer", "notes-misc", "notes-instructors"};
    for (size_t i = 0; i < kNoteTabs.size(); ++i) {
        game.pressGuiButton(kNoteTabs[i]);
        game.tick();
        ASSERT_EQ(openBook(), WINDOW_AUTONOTES_BOOK);
        game.moveMouse({620, 460});
        game.tick();
        capture(names[i]);
    }
    game.pressGuiButton("NotesBook_Close");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick();
    ASSERT_EQ(openBook(), WINDOW_JOURNAL_BOOK);
    capture("history-first");
    game.pressGuiButton("HistoryBook_NextPage");
    game.tick();
    ASSERT_EQ(openBook(), WINDOW_JOURNAL_BOOK);
    capture("history-next");
    game.pressGuiButton("HistoryBook_Close");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(openBook(), WINDOW_MAPS_BOOK);
    for (int i = 0; i < 3; ++i) {
        game.pressGuiButton("MapBook_ZoomOut");
        game.tick();
    }
    ASSERT_EQ(viewparams->uMapBookMapZoom, 384u);
    game.moveMouse({620, 460});
    game.tick();
    capture("map-outdoor-wide");
    for (int i = 0; i < 2; ++i) {
        game.pressGuiButton("MapBook_ZoomIn");
        game.tick();
    }
    ASSERT_EQ(viewparams->uMapBookMapZoom, 1536u);
    game.moveMouse({620, 460});
    game.tick();
    capture("map-outdoor-zoomed");
    game.hoverGuiButton("MapBook_North");
    game.tick();
    capture("map-north-hover");
    game.pressButton(BUTTON_LEFT);
    game.tick();
    capture("map-north-pressed");
    game.releaseButton(BUTTON_LEFT);
    game.tick();
    for (int i = 0; i < 2; ++i) {
        game.pressGuiButton("MapBook_ZoomOut");
        game.tick();
    }
    ASSERT_EQ(viewparams->uMapBookMapZoom, 384u);
    const auto building = mapBookBuilding(true);
    ASSERT_TRUE(building);
    game.pressButton(BUTTON_RIGHT, building->point);
    game.tick();
    capture("map-building-hint");
    game.releaseButton(BUTTON_RIGHT, building->point);
    game.tick();
    game.pressGuiButton("MapBook_WorldMap");
    game.tick();
    game.moveMouse({620, 460});
    game.tick();
    capture("map-world");
    game.pressGuiButton("MapBook_Close");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8BooksAndNotes, DISABLED_CaptureFramedWorldMap) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_WORLD_MAP_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));

    createClassProfileHero(game);
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    game.pressGuiButton("MapBook_WorldMap");
    game.tick();
    game.moveMouse({620, 460});
    game.tick();
    ASSERT_TRUE(quads.back().containsAll(DrawnQuad{"townport", {151, 165}}, DrawnQuad{"wormap", {129, 143}}));
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}

GAME_TEST(MM8BooksAndNotes, CloseHoverDoesNotPaintTheWorldStatusOverThePage) {
    createClassProfileHero(game);
    auto text = tapes.allGUIWindowsText();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick(2);
    ASSERT_EQ(openBook(), WINDOW_AUTONOTES_BOOK);
    game.hoverGuiButton("NotesBook_Close");
    game.tick(2);
    const std::string hover = localization->str(LSTR_EXIT_DIALOGUE);
    EXPECT_EQ(engine->_statusBar->get(), hover);
    EXPECT_MISSES(text.back(), hover);
    game.pressGuiButton("NotesBook_Close");
    game.tick(2);
    EXPECT_EQ(openBook(), WINDOW_NULL);
}

GAME_TEST(MM8BooksAndNotes, RightClickNamesTheNoteTabsAndTheCloseButtons) {
    // A held right click on a notes category tab or on a book's close button showed nothing, where MM8 names the button
    // in a box at the top of the page. The page tabs have no name and show nothing.
    createClassProfileHero(game);
    auto titles = tapes.titleLines();
    auto boxes = tapes.messageBoxes();
    auto book = tapes.custom(openBook);
    test.startTaping();
    const auto holdRightClick = [&](std::string_view id) {
        const auto button = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, id, &GUIButton::id);
        ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end()) << id;
        const Pointi point = (*button)->rect.center();
        game.pressButton(BUTTON_RIGHT, point);
        game.tick();
        game.releaseButton(BUTTON_RIGHT, point);
        game.tick();
    };
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick();
    for (std::string_view tab : kNoteTabs)
        holdRightClick(tab);
    holdRightClick("NotesBook_NextPage");
    holdRightClick("NotesBook_Close");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    holdRightClick("QuestBook_Close");

    const int nameY = 52 + assets->pFontCreate->GetHeight(); // The box's top is at 40, its name 12 pixels and a create.fnt line below.
    const auto named = titles.map([nameY](const AccessibleVector<DrawnLine> &frame) {
        std::string name;
        for (const DrawnLine &line : frame)
            if (line.position.y == nameY && line.color == colorTable.White)
                name += line.text;
        return name;
    }).unique();
    AccessibleVector<std::string> expected = {""};
    for (int i = 0; i < 6; ++i)
        expected.insert(expected.end(), {localization->str(static_cast<LstrId>(741 + i)), ""}); // MM8's global.txt names the categories from 741.
    for (int i = 0; i < 2; ++i)
        expected.insert(expected.end(), {localization->str(LSTR_EXIT_DIALOGUE), ""});
    EXPECT_EQ(named, expected);
    EXPECT_EQ(boxes.flatten().count(""), 8u);
    EXPECT_EQ(book, tape(WINDOW_AUTONOTES_BOOK, WINDOW_NULL, WINDOW_QUEST_BOOK));
}
