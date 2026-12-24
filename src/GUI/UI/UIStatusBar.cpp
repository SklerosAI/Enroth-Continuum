#include "UIStatusBar.h"

#include <string>

#include "Application/GameConfig.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/mm7_data.h"

#include "Engine/Graphics/Renderer/Renderer.h"

#include "GUI/GUIFont.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/MM8HudLayout.h"

#include "GUI/UI/UIGame.h"

static void drawMM8StatusText(std::string_view text, Color color, Color shadow) {
    GUIFont *font = assets->pFontLucida.get();
    int measured = 0;
    const int length = font->GetTextLenLimitedByWidth(text, mm8HudStatusTextWidth, measured);
    text = text.substr(0, length);
    const Recti field(mm8HudStatusTextPosition, Sizei(mm8HudStatusTextWidth, font->GetHeight()));
    // DrawText uses a legacy 12-pixel indent at x=0.
    const Recti origin(field.x - 1, field.y, field.w + 1, field.h);
    GUIWindow::DrawText(font, {1 + font->AlignText_Center(field.w, text), 0}, color, text, origin, field.y + field.h, shadow);
}

const std::string &StatusBar::get() {
    return showsEvent() ? _eventStatusString : _statusString;
}

void StatusBar::draw() {
    if (game_ui_statusbar)
        render->DrawQuad2D(game_ui_statusbar, {0, 352});

    // Full-page books and the loot preview cover the status strip; HUD text must not paint over their contents.
    if (current_screen_type == SCREEN_MONSTER_LOOT ||
        (engine->gameTitle() == GameTitle::MM8 && current_screen_type == SCREEN_BOOKS))
        return;
    if (engine->gameTitle() == GameTitle::MM8 && (current_screen_type == SCREEN_SAVEGAME || current_screen_type == SCREEN_LOADGAME) && !showsEvent())
        return; // MM8-Rel.exe draws no status line on its save and load panel (0x4CFFE4).

    const std::string &status = get();
    if (status.empty())
        return;

    if (engine->gameTitle() == GameTitle::MM8 && current_screen_type == SCREEN_MENU) {
        // MM8-Rel.exe 0x41C011 centers the game menu's status line in the strip below its buttons.
        GUIWindow::DrawTitleText(assets->pFontLucida.get(), 0, 444, uGameUIFontMain, status, 3, Recti(0, 0, 640, 480));
        return;
    }

    if (engine->gameTitle() == GameTitle::MM8 && current_screen_type == SCREEN_SPELL_BOOK) {
        // MM8-Rel.exe 0x41BFB6 writes the spellbook's status line dark on a white shadow at the top left of the book.
        GUIWindow::DrawText(assets->pFontLucida.get(), {52, 13}, Color::fromC16(1), status, Recti(0, 0, 640, 480), 0, colorTable.White);
        return;
    }

    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8StatusTextWidth.value()) {
        drawMM8StatusText(status, uGameUIFontMain, uGameUIFontShadow);
        return;
    }

    const int x = assets->pFontLucida->AlignText_Center(450, status) + 11;
    if (engine->gameTitle() == GameTitle::MM6) {
        Color color = showsEvent() ? colorTable.PaleCanary : colorTable.White;
        GUIWindow::DrawText(assets->pFontLucida.get(), {x, mm6HudStatusTextY}, color, status, pPrimaryWindow->frameRect, 0, colorTable.Black);
    } else if (engine->gameTitle() == GameTitle::MM8) {
        GUIWindow::DrawText(assets->pFontLucida.get(), {x, mm8HudStatusTextPosition.y}, uGameUIFontMain, status, pPrimaryWindow->frameRect, 0,
                            uGameUIFontShadow);
    } else {
        GUIWindow::DrawText(assets->pFontLucida.get(), {x, 357}, uGameUIFontMain, status, pPrimaryWindow->frameRect, 0, uGameUIFontShadow);
    }
}

void StatusBar::drawForced(std::string_view str, Color color) {
    if (engine->gameTitle() == GameTitle::MM8) {
        // MM8's status background belongs to Basebar. Restore only its strip above the portraits before replacing
        // the HUD status text with a shop or guild prompt. The MM7 status texture is intentionally absent in MM8.
        render->DrawQuad2D(assets->getIcon(mm8HudBaseBar.name), Recti(0, 0, 482, 20), mm8HudBaseBar.position);
        if (engine->config->gameplay.FixMM8StatusTextWidth.value()) {
            drawMM8StatusText(str, color, colorTable.Black);
            return;
        }
    } else if (game_ui_statusbar) {
        render->DrawQuad2D(game_ui_statusbar, {0, 352});
    }
    const int y = engine->gameTitle() == GameTitle::MM6 ? mm6HudStatusTextY : engine->gameTitle() == GameTitle::MM8 ? mm8HudStatusTextPosition.y : 357;
    GUIWindow::DrawText(assets->pFontLucida.get(), { assets->pFontLucida->AlignText_Center(450, str) + 11, y}, color, str, pPrimaryWindow->frameRect);
}

void StatusBar::update() {
    // Was also checking that event timer is not stopped
    if (_eventStatusExpireTime && !_mapLoading && platform->tickCount() >= _eventStatusExpireTime)
        clearEvent();
}

void StatusBar::setPermanent(std::string_view str) {
    if (!str.empty() && !showsEvent())
        _statusString = str;
}

void StatusBar::clearPermanent() {
    _statusString.clear();
}

void StatusBar::clearAll() {
    _statusString.clear();
    clearEvent();
}

void StatusBar::setEvent(std::string_view str) {
    startEvent(str, EVENT_DURATION);
}

void StatusBar::setEventShort(std::string_view str) {
    startEvent(str, EVENT_DURATION_SHORT);
}

void StatusBar::startEvent(std::string_view str, int duration) {
    _eventStatusString = str;
    _eventDuration = duration;
    _eventStatusExpireTime = platform->tickCount() + duration;
    _eventSpansMapLoad = _mapLoading;
}

void StatusBar::clearEvent() {
    _eventStatusExpireTime = 0;
    _eventSpansMapLoad = false;
}

void StatusBar::beginMapLoad() {
    _mapLoading = true;
    _eventSpansMapLoad = _eventStatusExpireTime != 0;
}

void StatusBar::endMapLoad() {
    _mapLoading = false;
    if (_eventSpansMapLoad)
        _eventStatusExpireTime = platform->tickCount() + _eventDuration;
}

void StatusBar::dismissMapLoadEvent() {
    if (_eventSpansMapLoad)
        clearEvent();
}

void StatusBar::nothingHere() {
    if (_eventStatusExpireTime == 0) {
        setEvent(LSTR_NOTHING_HERE);
    }
}

bool StatusBar::showsEvent() const {
    return _eventStatusExpireTime && !(engine && engine->config && engine->gameTitle() == GameTitle::MM8 &&
        engine->config->gameplay.FixRightClickHints.value() && isHoldingMouseRightButton());
}
