#include <memory>
#include <bit>
#include <string>
#include "Arcomage/Arcomage.h"
#include "Utility/String/Format.h"

#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/mm7_data.h"

#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/Houses/MM6Arcomage.h"
#include "GUI/UI/Books/MM6BookLayout.h"
#include "GUI/UI/Books/QuestBook.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/AcceptanceRed.h"

GraphicsImage *ui_book_quests_background = nullptr;

GUIWindow_QuestBook::GUIWindow_QuestBook() {
    this->eWindowType = WINDOW_QUEST_BOOK;
    initializeMM8BookTabs();

    pChildBooksOverlay = std::make_unique<GUIWindow_BooksButtonOverlay>(Pointi{493, 355}, Sizei{0, 0}, pBtn_Quests);
    bFlashQuestBook = false;

    if (engine->gameTitle() == GameTitle::MM6) {
        ui_book_quests_background = assets->getIcon("quest_bg");
        ui_book_quest_div_bar = assets->getIcon("divbar");

        ui_book_button1_on = assets->getIcon("tab--on");
        ui_book_button2_on = assets->getIcon("tab+on");
        ui_book_button1_off = assets->getIcon("tab--off");
        ui_book_button2_off = assets->getIcon("tab+off");

        pBtn_Book_1 = createMM6Tab(mm6::books::kPrevPageTabY, BOOK_PREV_PAGE, INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_UP), ui_book_button1_on);
        pBtn_Book_2 = createMM6Tab(mm6::books::kNextPageTabY, BOOK_NEXT_PAGE, INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_DOWN), ui_book_button2_on);
    } else if (engine->gameTitle() == GameTitle::MM8) {
        ui_book_quests_background = assets->getIcon("irbgrnd");
        _mm8Header = assets->getIcon("irb-2");
        ui_book_quest_div_bar = assets->getIcon("divbar");
        ui_book_button1_on = assets->getIcon("irt01r");
        ui_book_button2_on = assets->getIcon("irt02r");
        ui_book_button1_off = assets->getIcon("irt01b");
        ui_book_button2_off = assets->getIcon("irt02b");

        // MM8-Rel.exe's native scroll, page tabs and localized close button.
        pBtn_Book_1 = CreateButton("QuestBook_PreviousPage", {483, 39}, ui_book_button1_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_PREV_PAGE), INPUT_ACTION_DIALOG_LEFT,
                                   localization->str(LSTR_SCROLL_UP), {ui_book_button1_on});
        pBtn_Book_2 = CreateButton("QuestBook_NextPage", {483, 91}, ui_book_button2_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NEXT_PAGE), INPUT_ACTION_DIALOG_RIGHT,
                                   localization->str(LSTR_SCROLL_DOWN), {ui_book_button2_on});
        // Move the inherited exit hit box instead of leaving an invisible second exit over the page.
        vButtons.front()->id = "QuestBook_Close";
        vButtons.front()->rect = Recti(Pointi(555, 445), assets->getLocalizedIcon("c_close_up")->size());
    } else {
        ui_book_quests_background = assets->getIcon("sbquiknot");
        ui_book_quest_div_bar = assets->getIcon("divbar");

        ui_book_button1_on = assets->getIcon("tab-an-6b");
        ui_book_button2_on = assets->getIcon("tab-an-7b");
        ui_book_button1_off = assets->getIcon("tab-an-6a");
        ui_book_button2_off = assets->getIcon("tab-an-7a");

        pBtn_Book_1 = CreateButton(pViewport.topLeft() + Pointi(398, 1), ui_book_button1_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_PREV_PAGE), INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_UP), {ui_book_button1_on});
        pBtn_Book_2 = CreateButton(pViewport.topLeft() + Pointi(398, 38), ui_book_button2_on->size(), BUTTON_TYPE_NORMAL, 0,
                                   UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NEXT_PAGE), INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_DOWN), {ui_book_button2_on});
    }

    if (engine->gameTitle() == GameTitle::MM6 && !pParty->magisterRingClaimed)
        _activeQuests.push_back(fmt::format("Win Arcomage at all 21 taverns ({} / 21). Claim the Magister's Ring from the championship chest "
            "at A Lonely Knight in New Sorpigal. Ask any barkeep for the remaining taverns.", std::popcount(pParty->mm6ArcomageWins)));

    for (const std::string &entry : arcomageChampionshipJournalEntries())
        _activeQuests.push_back(entry);

    for (auto i : pQuestTable.indices()) {
        if (pParty->_questBits[i] && !pQuestTable[i].empty()) {
            _activeQuests.push_back(pQuestTable[i]);
        }
    }
}

void GUIWindow_QuestBook::Update() {
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    if (!isMM8)
        drawExitButton();

    int pTextHeight;
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    if (isMM6) {
        render->DrawQuad2D(ui_book_quests_background, mm6::books::kPagePosition);
        drawMM6Tab(mm6::books::kPrevPageTabY, ui_book_button1_on, ui_book_button1_off, isButtonPressed(BOOK_PREV_PAGE) || !_startingQuestIdx);
        drawMM6Tab(mm6::books::kNextPageTabY, ui_book_button2_on, ui_book_button2_off,
                   isButtonPressed(BOOK_NEXT_PAGE) || (_startingQuestIdx + _currentPageQuests) >= _activeQuests.size());
    } else if (isMM8) {
        render->DrawQuad2D(ui_book_quests_background, {0, 0});
        render->DrawQuad2D(_mm8Header, {0, 0});
        render->DrawQuad2D(isButtonPressed(BOOK_PREV_PAGE) || !_startingQuestIdx ? ui_book_button1_off : ui_book_button1_on, {483, 39});
        render->DrawQuad2D(isButtonPressed(BOOK_NEXT_PAGE) || (_startingQuestIdx + _currentPageQuests) >= _activeQuests.size() ?
            ui_book_button2_off : ui_book_button2_on, {483, 91});
        render->DrawQuad2D(assets->getLocalizedIcon("c_close_up"), {555, 445});
        drawMM8BookTabs();
    } else {
        render->DrawQuad2D(ui_book_quests_background, pViewport.topLeft());

        if ((_bookButtonClicked && _bookButtonAction == BOOK_PREV_PAGE) || !_startingQuestIdx) {
            render->DrawQuad2D(ui_book_button1_off, pViewport.topLeft() + Pointi(407, 2));
        } else {
            render->DrawQuad2D(ui_book_button1_on, pViewport.topLeft() + Pointi(398, 1));
        }

        if ((_bookButtonClicked && _bookButtonAction == BOOK_NEXT_PAGE) || (_startingQuestIdx + _currentPageQuests) >= _activeQuests.size()) {
            render->DrawQuad2D(ui_book_button2_off, pViewport.topLeft() + Pointi(407, 38));
        } else {
            render->DrawQuad2D(ui_book_button2_on, pViewport.topLeft() + Pointi(398, 38));
        }
    }

    if (isMM8) {
        DrawText(assets->pFontBookTitle.get(), {175, acceptanceRed("quest") ? 22 : 60}, colorTable.Black, localization->str(LSTR_CURRENT_QUESTS), Recti(0, 0, 640, 480));
    } else {
        DrawTitleText(assets->pFontBookTitle.get(), 0, 22, ui_book_quests_title_color,
            localization->str(LSTR_CURRENT_QUESTS), 3, isMM6 ? mm6::books::kTitleFrame : pViewport);
    }
    Recti questbook_window = isMM8 ? Recti(90, 90, 360, 300) : Recti(48, 70, 360, 264);

    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES && _bookButtonAction == BOOK_NEXT_PAGE && (_startingQuestIdx + _currentPageQuests) < _activeQuests.size()) {
        pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_BOOK);
        _startingQuestIdx += _currentPageQuests;
        _questsPerPage[_currentPage] = _currentPageQuests;
        _currentPage++;
    }

    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES && _bookButtonAction == BOOK_PREV_PAGE && _startingQuestIdx) {
        pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_BOOK);
        _currentPage--;
        _startingQuestIdx -= _questsPerPage[_currentPage];
    }

    if (_bookButtonClicked)
        _bookButtonClicked--;

    _currentPageQuests = 0;

    for (int i = _startingQuestIdx; i < _activeQuests.size(); ++i) {
        _currentPageQuests++;

        DrawText(assets->pFontBookOnlyShadow.get(), {1, 0}, ui_book_quests_text_color, _activeQuests[i], questbook_window);
        pTextHeight = assets->pFontBookOnlyShadow->CalcTextHeight(_activeQuests[i], questbook_window.w, 1);
        if ((questbook_window.y + pTextHeight) > questbook_window.h) {
            break;
        }

        render->DrawQuad2D(ui_book_quest_div_bar, {isMM8 ? 150 : 100, (questbook_window.y + pTextHeight) + 12});
        questbook_window.y = (questbook_window.y + pTextHeight) + 24;
    }
}
