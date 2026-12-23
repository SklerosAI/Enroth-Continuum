#include "GUI/UI/MM7SessionMods.h"

#include <algorithm>
#include <array>
#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Objects/Character.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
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

static std::string privateMM8Status(const mm8::mods::PrivateModReport &report) {
    using Status = mm8::mods::PrivateModStatus;
    switch (report.status) {
    case Status::DISABLED: return "Off";
    case Status::MISSING: return "Native (no files)";
    case Status::IGNORED: return "Native (" + std::to_string(report.ignored) + " invalid)";
    case Status::LOADED:
        return std::to_string(report.loaded) + " loaded" +
            (report.ignored ? ", " + std::to_string(report.ignored) + " ignored" : "");
    }
    return "Not loaded";
}

static std::string customRecruitStatus(const mm8::CustomRecruitCatalog *catalog) {
    if (!catalog)
        return "None";
    const auto count = std::ranges::count_if(catalog->instances(), [](const mm8::CustomRecruitInstance &instance) {
        return !mm8::isBuiltinRecruitId(instance.instanceId); // Valkyrie comes with the Dragoon class, not recruits.json.
    });
    return count ? std::to_string(count) + " loaded" : "None";
}

static std::string missingRecruitClasses(const mm8::CustomRecruitDependencies &missing) {
    if (missing.dragoon && missing.enhancedMinotaur)
        return "Custom recruits need: Dragoon class, Enhanced Minotaur";
    if (missing.dragoon)
        return "Custom recruits need: Dragoon class";
    if (missing.enhancedMinotaur)
        return "Custom recruits need: Enhanced Minotaur";
    return {};
}

static std::string enhancedMinotaurStatus() {
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8))
        return "Off";
    if (engine->_mm8SessionResources && engine->_mm8SessionResources->enhancedMinotaurRefusalReason())
        return "Refused";
    return "On";
}

static std::string arenaTorchStatus() {
    if (!engine->config->gameplay.FixMM8ArenaTorches.value())
        return "Off";
    return engine->resources()->hasMM8ArenaTorch() ? "On" : "Needs MM7 art";
}

void drawMM7SessionModsButton() {
    drawButton(engine->gameTitle() == GameTitle::MM8 ? Recti(213, 438, 214, 26) : Recti(19, 315, 214, 26), "Session mods");
}

GUIWindow_MM7SessionMods::GUIWindow_MM7SessionMods()
    : GUIWindow(WINDOW_MM7_SESSION_MODS, {0, 0}, render->GetRenderDimensions()) {
    CreateButton("SessionMods_Back", engine->gameTitle() == GameTitle::MM8 ? Pointi(254, 398) : Pointi(172, 305), {132, 28}, BUTTON_TYPE_NORMAL, 0,
                 UIMSG_Escape, 0, INPUT_ACTION_INVALID, "Back");
    if (engine->gameTitle() == GameTitle::MM8 && mm8::mods::storageEnabled(GameTitle::MM8))
        CreateButton("SessionMods_Storage", {254, 354}, {132, 28}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_OpenMM8Storage, 0, INPUT_ACTION_INVALID, "Item storage");
    setKeyboardControlGroup(static_cast<int>(vButtons.size()), false, 0, 0);
}

void GUIWindow_MM7SessionMods::Update() {
    const auto budget = customCreationPointBudget();
    const std::string creationBudget = "Creation point pool: " + (budget ? std::to_string(*budget) : "Native");
    if (engine->gameTitle() == GameTitle::MM8) {
        render->FillRect({0, 0, 640, 480}, colorTable.Tacha);
        render->FillRect({12, 12, 616, 456}, colorTable.CarnabyTan);
        render->FillRect({18, 18, 604, 444}, colorTable.Cioccolato);
        DrawTitleText(assets->pFontArrus.get(), 0, 48, colorTable.PaleCanary, "Session mods", 0, frameRect);
        DrawText(assets->pFontLucida.get(), {68, 104}, colorTable.White, "Active in this MM8 session", frameRect);
        const bool enabled = mm8::mods::monsterLootRerollEnabled(GameTitle::MM8);
        const bool chests = mm8::mods::chestRerollEnabled(GameTitle::MM8);
        const auto portraitReport = optionalMM8PortraitReport();
        const bool portraitsEnabled = mm8::mods::privatePortraitsEnabled(GameTitle::MM8);
        const std::string portraits = !portraitsEnabled ? "Off" : portraitReport.status == mm8::mods::PrivateModStatus::DISABLED ?
            "Not loaded" : privateMM8Status(portraitReport);
        const auto *catalog = engine->_mm8SessionResources ? engine->_mm8SessionResources->view().customRecruits : nullptr;
        const auto missing = catalog ? catalog->missingDependencies() : mm8::CustomRecruitDependencies{};
        const std::array rows = {
            std::string("Fortune's Turn: ") + (enabled ? "On" : chests ? "Chests only" : "Off"),
            std::string("Monster loot: ") + onOff(enabled && engine->config->gameplay.MM8MonsterLootRerollInGame.value()),
            std::string("Chests & other loot: ") + onOff(chests && engine->config->gameplay.MM8OtherLootRerollInGame.value()),
            std::string("All Artifacts: ") + onOff(mm8::mods::allArtifactsEnabled(GameTitle::MM8)),
            std::string("Item storage: ") + onOff(mm8::mods::storageEnabled(GameTitle::MM8)),
            "Custom portraits: " + portraits,
            "Armor AC overrides: " + privateMM8Status(pItemTable->mm8PrivateArmorReport())
        };
        const std::array classRows = {
            "Dragoon class: " + onOff(mm8::mods::dragoonClassEnabled(GameTitle::MM8)),
            "Enhanced Minotaur: " + enhancedMinotaurStatus(),
            "Custom recruits: " + customRecruitStatus(catalog),
            "Fresh vendor stock: " + onOff(mm8::mods::vendorRefreshEnabled(GameTitle::MM8)),
            "Horseshoe choices: " + onOff(mm8::mods::horseshoeSkillPointChoiceEnabled(GameTitle::MM8)),
            "Arena torches: " + arenaTorchStatus(),
            creationBudget
        };
        int y = 136;
        for (const auto &row : rows) {
            DrawText(assets->pFontLucida.get(), {68, y}, colorTable.PaleCanary, row, frameRect);
            y += 24;
        }
        y = 136;
        for (const auto &row : classRows) {
            DrawText(assets->pFontLucida.get(), {372, y}, colorTable.PaleCanary, row, frameRect);
            y += 24;
        }
        if (missing.appearance)
            DrawText(assets->pFontLucida.get(), {372, y}, colorTable.PaleCanary, "Recruit art missing: Native fallback", frameRect);
        const std::string missingClasses = missingRecruitClasses(missing);
        if (!missingClasses.empty())
            DrawText(assets->pFontLucida.get(), {68, 306}, colorTable.White, missingClasses, frameRect);
        DrawText(assets->pFontLucida.get(), {68, 326}, colorTable.White, "Change launch options in Atlas.", frameRect);
        if (mm8::mods::storageEnabled(GameTitle::MM8))
            drawButton({254, 354, 132, 28}, "Item storage");
        drawButton({254, 398, 132, 28}, "Back");
        return;
    }
    if (engine->gameTitle() != GameTitle::MM7)
        return;
    render->FillRect({8, 8, 460, 344}, colorTable.Tacha);
    render->FillRect({11, 11, 454, 338}, colorTable.CarnabyTan);
    render->FillRect({15, 15, 446, 330}, colorTable.Cioccolato);
    DrawTitleText(assets->pFontArrus.get(), 0, 28, colorTable.PaleCanary, "Session mods", 0, {8, 8, 460, 344});
    DrawText(assets->pFontLucida.get(), {38, 66}, colorTable.White, "Active in this MM7 session", frameRect);

    const GameTitle title = engine->gameTitle();
    const std::array rows = {
        "Custom portraits: " + std::to_string(assets->customPortraitCount()) + " of 4 loaded",
        "Armor AC overrides: " + std::to_string(pItemTable->privateArmorOverrideCount()) + " loaded",
        "Fresh vendor stock: " + onOff(mm7::mods::vendorRefreshEnabled(title)),
        "All Artifacts + Storage: " + onOff(mm7::mods::allArtifactsStorageEnabled(title)),
        "Monster loot rerolls: " + onOff(fortunesTurnSwitchedOn()),
        "Chests & other loot: " + onOff(mm7::mods::chestRerollEnabled(title) && engine->config->gameplay.OtherLootRerollInGame.value()),
        "Dragoon class: " + onOff(mm7::mods::dragoonClassEnabled(title)),
        creationBudget
    };
    int y = 101;
    for (const std::string &row : rows) {
        DrawText(assets->pFontLucida.get(), {38, y}, colorTable.PaleCanary, row, frameRect);
        y += 22;
    }
    DrawText(assets->pFontLucida.get(), {38, 279}, colorTable.White, "Change launch options in Atlas.", frameRect);
    drawButton({172, 305, 132, 28}, "Back");
}
