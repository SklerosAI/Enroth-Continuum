#include <array>
#include <memory>
#include <string>
#include <tuple>

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Engine.h"
#include "Engine/Timer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "Io/Mouse.h"
#include "GUI/UI/MM6CharacterScreen.h"
#include "GUI/UI/UIRest.h"

GraphicsImage *rest_ui_btn_4 = nullptr;
GraphicsImage *rest_ui_btn_exit = nullptr;
GraphicsImage *rest_ui_btn_3 = nullptr;
GraphicsImage *rest_ui_btn_1 = nullptr;
GraphicsImage *rest_ui_btn_2 = nullptr;
GraphicsImage *rest_ui_restmain = nullptr;

GraphicsImage *rest_ui_sky_frame_current = nullptr;

int foodRequiredToRest;
Duration remainingRestTime;
RestType currentRestType;

static void prepareToLoadRestUI() {
    if (current_screen_type != SCREEN_GAME) {
        pGUIWindow_CurrentMenu = nullptr;
        current_screen_type = SCREEN_GAME;
    }
    gameTimer->setPaused(true);
    if (currentRestType != REST_HEAL) {
        new OnButtonClick(engine->gameTitle() == GameTitle::MM8 ? pBtn_Rest->rect.topLeft() : Pointi(518, 450), {0, 0}, pBtn_Rest);
    }
    remainingRestTime = Duration();
    currentRestType = REST_NONE;
}

static void calculateRequiredFood() {
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        foodRequiredToRest = pOutdoor->getNumFoodRequiredToRestInCurrentPos(pParty->pos);
    } else {
        foodRequiredToRest = 2;
    }

    if (engine->gameTitle() == GameTitle::MM8)
        return; // MM8 uses terrain/indoor food only, without MM7's follower or rebuilt-castle adjustments.

    if (PartyHasDragon()) {
        ++foodRequiredToRest;
    }

    if (CheckHiredNPCSpeciality(NPC_PROFESSION_PORTER)) {
        --foodRequiredToRest;
    }
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_QUARTER_MASTER)) {
        foodRequiredToRest -= 2;
    }
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_GYPSY)) {
        --foodRequiredToRest;
    }
    if (foodRequiredToRest < 1) {
        foodRequiredToRest = 1;
    }
    if (engine->gameTitle() == GameTitle::MM7 && engine->_currentLoadedMapId == MAP_CASTLE_HARMONDALE &&
        pParty->_questBits[QBIT_HARMONDALE_REBUILT]) {
        foodRequiredToRest = 0;
    }
}

GUIWindow_Rest::GUIWindow_Rest()
    : GUIWindow(WINDOW_REST, {0, 0}, render->GetRenderDimensions()) {
    prepareToLoadRestUI();
    calculateRequiredFood();

    current_screen_type = SCREEN_REST;

    hourglassLoopTimer = 0_ticks;
    if (engine->gameTitle() == GameTitle::MM8) {
        _mm8Font = GUIFont::LoadFont("create.fnt");
        rest_ui_restmain = assets->getLocalizedIcon("restmain");
        const auto button = [&](std::string_view id, Pointi position, std::string_view stem, UIMessageType message, InputAction action) {
            auto *normal = assets->getLocalizedIcon(fmt::format("{}U", stem));
            auto *pressed = assets->getLocalizedIcon(fmt::format("{}D", stem));
            auto *hover = assets->getLocalizedIcon(fmt::format("{}H", stem));
            const Sizei size = normal->size();
            return CreateButton(std::string(id), position, {size.w - 1, size.h - 1}, BUTTON_TYPE_NORMAL, 0, message, 0, action, "",
                                {pressed, normal, hover});
        };
        pButton_RestUI_Exit = button("Rest_Exit", {362, 300}, "Rexit", UIMSG_ExitRest, INPUT_ACTION_INVALID);
        pButton_RestUI_Main = button("Rest_RestAndHeal", {60, 156}, "R8h", UIMSG_Rest8Hour, INPUT_ACTION_REST_HEAL);
        pButton_RestUI_WaitUntilDawn = button("Rest_WaitTillDawn", {99, 240}, "Rdawn", UIMSG_WaitTillDawn, INPUT_ACTION_REST_WAIT_TILL_DAWN);
        pButton_RestUI_Wait1Hour = button("Rest_Wait1Hour", {99, 272}, "R1h", UIMSG_Wait1Hour, INPUT_ACTION_REST_WAIT_1_HOUR);
        pButton_RestUI_Wait5Minutes = button("Rest_Wait5Minutes", {99, 304}, "R5m", UIMSG_Wait5Minutes, INPUT_ACTION_REST_WAIT_5_MINUTES);
        OutdoorLocation::LoadActualSkyFrame();
        return;
    }
    rest_ui_restmain = assets->getIcon("restmain");
    rest_ui_btn_1 = assets->getIcon("restb1");
    rest_ui_btn_2 = assets->getIcon("restb2");
    rest_ui_btn_3 = assets->getIcon("restb3");
    rest_ui_btn_4 = assets->getIcon("restb4");
    rest_ui_btn_exit = assets->getIcon("restexit");

    OutdoorLocation::LoadActualSkyFrame();

    if (engine->gameTitle() == GameTitle::MM6) { // CreateButton adds a pixel, these are MM6's exact sizes minus one.
        pButton_RestUI_Exit = CreateButton({283, 308}, {153, 36}, BUTTON_TYPE_NORMAL, 0, UIMSG_ExitRest, 0, INPUT_ACTION_INVALID, "", {rest_ui_btn_exit});
        pButton_RestUI_Main = CreateButton("Rest_RestAndHeal", {27, 161}, {224, 36}, BUTTON_TYPE_NORMAL, 0, UIMSG_Rest8Hour, 0, INPUT_ACTION_REST_HEAL, "", {rest_ui_btn_4});
        pButton_RestUI_WaitUntilDawn = CreateButton("Rest_WaitTillDawn", {64, 243}, {153, 26}, BUTTON_TYPE_NORMAL, 0, UIMSG_WaitTillDawn, 0, INPUT_ACTION_REST_WAIT_TILL_DAWN, "", {rest_ui_btn_1});
        pButton_RestUI_Wait1Hour = CreateButton("Rest_Wait1Hour", {64, 275}, {153, 26}, BUTTON_TYPE_NORMAL, 0, UIMSG_Wait1Hour, 0, INPUT_ACTION_REST_WAIT_1_HOUR, "", {rest_ui_btn_2});
        pButton_RestUI_Wait5Minutes = CreateButton({64, 307}, {153, 26}, BUTTON_TYPE_NORMAL, 0, UIMSG_Wait5Minutes, 0, INPUT_ACTION_REST_WAIT_5_MINUTES, "", {rest_ui_btn_3});
        return;
    }
    pButton_RestUI_Exit = CreateButton({280, 297}, {154, 37}, BUTTON_TYPE_NORMAL, 0, UIMSG_ExitRest, 0, INPUT_ACTION_INVALID, "", {rest_ui_btn_exit});
    pButton_RestUI_Main = CreateButton("Rest_RestAndHeal", {24, 154}, {225, 37}, BUTTON_TYPE_NORMAL, 0, UIMSG_Rest8Hour, 0, INPUT_ACTION_REST_HEAL, "", {rest_ui_btn_4});
    pButton_RestUI_WaitUntilDawn = CreateButton("Rest_WaitTillDawn", {61, 232}, {154, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_WaitTillDawn, 0, INPUT_ACTION_REST_WAIT_TILL_DAWN, "", {rest_ui_btn_1});
    pButton_RestUI_Wait1Hour = CreateButton("Rest_Wait1Hour", {61, 264}, {154, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_Wait1Hour, 0, INPUT_ACTION_REST_WAIT_1_HOUR, "", {rest_ui_btn_2});
    pButton_RestUI_Wait5Minutes = CreateButton({61, 296}, {154, 33}, BUTTON_TYPE_NORMAL, 0, UIMSG_Wait5Minutes, 0, INPUT_ACTION_REST_WAIT_5_MINUTES, "", {rest_ui_btn_3});
}

GUIWindow_Rest::~GUIWindow_Rest() = default;

void GUIWindow_Rest::updateMM8() {
    render->DrawQuad2D(rest_ui_restmain, {0, 0});
    render->DrawQuad2D(rest_ui_sky_frame_current, {96, 25});
    for (auto *button : {pButton_RestUI_Main, pButton_RestUI_Exit, pButton_RestUI_WaitUntilDawn,
                         pButton_RestUI_Wait1Hour, pButton_RestUI_Wait5Minutes})
        render->DrawQuad2D(button->vTextures[button->Contains(mouse->position()) ? 2 : 1], button->rect.topLeft());
    hourglassLoopTimer += gameTimer->dt();
    if (hourglassLoopTimer >= Duration::fromRealtimeSeconds(4))
        hourglassLoopTimer = 0_ticks;
    int frame = static_cast<int>(floorf((hourglassLoopTimer.ticks() / 512.0 * 120.0) + 0.5)) % 256 + 1;
    if (frame >= 120)
        frame = 1;
    render->DrawQuad2D(assets->getIcon(fmt::format("hglas{:03}", frame)), {384, 164});
    DrawText(_mm8Font.get(), {0, 168}, colorTable.White, fmt::format("\r315{}", foodRequiredToRest), frameRect);
    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
    DrawText(_mm8Font.get(), {486, 168}, colorTable.White,
             fmt::format("{}:{:02} {}", time.hourAmPm, time.minute, localization->amPm(time.isPm)), frameRect);
    for (const auto &[label, value, y] : std::array{
        std::tuple{localization->str(LSTR_DAY_CAPITALIZED), time.day, 190},
        std::tuple{localization->str(LSTR_MONTH), time.month, 222},
        std::tuple{localization->str(LSTR_YEAR), time.year, 254}})
        DrawText(_mm8Font.get(), {464, y}, colorTable.White, fmt::format("{}\r078{}", label, value), frameRect);
    if (currentRestType != REST_NONE)
        Party::restOneFrame();
}

void GUIWindow_Rest::Update() {
    GUIButton tmp_button;

    int liveCharacters = 0;
    for (Character &player : pParty->pCharacters) {
        if (!player.IsDead() && !player.IsEradicated() && player.health > 0) {
            ++liveCharacters;
        }
    }

    if (liveCharacters) {
        if (engine->gameTitle() == GameTitle::MM8) {
            updateMM8();
            return;
        }
        const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
        render->DrawQuad2D(rest_ui_restmain, {8, 8});
        if (isMM6)
            drawMM6CharacterScreenBorders();
        render->DrawQuad2D(rest_ui_sky_frame_current, {16, 26});

        hourglassLoopTimer += gameTimer->dt();
        if (hourglassLoopTimer >= Duration::fromRealtimeSeconds(4)) {
            hourglassLoopTimer = 0_ticks;
        }

        int hourglass_icon_idx = (int)floorf(((double)hourglassLoopTimer.ticks() / 512.0 * 120.0) + 0.5f) % 256 + 1;
        if (hourglass_icon_idx >= 120) {
            hourglass_icon_idx = 1;
        }

        render->DrawQuad2D(assets->getIcon(fmt::format("hglas{:03}", hourglass_icon_idx)), isMM6 ? Pointi(271, 164) : Pointi(267, 159));

        tmp_button.rect = isMM6 ? Recti(27, 161, 171, 37) : Recti(24, 154, 171, 37);
        tmp_button.pParent = pButton_RestUI_WaitUntilDawn->pParent;
        tmp_button.DrawLabel(localization->str(LSTR_REST_HEAL_8_HOURS), assets->pFontCreate.get(), colorTable.Diesel, colorTable.StarkWhite);
        tmp_button.pParent = 0;

        auto str1 = fmt::format("\r{}{}", isMM6 ? 392 : 408, foodRequiredToRest);
        GUIWindow::DrawText(assets->pFontCreate.get(), {0, isMM6 ? 170 : 164}, colorTable.Diesel, str1, pGUIWindow_CurrentMenu->frameRect, 0, colorTable.StarkWhite);

        pButton_RestUI_WaitUntilDawn->DrawLabel(localization->str(LSTR_WAIT_UNTIL_DAWN), assets->pFontCreate.get(), colorTable.Diesel, colorTable.StarkWhite);
        pButton_RestUI_Wait1Hour->DrawLabel(localization->str(LSTR_WAIT_1_HOUR), assets->pFontCreate.get(), colorTable.Diesel, colorTable.StarkWhite);
        pButton_RestUI_Wait5Minutes->DrawLabel(localization->str(LSTR_WAIT_5_MINUTES), assets->pFontCreate.get(), colorTable.Diesel, colorTable.StarkWhite);
        pButton_RestUI_Exit->DrawLabel(localization->str(LSTR_EXIT_REST), assets->pFontCreate.get(), colorTable.Diesel, colorTable.StarkWhite);
        tmp_button.rect = isMM6 ? Recti(48, 210, 185, 22) : Recti(45, 199, 185, 30);

        tmp_button.pParent = pButton_RestUI_WaitUntilDawn->pParent;
        tmp_button.DrawLabel(localization->str(LSTR_WAIT_WITHOUT_HEALING), assets->pFontCreate.get(), colorTable.Diesel, colorTable.StarkWhite);
        tmp_button.pParent = 0;

        CivilTime time = pParty->GetPlayingTime().toCivilTime();

        std::string str2 = fmt::format("{}:{:02} {}", time.hourAmPm, time.minute, localization->amPm(time.isPm));
        DrawText(assets->pFontCreate.get(), {368, 168}, colorTable.Diesel, str2, pGUIWindow_CurrentMenu->frameRect, 0, colorTable.StarkWhite);
        std::string str3 = fmt::format("{}\r190{}", localization->str(LSTR_DAY_CAPITALIZED), time.day);
        DrawText(assets->pFontCreate.get(), {350, 190}, colorTable.Diesel, str3, pGUIWindow_CurrentMenu->frameRect, 0, colorTable.StarkWhite);
        std::string str4 = fmt::format("{}\r190{}", localization->str(LSTR_MONTH), time.month);
        DrawText(assets->pFontCreate.get(), {350, 222}, colorTable.Diesel, str4, pGUIWindow_CurrentMenu->frameRect, 0, colorTable.StarkWhite);
        std::string str5 = fmt::format("{}\r190{}", localization->str(LSTR_YEAR), time.year);
        DrawText(assets->pFontCreate.get(), {350, 254}, colorTable.Diesel, str5, pGUIWindow_CurrentMenu->frameRect, 0, colorTable.StarkWhite);
        if (currentRestType != REST_NONE) {
            Party::restOneFrame();
        }
    } else if (!_cancelQueued) {
        _cancelQueued = true;
        new OnCancel(pButton_RestUI_Exit->rect.topLeft(), {0, 0}, pButton_RestUI_Exit, localization->str(LSTR_EXIT_REST));
    }
}
