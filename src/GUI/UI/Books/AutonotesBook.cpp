#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Application/GameConfig.h"

#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/Books/AutonotesBook.h"
#include "GUI/UI/Books/MM6BookLayout.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/AcceptanceRed.h"

GraphicsImage *ui_book_autonotes_background = nullptr;

AutonoteType autonoteBookDisplayType;

struct MM6AutonoteTab {
    int y;
    BookButtonAction action;
    AutonoteType type;
    GraphicsImage *onArt;
    GraphicsImage *offArt;
};

/**
 * MM6.exe sorts autonotes into tabs with its own table, which mostly follows the autonote.txt types.
 *
 * @param note                          Autonote id.
 * @return                              The MM6 autonotes tab that lists the note, or nothing if MM6 lists it in no tab.
 */
static std::optional<AutonoteType> mm6AutonoteCategory(int note) {
    auto in = [note](int first, int last) { return note >= first && note <= last; };
    if (in(1, 3) || note == 9 || in(11, 14) || in(17, 53) || in(94, 96))
        return AUTONOTE_STAT_HINT;
    if (in(54, 78))
        return AUTONOTE_POTION_RECIPE;
    if (in(79, 93))
        return AUTONOTE_OBELISK;
    if (in(108, 116))
        return AUTONOTE_SEER;
    if (in(97, 107) || in(117, 128))
        return AUTONOTE_MISC;
    return std::nullopt;
}

/**
 * A tab of MM8-Rel.exe's notes section. It shows `up` at rest and `down` while it is pressed.
 */
struct MM8NoteTab {
    std::string_view id;
    std::string_view up;
    std::string_view down;
    Pointi position;
    BookButtonAction action;
    InputAction inputAction;
    LstrId label;
    std::optional<AutonoteType> category;
};

static constexpr std::array<MM8NoteTab, 8> mm8NoteTabs = {{
    {"NotesBook_PreviousPage", "irt01r", "irt01b", {483, 39}, BOOK_PREV_PAGE, INPUT_ACTION_DIALOG_LEFT, LSTR_SCROLL_UP, std::nullopt}, // 0x4CF2C7
    {"NotesBook_NextPage", "irt02r", "irt02b", {483, 91}, BOOK_NEXT_PAGE, INPUT_ACTION_DIALOG_RIGHT, LSTR_SCROLL_DOWN, std::nullopt}, // 0x4CF32F
    {"NotesBook_Potion", "irt03r", "irt03b", {483, 143}, BOOK_NOTES_POTION, INPUT_ACTION_INVALID, LSTR_POTION_NOTES, AUTONOTE_POTION_RECIPE}, // 0x4CF394
    {"NotesBook_Fountain", "irt04r", "irt04b", {483, 192}, BOOK_NOTES_FOUNTAIN, INPUT_ACTION_INVALID, LSTR_FOUNTAIN_NOTES, AUTONOTE_STAT_HINT}, // 0x4CF3F9
    {"NotesBook_Obelisk", "irt05r", "irt05b", {484, 241}, BOOK_NOTES_OBELISK, INPUT_ACTION_INVALID, LSTR_OBELISK_NOTES, AUTONOTE_OBELISK}, // 0x4CF45E
    {"NotesBook_Seer", "irt06r", "irt06b", {484, 291}, BOOK_NOTES_SEER, INPUT_ACTION_INVALID, LSTR_SEER_NOTES, AUTONOTE_SEER}, // 0x4CF4C3
    {"NotesBook_Misc", "irt07r", "irt07b", {483, 343}, BOOK_NOTES_MISC, INPUT_ACTION_INVALID, LSTR_MISCELLANEOUS_NOTES, AUTONOTE_MISC}, // 0x4CF528
    {"NotesBook_Instructors", "irt08r", "irt08b", {482, 391}, BOOK_NOTES_INSTRUCTORS, INPUT_ACTION_INVALID, LSTR_INSTRUCTORS, AUTONOTE_TEACHER}, // 0x4CF58A
}};

/**
 * @param type                          Notes category.
 * @return                              MM8's own name for the category, which titles its page.
 */
static LstrId mm8NotesTitle(AutonoteType type) {
    return static_cast<LstrId>(741 + std::to_underlying(type)); // MM8's global.txt lists the six names in AutonoteType order, 0x4CF6DD.
}

void GUIWindow_AutonotesBook::recalculateCurrentNotesTypePages() {
    _startingNotesIdx = 0;
    _currentPage = 0;
    _currentPageNotes = 0;
    _activeNotesIdx.clear();
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    for (int i : pParty->autonoteIndices()) {
        const std::optional<AutonoteType> type = isMM6 ? mm6AutonoteCategory(i) : pAutonoteTxt[i].eType;
        if (pParty->hasAutonote(i) && autonoteBookDisplayType == type && !pAutonoteTxt[i].pText.empty())
            _activeNotesIdx.push_back(i);
    }
}

GUIWindow_AutonotesBook::GUIWindow_AutonotesBook() : GUIWindow_Book() {
    this->eWindowType = WINDOW_AUTONOTES_BOOK;
    initializeMM8BookTabs();

    pChildBooksOverlay = std::make_unique<GUIWindow_BooksButtonOverlay>(Pointi{527, 353}, Sizei{0, 0}, pBtn_Autonotes);
    bFlashAutonotesBook = false;

    if (engine->gameTitle() == GameTitle::MM6) {
        ui_book_autonotes_background = assets->getIcon("note_bg");
        ui_book_quest_div_bar = assets->getIcon("divbar");

        ui_book_button1_on = assets->getIcon("tab--on");
        ui_book_button2_on = assets->getIcon("tab+on");
        ui_book_button3_on = assets->getIcon("anot1on");
        ui_book_button4_on = assets->getIcon("anot2on");
        ui_book_button5_on = assets->getIcon("anot3on");
        ui_book_button6_on = assets->getIcon("anot5on");
        ui_book_button7_on = assets->getIcon("anot4on");
        ui_book_button1_off = assets->getIcon("tab--off");
        ui_book_button2_off = assets->getIcon("tab+off");
        ui_book_button3_off = assets->getIcon("anot1off");
        ui_book_button4_off = assets->getIcon("anot2off");
        ui_book_button5_off = assets->getIcon("anot3off");
        ui_book_button6_off = assets->getIcon("anot5off");
        ui_book_button7_off = assets->getIcon("anot4off");

        pBtn_Book_1 = createMM6Tab(mm6::books::kPrevPageTabY, BOOK_PREV_PAGE, INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_UP), ui_book_button1_on);
        pBtn_Book_2 = createMM6Tab(mm6::books::kNextPageTabY, BOOK_NEXT_PAGE, INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_DOWN), ui_book_button2_on);
        pBtn_Book_3 = createMM6Tab(mm6::books::kPotionTabY, BOOK_NOTES_POTION, INPUT_ACTION_INVALID, localization->str(LSTR_POTION_NOTES), ui_book_button3_on);
        pBtn_Book_4 = createMM6Tab(mm6::books::kFountainTabY, BOOK_NOTES_FOUNTAIN, INPUT_ACTION_INVALID, localization->str(LSTR_FOUNTAIN_NOTES), ui_book_button4_on);
        pBtn_Book_5 = createMM6Tab(mm6::books::kObeliskTabY, BOOK_NOTES_OBELISK, INPUT_ACTION_INVALID, localization->str(LSTR_OBELISK_NOTES), ui_book_button5_on);
        pBtn_Book_6 = createMM6Tab(mm6::books::kSeerTabY, BOOK_NOTES_SEER, INPUT_ACTION_INVALID, localization->str(LSTR_SEER_NOTES), ui_book_button6_on);
        pBtn_Autonotes_Misc = createMM6Tab(mm6::books::kMiscTabY, BOOK_NOTES_MISC, INPUT_ACTION_INVALID, localization->str(LSTR_MISCELLANEOUS_NOTES), ui_book_button7_on);
    } else if (engine->gameTitle() == GameTitle::MM8) {
        ui_book_autonotes_background = assets->getIcon("irbgrnd");
        ui_book_quest_div_bar = assets->getIcon("divbar");
        _mm8Header = assets->getIcon("irb-4"); // 0x4CF257
        for (const MM8NoteTab &tab : mm8NoteTabs) {
            GraphicsImage *up = assets->getIcon(tab.up);
            CreateButton(std::string(tab.id), tab.position, up->size(), BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn, std::to_underlying(tab.action),
                         tab.inputAction, localization->str(tab.label), {up});
        }
        vButtons.front()->id = "NotesBook_Close";
        vButtons.front()->rect = Recti(Pointi(555, 445), assets->getLocalizedIcon("c_close_up")->size()); // 0x4CE85B
    } else {
        ui_book_autonotes_background = assets->getIcon("sbautnot");
        ui_book_quest_div_bar = assets->getIcon("divbar");

        ui_book_button1_on = assets->getIcon("tab-an-6b");
        ui_book_button2_on = assets->getIcon("tab-an-7b");
        ui_book_button3_on = assets->getIcon("tab-an-1b");
        ui_book_button4_on = assets->getIcon("tab-an-2b");
        ui_book_button5_on = assets->getIcon("tab-an-3b");
        ui_book_button6_on = assets->getIcon("tab-an-5b");
        ui_book_button7_on = assets->getIcon("tab-an-4b");
        ui_book_button8_on = assets->getIcon("tab-an-8b");
        ui_book_button1_off = assets->getIcon("tab-an-6a");
        ui_book_button2_off = assets->getIcon("tab-an-7a");
        ui_book_button3_off = assets->getIcon("tab-an-1a");
        ui_book_button4_off = assets->getIcon("tab-an-2a");
        ui_book_button5_off = assets->getIcon("tab-an-3a");
        ui_book_button6_off = assets->getIcon("tab-an-5a");
        ui_book_button7_off = assets->getIcon("tab-an-4a");
        ui_book_button8_off = assets->getIcon("tab-an-8a");

        pBtn_Book_1 = CreateButton(pViewport.topLeft() + Pointi(398, 1), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_PREV_PAGE), INPUT_ACTION_DIALOG_LEFT, localization->str(LSTR_SCROLL_DOWN), {ui_book_button1_on});
        pBtn_Book_2 = CreateButton(pViewport.topLeft() + Pointi(398, 38), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NEXT_PAGE), INPUT_ACTION_DIALOG_RIGHT, localization->str(LSTR_SCROLL_UP), {ui_book_button2_on});
        pBtn_Book_3 = CreateButton(pViewport.topLeft() + Pointi(398, 113), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_POTION), INPUT_ACTION_INVALID, localization->str(LSTR_POTION_NOTES), {ui_book_button3_on});
        pBtn_Book_4 = CreateButton(pViewport.topLeft() + Pointi(399, 150), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_FOUNTAIN), INPUT_ACTION_INVALID, localization->str(LSTR_FOUNTAIN_NOTES), {ui_book_button4_on});
        pBtn_Book_5 = CreateButton(pViewport.topLeft() + Pointi(397, 188), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_OBELISK), INPUT_ACTION_INVALID, localization->str(LSTR_OBELISK_NOTES), {ui_book_button5_on});
        pBtn_Book_6 = CreateButton(pViewport.topLeft() + Pointi(397, 226), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_SEER), INPUT_ACTION_INVALID, localization->str(LSTR_SEER_NOTES), {ui_book_button6_on});
        pBtn_Autonotes_Misc = CreateButton(pViewport.topLeft() + Pointi(397, 264), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_MISC), INPUT_ACTION_INVALID, localization->str(LSTR_MISCELLANEOUS_NOTES), {ui_book_button7_on});
        pBtn_Autonotes_Instructors = CreateButton(pViewport.topLeft() + Pointi(397, 302), {50, 34}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_ClickBooksBtn, std::to_underlying(BOOK_NOTES_INSTRUCTORS), INPUT_ACTION_INVALID, localization->str(LSTR_INSTRUCTORS), {ui_book_button8_on});
    }

    recalculateCurrentNotesTypePages();
}

void GUIWindow_AutonotesBook::Update() {
    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    if (!isMM8)
        drawExitButton();

    int pTextHeight;
    bool noteTypeChanged = false;

    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    if (isMM6) {
        render->DrawQuad2D(ui_book_autonotes_background, mm6::books::kPagePosition);
        drawMM6Tab(mm6::books::kPrevPageTabY, ui_book_button1_on, ui_book_button1_off, isButtonPressed(BOOK_PREV_PAGE) || !_startingNotesIdx);
        drawMM6Tab(mm6::books::kNextPageTabY, ui_book_button2_on, ui_book_button2_off,
                   isButtonPressed(BOOK_NEXT_PAGE) || (_startingNotesIdx + _currentPageNotes) >= _activeNotesIdx.size());

        const std::array<MM6AutonoteTab, 5> tabs = {{
            {mm6::books::kPotionTabY, BOOK_NOTES_POTION, AUTONOTE_POTION_RECIPE, ui_book_button3_on, ui_book_button3_off},
            {mm6::books::kFountainTabY, BOOK_NOTES_FOUNTAIN, AUTONOTE_STAT_HINT, ui_book_button4_on, ui_book_button4_off},
            {mm6::books::kObeliskTabY, BOOK_NOTES_OBELISK, AUTONOTE_OBELISK, ui_book_button5_on, ui_book_button5_off},
            {mm6::books::kSeerTabY, BOOK_NOTES_SEER, AUTONOTE_SEER, ui_book_button6_on, ui_book_button6_off},
            {mm6::books::kMiscTabY, BOOK_NOTES_MISC, AUTONOTE_MISC, ui_book_button7_on, ui_book_button7_off}
        }};
        for (const MM6AutonoteTab &tab : tabs) {
            if (isButtonPressed(tab.action) && autonoteBookDisplayType != tab.type) {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autonoteBookDisplayType = tab.type;
                noteTypeChanged = true;
            }
            drawMM6Tab(tab.y, tab.onArt, tab.offArt, autonoteBookDisplayType == tab.type);
        }
    } else if (isMM8) {
        render->DrawQuad2D(ui_book_autonotes_background, {0, 0});
        render->DrawQuad2D(_mm8Header, {0, 0}); // 0x4CE4C6
        for (const MM8NoteTab &tab : mm8NoteTabs) {
            render->DrawQuad2D(assets->getIcon(isButtonPressed(tab.action) ? tab.down : tab.up), tab.position);
            if (tab.category && _bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES && _bookButtonAction == tab.action) {
                autonoteBookDisplayType = *tab.category;
                noteTypeChanged = true; // MM8-Rel.exe goes back to the first page even when the category is already shown, 0x432F39.
            }
        }
        render->DrawQuad2D(assets->getLocalizedIcon("c_close_up"), {555, 445});
        drawMM8BookTabs();
    } else {
        render->DrawQuad2D(ui_book_autonotes_background, pViewport.topLeft());
        if ((_bookButtonClicked && _bookButtonAction == BOOK_PREV_PAGE) || !_startingNotesIdx) {
            render->DrawQuad2D(ui_book_button1_off, pViewport.topLeft() + Pointi(407, 2));
        } else {
            render->DrawQuad2D(ui_book_button1_on, pViewport.topLeft() + Pointi(398, 1));
        }

        if ((_bookButtonClicked && _bookButtonAction == BOOK_NEXT_PAGE) || (_startingNotesIdx + _currentPageNotes) >= _activeNotesIdx.size()) {
            render->DrawQuad2D(ui_book_button2_off, pViewport.topLeft() + Pointi(407, 38));
        } else {
            render->DrawQuad2D(ui_book_button2_on, pViewport.topLeft() + Pointi(398, 38));
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_POTION) {
            if (autonoteBookDisplayType == AUTONOTE_POTION_RECIPE) {
                render->DrawQuad2D(ui_book_button3_on, pViewport.topLeft() + Pointi(398, 113));
            } else {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autonoteBookDisplayType = AUTONOTE_POTION_RECIPE;
                noteTypeChanged = true;
                render->DrawQuad2D(ui_book_button3_on, pViewport.topLeft() + Pointi(398, 113));
            }
        } else {
            if (autonoteBookDisplayType == AUTONOTE_POTION_RECIPE) {
                render->DrawQuad2D(ui_book_button3_on, pViewport.topLeft() + Pointi(398, 113));
            } else {
                render->DrawQuad2D(ui_book_button3_off, pViewport.topLeft() + Pointi(408, 113));
            }
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_FOUNTAIN) {
            if (autonoteBookDisplayType == AUTONOTE_STAT_HINT) {
                render->DrawQuad2D(ui_book_button4_on, pViewport.topLeft() + Pointi(399, 150));
            } else {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autonoteBookDisplayType = AUTONOTE_STAT_HINT;
                noteTypeChanged = true;
                render->DrawQuad2D(ui_book_button4_on, pViewport.topLeft() + Pointi(399, 150));
            }
        } else {
            if (autonoteBookDisplayType == AUTONOTE_STAT_HINT) {
                render->DrawQuad2D(ui_book_button4_on, pViewport.topLeft() + Pointi(399, 150));
            } else {
                render->DrawQuad2D(ui_book_button4_off, pViewport.topLeft() + Pointi(408, 150));
            }
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_OBELISK) {
            if (autonoteBookDisplayType == AUTONOTE_OBELISK) {
                render->DrawQuad2D(ui_book_button5_on, pViewport.topLeft() + Pointi(397, 188));
            } else {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autonoteBookDisplayType = AUTONOTE_OBELISK;
                noteTypeChanged = true;
                render->DrawQuad2D(ui_book_button5_on, pViewport.topLeft() + Pointi(397, 188));
            }
        } else {
            if (autonoteBookDisplayType == AUTONOTE_OBELISK) {
                render->DrawQuad2D(ui_book_button5_on, pViewport.topLeft() + Pointi(397, 188));
            } else {
                render->DrawQuad2D(ui_book_button5_off, pViewport.topLeft() + Pointi(408, 188));
            }
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_SEER) {
            if (autonoteBookDisplayType == AUTONOTE_SEER) {
                render->DrawQuad2D(ui_book_button6_on, pViewport.topLeft() + Pointi(397, 226));
            } else {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autonoteBookDisplayType = AUTONOTE_SEER;
                noteTypeChanged = true;
                render->DrawQuad2D(ui_book_button6_on, pViewport.topLeft() + Pointi(397, 226));
            }
        } else {
            if (autonoteBookDisplayType == AUTONOTE_SEER) {
                render->DrawQuad2D(ui_book_button6_on, pViewport.topLeft() + Pointi(397, 226));
            } else {
                render->DrawQuad2D(ui_book_button6_off, pViewport.topLeft() + Pointi(408, 226));
            }
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_MISC) {
            if (autonoteBookDisplayType == AUTONOTE_MISC) {
                render->DrawQuad2D(ui_book_button7_on, pViewport.topLeft() + Pointi(397, 264));
            } else {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autonoteBookDisplayType = AUTONOTE_MISC;
                noteTypeChanged = true;
                render->DrawQuad2D(ui_book_button7_on, pViewport.topLeft() + Pointi(397, 264));
            }
        } else {
            if (autonoteBookDisplayType == AUTONOTE_MISC) {
                render->DrawQuad2D(ui_book_button7_on, pViewport.topLeft() + Pointi(397, 264));
            } else {
                render->DrawQuad2D(ui_book_button7_off, pViewport.topLeft() + Pointi(408, 263));
            }
        }

        if (_bookButtonClicked && _bookButtonAction == BOOK_NOTES_INSTRUCTORS) {
            if (autonoteBookDisplayType == AUTONOTE_TEACHER) {
                render->DrawQuad2D(ui_book_button8_on, pViewport.topLeft() + Pointi(397, 302));
            } else {
                pAudioPlayer->playUISound(SOUND_StartMainChoice02);
                autonoteBookDisplayType = AUTONOTE_TEACHER;
                noteTypeChanged = true;
                render->DrawQuad2D(ui_book_button8_on, pViewport.topLeft() + Pointi(397, 302));
            }
        } else {
            if (autonoteBookDisplayType == AUTONOTE_TEACHER) {
                render->DrawQuad2D(ui_book_button8_on, pViewport.topLeft() + Pointi(397, 302));
            } else {
                render->DrawQuad2D(ui_book_button8_off, pViewport.topLeft() + Pointi(408, 302));
            }
        }
    }

    // for title
    if (isMM8) {
        DrawTitleText(assets->pFontBookTitle.get(), 0, 55, colorTable.Black, localization->str(mm8NotesTitle(autonoteBookDisplayType)), 3,
                      Recti(80, 0, 400, 480)); // 0x4CF6F0
    } else {
        DrawTitleText(assets->pFontBookTitle.get(), 0, 22, ui_book_autonotes_title_color, localization->str(LSTR_AUTO_NOTES), 3, isMM6 ? mm6::books::kTitleFrame : pViewport);
    }

    // for other text
    Recti autonotes_frameRect = isMM8 ? Recti(90, 90, 360, 300) : Recti(48, 70, 360, 264); // MM8's is at 0x4CF72D.
    const int divBarX = isMM8 ? 150 : 100; // MM8's is at 0x4CF89F.

    if (_bookButtonClicked == BOOK_BUTTON_PRESSED_FRAMES) {
        if (_bookButtonAction >= BOOK_NOTES_POTION && _bookButtonAction <= BOOK_NOTES_INSTRUCTORS) {
            if (noteTypeChanged) {
                recalculateCurrentNotesTypePages();
            }
        } else {
            if (_bookButtonAction == BOOK_NEXT_PAGE && (_startingNotesIdx + _currentPageNotes) < _activeNotesIdx.size()) {
                pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_BOOK);
                _startingNotesIdx += _currentPageNotes;
                _notesPerPage[_currentPage] = _currentPageNotes;
                _currentPage++;
            }
            if (_bookButtonAction == BOOK_PREV_PAGE && _startingNotesIdx) {
                pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_BOOK);
                _currentPage--;
                _startingNotesIdx -= _notesPerPage[_currentPage];
            }
        }
    }

    if (_bookButtonClicked)
        _bookButtonClicked--;

    _currentPageNotes = 0;

    for (int i = _startingNotesIdx; i < _activeNotesIdx.size(); ++i) {
        pTextHeight = assets->pFontBookOnlyShadow->CalcTextHeight(pAutonoteTxt[_activeNotesIdx[i]].pText, autonotes_frameRect.w, 1);
        const int glyphHeight = pTextHeight + 6; // CalcTextHeight excludes six pixels of the rendered glyph height.
        if (!acceptanceRed("notes") && isMM8 && engine->config->gameplay.FixMM8NotesPageFit.value() && _currentPageNotes && autonotes_frameRect.y + glyphHeight > 390)
            break;
        _currentPageNotes++;

        DrawText(assets->pFontBookOnlyShadow.get(), {1, 0}, ui_book_autonotes_text_color, pAutonoteTxt[_activeNotesIdx[i]].pText, autonotes_frameRect);
        if ((autonotes_frameRect.y + pTextHeight) > autonotes_frameRect.h) {
            break;
        }

        render->DrawQuad2D(ui_book_quest_div_bar, {divBarX, autonotes_frameRect.y + pTextHeight + 12});
        autonotes_frameRect.y = (autonotes_frameRect.y + pTextHeight) + 24;
    }
}
