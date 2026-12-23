#include <memory>
#include <string>
#include <string_view>

#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Tables/HistoryTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/Books/JournalBook.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/AcceptanceRed.h"

GraphicsImage *ui_book_journal_background = nullptr;

/**
 * @return                              The frame MM8-Rel.exe lays history text out in, cut to whole lines, 0x4CF10C.
 */
static Recti mm8HistoryFrame() {
    const int lineHeight = assets->pFontBookOnlyShadow->GetHeight() - 3;
    return Recti(90, 90, 360, 300 / lineHeight * lineHeight);
}

/**
 * @param text                          Formatted MM8 history entry.
 * @param pageSize                      Native history text frame size.
 * @param page                          Zero-based page within this entry.
 * @return                              Wrapped text after complete preceding native pages, without their separator.
 */
static std::string mm8HistoryPageText(std::string_view text, Sizei pageSize, int page) {
    GUIFont *font = assets->pFontBookOnlyShadow.get();
    if (acceptanceRed("history") && page > 0)
        return font->GetPageText(text, pageSize, 1, page);
    const std::string wrapped = font->WrapText(text, pageSize.w, 1);
    const int precedingLines = page * (pageSize.h / (font->GetHeight() - 3));
    size_t start = 0;
    for (int line = 0; line < precedingLines; ++line) {
        const size_t newline = wrapped.find('\n', start);
        if (newline == std::string::npos)
            return {};
        start = newline + 1;
    }
    return wrapped.substr(start);
}

GUIWindow_JournalBook::GUIWindow_JournalBook() {
    eWindowType = WINDOW_JOURNAL_BOOK;
    initializeMM8BookTabs();

    pChildBooksOverlay = std::make_unique<GUIWindow_BooksButtonOverlay>(Pointi{600, 361}, Sizei{0, 0}, pBtn_History);
    bFlashHistoryBook = false;

    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    if (isMM8) {
        ui_book_journal_background = assets->getIcon("irbgrnd");
        _mm8Header = assets->getIcon("irb-3"); // 0x4CF025

        ui_book_button1_on = assets->getIcon("irt01r");
        ui_book_button2_on = assets->getIcon("irt02r");
        ui_book_button1_off = assets->getIcon("irt01b");
        ui_book_button2_off = assets->getIcon("irt02b");

        pBtn_Book_1 = CreateButton("HistoryBook_PreviousPage", {483, 39}, ui_book_button1_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_PREV_PAGE), INPUT_ACTION_DIALOG_LEFT,
                                   localization->str(LSTR_SCROLL_UP), {ui_book_button1_on}); // 0x4CF082
        pBtn_Book_2 = CreateButton("HistoryBook_NextPage", {483, 91}, ui_book_button2_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NEXT_PAGE), INPUT_ACTION_DIALOG_RIGHT,
                                   localization->str(LSTR_SCROLL_DOWN), {ui_book_button2_on}); // 0x4CF0E7
        vButtons.front()->id = "HistoryBook_Close";
        vButtons.front()->rect = Recti(Pointi(555, 445), assets->getLocalizedIcon("c_close_up")->size()); // 0x4CE85B
    } else {
        ui_book_journal_background = assets->getIcon("sbplayrnot");

        ui_book_button1_on = assets->getIcon("tab-an-6b");
        ui_book_button2_on = assets->getIcon("tab-an-7b");
        ui_book_button1_off = assets->getIcon("tab-an-6a");
        ui_book_button2_off = assets->getIcon("tab-an-7a");

        pBtn_Book_1 = CreateButton(pViewport.topLeft() + Pointi(398, 1), ui_book_button1_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_PREV_PAGE), INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_UP), {ui_book_button1_on});
        pBtn_Book_2 = CreateButton(pViewport.topLeft() + Pointi(398, 38), ui_book_button2_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NEXT_PAGE), INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_DOWN), {ui_book_button2_on});
    }

    Recti journal_window(48, 70, 360, 264);
    journal_window.h = (assets->pFontBookOnlyShadow->GetHeight() - 3) * 264 / assets->pFontBookOnlyShadow->GetHeight() - 3;
    if (isMM8)
        journal_window = mm8HistoryFrame();

    // The physical time bank has an unrepresented tail; preserve it without inventing a catalog row.
    for (size_t i = 0; i < pParty->PartyTimes.HistoryEventTimes.size() && i + 1 < pHistoryTable->historyLines.size(); ++i) {
        if (pParty->PartyTimes.HistoryEventTimes[i].isValid()) {
            if (!pHistoryTable->historyLines[i + 1].pText.empty()) {
                NPCData dummyNpc;
                std::string str = BuildDialogueString(pHistoryTable->historyLines[i + 1].pText, 0, &dummyNpc, 0, HOUSE_INVALID, SHOP_SCREEN_INVALID, &pParty->PartyTimes.HistoryEventTimes[i]);
                int pTextHeight = assets->pFontBookOnlyShadow->CalcTextHeight(str, journal_window.w, 1);
                const int overflow = pTextHeight - (isMM8 ? 3 : assets->pFontBookOnlyShadow->GetHeight() - 3); // MM8's is at 0x4CF1C4.
                int pages = (overflow / (signed int)journal_window.h) + 1;
                for (int j = 0; j < pages; ++j) {
                    _journalIdx.push_back(i + 1);
                    _journalEntryPage.push_back(j);
                }
            }
        }
    }
}

void GUIWindow_JournalBook::Update() {
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    if (isMM8) {
        render->DrawQuad2D(ui_book_journal_background, {0, 0});
        render->DrawQuad2D(_mm8Header, {0, 0}); // 0x4CE4C6
        render->DrawQuad2D(isButtonPressed(BOOK_PREV_PAGE) ? ui_book_button1_off : ui_book_button1_on, {483, 39});
        render->DrawQuad2D(isButtonPressed(BOOK_NEXT_PAGE) ? ui_book_button2_off : ui_book_button2_on, {483, 91});
        render->DrawQuad2D(assets->getLocalizedIcon("c_close_up"), {555, 445});
        drawMM8BookTabs();
    } else {
        drawExitButton();

        render->DrawQuad2D(ui_book_journal_background, pViewport.topLeft());
        if ((_bookButtonClicked && _bookButtonAction == BOOK_PREV_PAGE) || !_currentIdx) {
            render->DrawQuad2D(ui_book_button1_off, pViewport.topLeft() + Pointi(407, 2));
        } else {
            render->DrawQuad2D(ui_book_button1_on, pViewport.topLeft() + Pointi(398, 1));
        }

        if ((_bookButtonClicked && _bookButtonAction == BOOK_NEXT_PAGE) || (_currentIdx + 1) >= _journalIdx.size()) {
            render->DrawQuad2D(ui_book_button2_off, pViewport.topLeft() + Pointi(407, 38));
        } else {
            render->DrawQuad2D(ui_book_button2_on, pViewport.topLeft() + Pointi(398, 38));
        }
    }

    if (_journalIdx.size() && !_journalEntryPage[_currentIdx]) {  // for title
        const std::string &title = pHistoryTable->historyLines[_journalIdx[_currentIdx]].pPageTitle;
        if (!title.empty()) {
            if (isMM8) {
                DrawTitleText(assets->pFontBookTitle.get(), 0, 55, colorTable.Black, title, 3, Recti(80, 0, 400, 480)); // 0x4CFBDD
            } else {
                DrawTitleText(assets->pFontBookTitle.get(), 0, 22, ui_book_journal_title_color, title, 3, pViewport);
            }
        }
    }

    // for other text
    Recti journal_window = isMM8 ? mm8HistoryFrame() : Recti(48, 70, 360, 264);

    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES && _bookButtonAction == BOOK_NEXT_PAGE && (_currentIdx + 1) < _journalIdx.size()) {
        pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_BOOK);
        _currentIdx++;
    }
    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES && _bookButtonAction == BOOK_PREV_PAGE && _currentIdx) {
        pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_BOOK);
        _currentIdx--;
    }

    if (_bookButtonClicked)
        _bookButtonClicked--;

    if (_journalIdx.size()) {
        NPCData dummyNpc;
        std::string str = BuildDialogueString(pHistoryTable->historyLines[_journalIdx[_currentIdx]].pText, 0, &dummyNpc, 0, HOUSE_INVALID,
                                              SHOP_SCREEN_INVALID, &pParty->PartyTimes.HistoryEventTimes[_journalIdx[_currentIdx] - 1]);
        std::string pStringOnPage = isMM8 ? mm8HistoryPageText(str, journal_window.size(), _journalEntryPage[_currentIdx]) :
            assets->pFontBookOnlyShadow->GetPageText(str, journal_window.size(), 1, _journalEntryPage[_currentIdx]);
        DrawText(assets->pFontBookOnlyShadow.get(), {1, 0}, ui_book_journal_text_color, pStringOnPage, journal_window,
                                journal_window.y + journal_window.h, ui_book_journal_text_shadow);
    }
}
