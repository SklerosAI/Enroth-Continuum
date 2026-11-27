#include "GUI/UI/MM7SessionMods.h"

#include <array>
#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/UI/UIMonsterLoot.h"

static void drawButton(Recti rect, std::string_view label) {
    render->FillRect(rect, colorTable.Tacha);
    render->FillRect({rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4}, colorTable.Cioccolato);
    GUIFont *font = assets->pFontLucida.get();
    GUIWindow::DrawText(font, {rect.x + font->AlignText_Center(rect.w, label), rect.y + 4},
                        colorTable.PaleCanary, label, {0, 0, 640, 480});
}

static std::string onOff(bool enabled) {
    return enabled ? "On" : "Off";
}

void drawMM7SessionModsButton() {
    drawButton({19, 315, 214, 26}, "Session mods");
}

GUIWindow_MM7SessionMods::GUIWindow_MM7SessionMods()
    : GUIWindow(WINDOW_MM7_SESSION_MODS, {0, 0}, render->GetRenderDimensions()) {
    CreateButton("SessionMods_Back", {172, 305}, {132, 28}, BUTTON_TYPE_NORMAL, 0,
                 UIMSG_Escape, 0, INPUT_ACTION_INVALID, "Back");
    setKeyboardControlGroup(1, false, 0, 0);
}

void GUIWindow_MM7SessionMods::Update() {
    if (engine->gameTitle() != GameTitle::MM7)
        return;
    render->FillRect({8, 8, 460, 344}, colorTable.Tacha);
    render->FillRect({11, 11, 454, 338}, colorTable.CarnabyTan);
    render->FillRect({15, 15, 446, 330}, colorTable.Cioccolato);
    DrawTitleText(assets->pFontArrus.get(), 0, 28, colorTable.PaleCanary, "Session mods", 0, {8, 8, 460, 344});
    DrawText(assets->pFontLucida.get(), {38, 66}, colorTable.White, "Active in this MM7 session", frameRect);

    const GameTitle title = engine->gameTitle();
    const std::string fortune = fortunesTurnSwitchedOn() ? "Chest + other rewards" :
                                mm7::mods::chestRerollEnabled(title) ? "Chest only" : "Off";
    const std::array<std::string, 6> rows = {
        "Custom portraits: " + std::to_string(assets->customPortraitCount()) + " of 4 loaded",
        "Armor AC overrides: " + std::to_string(pItemTable->privateArmorOverrideCount()) + " loaded",
        "Fresh vendor stock: " + onOff(mm7::mods::vendorRefreshEnabled(title)),
        "All Artifacts + Storage: " + onOff(mm7::mods::allArtifactsStorageEnabled(title)),
        "Fortune's Turn: " + fortune,
        "Dragoon class: " + onOff(mm7::mods::dragoonClassEnabled(title))
    };
    int y = 101;
    for (const std::string &row : rows) {
        DrawText(assets->pFontLucida.get(), {38, y}, colorTable.PaleCanary, row, frameRect);
        y += 29;
    }
    DrawText(assets->pFontLucida.get(), {38, 279}, colorTable.White, "Change launch options in Atlas.", frameRect);
    drawButton({172, 305, 132, 28}, "Back");
}
