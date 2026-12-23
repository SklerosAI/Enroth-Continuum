#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <utility>

#include "Application/GameConfig.h"

#include "Engine/Localization.h"
#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Timer.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/MM6HudBookControls.h"
#include "GUI/UI/UIBooks.h"
#include "GUI/UI/Books/MM6BookLayout.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/AcceptanceRed.h"

GUIWindow_Book::~GUIWindow_Book() {
    pAudioPlayer->playUISound(INTERFACE_SOUND_CLOSE_BOOK);

    pChildBooksOverlay = nullptr;
}

GUIWindow_Book::GUIWindow_Book() : GUIWindow(WINDOW_BOOK, {0, 0}, render->GetRenderDimensions()) {
    initializeFonts();
    if (engine->gameTitle() == GameTitle::MM6)
        CreateButton({360, 332}, {54, 16}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE));
    else
        CreateButton({475, 445}, {158, 34}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE));
    current_screen_type = SCREEN_BOOKS;
    gameTimer->setPaused(true);
}

void GUIWindow_Book::drawExitButton() {
    if (engine->gameTitle() == GameTitle::MM6) {
        // The original MM6 book frame and exit tab are drawn at these screen positions.
        render->DrawQuad2D(assets->getIcon("book"), {8, 8});
        render->DrawQuad2D(assets->getIcon("tabexit"), {360, 332});
        render->DrawQuad2D(assets->getIcon("border5"), mm6::books::kBorder5Position);
        render->DrawQuad2D(assets->getIcon("border6"), mm6::books::kBorder6Position);
    } else {
        render->DrawQuad2D(ui_exit_cancel_button_background, {471, 445});
    }
}

namespace {
struct MM8BookTab {
    const char *id;
    Pointi position;
    UIMessageType message;
    LstrId label;
    int frames;
};
constexpr std::array<MM8BookTab, 4> mm8BookTabs = {{
    {"MM8Book_Maps", {556, 24}, UIMSG_OpenMapBook, LSTR_MAPS, 10},
    {"MM8Book_Quests", {556, 123}, UIMSG_OpenQuestBook, LSTR_CURRENT_QUESTS, 10},
    {"MM8Book_History", {556, 222}, UIMSG_OpenHistoryBook, LSTR_HISTORY, 9},
    {"MM8Book_Notes", {556, 321}, UIMSG_OpenAutonotes, LSTR_AUTO_NOTES, 10}
}};
} // namespace

void GUIWindow_Book::initializeMM8BookTabs() {
    if (engine->gameTitle() != GameTitle::MM8 || !engine->config->gameplay.FixMM8BookTabs.value())
        return;
    _mm8BookTabsStartedAtMs = animTimer->time().realtimeMilliseconds();
    for (size_t tab = 0; tab < mm8BookTabs.size(); ++tab) {
        const auto &definition = mm8BookTabs[tab];
        auto &images = _mm8BookTabImages[tab];
        for (int frame = 1; frame <= definition.frames; ++frame)
            images.push_back(assets->getIcon(fmt::format("ira-{}_{:02}", tab + 1, frame)));
        const Sizei size = images.front()->size();
        CreateButton(definition.id, definition.position, {size.w - 1, size.h - 1}, BUTTON_TYPE_NORMAL, 0,
            definition.message, MM8_BOOK_TAB_MESSAGE_PARAM, INPUT_ACTION_INVALID, localization->str(definition.label));
    }
}

void GUIWindow_Book::drawMM8BookTabs() {
    if (_mm8BookTabImages.front().empty() || !engine->config->gameplay.FixMM8BookTabs.value())
        return;
    if (!acceptanceRed("b31", true)) {
        const int64_t frame = std::max<int64_t>(0, animTimer->time().realtimeMilliseconds() - _mm8BookTabsStartedAtMs) / 100;
        for (size_t tab = 0; tab < mm8BookTabs.size(); ++tab) {
            const auto &images = _mm8BookTabImages[tab];
            render->DrawQuad2D(images[frame % images.size()], mm8BookTabs[tab].position);
        }
    }
}

GUIButton *GUIWindow_Book::createMM6Tab(int y, BookButtonAction action, InputAction inputAction, std::string_view label, GraphicsImage *onArt) {
    return CreateButton({mm6::books::kTabX, y}, mm6::books::kTabSize, BUTTON_TYPE_NORMAL, 0, UIMSG_ClickBooksBtn, std::to_underlying(action),
                        inputAction, label, {onArt});
}

void GUIWindow_Book::drawMM6Tab(int y, GraphicsImage *onArt, GraphicsImage *offArt, bool drawOn) {
    if (drawOn) {
        render->DrawQuad2D(onArt, {mm6::books::kTabX, y});
    } else {
        render->DrawQuad2D(offArt, {mm6::books::kTabOffX, y});
    }
}

bool GUIWindow_Book::isButtonPressed(BookButtonAction action) const {
    return _bookButtonClicked && _bookButtonAction == action;
}

void GUIWindow_Book::initializeFonts() {
    pAudioPlayer->playUISound(INTERFACE_SOUND_OPEN_BOOK);

    ui_book_map_frame = assets->getIcon("mapbordr");

    if (!assets->pFontBookCalendar)
        assets->pFontBookCalendar = GUIFont::LoadFont("book.fnt");
    if (!assets->pFontBookTitle)
        assets->pFontBookTitle = GUIFont::LoadFont("book2.fnt");
    if (!assets->pFontBookOnlyShadow)
        assets->pFontBookOnlyShadow = GUIFont::LoadFont("autonote.fnt");
    if (!assets->pFontBookLloyds)
        assets->pFontBookLloyds = GUIFont::LoadFont("spell.fnt");
}

void GUIWindow_Book::bookButtonClicked(BookButtonAction action) {
    _bookButtonClicked = BOOK_BUTTON_PRESSED_FRAMES;
    _bookButtonAction = action;
}

GUIWindow_BooksButtonOverlay::GUIWindow_BooksButtonOverlay(Pointi position, Sizei dimensions, GUIButton *button, std::string_view hint) :
    GUIWindow(WINDOW_BOOKS_BUTTON_OVERLAY, position, dimensions, hint),
    _button(button)
{}

void GUIWindow_BooksButtonOverlay::Update() {
    if (useMm6HudBookControls(engine->gameTitle()) || engine->gameTitle() == GameTitle::MM8)
        return; // Baked MM6 book images have no separate selected texture yet, and MM8's HUD has no book images.
    render->DrawQuad2D(_button->vTextures[0], frameRect.topLeft());
}
